/* ABR — Artificial Brain Runtime
 * network/autoregressive.c — Rede autorregressiva (PLANO.md §5, etapa 6)
 *
 * Modelo log-linear (ver MODELO.md §12): média dos embeddings dos
 * últimos K tokens -> camada linear -> softmax. Treino por SGD com
 * entropia cruzada. Pesos salvos em formato weights.bin v4 (v5 com
 * a camada escondida MLP opcional, §13.5d).
 *
 * Por que este modelo (e não contagem de n-gramas nem transformer):
 * é uma rede neural de verdade (embeddings + pesos treináveis), cabe
 * na memória do telefone, treina em segundos na CPU e é determinística
 * (semente fixa). O transformer com atenção fica para depois, quando
 * o vocabulário e o corpus forem maiores.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "autoregressive.h"
#include "language/tokenizer.h"
#if defined(ABR_HAVE_VULKAN)
#include "gpu_vulkan.h"
#define ABR_HAVE_GPU 1
#elif defined(ABR_HAVE_OPENCL)
#include "gpu_opencl.h"
#define ABR_HAVE_GPU 1
#endif
#ifdef ABR_HAVE_GPU

/* Limiar do caminho GPU: abaixo de vocab*dim ≈ 200 mil, o custo de
 * lançar kernels por passo não compensa (ver GPU.md). */
#define AR_GPU_MIN_WORK 200000.0

/* ABR_GPU=0 força CPU; ABR_GPU=1 força a tentativa de GPU (ignora o
 * limiar); sem a variável, vale o limiar. Sem dispositivo GPU
 * utilizável, cai para a CPU silenciosamente. */
static int ar_gpu_mode(void)
{
    const char *e = getenv("ABR_GPU");
    if (!e || !*e)
        return 0;
    if (e[0] == '0')
        return -1;
    if (e[0] == '1')
        return 1;
    return 0;
}
#endif

/* PRNG determinístico (xorshift32): pesos iniciais reproduzíveis. */
static uint32_t ar_rng_state = 123456789u;

static float ar_rand_sym(void)
{
    uint32_t x = ar_rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    ar_rng_state = x;
    /* uniforme em [-0.1, 0.1) */
    return ((float)(x % 1000000u) / 1000000.0f) * 0.2f - 0.1f;
}

static void ar_reset_rng(void)
{
    ar_rng_state = 123456789u;
}

/* Pesos posicionais (frente 1(a)): definidos após ar_free. */
static void ar_pos_init_linear(AutoregressiveNet *net);
static void ar_pos_projetar(AutoregressiveNet *net);
static float ar_pos_linear_peso(const AutoregressiveNet *net, int p);
#ifdef ABR_HAVE_GPU
static int ar_pos_eh_linear(const AutoregressiveNet *net);
#endif

int ar_init(AutoregressiveNet *net, int context, int dim, float lr)
{
    if (!net)
        return -1;
    net->context = context > 0 ? context : AR_CONTEXT;
    net->dim = dim > 0 ? dim : AR_DIM;
    net->lr = lr > 0.0f ? lr : AR_LR_DEFAULT;
    net->char_mode = 0;
    net->formato_tags = 0;
    net->vocab_cap = 0;
    net->emb = NULL;
    net->w = NULL;
    net->bias = NULL;
    net->pos_w = NULL;
    net->mlp_h = 0;
    net->mlp_v = NULL;
    net->mlp_c = NULL;
    net->mlp_u = NULL;
    net->attn = NULL;
    net->trained_tokens = 0;
    net->epochs = 0;
    net->text_hashes = NULL;
    net->n_text_hashes = 0;
    net->cap_text_hashes = 0;
    ar_reset_rng();
    /* Peso posicional: nasce linear ((p+1)/soma(1..K)) e aprende
     * com o treino (ver ar_pos_projetar). */
    net->pos_w = (float *)malloc((size_t)net->context * sizeof(float));
    if (!net->pos_w)
        return -1;
    ar_pos_init_linear(net);
    return 0;
}

void ar_free(AutoregressiveNet *net)
{
    if (!net)
        return;
    free(net->emb);
    free(net->w);
    free(net->bias);
    free(net->pos_w);
    free(net->mlp_v);
    free(net->mlp_c);
    free(net->mlp_u);
    if (net->attn) {
        atn_free(net->attn);
        free(net->attn);
    }
    free(net->text_hashes);
    net->emb = NULL;
    net->w = NULL;
    net->bias = NULL;
    net->pos_w = NULL;
    net->mlp_h = 0;
    net->mlp_v = NULL;
    net->mlp_c = NULL;
    net->mlp_u = NULL;
    net->attn = NULL;
    net->text_hashes = NULL;
    net->vocab_cap = 0;
    net->n_text_hashes = 0;
    net->cap_text_hashes = 0;
}

/* --- Pesos posicionais (frente 1(a)) --- */

/* Peso linear da posição p (o perfil fixo antigo). */
static float ar_pos_linear_peso(const AutoregressiveNet *net, int p)
{
    float wsum = (float)(net->context * (net->context + 1)) / 2.0f;
    return (float)(p + 1) / wsum;
}

float ar_pos_peso(const AutoregressiveNet *net, int p)
{
    if (!net || p < 0 || p >= net->context)
        return 0.0f;
    if (!net->pos_w)
        return ar_pos_linear_peso(net, p);
    return net->pos_w[p];
}

/* Inicializa pos_w com o perfil linear. */
static void ar_pos_init_linear(AutoregressiveNet *net)
{
    int p;
    if (!net || !net->pos_w)
        return;
    for (p = 0; p < net->context; p++)
        net->pos_w[p] = ar_pos_linear_peso(net, p);
}

/* Projeção no simplex: corta negativos e renormaliza para soma 1.
 * Se tudo zerou (soma 0), volta ao linear. Mantém o perfil válido
 * depois de cada passo SGD. */
static void ar_pos_projetar(AutoregressiveNet *net)
{
    int p;
    float soma = 0.0f;
    if (!net || !net->pos_w)
        return;
    for (p = 0; p < net->context; p++) {
        if (net->pos_w[p] < 0.0f)
            net->pos_w[p] = 0.0f;
        soma += net->pos_w[p];
    }
    if (!(soma > 0.0f) || !isfinite(soma)) {
        ar_pos_init_linear(net);
        return;
    }
    for (p = 0; p < net->context; p++)
        net->pos_w[p] /= soma;
}

/* Verdadeiro quando pos_w ainda é o linear (dentro de 1e-6): o
 * kernel GPU usa pesos lineares fixos, então só pode treinar
 * modelos com o perfil ainda linear (ver ar_train_ids). Só existe
 * em builds com GPU. */
#ifdef ABR_HAVE_GPU
static int ar_pos_eh_linear(const AutoregressiveNet *net)
{
    int p;
    if (!net || !net->pos_w)
        return 1;
    for (p = 0; p < net->context; p++)
        if (fabsf(net->pos_w[p] - ar_pos_linear_peso(net, p)) > 1e-6f)
            return 0;
    return 1;
}
#endif

int ar_ensure_vocab(AutoregressiveNet *net, size_t vocab_size)
{
    size_t need, i, j;
    float *nemb, *nw, *nbias, *nu = NULL;

    if (!net || vocab_size == 0)
        return -1;
    if ((int)vocab_size <= net->vocab_cap)
        return 0;
    /* Cresce dobrando (mínimo 16) para não realocar a cada palavra. */
    need = net->vocab_cap ? (size_t)net->vocab_cap * 2 : 16;
    while (need < vocab_size)
        need *= 2;
    nemb = (float *)realloc(net->emb, need * (size_t)net->dim * sizeof(float));
    nw = (float *)realloc(net->w, need * (size_t)net->dim * sizeof(float));
    nbias = (float *)realloc(net->bias, need * sizeof(float));
    /* Com MLP ativo, a matriz escondida->saída cresce junto. */
    if (net->mlp_h > 0)
        nu = (float *)realloc(net->mlp_u,
                              need * (size_t)net->mlp_h * sizeof(float));
    if (!nemb || !nw || !nbias || (net->mlp_h > 0 && !nu)) {
        /* Não perde os ponteiros antigos em caso de falha parcial. */
        if (nemb)
            net->emb = nemb;
        if (nw)
            net->w = nw;
        if (nbias)
            net->bias = nbias;
        if (nu)
            net->mlp_u = nu;
        return -1;
    }
    net->emb = nemb;
    net->w = nw;
    net->bias = nbias;
    if (net->mlp_h > 0)
        net->mlp_u = nu;
    /* Inicializa as linhas novas com valores pequenos. */
    for (i = (size_t)net->vocab_cap; i < need; i++) {
        for (j = 0; j < (size_t)net->dim; j++) {
            net->emb[i * (size_t)net->dim + j] = ar_rand_sym();
            net->w[i * (size_t)net->dim + j] = ar_rand_sym();
        }
        net->bias[i] = 0.0f;
        for (j = 0; j < (size_t)net->mlp_h; j++)
            net->mlp_u[i * (size_t)net->mlp_h + j] =
                ar_rand_sym() * (10.0f / sqrtf((float)net->mlp_h));
    }
    net->vocab_cap = (int)need;
    return 0;
}

/* Ativa a camada escondida MLP (ver autoregressive.h). A matriz
 * escondida->saída é alocada para o vocab_cap atual; se o
 * vocabulário ainda não cresceu, ar_ensure_vocab aloca/cresce
 * depois. */
int ar_mlp_ativar(AutoregressiveNet *net, int h)
{
    int m, d;
    float *v, *c, *u = NULL;

    if (!net || h < 1 || h > AR_MLP_MAX_H)
        return -1;
    if (net->mlp_h == h)
        return 0;  /* já ativo com este tamanho: nada a fazer */
    if (net->mlp_h != 0)
        return -1;  /* já tem outra arquitetura: não troca em silêncio */
    v = (float *)malloc((size_t)h * (size_t)net->dim * sizeof(float));
    c = (float *)calloc((size_t)h, sizeof(float));
    if (net->vocab_cap > 0)
        u = (float *)malloc((size_t)net->vocab_cap * (size_t)h *
                            sizeof(float));
    if (!v || !c || (net->vocab_cap > 0 && !u)) {
        free(v);
        free(c);
        free(u);
        return -1;
    }
    if (net->w) {
        /* Identidade escalada (parcial quando h != dim): V =
         * 0,5 [I | 0], U = 2 [W | 0] — a = tanh(0,5 h[0..h)),
         * logits = 2 W[:,0..h) a. Para h = dim e |h| pequeno,
         * tanh(0,5 h) ≈ 0,5 h e os logits partem de ≈ W h — a
         * função que o modelo já tinha. Para h < dim, preserva a
         * parte da função nas primeiras h dimensões; para
         * h > dim, as unidades extras nascem zeradas e aprendem.
         * O treino depois dobra a camada onde ela ajuda. */
        int j;
        for (m = 0; m < h; m++)
            for (d = 0; d < net->dim; d++)
                v[m * net->dim + d] = (m == d) ? 0.5f : 0.0f;
        if (u)
            for (j = 0; j < net->vocab_cap; j++)
                for (m = 0; m < h; m++)
                    u[j * h + m] = m < net->dim
                                       ? 2.0f * net->w[j * net->dim + m]
                                       : 0.0f;
    } else {
        float sv = 10.0f / sqrtf((float)net->dim);
        float su = 10.0f / sqrtf((float)h);
        int j;
        for (m = 0; m < h; m++)
            for (d = 0; d < net->dim; d++)
                v[m * net->dim + d] = ar_rand_sym() * sv;
        if (u)
            for (j = 0; j < net->vocab_cap; j++)
                for (m = 0; m < h; m++)
                    u[j * h + m] = ar_rand_sym() * su;
    }
    net->mlp_h = h;
    net->mlp_v = v;
    net->mlp_c = c;
    net->mlp_u = u;
    return 0;
}

/* Ativa a atenção causal (ver autoregressive.h). A rede vira só
 * o envelope: contexto/dim passam a ser os da atenção, a lr vira
 * a do AdamW (0,003) e emb/w/bias são realocados zerados no
 * tamanho novo (o formato v6 os grava por compatibilidade, mas
 * quem gera é a atenção). */
int ar_atencao_ativar_config(AutoregressiveNet *net, int contexto,
                             int dim, int cabecas, int camadas,
                             int ff)
{
    AtencaoNet *atn;
    float *pos;
    if (!net || !net->char_mode || contexto < 0 || contexto > 512 ||
        dim < 0 || cabecas < 0 || camadas < 0 || ff < 0)
        return -1;
    if (net->attn)
        return 0;
    if (net->trained_tokens > 0 || net->mlp_h > 0)
        return -1; /* não converte modelo treinado em silêncio */
    atn = (AtencaoNet *)calloc(1, sizeof(AtencaoNet));
    if (!atn)
        return -1;
    if (atn_init(atn, 0, contexto, dim, cabecas, camadas, ff) != 0) {
        free(atn);
        return -1;
    }
    free(net->emb);
    free(net->w);
    free(net->bias);
    free(net->pos_w);
    net->emb = net->w = net->bias = NULL;
    net->vocab_cap = 0;
    net->context = atn->contexto;
    net->dim = atn->dim;
    net->lr = 0.003f;
    pos = (float *)malloc((size_t)net->context * sizeof(float));
    if (!pos) {
        atn_free(atn);
        free(atn);
        net->pos_w = NULL;
        return -1;
    }
    net->pos_w = pos;
    ar_pos_init_linear(net);
    net->attn = atn;
    if (ar_ensure_vocab(net, (size_t)atn->vocab) != 0)
        return -1;
    return 0;
}

int ar_atencao_expandir_contexto(AutoregressiveNet *net,
                                 int novo_contexto)
{
    float *pos;
    if (!net || !net->attn || novo_contexto <= net->attn->contexto ||
        novo_contexto > 512)
        return -1;
    if (atn_expandir_contexto(net->attn, novo_contexto) != 0)
        return -1;
    net->context = net->attn->contexto;
    pos = (float *)malloc((size_t)net->context * sizeof(float));
    if (!pos)
        return -1;
    free(net->pos_w);
    net->pos_w = pos;
    ar_pos_init_linear(net);
    return 0;
}

int ar_atencao_expandir_camadas_ff(AutoregressiveNet *net,
                                   int novas_camadas, int novo_ff)
{
    if (!net || !net->attn)
        return -1;
    return atn_expandir_camadas_ff(net->attn, novas_camadas,
                                   novo_ff);
}

int ar_atencao_ativar(AutoregressiveNet *net)
{
    return ar_atencao_ativar_config(net, 0, 0, 0, 0, 0);
}

/* Monta a oculta h (média ponderada dos embeddings dos últimos K
 * tokens, com peso maior para os mais recentes) e os logits; preenche
 * probs com o softmax. `ctx` já vem com os últimos K ids (com <bos>
 * à esquerda se o contexto for curto). Com MLP ativo (mlp_h > 0),
 * `act` recebe as ativações escondidas a = tanh(V h + c) e os
 * logits são U a + bias; sem MLP, `act` pode ser NULL e os logits
 * são W h + bias. */
static int ar_forward(const AutoregressiveNet *net, const Vocabulary *v,
                      const int *ctx, float *hidden, float *act,
                      float *probs)
{
    size_t vs = vocab_size(v);
    size_t j, d, i;
    float mx, sum, z;

    if (!net || !v || !ctx || !hidden || !probs || vs == 0)
        return -1;
    if (net->mlp_h > 0 && (!act || !net->mlp_v || !net->mlp_c ||
                           !net->mlp_u))
        return -1;
    for (d = 0; d < (size_t)net->dim; d++)
        hidden[d] = 0.0f;
    for (i = 0; i < (size_t)net->context; i++) {
        int id = ctx[i];
        float wi;
        if (id < 0 || (size_t)id >= vs)
            return -1;
        /* Peso posicional aprendido (v4); sem ele, o linear. */
        wi = ar_pos_peso(net, (int)i);
        for (d = 0; d < (size_t)net->dim; d++)
            hidden[d] += wi * net->emb[(size_t)id * (size_t)net->dim + d];
    }

    if (net->mlp_h > 0) {
        int m;
        for (m = 0; m < net->mlp_h; m++) {
            z = net->mlp_c[m];
            for (d = 0; d < (size_t)net->dim; d++)
                z += net->mlp_v[m * (size_t)net->dim + d] * hidden[d];
            act[m] = tanhf(z);
        }
    }

    mx = -1e30f;
    for (j = 0; j < vs; j++) {
        z = net->bias[j];
        if (net->mlp_h > 0) {
            int m;
            for (m = 0; m < net->mlp_h; m++)
                z += net->mlp_u[j * (size_t)net->mlp_h + m] * act[m];
        } else {
            for (d = 0; d < (size_t)net->dim; d++)
                z += net->w[j * (size_t)net->dim + d] * hidden[d];
        }
        probs[j] = z;
        if (z > mx)
            mx = z;
    }
    sum = 0.0f;
    for (j = 0; j < vs; j++) {
        probs[j] = expf(probs[j] - mx);
        sum += probs[j];
    }
    if (sum <= 0.0f)
        return -1;
    for (j = 0; j < vs; j++)
        probs[j] /= sum;
    return 0;
}

/* Contexto efetivo: os últimos K ids, preenchidos com <bos> à
 * esquerda quando há menos que K. Escreve em `out` (K posições). */
static void ar_make_context(const int *ids, size_t n_ids, int context, int *out)
{
    size_t i;
    int k;
    for (k = 0; k < context; k++)
        out[k] = AR_BOS_ID;
    for (i = 0; i < n_ids && i < (size_t)context; i++)
        out[context - 1 - (int)i] = ids[n_ids - 1 - i];
}

int ar_predict(const AutoregressiveNet *net, const Vocabulary *v,
               const int *context_ids, size_t n_ctx, float *probs)
{
    int *ctx;
    int rc;

    if (!net || !v || !probs || vocab_size(v) == 0)
        return -1;
    if (net->attn) {
        /* Atenção: logits da última posição + softmax. */
        float *logits;
        size_t j, vs = vocab_size(v);
        float mx = -1e30f, soma = 0.0f;
        if ((int)vs != net->attn->vocab || n_ctx < 1)
            return -1;
        logits = (float *)malloc(vs * sizeof(float));
        if (!logits)
            return -1;
        if (atn_logits(net->attn, context_ids, n_ctx, logits) != 0) {
            free(logits);
            return -1;
        }
        for (j = 0; j < vs; j++)
            if (logits[j] > mx)
                mx = logits[j];
        for (j = 0; j < vs; j++) {
            probs[j] = expf(logits[j] - mx);
            soma += probs[j];
        }
        free(logits);
        if (soma <= 0.0f)
            return -1;
        for (j = 0; j < vs; j++)
            probs[j] /= soma;
        return 0;
    }
    if (ar_ensure_vocab((AutoregressiveNet *)net, vocab_size(v)) != 0)
        return -1;
    ctx = (int *)malloc((size_t)net->context * sizeof(int));
    if (!ctx)
        return -1;
    ar_make_context(context_ids ? context_ids : NULL, n_ctx, net->context, ctx);
    float *hidden = (float *)malloc((size_t)net->dim * sizeof(float));
    float *act = net->mlp_h > 0
                     ? (float *)malloc((size_t)net->mlp_h * sizeof(float))
                     : NULL;
    if (!hidden || (net->mlp_h > 0 && !act)) {
        free(ctx);
        free(hidden);
        free(act);
        return -1;
    }
    rc = ar_forward(net, v, ctx, hidden, act, probs);
    free(ctx);
    free(hidden);
    free(act);
    return rc;
}

/* Um passo SGD com buffers já alocados (hidden, act, probs). */
static double ar_step_bufs(AutoregressiveNet *net, const Vocabulary *v,
                           const int *ctx, int target,
                           float *hidden, float *act, float *probs)
{
    size_t vs = vocab_size(v);
    size_t j, d, i;
    double loss;
    float g, lr = net->lr;

    if (ar_forward(net, v, ctx, hidden, act, probs) != 0)
        return -1.0;
    if (target < 0 || (size_t)target >= vs)
        return -1.0;
    /* Palavra rara em vocabulário grande: a probabilidade dela pode
     * sofrer underflow a 0.0f no softmax (expf de um logit muito
     * abaixo do máximo). Isso NÃO é erro de treino: o gradiente
     * (p - onehot) continua válido com p = 0 e é justamente o que
     * levanta a palavra rara. Só a perda precisa de um piso para o
     * log. (Antes, este caso abortava o treino contínuo inteiro em
     * textos grandes — achado de 2026-12-09 com o livro de 900 KB.) */
    loss = -log((double)(probs[target] > 0.0f ? probs[target] : 1e-12f));

    /* Gradiente da oculta (com os pesos ANTES da atualização): soma
     * dos gradientes dos logits ponderados pela linha de saída.
     * Com MLP, o gradiente atravessa a camada escondida:
     * delta_m = (soma_j g_j U[j][m]) (1 - a_m^2) e
     * dh = soma_m delta_m V[m][.]; U, c e V atualizam com os
     * valores de antes (delta e dh calculados primeiro). */
    float *dh = (float *)malloc((size_t)net->dim * sizeof(float));
    if (!dh)
        return -1.0;
    if (net->mlp_h > 0) {
        int m;
        /* Parâmetros MLP aprendem com lr reduzida (AR_MLP_LR_FACTOR):
         * com lr cheio o viés escondido explode e o tanh satura. */
        float lr_mlp = lr * AR_MLP_LR_FACTOR;
        float *delta = (float *)malloc((size_t)net->mlp_h * sizeof(float));
        if (!delta) {
            free(dh);
            return -1.0;
        }
        for (m = 0; m < net->mlp_h; m++) {
            float s = 0.0f;
            for (j = 0; j < vs; j++) {
                g = probs[j] - ((int)j == target ? 1.0f : 0.0f);
                s += g * net->mlp_u[j * (size_t)net->mlp_h + m];
            }
            delta[m] = s * (1.0f - act[m] * act[m]);
        }
        for (d = 0; d < (size_t)net->dim; d++) {
            dh[d] = 0.0f;
            for (m = 0; m < net->mlp_h; m++)
                dh[d] += delta[m] * net->mlp_v[m * (size_t)net->dim + d];
        }
        /* Atualiza U e o viés de saída (viés com lr cheia, como no
         * linear; U com lr reduzida). */
        for (j = 0; j < vs; j++) {
            g = probs[j] - ((int)j == target ? 1.0f : 0.0f);
            if (g == 0.0f)
                continue;
            for (m = 0; m < net->mlp_h; m++)
                net->mlp_u[j * (size_t)net->mlp_h + m] -= lr_mlp * g * act[m];
            net->bias[j] -= lr * g;
        }
        /* Atualiza V e o viés da escondida. */
        for (m = 0; m < net->mlp_h; m++) {
            for (d = 0; d < (size_t)net->dim; d++)
                net->mlp_v[m * (size_t)net->dim + d] -=
                    lr_mlp * delta[m] * hidden[d];
            net->mlp_c[m] -= lr_mlp * delta[m];
        }
        free(delta);
    } else {
        for (d = 0; d < (size_t)net->dim; d++) {
            dh[d] = 0.0f;
            for (j = 0; j < vs; j++) {
                g = probs[j] - ((int)j == target ? 1.0f : 0.0f);
                dh[d] += g * net->w[j * (size_t)net->dim + d];
            }
        }
        /* Gradiente dos logits: p - onehot(alvo). Atualiza W e o viés. */
        for (j = 0; j < vs; j++) {
            g = probs[j] - ((int)j == target ? 1.0f : 0.0f);
            if (g == 0.0f)
                continue;
            for (d = 0; d < (size_t)net->dim; d++)
                net->w[j * (size_t)net->dim + d] -= lr * g * hidden[d];
            net->bias[j] -= lr * g;
        }
    }
    /* O gradiente da oculta é repartido entre os embeddings do
     * contexto, com os mesmos pesos posicionais do forward. O peso
     * posicional também aprende: d(pos_w[i]) = soma_d dh[d] *
     * emb[ctx[i]][d] — calculado com os embeddings ANTES da
     * atualização (o mesmo id pode aparecer em várias posições).
     * A taxa do pos_w é lr/dim: o gradiente soma `dim` termos, e
     * sem a divisão cada passo moveria os pesos (da ordem de 0,01)
     * mais que o próprio valor deles. Depois do passo, projeção
     * no simplex (corta negativos, soma 1). */
    {
        float *dpos = (float *)malloc((size_t)net->context *
                                      sizeof(float));
        float lr_pos = lr / (float)net->dim;
        if (!dpos) {
            free(dh);
            return -1.0;
        }
        /* Primeiro todos os gradientes (o mesmo id pode aparecer
         * em várias posições — ex.: <bos> preenche o contexto
         * curto — e o gradiente tem que usar o embedding de antes
         * da atualização). */
        for (i = 0; i < (size_t)net->context; i++) {
            int id = ctx[i];
            dpos[i] = 0.0f;
            for (d = 0; d < (size_t)net->dim; d++)
                dpos[i] += dh[d] *
                           net->emb[(size_t)id * (size_t)net->dim + d];
        }
        for (i = 0; i < (size_t)net->context; i++) {
            int id = ctx[i];
            float wi = ar_pos_peso(net, (int)i);
            for (d = 0; d < (size_t)net->dim; d++)
                net->emb[(size_t)id * (size_t)net->dim + d] -=
                    lr * wi * dh[d];
        }
        if (net->pos_w) {
            for (i = 0; i < (size_t)net->context; i++)
                net->pos_w[i] -= lr_pos * dpos[i];
            ar_pos_projetar(net);
        }
        free(dpos);
    }
    free(dh);
    net->trained_tokens++;
    return loss;
}

double ar_train_step(AutoregressiveNet *net, Vocabulary *v,
                     const int *context_ids, size_t n_ctx, int target)
{
    int *ctx;
    float *hidden, *act, *probs;
    double loss;

    if (!net || !v || target < 0 || (size_t)target >= vocab_size(v))
        return -1.0;
    if (net->attn)
        return -1.0; /* atenção treina em lote (ar_train_ids) */
    if (ar_ensure_vocab(net, vocab_size(v)) != 0)
        return -1.0;
    ctx = (int *)malloc((size_t)net->context * sizeof(int));
    hidden = (float *)malloc((size_t)net->dim * sizeof(float));
    act = net->mlp_h > 0
              ? (float *)malloc((size_t)net->mlp_h * sizeof(float))
              : NULL;
    probs = (float *)malloc(vocab_size(v) * sizeof(float));
    if (!ctx || !hidden || !probs || (net->mlp_h > 0 && !act)) {
        free(ctx);
        free(hidden);
        free(act);
        free(probs);
        return -1.0;
    }
    ar_make_context(context_ids, n_ctx, net->context, ctx);
    loss = ar_step_bufs(net, v, ctx, target, hidden, act, probs);
    free(ctx);
    free(hidden);
    free(act);
    free(probs);
    return loss;
}

double ar_train_ids(AutoregressiveNet *net, Vocabulary *v,
                    const int *ids, size_t n_ids, int epochs)
{
    int *ctx;
    float *hidden, *act, *probs;
    double epoch_loss = -1.0;
    int e;
    size_t i;

    if (!net || !v || !ids || n_ids < 2 || epochs < 1)
        return -1.0;
    if (net->attn) {
        double lr = net->lr > 0.02f ? 0.003 : (double)net->lr;
        /* Texto curto (troca de conversa do treino autônomo):
         * poucos passos Adam com a lr cheia deslocam todos os
         * pesos e apagam o dataset (medido: 3 trocas destruíam
         * a geração). Texto curto treina com lr 10x menor —
         * aprende devagar, sem esquecer. */
        if (n_ids < 5000)
            lr *= 0.1;
        double perda = atn_treinar_fluxo(net->attn, ids, n_ids,
                                         epochs, lr);
        if (perda < 0.0)
            return -1.0;
        net->trained_tokens += (uint64_t)epochs * (n_ids - 1);
        net->epochs += (uint64_t)epochs;
        return perda;
    }
    if (ar_ensure_vocab(net, vocab_size(v)) != 0)
        return -1.0;
#ifdef ABR_HAVE_GPU
    {
        int gm = ar_gpu_mode();
        size_t vs = vocab_size(v);
        /* O kernel GPU usa pesos lineares fixos e não conhece a
         * camada escondida: só pode treinar enquanto pos_w ainda é
         * o linear e não há MLP. Nos outros casos, cai para a CPU. */
        if (gm >= 0 && net->mlp_h == 0 && ar_pos_eh_linear(net) &&
            (gm == 1 || (double)vs * (double)net->dim >= AR_GPU_MIN_WORK)) {
            double gl = -1.0;
            uint64_t gsteps = 0;
            if (abr_gpu_train(net->emb, net->w, net->bias,
                              (int)vs, net->dim, net->context,
                              ids, n_ids, epochs, net->lr,
                              &gl, &gsteps) == 0) {
                net->trained_tokens += gsteps;
                net->epochs += (uint64_t)epochs;
                return gl;
            }
            /* Falhou (sem dispositivo, erro de driver...): segue
             * para a CPU com as matrizes intactas. */
        }
    }
#endif
    ctx = (int *)malloc((size_t)net->context * sizeof(int));
    hidden = (float *)malloc((size_t)net->dim * sizeof(float));
    act = net->mlp_h > 0
              ? (float *)malloc((size_t)net->mlp_h * sizeof(float))
              : NULL;
    probs = (float *)malloc(vocab_size(v) * sizeof(float));
    if (!ctx || !hidden || !probs || (net->mlp_h > 0 && !act)) {
        free(ctx);
        free(hidden);
        free(act);
        free(probs);
        return -1.0;
    }
    for (e = 0; e < epochs; e++) {
        double total = 0.0;
        size_t steps = 0;
        /* Posição i: contexto = ids[i-K..i-1], alvo = ids[i]. */
        for (i = 1; i < n_ids; i++) {
            size_t start = i >= (size_t)net->context ? i - (size_t)net->context : 0;
            ar_make_context(ids + start, i - start, net->context, ctx);
            double l = ar_step_bufs(net, v, ctx, ids[i], hidden, act, probs);
            if (l < 0.0) {
                free(ctx);
                free(hidden);
                free(act);
                free(probs);
                return -1.0;
            }
            total += l;
            steps++;
        }
        epoch_loss = steps ? total / (double)steps : -1.0;
        net->epochs++;
    }
    free(ctx);
    free(hidden);
    free(act);
    free(probs);
    return epoch_loss;
}

double ar_train_text(AutoregressiveNet *net, Vocabulary *v,
                     const char *text, int epochs)
{
    int *ids;
    size_t cap, n = 0;
    double loss;
    int r;

    if (!net || !v || !text || !*text || epochs < 1)
        return -1.0;
    /* Reserva os tokens especiais primeiro: ids fixos 0 e 1. No
     * modo caracteres, semeia o vocabulário fixo de 129 (que já
     * inclui <bos>/<fim>); no modo palavra, adiciona os dois. */
    if (net->char_mode) {
        if (tokenizer_vocab_init_char(v) != 0)
            return -1.0;
    } else {
        if (vocab_add(v, AR_BOS) != AR_BOS_ID)
            return -1.0;
        if (vocab_add(v, AR_FIM) != AR_FIM_ID)
            return -1.0;
    }
    /* O texto pode ter, no pior caso, 1 token por byte. */
    cap = strlen(text) + 3;
    ids = (int *)malloc(cap * sizeof(int));
    if (!ids)
        return -1.0;
    ids[n++] = AR_BOS_ID;
    r = net->char_mode
            ? tokenizer_encode_char(text, ids + 1, cap - 2)
            : tokenizer_encode(v, text, ids + 1, cap - 2);
    if (r < 0) {
        free(ids);
        return -1.0;
    }
    n += (size_t)r;
    if (n >= cap) {
        free(ids);
        return -1.0;
    }
    ids[n++] = AR_FIM_ID;
    if (ar_ensure_vocab(net, vocab_size(v)) != 0) {
        free(ids);
        return -1.0;
    }
    loss = ar_train_ids(net, v, ids, n, epochs);
    free(ids);
    return loss;
}

int ar_generate(const AutoregressiveNet *net, const Vocabulary *v,
                const int *prompt_ids, size_t n_prompt,
                int max_tokens, int *out_ids)
{
    int *ctx;
    float *hidden, *act, *probs;
    int generated = 0;
    int t;

    if (!net || !v || !prompt_ids || n_prompt == 0 || max_tokens < 1 || !out_ids)
        return -1;
    if (net->attn)
        return atn_gerar(net->attn, prompt_ids, n_prompt, max_tokens,
                         out_ids, NULL, 0, NULL, 0.0, 1,
                         net->formato_tags ? 2 : 0);
    if (ar_ensure_vocab((AutoregressiveNet *)net, vocab_size(v)) != 0)
        return -1;
    ctx = (int *)malloc((size_t)net->context * sizeof(int));
    hidden = (float *)malloc((size_t)net->dim * sizeof(float));
    act = net->mlp_h > 0
              ? (float *)malloc((size_t)net->mlp_h * sizeof(float))
              : NULL;
    probs = (float *)malloc(vocab_size(v) * sizeof(float));
    if (!ctx || !hidden || !probs || (net->mlp_h > 0 && !act)) {
        free(ctx);
        free(hidden);
        free(act);
        free(probs);
        return -1;
    }
    /* Contexto deslizante: últimos K ids (prompt + gerados). */
    int *window = (int *)malloc((n_prompt + (size_t)max_tokens) * sizeof(int));
    if (!window) {
        free(ctx);
        free(hidden);
        free(act);
        free(probs);
        return -1;
    }
    size_t wlen = 0;
    for (size_t i = 0; i < n_prompt; i++)
        window[wlen++] = prompt_ids[i];

    for (t = 0; t < max_tokens; t++) {
        size_t start = wlen >= (size_t)net->context ? wlen - (size_t)net->context : 0;
        ar_make_context(window + start, wlen - start, net->context, ctx);
        if (ar_forward(net, v, ctx, hidden, act, probs) != 0)
            break;
        /* Argmax, sem o <bos> (ele nunca é alvo no treino). */
        int best = -1;
        float bestp = -1.0f;
        for (size_t j = 1; j < vocab_size(v); j++) {
            if (probs[j] > bestp) {
                bestp = probs[j];
                best = (int)j;
            }
        }
        if (best < 0)
            break;
        if (best == AR_FIM_ID)
            break;  /* fim da sequência: não entra na saída */
        out_ids[generated++] = best;
        window[wlen++] = best;
    }
    free(ctx);
    free(hidden);
    free(act);
    free(probs);
    free(window);
    return generated;
}

/* Registro de textos treinados (v0.4.0): hashes FNV-1a guardados no
 * modelo e persistidos no arquivo (v2). */
int ar_hash_has(const AutoregressiveNet *net, uint64_t hash)
{
    size_t i;

    if (!net)
        return 0;
    for (i = 0; i < net->n_text_hashes; i++)
        if (net->text_hashes[i] == hash)
            return 1;
    return 0;
}

int ar_hash_add(AutoregressiveNet *net, uint64_t hash)
{
    uint64_t *novo;
    size_t need;

    if (!net)
        return -1;
    if (ar_hash_has(net, hash))
        return 1;
    if (net->n_text_hashes >= net->cap_text_hashes) {
        need = net->cap_text_hashes ? net->cap_text_hashes * 2 : 16;
        novo = (uint64_t *)realloc(net->text_hashes, need * sizeof(uint64_t));
        if (!novo)
            return -1;
        net->text_hashes = novo;
        net->cap_text_hashes = need;
    }
    net->text_hashes[net->n_text_hashes++] = hash;
    return 0;
}

/* ---- Formato weights.bin (v1 a v5; ver MODELO.md §12.5, §13.5,
 * §13.5b, §13.5c e §13.5d) ---- */

#define AR_MAGIC "ABRW"

static int write_u32(FILE *f, uint32_t x)
{
    return fwrite(&x, sizeof(x), 1, f) == 1 ? 0 : -1;
}

static int write_u64(FILE *f, uint64_t x)
{
    return fwrite(&x, sizeof(x), 1, f) == 1 ? 0 : -1;
}

static int write_f32(FILE *f, float x)
{
    return fwrite(&x, sizeof(x), 1, f) == 1 ? 0 : -1;
}

static int read_u32(FILE *f, uint32_t *x)
{
    return fread(x, sizeof(*x), 1, f) == 1 ? 0 : -1;
}

static int read_u64(FILE *f, uint64_t *x)
{
    return fread(x, sizeof(*x), 1, f) == 1 ? 0 : -1;
}

static int read_f32(FILE *f, float *x)
{
    return fread(x, sizeof(*x), 1, f) == 1 ? 0 : -1;
}

int ar_save(const AutoregressiveNet *net, const Vocabulary *v, const char *path)
{
    FILE *f;
    size_t vs, i, d;

    if (!net || !v || !path)
        return -1;
    vs = vocab_size(v);
    if (vs == 0)
        return -1;
    f = fopen(path, "wb");
    if (!f)
        return -1;
    int rc = 0;
    if (fwrite(AR_MAGIC, 1, 4, f) != 4)
        rc = -1;
    /* v6 só quando há atenção, v5 só quando há camada MLP: modelo
     * linear continua v4, para o binário já publicado seguir
     * lendo os modelos antigos. */
    if (rc == 0 && write_u32(f, net->attn ? AR_FORMAT_VERSION_ATN
                               : net->mlp_h > 0 ? AR_FORMAT_VERSION_MLP
                                               : AR_FORMAT_VERSION) != 0)
        rc = -1;
    if (rc == 0 && write_u32(f, (uint32_t)net->context) != 0)
        rc = -1;
    if (rc == 0 && write_u32(f, (uint32_t)net->dim) != 0)
        rc = -1;
    if (rc == 0 && write_u32(f, (uint32_t)vs) != 0)
        rc = -1;
    if (rc == 0 && write_u64(f, net->trained_tokens) != 0)
        rc = -1;
    if (rc == 0 && write_u64(f, net->epochs) != 0)
        rc = -1;
    if (rc == 0 && write_f32(f, net->lr) != 0)
        rc = -1;
    /* Modo (v3): 0 = palavras, 1 = caracteres, 2 = caracteres
     * com tags antigas, 3 = caracteres com tags próprias. */
    if (rc == 0 && write_u32(f, (uint32_t)(net->char_mode
                              ? (net->formato_tags == 2 ? 3
                                 : net->formato_tags ? 2 : 1) : 0)) != 0)
        rc = -1;
    /* Pesos posicionais (v4): um float por posição da janela. */
    if (rc == 0) {
        int p;
        for (p = 0; p < net->context; p++)
            if (write_f32(f, ar_pos_peso(net, p)) != 0) {
                rc = -1;
                break;
            }
    }
    /* Vocabulário: tamanho + bytes de cada palavra, em ordem de id. */
    for (i = 0; rc == 0 && i < vs; i++) {
        const char *w = vocab_word(v, (int)i);
        uint32_t len = w ? (uint32_t)strlen(w) : 0;
        if (write_u32(f, len) != 0)
            rc = -1;
        else if (len > 0 && fwrite(w, 1, len, f) != len)
            rc = -1;
    }
    /* Embeddings, pesos de saída e viés (float32). */
    for (i = 0; rc == 0 && i < vs; i++)
        for (d = 0; d < (size_t)net->dim; d++)
            if (write_f32(f, net->emb[i * (size_t)net->dim + d]) != 0)
                rc = -1;
    for (i = 0; rc == 0 && i < vs; i++)
        for (d = 0; d < (size_t)net->dim; d++)
            if (write_f32(f, net->w[i * (size_t)net->dim + d]) != 0)
                rc = -1;
    for (i = 0; rc == 0 && i < vs; i++)
        if (write_f32(f, net->bias[i]) != 0)
            rc = -1;
    /* Bloco MLP (v5): H, V [H][dim], c [H], U [vs][H]. Fica entre
     * o viés e o registro de hashes. */
    if (rc == 0 && net->mlp_h > 0) {
        int m;
        if (write_u32(f, (uint32_t)net->mlp_h) != 0)
            rc = -1;
        for (m = 0; rc == 0 && m < net->mlp_h; m++)
            for (d = 0; d < (size_t)net->dim; d++)
                if (write_f32(f, net->mlp_v[m * (size_t)net->dim + d]) != 0)
                    rc = -1;
        for (m = 0; rc == 0 && m < net->mlp_h; m++)
            if (write_f32(f, net->mlp_c[m]) != 0)
                rc = -1;
        for (i = 0; rc == 0 && i < vs; i++)
            for (m = 0; m < net->mlp_h; m++)
                if (write_f32(f, net->mlp_u[i * (size_t)net->mlp_h + m]) != 0)
                    rc = -1;
    }
    /* Bloco de atenção (v6): configuração + pesos, entre o viés e
     * o registro de hashes. */
    if (rc == 0 && net->attn) {
        AtencaoNet *a = net->attn;
        size_t pi;
        if (write_u32(f, (uint32_t)a->vocab) != 0 ||
            write_u32(f, (uint32_t)a->contexto) != 0 ||
            write_u32(f, (uint32_t)a->dim) != 0 ||
            write_u32(f, (uint32_t)a->cabecas) != 0 ||
            write_u32(f, (uint32_t)a->camadas) != 0 ||
            write_u32(f, (uint32_t)a->ff) != 0 ||
            write_u64(f, a->adam_t) != 0 ||
            write_u32(f, a->rng) != 0)
            rc = -1;
        for (pi = 0; rc == 0 && pi < a->n_params; pi++)
            if (write_f32(f, a->params[pi]) != 0)
                rc = -1;
    }
    /* Registro de textos treinados (v2 e v3): quantos hashes + os hashes. */
    if (rc == 0 && write_u32(f, (uint32_t)net->n_text_hashes) != 0)
        rc = -1;
    for (i = 0; rc == 0 && i < net->n_text_hashes; i++)
        if (write_u64(f, net->text_hashes[i]) != 0)
            rc = -1;
    if (fclose(f) != 0)
        rc = -1;
    return rc;
}

int ar_load(AutoregressiveNet *net, Vocabulary *v, const char *path)
{
    FILE *f;
    char magic[4];
    uint32_t version, context, dim, vs;
    uint32_t mode = 0;  /* v1/v2 não têm o campo: sempre palavras */
    uint64_t trained_tokens, epochs;
    float lr;
    size_t i, d;
    int rc = 0;

    if (!net || !v || !path)
        return -1;
    f = fopen(path, "rb");
    if (!f)
        return -1;
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, AR_MAGIC, 4) != 0)
        rc = -1;
    if (rc == 0 && read_u32(f, &version) != 0)
        rc = -1;
    /* v1 a v5 são legíveis; v1 não tem o registro de textos (fica
     * vazio), v1/v2 não têm o modo (sempre palavras), v<=3 não têm
     * os pesos posicionais (ficam com o linear) e v<=4 não têm a
     * camada MLP (mlp_h = 0, log-linear). */
    if (rc == 0 && version != AR_FORMAT_VERSION_ATN &&
        version != AR_FORMAT_VERSION_MLP &&
        version != AR_FORMAT_VERSION && version != 3 &&
        version != 2 && version != AR_FORMAT_VERSION_MIN)
        rc = -1;
    if (rc == 0 && read_u32(f, &context) != 0)
        rc = -1;
    if (rc == 0 && read_u32(f, &dim) != 0)
        rc = -1;
    if (rc == 0 && read_u32(f, &vs) != 0)
        rc = -1;
    if (rc == 0 && (context == 0 || context > 512 || dim == 0 || dim > 1024 ||
                    vs == 0 || vs > 1000000))
        rc = -1;
    if (rc == 0 && read_u64(f, &trained_tokens) != 0)
        rc = -1;
    if (rc == 0 && read_u64(f, &epochs) != 0)
        rc = -1;
    if (rc == 0 && read_f32(f, &lr) != 0)
        rc = -1;
    /* Modo (v3+). Modo caracteres: vocabulário atual (129) ou o
     * antigo de 64, que é migrado no fim da carga (alfabeto
     * expandido em 2026-12-13, ids antigos intactos). */
    if (rc == 0 && version >= 3) {
        if (read_u32(f, &mode) != 0)
            rc = -1;
        else if (mode > 3)
            rc = -1;
        else if (mode >= 1 && vs != TOKENIZER_CHAR_VOCAB &&
                 vs != TOKENIZER_CHAR_VOCAB_ANTIGO)
            rc = -1;
    }
    if (rc != 0) {
        fclose(f);
        return -1;
    }
    /* Reconstrói a rede e o vocabulário do zero. */
    ar_free(net);
    vocab_free(v);
    if (ar_init(net, (int)context, (int)dim, lr) != 0) {
        fclose(f);
        return -1;
    }
    net->char_mode = mode >= 1 ? 1 : 0;
    net->formato_tags = mode == 3 ? 2 : mode == 2 ? 1 : 0;
    if (vocab_init(v, 0) != 0) {
        fclose(f);
        ar_free(net);
        return -1;
    }
    if (ar_ensure_vocab(net, vs) != 0) {
        fclose(f);
        ar_free(net);
        vocab_free(v);
        return -1;
    }
    net->trained_tokens = trained_tokens;
    net->epochs = epochs;
    /* Pesos posicionais (v4): lidos logo após o modo, antes do
     * vocabulário. v<=3 não têm o campo: ficam com o linear do
     * ar_init. Valores inválidos (não-finitos, negativos, soma
     * fora de (0,5; 2,0)) recusam o arquivo; depois da leitura, a
     * soma é normalizada para 1 exato. */
    if (rc == 0 && version >= 4) {
        float soma = 0.0f;
        int p;
        for (p = 0; rc == 0 && p < (int)context; p++) {
            float a;
            if (read_f32(f, &a) != 0) {
                rc = -1;
                break;
            }
            if (!isfinite(a) || a < 0.0f) {
                rc = -1;
                break;
            }
            net->pos_w[p] = a;
            soma += a;
        }
        if (rc == 0 && !(soma > 0.5f && soma < 2.0f))
            rc = -1;
        if (rc == 0)
            for (p = 0; p < (int)context; p++)
                net->pos_w[p] /= soma;
    }
    /* Vocabulário: as palavras entram em ordem e ganham os mesmos ids. */
    for (i = 0; rc == 0 && i < vs; i++) {
        uint32_t len;
        char *word;
        if (read_u32(f, &len) != 0 || len > 10000) {
            rc = -1;
            break;
        }
        word = (char *)malloc((size_t)len + 1);
        if (!word) {
            rc = -1;
            break;
        }
        if (len > 0 && fread(word, 1, len, f) != len) {
            free(word);
            rc = -1;
            break;
        }
        word[len] = '\0';
        if (vocab_add(v, word) != (int)i) {
            free(word);
            rc = -1;
            break;
        }
        free(word);
    }
    /* Modo caracteres: o vocabulário carregado tem que ser o fixo
     * (129 atual ou 64 antigo), na ordem certa — senão o arquivo
     * não é um modelo de caracteres íntegro. E trava o
     * vocabulário, como no treino. */
    if (rc == 0 && mode >= 1) {
        const char *w0 = vocab_word(v, 0);
        const char *w1 = vocab_word(v, 1);
        if (!w0 || strcmp(w0, "<bos>") != 0 ||
            !w1 || strcmp(w1, "<fim>") != 0)
            rc = -1;
        for (i = 0; rc == 0 && i + 2 < vs; i++) {
            const char *w = vocab_word(v, (int)(2 + i));
            const char *esperada = tokenizer_char_at((int)i);
            if (!w || !esperada || strcmp(w, esperada) != 0)
                rc = -1;
        }
        if (rc == 0)
            vocab_set_fixed(v, 1);
    }
    for (i = 0; rc == 0 && i < vs; i++)
        for (d = 0; d < (size_t)dim; d++)
            if (read_f32(f, &net->emb[i * (size_t)dim + d]) != 0)
                rc = -1;
    for (i = 0; rc == 0 && i < vs; i++)
        for (d = 0; d < (size_t)dim; d++)
            if (read_f32(f, &net->w[i * (size_t)dim + d]) != 0)
                rc = -1;
    for (i = 0; rc == 0 && i < vs; i++)
        if (read_f32(f, &net->bias[i]) != 0)
            rc = -1;
    /* Bloco MLP (v5): H, V [H][dim], c [H], U [vs][H], entre o
     * viés e o registro de hashes. H fora de [1, AR_MLP_MAX_H] ou
     * peso não-finito recusa o arquivo. (v6 não tem bloco MLP:
     * tem bloco de atenção, logo abaixo.) */
    if (rc == 0 && version == AR_FORMAT_VERSION_MLP) {
        uint32_t h = 0;
        int m;
        if (read_u32(f, &h) != 0 || h < 1 || h > AR_MLP_MAX_H) {
            rc = -1;
        } else {
            net->mlp_v = (float *)malloc((size_t)h * (size_t)dim *
                                         sizeof(float));
            net->mlp_c = (float *)malloc((size_t)h * sizeof(float));
            net->mlp_u = (float *)malloc((size_t)net->vocab_cap *
                                         (size_t)h * sizeof(float));
            if (!net->mlp_v || !net->mlp_c || !net->mlp_u)
                rc = -1;
            else
                net->mlp_h = (int)h;
        }
        for (m = 0; rc == 0 && m < net->mlp_h; m++)
            for (d = 0; d < (size_t)dim; d++) {
                float x;
                if (read_f32(f, &x) != 0 || !isfinite(x))
                    rc = -1;
                else
                    net->mlp_v[m * (size_t)dim + d] = x;
            }
        for (m = 0; rc == 0 && m < net->mlp_h; m++) {
            float x;
            if (read_f32(f, &x) != 0 || !isfinite(x))
                rc = -1;
            else
                net->mlp_c[m] = x;
        }
        for (i = 0; rc == 0 && i < vs; i++)
            for (m = 0; m < net->mlp_h; m++) {
                float x;
                if (read_f32(f, &x) != 0 || !isfinite(x))
                    rc = -1;
                else
                    net->mlp_u[i * (size_t)net->mlp_h + m] = x;
            }
    }
    /* Bloco de atenção (v6): configuração + pesos. Configuração
     * divergente do cabeçalho (contexto/dim/vocab) ou peso
     * não-finito recusa o arquivo. */
    if (rc == 0 && version == AR_FORMAT_VERSION_ATN) {
        uint32_t av, actx, adim, acab, acam, aff, arng;
        uint64_t aadam;
        AtencaoNet *a = NULL;
        size_t pi;
        if (read_u32(f, &av) != 0 || read_u32(f, &actx) != 0 ||
            read_u32(f, &adim) != 0 || read_u32(f, &acab) != 0 ||
            read_u32(f, &acam) != 0 || read_u32(f, &aff) != 0 ||
            read_u64(f, &aadam) != 0 || read_u32(f, &arng) != 0)
            rc = -1;
        else if (av != vs || actx != context || adim != dim)
            rc = -1;
        else {
            a = (AtencaoNet *)calloc(1, sizeof(AtencaoNet));
            if (!a || atn_init(a, (int)av, (int)actx, (int)adim,
                               (int)acab, (int)acam, (int)aff) != 0)
                rc = -1;
        }
        if (rc == 0) {
            a->adam_t = aadam;
            a->rng = arng ? arng : a->rng;
            for (pi = 0; rc == 0 && pi < a->n_params; pi++) {
                float x;
                if (read_f32(f, &x) != 0 || !isfinite(x))
                    rc = -1;
                else
                    a->params[pi] = x;
            }
        }
        if (rc == 0)
            net->attn = a;
        else if (a) {
            atn_free(a);
            free(a);
        }
    }
    /* Registro de textos treinados (v2 e v3). v1 não tem: fica vazio. */
    if (rc == 0 && version >= 2) {
        uint32_t n_hashes = 0;
        if (read_u32(f, &n_hashes) != 0 || n_hashes > 100000) {
            rc = -1;
        } else {
            for (i = 0; rc == 0 && i < n_hashes; i++) {
                uint64_t h;
                if (read_u64(f, &h) != 0) {
                    rc = -1;
                    break;
                }
                if (ar_hash_add(net, h) < 0)
                    rc = -1;
            }
        }
    }
    if (fclose(f) != 0)
        rc = -1;
    /* Migração do alfabeto antigo (64 -> 129): o checkpoint de
     * caracteres anterior a 2026-12-13 carrega expandido — os ids
     * 0..63 e os pesos deles ficam intactos, os caracteres novos
     * (acentos, símbolos, emojis) entram no fim com linhas novas
     * inicializadas pequenas por ar_ensure_vocab, prontas para o
     * treino contínuo ensinar. Salvar depois grava já no tamanho
     * novo. */
    if (rc == 0 && mode == 1 && vs == TOKENIZER_CHAR_VOCAB_ANTIGO) {
        int i2;
        vocab_set_fixed(v, 0);
        if (ar_ensure_vocab(net, TOKENIZER_CHAR_VOCAB) != 0)
            rc = -1;
        for (i2 = TOKENIZER_CHAR_N_ANTIGO;
             rc == 0 && i2 < TOKENIZER_CHAR_N; i2++) {
            if (vocab_add(v, tokenizer_char_at(i2)) != 2 + i2)
                rc = -1;
        }
        if (rc == 0)
            vocab_set_fixed(v, 1);
    }
    if (rc != 0) {
        ar_free(net);
        vocab_free(v);
        return -1;
    }
    return 0;
}

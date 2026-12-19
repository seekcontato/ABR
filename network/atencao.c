/* ABR — Artificial Brain Runtime
 * network/atencao.c — Atenção causal do zero (ver atencao.h)
 *
 * Todos os pesos vivem num vetor só (`params`), nesta ordem:
 *   emb_token [V][D], emb_pos [T][D],
 *   por camada: ln1_g, ln1_b, Wq, bq, Wk, bk, Wv, bv, Wo, bo,
 *               ln2_g, ln2_b, W1, b1, W2, b2,
 *   lnf_g, lnf_b, viés_saída [V].
 * Matrizes são [entrada][saída] (W[i*O+o]): a multiplicação
 * X·W vira somas saxpy sobre linhas contíguas, que o compilador
 * vetoriza sem biblioteca nenhuma. A cabeça de saída é amarrada
 * ao embedding (logits = h·embᵀ + viés): menos parâmetros e o
 * gradiente ensina o embedding dos dois lados.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "atencao.h"

#define ATN_LN_EPS 1e-5f
#define ATN_LOTE 24

/* ---- layout dos parâmetros ---- */

static size_t camada_tamanho(const AtencaoNet *net)
{
    size_t D = (size_t)net->dim, F = (size_t)net->ff;
    /* ln1(2D) q/k/v/o (4·D² + 4D) ln2(2D) ff (2·D·F + F + D) */
    return 2 * D + 4 * D * D + 4 * D + 2 * D + 2 * D * F + F + D;
}

static size_t total_params(const AtencaoNet *net)
{
    size_t D = (size_t)net->dim;
    return (size_t)net->vocab * D + (size_t)net->contexto * D +
           (size_t)net->camadas * camada_tamanho(net) + 2 * D +
           (size_t)net->vocab;
}

/* Ponteiros de uma camada dentro de `base` (params ou gradiente:
 * o layout é o mesmo). */
typedef struct {
    float *ln1_g, *ln1_b, *wq, *bq, *wk, *bk, *wv, *bv, *wo, *bo;
    float *ln2_g, *ln2_b, *w1, *b1, *w2, *b2;
} CamadaPtr;

static CamadaPtr camada_ptr(const AtencaoNet *net, float *base, int camada)
{
    size_t D = (size_t)net->dim, F = (size_t)net->ff;
    float *p = base + (size_t)net->vocab * D +
               (size_t)net->contexto * D +
               (size_t)camada * camada_tamanho(net);
    CamadaPtr c;
    c.ln1_g = p; p += D;
    c.ln1_b = p; p += D;
    c.wq = p; p += D * D;
    c.bq = p; p += D;
    c.wk = p; p += D * D;
    c.bk = p; p += D;
    c.wv = p; p += D * D;
    c.bv = p; p += D;
    c.wo = p; p += D * D;
    c.bo = p; p += D;
    c.ln2_g = p; p += D;
    c.ln2_b = p; p += D;
    c.w1 = p; p += D * F;
    c.b1 = p; p += F;
    c.w2 = p; p += F * D;
    c.b2 = p;
    return c;
}

static float *emb_token(const AtencaoNet *net, float *base)
{
    (void)net;
    return base;
}

static float *emb_pos(const AtencaoNet *net, float *base)
{
    return base + (size_t)net->vocab * (size_t)net->dim;
}

static float *lnf_g(const AtencaoNet *net, float *base)
{
    return base + (size_t)net->vocab * (size_t)net->dim +
           (size_t)net->contexto * (size_t)net->dim +
           (size_t)net->camadas * camada_tamanho(net);
}

static float *lnf_b(const AtencaoNet *net, float *base)
{
    return lnf_g(net, base) + net->dim;
}

static float *vies_saida(const AtencaoNet *net, float *base)
{
    return lnf_b(net, base) + net->dim;
}

/* ---- PRNG determinístico (xorshift32) ---- */

static uint32_t atn_rand(AtencaoNet *net)
{
    uint32_t x = net->rng ? net->rng : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    net->rng = x;
    return x;
}

static float atn_uniforme(AtencaoNet *net) /* [-1, 1) */
{
    return (float)(atn_rand(net) % 1000000u) / 500000.0f - 1.0f;
}

/* Gaussiana aproximada (soma de 4 uniformes) com o desvio dado. */
static float atn_gauss(AtencaoNet *net, float desvio)
{
    float s = atn_uniforme(net) + atn_uniforme(net) +
              atn_uniforme(net) + atn_uniforme(net);
    return s * 0.8660254f * desvio; /* var(soma)=4/3 -> escala p/ desvio */
}

static int configurar_net(AtencaoNet *net, int vocab, int contexto,
                          int dim, int cabecas, int camadas, int ff)
{
    if (!net)
        return -1;
    memset(net, 0, sizeof(*net));
    net->vocab = vocab > 0 ? vocab : ATN_VOCAB_PADRAO;
    net->contexto = contexto > 0 ? contexto : ATN_CONTEXTO_PADRAO;
    net->cabecas = cabecas > 0 ? cabecas : ATN_CABECAS_PADRAO;
    if (dim > 0)
        net->dim = dim;
    else if (net->cabecas > 0 && ATN_DIM_PADRAO % net->cabecas != 0) {
        /* Sem dim explícita, mantém pelo menos 8 por cabeça e
         * arredonda para múltiplo das cabeças: 20 cabeças -> dim
         * 160 (não 96, que nem divide por 20). */
        int alvo = net->cabecas * 8;
        if (alvo < ATN_DIM_PADRAO)
            alvo = ATN_DIM_PADRAO;
        net->dim = ((alvo + net->cabecas - 1) / net->cabecas) *
                   net->cabecas;
    } else
        net->dim = ATN_DIM_PADRAO;
    net->camadas = camadas > 0 ? camadas : ATN_CAMADAS_PADRAO;
    net->ff = ff > 0 ? ff : 4 * net->dim;
    if (net->vocab < 3 || net->contexto < 4 || net->dim < 4 ||
        net->cabecas < 1 || net->cabecas > 128 ||
        net->dim % net->cabecas != 0 ||
        net->camadas < 1 || net->camadas > 32 || net->ff < 4 ||
        net->ff > 8192 || net->contexto > 4096 || net->dim > 1024)
        return -1;
    net->n_params = total_params(net);
    if (net->n_params > ATN_MAX_PARAMETROS)
        return -1; /* teto: 500 MB só de pesos em float32 */
    return 0;
}

size_t atn_contar_parametros(int vocab, int contexto, int dim,
                             int cabecas, int camadas, int ff)
{
    AtencaoNet cfg;
    if (configurar_net(&cfg, vocab, contexto, dim, cabecas, camadas,
                       ff) != 0)
        return 0;
    return cfg.n_params;
}

int atn_init(AtencaoNet *net, int vocab, int contexto, int dim,
             int cabecas, int camadas, int ff)
{
    int l;
    size_t i, D, F;
    float *p;
    if (configurar_net(net, vocab, contexto, dim, cabecas, camadas,
                       ff) != 0)
        return -1;
    net->rng = 20261213u;
    net->params = (float *)calloc(net->n_params, sizeof(float));
    if (!net->params)
        return -1;
    D = (size_t)net->dim;
    F = (size_t)net->ff;
    p = net->params;
    /* Embeddings: desvio pequeno (0,02), como nos transformers. */
    for (i = 0; i < (size_t)net->vocab * D; i++)
        p[i] = atn_gauss(net, 0.02f);
    p = emb_pos(net, net->params);
    for (i = 0; i < (size_t)net->contexto * D; i++)
        p[i] = atn_gauss(net, 0.02f);
    for (l = 0; l < net->camadas; l++) {
        CamadaPtr c = camada_ptr(net, net->params, l);
        float s_res = 1.0f / sqrtf((float)D) /
                      sqrtf(2.0f * (float)net->camadas);
        size_t j;
        for (j = 0; j < D; j++) {
            c.ln1_g[j] = 1.0f;
            c.ln2_g[j] = 1.0f;
        }
        for (j = 0; j < D * D; j++) {
            c.wq[j] = atn_gauss(net, 1.0f / sqrtf((float)D));
            c.wk[j] = atn_gauss(net, 1.0f / sqrtf((float)D));
            c.wv[j] = atn_gauss(net, 1.0f / sqrtf((float)D));
            c.wo[j] = atn_gauss(net, s_res);
        }
        for (j = 0; j < D * F; j++)
            c.w1[j] = atn_gauss(net, 1.0f / sqrtf((float)D));
        for (j = 0; j < F * D; j++)
            c.w2[j] = atn_gauss(net, s_res * sqrtf((float)D / (float)F));
    }
    p = lnf_g(net, net->params);
    for (i = 0; i < D; i++)
        p[i] = 1.0f;
    return 0;
}

void atn_free(AtencaoNet *net)
{
    if (!net)
        return;
    free(net->params);
    free(net->adam_m);
    free(net->adam_v);
    memset(net, 0, sizeof(*net));
}

size_t atn_n_params(const AtencaoNet *net)
{
    return net ? net->n_params : 0;
}

float *atn_params(AtencaoNet *net)
{
    return net ? net->params : NULL;
}

size_t atn_bytes_pesos(const AtencaoNet *net)
{
    return net ? net->n_params * sizeof(float) : 0;
}

size_t atn_bytes_cache_kv(const AtencaoNet *net)
{
    if (!net)
        return 0;
    return (size_t)net->camadas * 2 * (size_t)net->contexto *
           (size_t)net->dim * sizeof(float);
}

/* ---- álgebra linear mínima (saxpy sobre linhas contíguas) ---- */

/* C[N][O] = X[N][I] · W[I][O] + viés[O] (viés pode ser NULL).
 * Bloco 4 linhas × 32 saídas acumulado em registradores: sem
 * isso, cada elemento de C é lido/escrito I vezes e a memória
 * manda no treino quando dim/camadas crescem. Restos usam o
 * caminho saxpy bloqueado por linhas. */
static void mm_xw(const float *restrict x, const float *restrict w,
                  const float *restrict vies, float *restrict c,
                  int N, int I, int O)
{
    int nb, ob, n, i, o, r;
    for (nb = 0; nb + 4 <= N; nb += 4) {
        for (ob = 0; ob + 32 <= O; ob += 32) {
            float acc[4][32];
            for (r = 0; r < 4; r++)
                for (o = 0; o < 32; o++)
                    acc[r][o] = vies ? vies[ob + o] : 0.0f;
            for (i = 0; i < I; i++) {
                const float *wr = w + (size_t)i * O + ob;
                float xv[4];
                for (r = 0; r < 4; r++)
                    xv[r] = x[(size_t)(nb + r) * I + i];
                for (r = 0; r < 4; r++)
                    for (o = 0; o < 32; o++)
                        acc[r][o] += xv[r] * wr[o];
            }
            for (r = 0; r < 4; r++)
                for (o = 0; o < 32; o++)
                    c[(size_t)(nb + r) * O + ob + o] = acc[r][o];
        }
        if (ob < O) {
            for (r = 0; r < 4; r++) {
                float *cr = c + (size_t)(nb + r) * O;
                for (o = ob; o < O; o++)
                    cr[o] = vies ? vies[o] : 0.0f;
            }
            for (i = 0; i < I; i++) {
                const float *wr = w + (size_t)i * O;
                for (r = 0; r < 4; r++) {
                    float xv = x[(size_t)(nb + r) * I + i];
                    float *cr = c + (size_t)(nb + r) * O;
                    for (o = ob; o < O; o++)
                        cr[o] += xv * wr[o];
                }
            }
        }
    }
    for (n = nb; n < N; n++) {
        float *cr = c + (size_t)n * O;
        for (o = 0; o < O; o++)
            cr[o] = vies ? vies[o] : 0.0f;
        for (i = 0; i < I; i++) {
            float xv = x[(size_t)n * I + i];
            const float *wr = w + (size_t)i * O;
            for (o = 0; o < O; o++)
                cr[o] += xv * wr[o];
        }
    }
}

/* dW[I][O] += X[N][I]ᵀ · dY[N][O]; dviés[O] += soma_N dY.
 * Mesmo bloco 4×32 em registradores sobre dW. */
static void mm_xt_dy(const float *restrict x,
                     const float *restrict dy,
                     float *restrict dw, float *restrict dvies,
                     int N, int I, int O)
{
    int ib, ob, n, i, o, r;
    for (ib = 0; ib + 4 <= I; ib += 4) {
        for (ob = 0; ob + 32 <= O; ob += 32) {
            float acc[4][32];
            for (r = 0; r < 4; r++)
                for (o = 0; o < 32; o++)
                    acc[r][o] = dw[(size_t)(ib + r) * O + ob + o];
            for (n = 0; n < N; n++) {
                const float *dyr = dy + (size_t)n * O + ob;
                float xv[4];
                for (r = 0; r < 4; r++)
                    xv[r] = x[(size_t)n * I + ib + r];
                for (r = 0; r < 4; r++)
                    for (o = 0; o < 32; o++)
                        acc[r][o] += xv[r] * dyr[o];
            }
            for (r = 0; r < 4; r++)
                for (o = 0; o < 32; o++)
                    dw[(size_t)(ib + r) * O + ob + o] = acc[r][o];
        }
        if (ob < O)
            for (r = 0; r < 4; r++) {
                float *dwr = dw + (size_t)(ib + r) * O;
                for (n = 0; n < N; n++) {
                    float xv = x[(size_t)n * I + ib + r];
                    const float *dyr = dy + (size_t)n * O;
                    for (o = ob; o < O; o++)
                        dwr[o] += xv * dyr[o];
                }
            }
    }
    for (i = ib; i < I; i++) {
        float *dwr = dw + (size_t)i * O;
        for (n = 0; n < N; n++) {
            float xv = x[(size_t)n * I + i];
            const float *dyr = dy + (size_t)n * O;
            for (o = 0; o < O; o++)
                dwr[o] += xv * dyr[o];
        }
    }
    if (dvies)
        for (n = 0; n < N; n++) {
            const float *dyr = dy + (size_t)n * O;
            for (o = 0; o < O; o++)
                dvies[o] += dyr[o];
        }
}

/* dX[N][I] = dY[N][O] · W[I][O]ᵀ (sobrescreve dX). */
static void mm_dy_wt(const float *restrict dy,
                     const float *restrict w, float *restrict dx,
                     int N, int I, int O)
{
    int nb, ib, n, i, o;
    for (nb = 0; nb < N; nb += 16) {
        int fim_n = nb + 16 < N ? nb + 16 : N;
        for (ib = 0; ib < I; ib += 32) {
            int fim_i = ib + 32 < I ? ib + 32 : I;
            for (n = nb; n < fim_n; n++) {
                const float *dyr = dy + (size_t)n * O;
                float *dxr = dx + (size_t)n * I;
                for (i = ib; i < fim_i; i++) {
                    const float *wr = w + (size_t)i * O;
                    float soma = 0.0f;
                    for (o = 0; o < O; o++)
                        soma += dyr[o] * wr[o];
                    dxr[i] = soma;
                }
            }
        }
    }
}

/* ---- LayerNorm ---- */

static void ln_forward(const float *x, const float *g, const float *b,
                       float *y, int N, int D)
{
    int n, d;
    for (n = 0; n < N; n++) {
        const float *xr = x + (size_t)n * D;
        float *yr = y + (size_t)n * D;
        double media = 0.0, var = 0.0;
        float inv;
        for (d = 0; d < D; d++)
            media += xr[d];
        media /= D;
        for (d = 0; d < D; d++) {
            double dif = xr[d] - media;
            var += dif * dif;
        }
        var /= D;
        inv = 1.0f / sqrtf((float)var + ATN_LN_EPS);
        for (d = 0; d < D; d++)
            yr[d] = (xr[d] - (float)media) * inv * g[d] + b[d];
    }
}

/* dx a partir de dy (sobrescreve dx); acumula dg/db. */
static void ln_backward(const float *dy, const float *x, const float *g,
                        float *dx, float *dg, float *db, int N, int D)
{
    int n, d;
    for (n = 0; n < N; n++) {
        const float *xr = x + (size_t)n * D;
        const float *dyr = dy + (size_t)n * D;
        float *dxr = dx + (size_t)n * D;
        double media = 0.0, var = 0.0;
        float inv, soma_dxhat = 0.0f, soma_dxhat_xhat = 0.0f;
        for (d = 0; d < D; d++)
            media += xr[d];
        media /= D;
        for (d = 0; d < D; d++) {
            double dif = xr[d] - media;
            var += dif * dif;
        }
        var /= D;
        inv = 1.0f / sqrtf((float)var + ATN_LN_EPS);
        for (d = 0; d < D; d++) {
            float xhat = (xr[d] - (float)media) * inv;
            float dxhat = dyr[d] * g[d];
            dg[d] += dyr[d] * xhat;
            db[d] += dyr[d];
            soma_dxhat += dxhat;
            soma_dxhat_xhat += dxhat * xhat;
            dxr[d] = dxhat; /* temporário: guarda dxhat */
        }
        for (d = 0; d < D; d++) {
            float xhat = (xr[d] - (float)media) * inv;
            dxr[d] = inv / (float)D *
                     ((float)D * dxr[d] - soma_dxhat -
                      xhat * soma_dxhat_xhat);
        }
    }
}

static float gelu(float x)
{
    float u = 0.79788456f * (x + 0.044715f * x * x * x);
    return 0.5f * x * (1.0f + tanhf(u));
}

static float gelu_deriv(float x)
{
    float x3 = x * x * x;
    float u = 0.79788456f * (x + 0.044715f * x3);
    float t = tanhf(u);
    float du = 0.79788456f * (1.0f + 3.0f * 0.044715f * x * x);
    return 0.5f * (1.0f + t) + 0.5f * x * (1.0f - t * t) * du;
}

/* ---- espaço de trabalho do forward/backward em lote ---- */

typedef struct {
    int B, T, N;          /* N = B*T posições */
    float *estagios;      /* [2L+1][N][D]: entrada de cada norma */
    float *ln_out;        /* [2L][N][D] */
    float *q, *k, *v;     /* [L][N][D] */
    float *probs;         /* [L][B][H][T][T], só se guardar_probs */
    float *linha;         /* [T] softmax de uma linha no forward */
    float *probs_cabeca;  /* [T][T] recalculada no backward */
    float *concat;        /* [L][N][D] saída das cabeças */
    float *ff_pre;        /* [L][N][FF] */
    float *ff_act;        /* [L][N][FF] */
    float *h_final;       /* [N][D] depois da norma final */
    float *logits;        /* [N][V] (vira dlogits no backward) */
    /* backward */
    float *dx, *dtmp, *dtmp2;   /* [N][D] */
    float *dq, *dk, *dv;        /* [N][D] */
    float *dconcat;             /* [N][D] */
    float *dff;                 /* [N][FF] */
    float *dprobs;              /* [B][H][T][T] de uma camada */
} Espaco;

static void espaco_free(Espaco *e)
{
    if (!e)
        return;
    free(e->estagios); free(e->ln_out);
    free(e->q); free(e->k); free(e->v); free(e->probs);
    free(e->linha); free(e->probs_cabeca);
    free(e->concat); free(e->ff_pre); free(e->ff_act);
    free(e->h_final); free(e->logits);
    free(e->dx); free(e->dtmp); free(e->dtmp2);
    free(e->dq); free(e->dk); free(e->dv); free(e->dconcat);
    free(e->dff); free(e->dprobs);
    memset(e, 0, sizeof(*e));
}

static int espaco_init(Espaco *e, const AtencaoNet *net, int B, int T,
                       int guardar_probs)
{
    size_t N = (size_t)B * (size_t)T;
    size_t D = (size_t)net->dim, F = (size_t)net->ff;
    size_t L = (size_t)net->camadas, H = (size_t)net->cabecas;
    memset(e, 0, sizeof(*e));
    e->B = B; e->T = T; e->N = (int)N;
    e->estagios = malloc((2 * L + 1) * N * D * sizeof(float));
    e->ln_out = malloc(2 * L * N * D * sizeof(float));
    e->q = malloc(L * N * D * sizeof(float));
    e->k = malloc(L * N * D * sizeof(float));
    e->v = malloc(L * N * D * sizeof(float));
    /* Guardar as probabilidades de TODAS as camadas custa
     * L*B*H*T² floats (20 cabeças/12 camadas: centenas de MiB por
     * lote). No treino elas são recalculadas cabeça a cabeça no
     * backward a partir de q/k guardados — mesma matemática,
     * memória de uma cabeça só. Só atn_pesos guarda tudo. */
    e->probs = guardar_probs
        ? malloc(L * (size_t)B * H * (size_t)T * (size_t)T *
                 sizeof(float))
        : NULL;
    e->linha = malloc((size_t)T * sizeof(float));
    e->probs_cabeca = malloc((size_t)T * (size_t)T * sizeof(float));
    e->concat = malloc(L * N * D * sizeof(float));
    e->ff_pre = malloc(L * N * F * sizeof(float));
    e->ff_act = malloc(L * N * F * sizeof(float));
    e->h_final = malloc(N * D * sizeof(float));
    e->logits = malloc(N * (size_t)net->vocab * sizeof(float));
    e->dx = malloc(N * D * sizeof(float));
    e->dtmp = malloc(N * D * sizeof(float));
    e->dtmp2 = malloc(N * D * sizeof(float));
    e->dq = malloc(N * D * sizeof(float));
    e->dk = malloc(N * D * sizeof(float));
    e->dv = malloc(N * D * sizeof(float));
    e->dconcat = malloc(N * D * sizeof(float));
    e->dff = malloc(N * F * sizeof(float));
    e->dprobs = malloc((size_t)T * (size_t)T * sizeof(float));
    if (!e->estagios || !e->ln_out || !e->q || !e->k || !e->v ||
        (guardar_probs && !e->probs) || !e->linha ||
        !e->probs_cabeca || !e->concat || !e->ff_pre || !e->ff_act ||
        !e->h_final || !e->logits || !e->dx || !e->dtmp ||
        !e->dtmp2 || !e->dq || !e->dk || !e->dv || !e->dconcat ||
        !e->dff || !e->dprobs) {
        espaco_free(e);
        return -1;
    }
    return 0;
}

/* Forward do lote: `ids` tem B sequências de T ids (a entrada).
 * Preenche o espaço (estágios, q/k/v, probs, concat, ff, h_final,
 * logits). Retorna 0 ou -1 (id fora do vocabulário). */
static int forward_lote(AtencaoNet *net, Espaco *e, const int *ids)
{
    int B = e->B, T = e->T, N = e->N;
    int D = net->dim, H = net->cabecas, hd = D / H;
    int b, t, d, l, h, i, j;
    float *emb = emb_token(net, net->params);
    float *pos = emb_pos(net, net->params);
    float *x = e->estagios; /* estágio 0: embedding + posição */

    for (b = 0; b < B; b++)
        for (t = 0; t < T; t++) {
            int id = ids[b * T + t];
            float *xr = x + (size_t)(b * T + t) * D;
            if (id < 0 || id >= net->vocab)
                return -1;
            for (d = 0; d < D; d++)
                xr[d] = emb[(size_t)id * D + d] + pos[(size_t)t * D + d];
        }

    for (l = 0; l < net->camadas; l++) {
        CamadaPtr c = camada_ptr(net, net->params, l);
        float *x_in = e->estagios + (size_t)(2 * l) * N * D;
        float *x_mid = e->estagios + (size_t)(2 * l + 1) * N * D;
        float *x_out = e->estagios + (size_t)(2 * l + 2) * N * D;
        float *a = e->ln_out + (size_t)(2 * l) * N * D;
        float *q = e->q + (size_t)l * N * D;
        float *k = e->k + (size_t)l * N * D;
        float *v = e->v + (size_t)l * N * D;
        float *concat = e->concat + (size_t)l * N * D;
        float escala = 1.0f / sqrtf((float)hd);

        /* --- atenção causal multi-cabeça --- */
        ln_forward(x_in, c.ln1_g, c.ln1_b, a, N, D);
        mm_xw(a, c.wq, c.bq, q, N, D, D);
        mm_xw(a, c.wk, c.bk, k, N, D, D);
        mm_xw(a, c.wv, c.bv, v, N, D, D);
        for (b = 0; b < B; b++)
            for (h = 0; h < H; h++) {
                float *probs = e->probs
                    ? e->probs +
                          (((size_t)l * B + b) * H + h) * (size_t)T * T
                    : NULL;
                for (i = 0; i < T; i++) {
                    const float *qr = q + (size_t)(b * T + i) * D + h * hd;
                    float *pr = probs ? probs + (size_t)i * T
                                      : e->linha;
                    float mx = -1e30f, soma = 0.0f;
                    for (j = 0; j <= i; j++) {
                        const float *kr = k + (size_t)(b * T + j) * D +
                                          h * hd;
                        float s = 0.0f;
                        for (d = 0; d < hd; d++)
                            s += qr[d] * kr[d];
                        pr[j] = s * escala;
                        if (pr[j] > mx)
                            mx = pr[j];
                    }
                    for (j = i + 1; j < T; j++)
                        pr[j] = 0.0f; /* máscara causal: futuro é 0 */
                    for (j = 0; j <= i; j++) {
                        pr[j] = expf(pr[j] - mx);
                        soma += pr[j];
                    }
                    for (j = 0; j <= i; j++)
                        pr[j] /= soma;
                    /* saída da cabeça: soma ponderada dos valores */
                    float *orow = concat + (size_t)(b * T + i) * D +
                                  h * hd;
                    for (d = 0; d < hd; d++)
                        orow[d] = 0.0f;
                    for (j = 0; j <= i; j++) {
                        const float *vr = v + (size_t)(b * T + j) * D +
                                          h * hd;
                        float p = pr[j];
                        for (d = 0; d < hd; d++)
                            orow[d] += p * vr[d];
                    }
                }
            }
        /* projeção de saída + residual -> x_mid (usa dtmp) */
        mm_xw(concat, c.wo, c.bo, e->dtmp, N, D, D);
        for (i = 0; i < N * D; i++)
            x_mid[i] = x_in[i] + e->dtmp[i];

        /* --- FFN --- */
        {
            float *bb = e->ln_out + (size_t)(2 * l + 1) * N * D;
            float *pre = e->ff_pre + (size_t)l * N * net->ff;
            float *act = e->ff_act + (size_t)l * N * net->ff;
            ln_forward(x_mid, c.ln2_g, c.ln2_b, bb, N, D);
            mm_xw(bb, c.w1, c.b1, pre, N, D, net->ff);
            for (i = 0; i < N * net->ff; i++)
                act[i] = gelu(pre[i]);
            mm_xw(act, c.w2, c.b2, e->dtmp, N, net->ff, D);
            for (i = 0; i < N * D; i++)
                x_out[i] = x_mid[i] + e->dtmp[i];
        }
    }

    /* Norma final + cabeça amarrada ao embedding. */
    {
        float *x_last = e->estagios +
                        (size_t)(2 * net->camadas) * N * D;
        ln_forward(x_last, lnf_g(net, net->params),
                   lnf_b(net, net->params), e->h_final, N, D);
        /* logits[n][j] = h[n] · emb[j] + viés[j] */
        mm_dy_wt(e->h_final, emb, e->logits, N, net->vocab, D);
        /* mm_dy_wt calcula dX = dY·Wᵀ com W[I][O]; aqui queremos
         * logits = h · embᵀ: é o mesmo produto com I=vocab, O=D,
         * mas a saída é [N][vocab] — conferir: mm_dy_wt(dy=h,
         * w=emb, dx=logits, N, I=vocab, O=D) faz
         * logits[n][i] = soma_o h[n][o]·emb[i][o]. Correto. */
        for (i = 0; i < N; i++) {
            float *lr = e->logits + (size_t)i * net->vocab;
            float *vs = vies_saida(net, net->params);
            for (j = 0; j < net->vocab; j++)
                lr[j] += vs[j];
        }
    }
    return 0;
}

/* Backward do lote: `alvos` tem B sequências de T ids (o token
 * seguinte de cada posição). Acumula em grad (já zerado por quem
 * chama) e devolve a perda média. O forward precisa ter rodado
 * com a entrada correspondente. */
static double backward_lote(AtencaoNet *net, Espaco *e,
                            const int *ids, const int *alvos,
                            float *grad)
{
    int B = e->B, T = e->T, N = e->N;
    int D = net->dim, H = net->cabecas, hd = D / H, V = net->vocab;
    int b, t, d, l, h, i, j;
    double perda = 0.0;
    float inv_n = 1.0f / (float)N;
    float *emb = emb_token(net, net->params);
    float *g_emb = emb_token(net, grad);
    float *g_pos = emb_pos(net, grad);

    /* Softmax + entropia cruzada: logits viram dlogits. */
    for (i = 0; i < N; i++) {
        float *lr = e->logits + (size_t)i * V;
        int alvo = alvos[i];
        float mx = -1e30f, soma = 0.0f;
        for (j = 0; j < V; j++)
            if (lr[j] > mx)
                mx = lr[j];
        for (j = 0; j < V; j++) {
            lr[j] = expf(lr[j] - mx);
            soma += lr[j];
        }
        for (j = 0; j < V; j++)
            lr[j] /= soma;
        perda += -log((double)(lr[alvo] > 0.0f ? lr[alvo] : 1e-12f));
        lr[alvo] -= 1.0f;
        for (j = 0; j < V; j++)
            lr[j] *= inv_n;
    }
    perda /= N;

    /* Cabeça amarrada: dviés, demb (pela cabeça) e dh. */
    {
        float *g_vs = vies_saida(net, grad);
        for (i = 0; i < N; i++) {
            const float *lr = e->logits + (size_t)i * V;
            for (j = 0; j < V; j++)
                g_vs[j] += lr[j];
        }
        mm_xt_dy(e->logits, e->h_final, g_emb, NULL, N, V, D);
        mm_xw(e->logits, emb, NULL, e->dtmp, N, V, D);
    }
    /* Norma final: dx do último estágio. */
    ln_backward(e->dtmp,
                e->estagios + (size_t)(2 * net->camadas) * N * D,
                lnf_g(net, net->params), e->dx,
                lnf_g(net, grad), lnf_b(net, grad), N, D);

    for (l = net->camadas - 1; l >= 0; l--) {
        CamadaPtr c = camada_ptr(net, net->params, l);
        CamadaPtr g = camada_ptr(net, grad, l);
        float *x_in = e->estagios + (size_t)(2 * l) * N * D;
        float *x_mid = e->estagios + (size_t)(2 * l + 1) * N * D;
        float *a = e->ln_out + (size_t)(2 * l) * N * D;
        float *bb = e->ln_out + (size_t)(2 * l + 1) * N * D;
        float *q = e->q + (size_t)l * N * D;
        float *k = e->k + (size_t)l * N * D;
        float *v = e->v + (size_t)l * N * D;
        float *concat = e->concat + (size_t)l * N * D;
        float *pre = e->ff_pre + (size_t)l * N * net->ff;
        float *act = e->ff_act + (size_t)l * N * net->ff;
        float escala = 1.0f / sqrtf((float)hd);

        /* --- FFN (de trás para frente) --- */
        /* e->dx = gradiente na saída da camada (x_out). O ramo
         * residual passa direto; o ramo FFN soma por cima. */
        mm_xt_dy(act, e->dx, g.w2, g.b2, N, net->ff, D);
        mm_dy_wt(e->dx, c.w2, e->dff, N, net->ff, D);
        for (i = 0; i < N * net->ff; i++)
            e->dff[i] *= gelu_deriv(pre[i]);
        mm_xt_dy(bb, e->dff, g.w1, g.b1, N, D, net->ff);
        mm_dy_wt(e->dff, c.w1, e->dtmp, N, D, net->ff);
        ln_backward(e->dtmp, x_mid, c.ln2_g, e->dtmp2,
                    g.ln2_g, g.ln2_b, N, D);
        for (i = 0; i < N * D; i++)
            e->dx[i] += e->dtmp2[i]; /* agora dx é de x_mid */

        /* --- atenção --- */
        mm_xt_dy(concat, e->dx, g.wo, g.bo, N, D, D);
        mm_dy_wt(e->dx, c.wo, e->dconcat, N, D, D);
        memset(e->dq, 0, (size_t)N * D * sizeof(float));
        memset(e->dk, 0, (size_t)N * D * sizeof(float));
        memset(e->dv, 0, (size_t)N * D * sizeof(float));
        for (b = 0; b < B; b++)
            for (h = 0; h < H; h++) {
                float *probs = e->probs_cabeca;
                float *dprobs = e->dprobs;
                /* Recalcula as probabilidades desta cabeça a
                 * partir de q/k (idêntico ao forward). */
                for (i = 0; i < T; i++) {
                    const float *qr = q + (size_t)(b * T + i) * D +
                                      h * hd;
                    float *pr = probs + (size_t)i * T;
                    float mx = -1e30f, soma = 0.0f;
                    for (j = 0; j <= i; j++) {
                        const float *kr = k + (size_t)(b * T + j) * D +
                                          h * hd;
                        float sc = 0.0f;
                        for (d = 0; d < hd; d++)
                            sc += qr[d] * kr[d];
                        pr[j] = sc * escala;
                        if (pr[j] > mx)
                            mx = pr[j];
                    }
                    for (j = i + 1; j < T; j++)
                        pr[j] = 0.0f;
                    for (j = 0; j <= i; j++) {
                        pr[j] = expf(pr[j] - mx);
                        soma += pr[j];
                    }
                    for (j = 0; j <= i; j++)
                        pr[j] /= soma;
                }
                /* dprobs[i][j] = dout_i · v_j ; dv_j += p_ij·dout_i */
                for (i = 0; i < T; i++) {
                    const float *dout = e->dconcat +
                        (size_t)(b * T + i) * D + h * hd;
                    float *dpr = dprobs + (size_t)i * T;
                    const float *pr = probs + (size_t)i * T;
                    for (j = 0; j <= i; j++) {
                        const float *vr = v + (size_t)(b * T + j) * D +
                                          h * hd;
                        float *dvr = e->dv + (size_t)(b * T + j) * D +
                                     h * hd;
                        float s = 0.0f;
                        for (d = 0; d < hd; d++)
                            s += dout[d] * vr[d];
                        dpr[j] = s;
                        for (d = 0; d < hd; d++)
                            dvr[d] += pr[j] * dout[d];
                    }
                    for (j = i + 1; j < T; j++)
                        dpr[j] = 0.0f;
                }
                /* dscores via jacobiano do softmax; dq/dk. */
                for (i = 0; i < T; i++) {
                    const float *pr = probs + (size_t)i * T;
                    float *dpr = dprobs + (size_t)i * T;
                    float soma = 0.0f;
                    float *dqr = e->dq + (size_t)(b * T + i) * D + h * hd;
                    for (j = 0; j <= i; j++)
                        soma += dpr[j] * pr[j];
                    for (j = 0; j <= i; j++) {
                        float ds = pr[j] * (dpr[j] - soma) * escala;
                        const float *kr = k + (size_t)(b * T + j) * D +
                                          h * hd;
                        const float *qr = q + (size_t)(b * T + i) * D +
                                          h * hd;
                        float *dkr = e->dk + (size_t)(b * T + j) * D +
                                     h * hd;
                        dpr[j] = ds; /* reusa o buffer como dscores */
                        for (d = 0; d < hd; d++) {
                            dqr[d] += ds * kr[d];
                            dkr[d] += ds * qr[d];
                        }
                    }
                }
            }
        mm_xt_dy(a, e->dq, g.wq, g.bq, N, D, D);
        mm_xt_dy(a, e->dk, g.wk, g.bk, N, D, D);
        mm_xt_dy(a, e->dv, g.wv, g.bv, N, D, D);
        /* da = dq·Wqᵀ + dk·Wkᵀ + dv·Wvᵀ */
        mm_dy_wt(e->dq, c.wq, e->dtmp, N, D, D);
        mm_dy_wt(e->dk, c.wk, e->dtmp2, N, D, D);
        for (i = 0; i < N * D; i++)
            e->dtmp[i] += e->dtmp2[i];
        mm_dy_wt(e->dv, c.wv, e->dtmp2, N, D, D);
        for (i = 0; i < N * D; i++)
            e->dtmp[i] += e->dtmp2[i];
        ln_backward(e->dtmp, x_in, c.ln1_g, e->dtmp2,
                    g.ln1_g, g.ln1_b, N, D);
        for (i = 0; i < N * D; i++)
            e->dx[i] += e->dtmp2[i]; /* dx de x_in p/ camada anterior */
    }

    /* Embeddings: token (pela entrada) e posição. */
    for (b = 0; b < B; b++)
        for (t = 0; t < T; t++) {
            int id = ids[b * T + t];
            const float *dxr = e->dx + (size_t)(b * T + t) * D;
            for (d = 0; d < D; d++) {
                g_emb[(size_t)id * D + d] += dxr[d];
                g_pos[(size_t)t * D + d] += dxr[d];
            }
        }
    return perda;
}

int atn_gradiente_lote(AtencaoNet *net, const int *janelas, int B, int T,
                       float *grad, double *perda_out)
{
    Espaco e;
    int *entrada, *alvos;
    int b, t, rc;
    if (!net || !net->params || !janelas || !grad || B < 1 || T < 1 ||
        T > net->contexto)
        return -1;
    entrada = (int *)malloc((size_t)B * T * sizeof(int));
    alvos = (int *)malloc((size_t)B * T * sizeof(int));
    if (!entrada || !alvos) {
        free(entrada);
        free(alvos);
        return -1;
    }
    for (b = 0; b < B; b++)
        for (t = 0; t < T; t++) {
            entrada[b * T + t] = janelas[b * (T + 1) + t];
            alvos[b * T + t] = janelas[b * (T + 1) + t + 1];
            if (alvos[b * T + t] < 0 || alvos[b * T + t] >= net->vocab) {
                free(entrada);
                free(alvos);
                return -1;
            }
        }
    if (espaco_init(&e, net, B, T, 0) != 0) {
        free(entrada);
        free(alvos);
        return -1;
    }
    memset(grad, 0, net->n_params * sizeof(float));
    rc = forward_lote(net, &e, entrada);
    if (rc == 0) {
        double perda = backward_lote(net, &e, entrada, alvos, grad);
        if (perda_out)
            *perda_out = perda;
    }
    espaco_free(&e);
    free(entrada);
    free(alvos);
    return rc;
}

/* 1 se o parâmetro `idx` é de matriz (recebe decaimento de peso):
 * Wq/Wk/Wv/Wo/W1/W2 de cada camada. Embeddings, vieses e normas
 * não decaem. */
static int eh_matriz(const AtencaoNet *net, size_t idx)
{
    size_t D = (size_t)net->dim, F = (size_t)net->ff;
    size_t base = (size_t)net->vocab * D + (size_t)net->contexto * D;
    size_t tam = camada_tamanho(net);
    size_t rel;
    int l;
    if (idx < base || idx >= base + (size_t)net->camadas * tam)
        return 0;
    rel = (idx - base) % tam;
    /* deslocamentos dentro da camada */
    {
        size_t o_wq = 2 * D;
        size_t o_wk = o_wq + D * D + D;
        size_t o_wv = o_wk + D * D + D;
        size_t o_wo = o_wv + D * D + D;
        size_t o_w1 = o_wo + D * D + D + 2 * D;
        size_t o_w2 = o_w1 + D * F + F;
        (void)l;
        if (rel >= o_wq && rel < o_wq + D * D) return 1;
        if (rel >= o_wk && rel < o_wk + D * D) return 1;
        if (rel >= o_wv && rel < o_wv + D * D) return 1;
        if (rel >= o_wo && rel < o_wo + D * D) return 1;
        if (rel >= o_w1 && rel < o_w1 + D * F) return 1;
        if (rel >= o_w2 && rel < o_w2 + F * D) return 1;
    }
    return 0;
}

int atn_adam_passo(AtencaoNet *net, const float *grad, double lr,
                   double weight_decay)
{
    size_t i;
    double norma = 0.0, escala = 1.0;
    const double b1 = 0.9, b2 = 0.95, eps = 1e-8;
    double bc1, bc2;
    if (!net || !net->params || !grad || lr <= 0.0)
        return -1;
    if (!net->adam_m) {
        net->adam_m = (float *)calloc(net->n_params, sizeof(float));
        net->adam_v = (float *)calloc(net->n_params, sizeof(float));
        if (!net->adam_m || !net->adam_v) {
            free(net->adam_m);
            free(net->adam_v);
            net->adam_m = net->adam_v = NULL;
            return -1;
        }
    }
    for (i = 0; i < net->n_params; i++)
        norma += (double)grad[i] * grad[i];
    norma = sqrt(norma);
    if (norma > 1.0)
        escala = 1.0 / norma;
    net->adam_t++;
    bc1 = 1.0 - pow(b1, (double)net->adam_t);
    bc2 = 1.0 - pow(b2, (double)net->adam_t);
    for (i = 0; i < net->n_params; i++) {
        double g = grad[i] * escala;
        double m, v, passo;
        net->adam_m[i] = (float)(b1 * net->adam_m[i] + (1.0 - b1) * g);
        net->adam_v[i] = (float)(b2 * net->adam_v[i] +
                                 (1.0 - b2) * g * g);
        m = net->adam_m[i] / bc1;
        v = net->adam_v[i] / bc2;
        passo = lr * m / (sqrt(v) + eps);
        if (weight_decay > 0.0 && eh_matriz(net, i))
            passo += lr * weight_decay * net->params[i];
        net->params[i] = (float)(net->params[i] - passo);
    }
    return 0;
}

double atn_treinar_fluxo_faixa(AtencaoNet *net, const int *ids,
                               size_t n_ids, int epocas,
                               double lr_ini, double lr_fim,
                               int aquecimento)
{
    int T, B, passos_epoca, total_passos, passo = 0, ep, s, b;
    int *janelas;
    float *grad;
    double perda_epoca = -1.0;
    if (!net || !net->params || !ids || n_ids < 8 || epocas < 1 ||
        lr_ini <= 0.0)
        return -1.0;
    T = net->contexto;
    if ((size_t)(T + 1) > n_ids)
        T = (int)n_ids - 1;
    B = ATN_LOTE;
    passos_epoca = (int)((n_ids - 1) / ((size_t)B * (size_t)T));
    if (passos_epoca < 1) {
        B = 1;
        passos_epoca = (int)((n_ids - 1) / (size_t)T);
        if (passos_epoca < 1)
            passos_epoca = 1;
    }
    total_passos = passos_epoca * epocas;
    if (aquecimento > total_passos / 5)
        aquecimento = total_passos / 5; /* treino curto não passa a
                                        * vida aquecendo */
    janelas = (int *)malloc((size_t)B * (T + 1) * sizeof(int));
    grad = (float *)malloc(net->n_params * sizeof(float));
    if (!janelas || !grad) {
        free(janelas);
        free(grad);
        return -1.0;
    }
    for (ep = 0; ep < epocas; ep++) {
        double soma = 0.0;
        for (s = 0; s < passos_epoca; s++, passo++) {
            double lr, perda = 0.0;
            size_t max_off = n_ids - (size_t)T - 1;
            for (b = 0; b < B; b++) {
                size_t off = max_off
                    ? (size_t)(atn_rand(net) % (uint32_t)(max_off + 1))
                    : 0;
                memcpy(janelas + (size_t)b * (T + 1), ids + off,
                       (size_t)(T + 1) * sizeof(int));
            }
            if (atn_gradiente_lote(net, janelas, B, T, grad,
                                   &perda) != 0) {
                free(janelas);
                free(grad);
                return -1.0;
            }
            if (aquecimento > 0 && passo < aquecimento)
                lr = lr_ini * (double)(passo + 1) / aquecimento;
            else {
                double frac = total_passos > aquecimento
                    ? (double)(passo - aquecimento) /
                          (total_passos - aquecimento)
                    : 1.0;
                if (frac > 1.0)
                    frac = 1.0;
                lr = lr_fim + 0.5 * (lr_ini - lr_fim) *
                              (1.0 + cos(3.141592653589793 * frac));
            }
            if (atn_adam_passo(net, grad, lr, 0.05) != 0) {
                free(janelas);
                free(grad);
                return -1.0;
            }
            soma += perda;
        }
        perda_epoca = soma / passos_epoca;
    }
    free(janelas);
    free(grad);
    return perda_epoca;
}

double atn_treinar_fluxo(AtencaoNet *net, const int *ids, size_t n_ids,
                         int epocas, double lr)
{
    int aquecimento = 100;
    return atn_treinar_fluxo_faixa(net, ids, n_ids, epocas, lr,
                                   lr * 0.1, aquecimento);
}

double atn_perda(const AtencaoNet *net, const int *ids, size_t n_ids)
{
    int T, B = 8;
    size_t pos = 0;
    double soma = 0.0;
    size_t janelas_total = 0;
    int *buf;
    float *grad;
    if (!net || !net->params || !ids || n_ids < 2)
        return -1.0;
    T = net->contexto;
    if ((size_t)(T + 1) > n_ids)
        T = (int)n_ids - 1;
    buf = (int *)malloc((size_t)B * (T + 1) * sizeof(int));
    grad = (float *)malloc(net->n_params * sizeof(float));
    if (!buf || !grad) {
        free(buf);
        free(grad);
        return -1.0;
    }
    while (pos + (size_t)T + 1 <= n_ids) {
        int b = 0;
        double perda = 0.0;
        while (b < B && pos + (size_t)T + 1 <= n_ids) {
            memcpy(buf + (size_t)b * (T + 1), ids + pos,
                   (size_t)(T + 1) * sizeof(int));
            pos += (size_t)T;
            b++;
        }
        if (atn_gradiente_lote((AtencaoNet *)net, buf, b, T, grad,
                               &perda) != 0) {
            free(buf);
            free(grad);
            return -1.0;
        }
        soma += perda * b;
        janelas_total += (size_t)b;
    }
    free(buf);
    free(grad);
    return janelas_total ? soma / (double)janelas_total : -1.0;
}

int atn_logits_todos(const AtencaoNet *net, const int *ids, size_t n_ids,
                     float *out)
{
    Espaco e;
    int rc;
    if (!net || !net->params || !ids || !out || n_ids < 1 ||
        n_ids > (size_t)net->contexto)
        return -1;
    if (espaco_init(&e, net, 1, (int)n_ids, 0) != 0)
        return -1;
    rc = forward_lote((AtencaoNet *)net, &e, ids);
    if (rc == 0)
        memcpy(out, e.logits, n_ids * (size_t)net->vocab * sizeof(float));
    espaco_free(&e);
    return rc;
}

int atn_logits(const AtencaoNet *net, const int *ids, size_t n_ids,
               float *logits)
{
    size_t n = n_ids, inicio = 0;
    float *todos;
    int rc;
    if (!net || !logits || n_ids < 1)
        return -1;
    if (n > (size_t)net->contexto) {
        inicio = n - (size_t)net->contexto;
        n = (size_t)net->contexto;
    }
    todos = (float *)malloc(n * (size_t)net->vocab * sizeof(float));
    if (!todos)
        return -1;
    rc = atn_logits_todos(net, ids + inicio, n, todos);
    if (rc == 0)
        memcpy(logits, todos + (n - 1) * (size_t)net->vocab,
               (size_t)net->vocab * sizeof(float));
    free(todos);
    return rc;
}

int atn_pesos(const AtencaoNet *net, const int *ids, size_t n_ids,
              int camada, int cabeca, float *out)
{
    Espaco e;
    int rc;
    if (!net || !net->params || !ids || !out || n_ids < 1 ||
        n_ids > (size_t)net->contexto || camada < 0 ||
        camada >= net->camadas || cabeca < 0 ||
        cabeca >= net->cabecas)
        return -1;
    if (espaco_init(&e, net, 1, (int)n_ids, 1) != 0)
        return -1;
    rc = forward_lote((AtencaoNet *)net, &e, ids);
    if (rc == 0) {
        const float *p = e.probs +
            ((size_t)camada * net->cabecas + cabeca) * n_ids * n_ids;
        memcpy(out, p, n_ids * n_ids * sizeof(float));
    }
    espaco_free(&e);
    return rc;
}

/* ---- geração com cache KV ---- */

typedef struct {
    float *cache_k;  /* [L][T][D] */
    float *cache_v;
    int pos;         /* posições ocupadas no cache */
    float *x, *a, *q, *concat, *pre, *act, *h; /* [D]/[FF] */
} CacheKV;

static void cache_free(CacheKV *c)
{
    free(c->cache_k); free(c->cache_v);
    free(c->x); free(c->a); free(c->q); free(c->concat);
    free(c->pre); free(c->act); free(c->h);
    memset(c, 0, sizeof(*c));
}

static int cache_init(CacheKV *c, const AtencaoNet *net)
{
    size_t D = (size_t)net->dim;
    memset(c, 0, sizeof(*c));
    c->cache_k = malloc((size_t)net->camadas * net->contexto * D *
                        sizeof(float));
    c->cache_v = malloc((size_t)net->camadas * net->contexto * D *
                        sizeof(float));
    c->x = malloc(D * sizeof(float));
    c->a = malloc(D * sizeof(float));
    c->q = malloc(D * sizeof(float));
    c->concat = malloc(D * sizeof(float));
    c->pre = malloc((size_t)net->ff * sizeof(float));
    c->act = malloc((size_t)net->ff * sizeof(float));
    c->h = malloc(D * sizeof(float));
    if (!c->cache_k || !c->cache_v || !c->x || !c->a || !c->q ||
        !c->concat || !c->pre || !c->act || !c->h) {
        cache_free(c);
        return -1;
    }
    return 0;
}

/* Processa UM token na posição atual do cache e devolve os logits
 * do próximo. O cache precisa ter espaço (pos < contexto). */
static int cache_passo(AtencaoNet *net, CacheKV *c, int token,
                       float *logits)
{
    int D = net->dim, H = net->cabecas, hd = D / H;
    int d, l, h, j;
    float *emb = emb_token(net, net->params);
    float *pos = emb_pos(net, net->params);
    if (token < 0 || token >= net->vocab || c->pos >= net->contexto)
        return -1;
    for (d = 0; d < D; d++)
        c->x[d] = emb[(size_t)token * D + d] +
                  pos[(size_t)c->pos * D + d];
    for (l = 0; l < net->camadas; l++) {
        CamadaPtr cm = camada_ptr(net, net->params, l);
        float *ck = c->cache_k + (size_t)l * net->contexto * D;
        float *cv = c->cache_v + (size_t)l * net->contexto * D;
        float escala = 1.0f / sqrtf((float)hd);
        ln_forward(c->x, cm.ln1_g, cm.ln1_b, c->a, 1, D);
        mm_xw(c->a, cm.wq, cm.bq, c->q, 1, D, D);
        mm_xw(c->a, cm.wk, cm.bk, ck + (size_t)c->pos * D, 1, D, D);
        mm_xw(c->a, cm.wv, cm.bv, cv + (size_t)c->pos * D, 1, D, D);
        for (h = 0; h < H; h++) {
            float pesos[4096];
            float mx = -1e30f, soma = 0.0f;
            float *orow = c->concat + h * hd;
            if (c->pos + 1 > 4096)
                return -1;
            for (j = 0; j <= c->pos; j++) {
                const float *kr = ck + (size_t)j * D + h * hd;
                float s = 0.0f;
                for (d = 0; d < hd; d++)
                    s += c->q[h * hd + d] * kr[d];
                pesos[j] = s * escala;
                if (pesos[j] > mx)
                    mx = pesos[j];
            }
            for (j = 0; j <= c->pos; j++) {
                pesos[j] = expf(pesos[j] - mx);
                soma += pesos[j];
            }
            for (d = 0; d < hd; d++)
                orow[d] = 0.0f;
            for (j = 0; j <= c->pos; j++) {
                const float *vr = cv + (size_t)j * D + h * hd;
                float p = pesos[j] / soma;
                for (d = 0; d < hd; d++)
                    orow[d] += p * vr[d];
            }
        }
        mm_xw(c->concat, cm.wo, cm.bo, c->a, 1, D, D);
        for (d = 0; d < D; d++)
            c->x[d] += c->a[d];
        ln_forward(c->x, cm.ln2_g, cm.ln2_b, c->a, 1, D);
        mm_xw(c->a, cm.w1, cm.b1, c->pre, 1, D, net->ff);
        for (j = 0; j < net->ff; j++)
            c->act[j] = gelu(c->pre[j]);
        mm_xw(c->act, cm.w2, cm.b2, c->a, 1, net->ff, D);
        for (d = 0; d < D; d++)
            c->x[d] += c->a[d];
    }
    c->pos++;
    ln_forward(c->x, lnf_g(net, net->params),
               lnf_b(net, net->params), c->h, 1, D);
    mm_dy_wt(c->h, emb, logits, 1, net->vocab, D);
    {
        float *vs = vies_saida(net, net->params);
        for (j = 0; j < net->vocab; j++)
            logits[j] += vs[j];
    }
    return 0;
}

int atn_gerar_copia_cabeca(AtencaoNet *net, const int *prompt_ids,
                    size_t n_prompt, int max_tokens, int *out_ids,
                    AtencaoPasso *passos, size_t max_passos,
                    size_t *out_n_passos, double temperatura,
                    int top_k, int parar_nova_linha,
                    const int *copia_ids, size_t n_copia,
                    float vies, AtnCopiaDistFn copia_fn,
                    void *copia_ctx, float gate_escala)
{
    CacheKV c;
    float *logits, *probs;
    int *historico;
    size_t n_hist = 0, cap_hist;
    int gerados = 0, t, j;
    uint32_t rng = 2166136261u;
    int id_nova_linha = 3; /* alfabeto: ' '=2, '\n'=3 (tokenizer.h) */

    if (!net || !net->params || !prompt_ids || n_prompt < 1 ||
        max_tokens < 1 || !out_ids)
        return -1;
    if (cache_init(&c, net) != 0)
        return -1;
    logits = (float *)malloc((size_t)net->vocab * sizeof(float));
    probs = (float *)malloc((size_t)net->vocab * sizeof(float));
    cap_hist = n_prompt + (size_t)max_tokens;
    historico = (int *)malloc(cap_hist * sizeof(int));
    if (!logits || !probs || !historico) {
        free(logits); free(probs); free(historico);
        cache_free(&c);
        return -1;
    }
    for (t = 0; t < (int)n_prompt; t++) {
        rng ^= (uint32_t)(prompt_ids[t] + 0x9e3779b9u);
        rng *= 16777619u;
    }
    /* Pré-preenche o cache com o prompt. Se o prompt (ou a geração)
     * estourar a janela, descarta a metade antiga e reprocessa o
     * resto — as posições recomeçam, como uma janela deslizante. */
    for (t = 0; t < (int)n_prompt; t++) {
        if (c.pos >= net->contexto) {
            size_t manter = (size_t)net->contexto / 2, i2;
            memmove(historico, historico + (n_hist - manter),
                    manter * sizeof(int));
            n_hist = manter;
            c.pos = 0;
            for (i2 = 0; i2 < n_hist; i2++)
                if (cache_passo(net, &c, historico[i2], logits) != 0)
                    goto erro;
        }
        historico[n_hist++] = prompt_ids[t];
        if (cache_passo(net, &c, prompt_ids[t], logits) != 0)
            goto erro;
    }

    for (t = 0; t < max_tokens; t++) {
        int escolhido;
        float mx = -1e30f, soma = 0.0f;
        /* Penalidade de repetição sobre os últimos 32 gerados.
         * Padrão 1,05 (coerência 2026-12-17, medido no
         * candidato A: matriz 36->39, telefone 19->22, conta
         * 6/6; 1,15 penalizava letras comuns do português).
         * ABR_REPETICAO_PENALIDADE restaura/mede outro valor. */
        {
            float penalidade = 1.05f;
            const char *env_pen = getenv("ABR_REPETICAO_PENALIDADE");
            int vistos[32], n_vistos = 0, i2, k2;
            if (env_pen) {
                penalidade = (float)atof(env_pen);
                if (penalidade < 1.0f) penalidade = 1.0f;
                if (penalidade > 1.5f) penalidade = 1.5f;
            }
            for (i2 = gerados - 1; i2 >= 0 && n_vistos < 32; i2--) {
                int tok = out_ids[i2], ja = 0;
                for (k2 = 0; k2 < n_vistos; k2++)
                    if (vistos[k2] == tok)
                        ja = 1;
                if (!ja)
                    vistos[n_vistos++] = tok;
            }
            for (i2 = 0; i2 < n_vistos; i2++) {
                float *lp = &logits[vistos[i2]];
                *lp = *lp > 0.0f ? *lp / penalidade : *lp * penalidade;
            }
        }
        /* Viés de cópia: caracteres do rascunho competem melhor;
         * nenhum token é forçado (vies medido por varredura). */
        if (copia_ids && vies != 0.0f) {
            size_t ci2;
            for (ci2 = 0; ci2 < n_copia; ci2++)
                if (copia_ids[ci2] > 1 && copia_ids[ci2] < net->vocab)
                    logits[copia_ids[ci2]] += vies;
        }
        logits[0] = -1e30f; /* <bos> nunca é gerado */
        {
            double temp = temperatura > 0.0 ? temperatura : 1.0;
            for (j = 0; j < net->vocab; j++) {
                probs[j] = (float)(logits[j] / temp);
                if (probs[j] > mx)
                    mx = probs[j];
            }
            for (j = 0; j < net->vocab; j++) {
                probs[j] = expf(probs[j] - mx);
                soma += probs[j];
            }
            for (j = 0; j < net->vocab; j++)
                probs[j] /= soma;
        }
        /* Cabeça de cópia treinada: p = (1-g)·p_modelo + g·p_copy.
         * O prefixo é a parte da resposta já gerada depois da tag
         * <|abr|> (quem chama passa gerados da resposta via
         * out_ids; aqui usamos todos os gerados — a tag inicial
         * entra como contexto, como no treino da cabeça o
         * prefixo começa em <bos>). */
        if (copia_fn) {
            float dist[1024], gate = 0.0f;
            if (net->vocab <= 1024 &&
                copia_fn(copia_ctx, out_ids, (size_t)gerados,
                         dist, net->vocab, &gate) == 0) {
                float g = gate * gate_escala;
                float soma2 = 0.0f;
                if (g > 0.95f) g = 0.95f;
                if (g < 0.0f) g = 0.0f;
                for (j = 0; j < net->vocab; j++) {
                    probs[j] = (1.0f - g) * probs[j] + g * dist[j];
                    soma2 += probs[j];
                }
                if (soma2 > 0.0f)
                    for (j = 0; j < net->vocab; j++)
                        probs[j] /= soma2;
                probs[0] = 0.0f;
            }
        }
        /* Top-3 para o passo verboso + escolha. */
        {
            int cand[3] = {-1, -1, -1};
            float candp[3] = {-1.0f, -1.0f, -1.0f};
            int k2, m2;
            for (j = 1; j < net->vocab; j++) {
                for (k2 = 0; k2 < 3; k2++) {
                    if (probs[j] > candp[k2]) {
                        for (m2 = 2; m2 > k2; m2--) {
                            cand[m2] = cand[m2 - 1];
                            candp[m2] = candp[m2 - 1];
                        }
                        cand[k2] = j;
                        candp[k2] = probs[j];
                        break;
                    }
                }
            }
            if (temperatura <= 0.0 || top_k <= 1) {
                escolhido = cand[0];
            } else {
                /* Amostra entre os top_k (determinístico: a mesma
                 * semente do prompt gera o mesmo texto). */
                int kk = top_k > 32 ? 32 : top_k;
                int ids_k[32];
                float p_k[32], soma_k = 0.0f, r;
                int n_k = 0;
                /* seleção simples dos kk maiores */
                {
                    float copia[1024];
                    if (net->vocab > 1024)
                        goto erro;
                    memcpy(copia, probs,
                           (size_t)net->vocab * sizeof(float));
                    copia[0] = -1.0f;
                    for (k2 = 0; k2 < kk; k2++) {
                        int melhor = -1;
                        float mp = -1.0f;
                        for (j = 1; j < net->vocab; j++)
                            if (copia[j] > mp) {
                                mp = copia[j];
                                melhor = j;
                            }
                        if (melhor < 0)
                            break;
                        ids_k[n_k] = melhor;
                        p_k[n_k] = mp;
                        soma_k += mp;
                        n_k++;
                        copia[melhor] = -1.0f;
                    }
                }
                rng ^= rng << 13;
                rng ^= rng >> 17;
                rng ^= rng << 5;
                r = (float)(rng % 1000000u) / 1000000.0f * soma_k;
                escolhido = ids_k[n_k - 1];
                for (k2 = 0; k2 < n_k; k2++) {
                    r -= p_k[k2];
                    if (r <= 0.0f) {
                        escolhido = ids_k[k2];
                        break;
                    }
                }
            }
            if (passos && (size_t)gerados < max_passos) {
                AtencaoPasso *p = &passos[gerados];
                p->token = escolhido;
                p->n_cand = 0;
                for (k2 = 0; k2 < 3; k2++) {
                    p->cand[k2] = cand[k2];
                    p->cand_prob[k2] = candp[k2];
                    if (cand[k2] >= 0)
                        p->n_cand++;
                }
                p->prob_escolhido = probs[escolhido];
            }
        }
        if (escolhido == 1) /* <fim> */
            break;
        out_ids[gerados++] = escolhido;
        if (parar_nova_linha == 1 && escolhido == id_nova_linha)
            break;
        if (parar_nova_linha == 2 && gerados >= 7) {
            /* "<|fim|>" no alfabeto fixo de 129 (tokenizer.c):
             * '<'=78, '|'=82, 'f'=30, 'i'=33, 'm'=37, '>'=79. */
            static const int tag_fim[7] = {78, 82, 30, 33, 37, 82, 79};
            int igual = 1, k2;
            for (k2 = 0; k2 < 7; k2++)
                if (out_ids[gerados - 7 + k2] != tag_fim[k2])
                    igual = 0;
            if (igual)
                break;
        }
        if (t + 1 >= max_tokens)
            break;
        if (c.pos >= net->contexto) {
            size_t manter = (size_t)net->contexto / 2, i2;
            historico[n_hist++] = escolhido;
            memmove(historico, historico + (n_hist - manter),
                    manter * sizeof(int));
            n_hist = manter;
            c.pos = 0;
            for (i2 = 0; i2 < n_hist; i2++)
                if (cache_passo(net, &c, historico[i2], logits) != 0)
                    goto erro;
        } else {
            historico[n_hist++] = escolhido;
            if (cache_passo(net, &c, escolhido, logits) != 0)
                goto erro;
        }
    }
    if (out_n_passos)
        *out_n_passos = (size_t)gerados;
    free(logits);
    free(probs);
    free(historico);
    cache_free(&c);
    return gerados;
erro:
    free(logits);
    free(probs);
    free(historico);
    cache_free(&c);
    return -1;
}

int atn_gerar(AtencaoNet *net, const int *prompt_ids, size_t n_prompt,
              int max_tokens, int *out_ids,
              AtencaoPasso *passos, size_t max_passos,
              size_t *out_n_passos, double temperatura, int top_k,
              int parar_nova_linha)
{
    return atn_gerar_copia_cabeca(net, prompt_ids, n_prompt,
                           max_tokens, out_ids, passos, max_passos,
                           out_n_passos, temperatura, top_k,
                           parar_nova_linha, NULL, 0, 0.0f,
                           NULL, NULL, 1.0f);
}

int atn_expandir_contexto(AtencaoNet *net, int novo_contexto)
{
    AtencaoNet novo;
    size_t D, resto;
    int i, d;
    if (!net || !net->params || novo_contexto <= net->contexto ||
        novo_contexto > 4096)
        return -1;
    memset(&novo, 0, sizeof(novo));
    novo.vocab = net->vocab;
    novo.contexto = novo_contexto;
    novo.dim = net->dim;
    novo.cabecas = net->cabecas;
    novo.camadas = net->camadas;
    novo.ff = net->ff;
    novo.rng = net->rng;
    novo.adam_t = net->adam_t;
    novo.n_params = total_params(&novo);
    novo.params = (float *)calloc(novo.n_params, sizeof(float));
    if (!novo.params)
        return -1;
    D = (size_t)net->dim;
    /* Embeddings de token intactos. */
    memcpy(novo.params, net->params, (size_t)net->vocab * D * sizeof(float));
    /* Posicionais interpolados: posição nova i lê a antiga
     * i*(velho-1)/(novo-1), mistura linear dos vizinhos. */
    {
        float *pos_velho = emb_pos(net, net->params);
        float *pos_novo = emb_pos(&novo, novo.params);
        for (i = 0; i < novo_contexto; i++) {
            double x = (double)i * (net->contexto - 1) /
                       (double)(novo_contexto - 1);
            int i0 = (int)x;
            int i1 = i0 + 1 < net->contexto ? i0 + 1 : i0;
            float frac = (float)(x - i0);
            for (d = 0; d < net->dim; d++)
                pos_novo[(size_t)i * D + d] =
                    pos_velho[(size_t)i0 * D + d] * (1.0f - frac) +
                    pos_velho[(size_t)i1 * D + d] * frac;
        }
    }
    /* Camadas + norma final + viés: bloco contíguo depois dos
     * posicionais, copiado intacto. */
    resto = net->n_params - (size_t)net->vocab * D -
            (size_t)net->contexto * D;
    memcpy(novo.params + (size_t)novo.vocab * D +
               (size_t)novo.contexto * D,
           net->params + (size_t)net->vocab * D +
               (size_t)net->contexto * D,
           resto * sizeof(float));
    free(net->params);
    free(net->adam_m);
    free(net->adam_v);
    novo.adam_m = NULL;
    novo.adam_v = NULL;
    *net = novo;
    return 0;
}

/* Expansão de arquitetura preservando a função (migração):
 * camadas novas entram com Wo/W2 zerados (resíduo nulo: a saída
 * é bit a bit a mesma antes do treino) e FF maior entra com
 * linhas novas de W2 zeradas. Pesos antigos copiados intactos;
 * Adam descartado. Só cresce; dim/cabeças/contexto intactos. */
int atn_expandir_camadas_ff(AtencaoNet *net, int novas_camadas,
                            int novo_ff)
{
    AtencaoNet novo;
    size_t D, Fold, Fnew;
    int l;
    if (!net || !net->params)
        return -1;
    if (novas_camadas == 0)
        novas_camadas = net->camadas;
    if (novo_ff == 0)
        novo_ff = net->ff;
    if (novas_camadas < net->camadas || novas_camadas > 32 ||
        novo_ff < net->ff || novo_ff > 8192 ||
        (novas_camadas == net->camadas && novo_ff == net->ff))
        return -1;
    memset(&novo, 0, sizeof(novo));
    novo.vocab = net->vocab;
    novo.contexto = net->contexto;
    novo.dim = net->dim;
    novo.cabecas = net->cabecas;
    novo.camadas = novas_camadas;
    novo.ff = novo_ff;
    novo.rng = net->rng;
    novo.adam_t = net->adam_t;
    novo.n_params = total_params(&novo);
    if (novo.n_params > 100000000u)
        return -1;
    novo.params = (float *)calloc(novo.n_params, sizeof(float));
    if (!novo.params)
        return -1;
    D = (size_t)net->dim;
    Fold = (size_t)net->ff;
    Fnew = (size_t)novo_ff;
    memcpy(novo.params, net->params,
           ((size_t)net->vocab + (size_t)net->contexto) * D *
           sizeof(float));
    for (l = 0; l < novas_camadas; l++) {
        CamadaPtr cn = camada_ptr(&novo, novo.params, l);
        size_t j;
        for (j = 0; j < D; j++) {
            cn.ln1_g[j] = 1.0f;
            cn.ln2_g[j] = 1.0f;
        }
        if (l < net->camadas) {
            CamadaPtr cv = camada_ptr(net, net->params, l);
            size_t i2;
            memcpy(cn.ln1_g, cv.ln1_g, D * sizeof(float));
            memcpy(cn.ln1_b, cv.ln1_b, D * sizeof(float));
            memcpy(cn.wq, cv.wq, D * D * sizeof(float));
            memcpy(cn.bq, cv.bq, D * sizeof(float));
            memcpy(cn.wk, cv.wk, D * D * sizeof(float));
            memcpy(cn.bk, cv.bk, D * sizeof(float));
            memcpy(cn.wv, cv.wv, D * D * sizeof(float));
            memcpy(cn.bv, cv.bv, D * sizeof(float));
            memcpy(cn.wo, cv.wo, D * D * sizeof(float));
            memcpy(cn.bo, cv.bo, D * sizeof(float));
            memcpy(cn.ln2_g, cv.ln2_g, D * sizeof(float));
            memcpy(cn.ln2_b, cv.ln2_b, D * sizeof(float));
            for (i2 = 0; i2 < D; i2++)
                memcpy(cn.w1 + i2 * Fnew, cv.w1 + i2 * Fold,
                       Fold * sizeof(float));
            memcpy(cn.b1, cv.b1, Fold * sizeof(float));
            for (i2 = 0; i2 < Fold; i2++)
                memcpy(cn.w2 + i2 * D, cv.w2 + i2 * D,
                       D * sizeof(float));
            memcpy(cn.b2, cv.b2, D * sizeof(float));
            /* Unidades FF novas: W1 aleatório pequeno, W2 zero
             * (calloc) — função preservada, gradiente entra. */
            for (i2 = 0; i2 < D; i2++)
                for (j = Fold; j < Fnew; j++)
                    cn.w1[i2 * Fnew + j] =
                        atn_gauss(&novo, 1.0f / sqrtf((float)D));
        } else {
            float s = 1.0f / sqrtf((float)D);
            for (j = 0; j < D * D; j++) {
                cn.wq[j] = atn_gauss(&novo, s);
                cn.wk[j] = atn_gauss(&novo, s);
                cn.wv[j] = atn_gauss(&novo, s);
                /* wo fica zero: resíduo nulo */
            }
            for (j = 0; j < D * Fnew; j++)
                cn.w1[j] = atn_gauss(&novo, s);
            /* w2/bo/b2 zero: camada identidade */
        }
    }
    memcpy(lnf_g(&novo, novo.params), lnf_g(net, net->params),
           (2 * D + (size_t)net->vocab) * sizeof(float));
    free(net->params);
    free(net->adam_m);
    free(net->adam_v);
    novo.adam_m = NULL;
    novo.adam_v = NULL;
    *net = novo;
    return 0;
}


int atn_gerar_copia(AtencaoNet *net, const int *prompt_ids,
                    size_t n_prompt, int max_tokens, int *out_ids,
                    AtencaoPasso *passos, size_t max_passos,
                    size_t *out_n_passos, double temperatura,
                    int top_k, int parar_nova_linha,
                    const int *copia_ids, size_t n_copia,
                    float vies)
{
    return atn_gerar_copia_cabeca(net, prompt_ids, n_prompt,
                    max_tokens, out_ids, passos, max_passos,
                    out_n_passos, temperatura, top_k,
                    parar_nova_linha, copia_ids, n_copia, vies,
                    NULL, NULL, 1.0f);
}

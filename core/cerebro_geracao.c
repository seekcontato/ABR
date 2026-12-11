/* ABR — Artificial Brain Runtime
 * core/cerebro_geracao.c — O modelo inteiro dentro do cérebro
 * (ver cerebro_geracao.h para o desenho e o mapeamento)
 *
 * A pontuação usa SÓ a dinâmica do núcleo compacto (n5_passo):
 * os pesos vivem nas sinapses, a soma vive nos potenciais, e a
 * leitura é o neurônio de saída de maior potencial. A tabela não
 * é consultada em nenhum ponto da geração — a rede só é lida na
 * importação (o teste de geração sem a tabela prova isso).
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "cerebro_geracao.h"
#include "language/tokenizer.h"

/* --- acesso aos neurônios do modelo --- */

/* Bloco e índice local de um neurônio da Ativação. NULL se o
 * local não existe no núcleo. */
static N5Bloco *cg_bloco_ativacao(Nucleo5 *n, size_t local, size_t *li)
{
    size_t bloco;
    if (!n || local >= n5_n_neuronios_regiao(n, N5_ATIVACAO))
        return NULL;
    bloco = local / N5_BLOCK;
    *li = local % N5_BLOCK;
    if (bloco >= n->regiao[N5_ATIVACAO].n_blocos)
        return NULL;
    if (*li >= n->regiao[N5_ATIVACAO].blocos[bloco].n_neuronios)
        return NULL;
    return &n->regiao[N5_ATIVACAO].blocos[bloco];
}

int cg_ctx_neuronios(int k)
{
    if (k < 1 || k > 32)
        return -1;
    return 2 * TOKENIZER_CHAR_VOCAB * k;
}

int cg_n_modelo_neuronios(int k)
{
    int ctx = cg_ctx_neuronios(k);
    if (ctx < 0)
        return -1;
    return ctx + CG_OUT_NEURONIOS + CG_BIAS_NEURONIOS;
}

int cg_neuronio_contexto(int token, int fatia, int pos)
{
    if (token < 0 || token >= TOKENIZER_CHAR_VOCAB || fatia < 0 ||
        fatia > 1 || pos < 0 || pos > 31)
        return -1;
    return CG_BASE_ATIVACAO + (pos * TOKENIZER_CHAR_VOCAB + token) * 2 +
           fatia;
}

int cg_neuronio_saida(int token, int k)
{
    int ctx;
    if (token < 0 || token >= TOKENIZER_CHAR_VOCAB)
        return -1;
    ctx = cg_ctx_neuronios(k);
    if (ctx < 0)
        return -1;
    return CG_BASE_ATIVACAO + ctx + token;
}

int cg_neuronio_vies(int fatia, int k)
{
    int ctx;
    if (fatia < 0 || fatia > 1)
        return -1;
    ctx = cg_ctx_neuronios(k);
    if (ctx < 0)
        return -1;
    return CG_BASE_ATIVACAO + ctx + CG_OUT_NEURONIOS + fatia;
}

/* Escreve UMA sinapse de um neurônio do modelo (alvo + peso,
 * traço zerado). `sinapse` é 0..31 (densidade da Ativação). */
static int cg_escrever_sinapse(Nucleo5 *n, int local, int sinapse,
                               int alvo, int peso)
{
    N5Bloco *bl;
    size_t li;
    size_t t;
    if (!n || local < 0 || sinapse < 0 || sinapse >= N5_DENS_ATIVACAO)
        return -1;
    bl = cg_bloco_ativacao(n, (size_t)local, &li);
    if (!bl)
        return -1;
    t = li * (size_t)N5_DENS_ATIVACAO + (size_t)sinapse;
    bl->tgt[t] = (uint16_t)alvo;
    bl->w[t] = (int8_t)(peso > 127 ? 127 : peso < -127 ? -127 : peso);
    bl->tr[t] = 0;
    return 0;
}

/* Quantiza um peso real [-inf, +inf] para int8 (q = round(x),
 * grampeado em [-127, 127]). */
static int cg_qpeso(double x)
{
    long q = lround(x);
    if (q > 127)
        q = 127;
    if (q < -127)
        q = -127;
    return (int)q;
}

/* Soma de decaimento temporal: soma_{k=1..K} 0,85^k. */
/* Soma dos pesos de recência do modo temporal: 0,85 + 0,85^2 +
 * ... + 0,85^K. O caractere mais recente chega com 0,85 (o
 * último passo decai uma vez) e o mais antigo com 0,85^K; a soma
 * normaliza os pesos para somar 1 (vezes S). */
static double cg_soma_dec(int k)
{
    double s = 0.0, p = 0.85;
    int i;
    for (i = 0; i < k; i++) {
        s += p;
        p *= 0.85;
    }
    return s;
}

/* Razão de realização do perfil no cérebro (modo temporal):
 * r_p = alfa_p / B_p, onde alfa_p = pos_w[p] da tabela e
 * B_p = 0,85^(K-p)/soma_dec é o peso exponencial efetivo do
 * decaimento. Multiplicar a escala da posição p por r_p faz o
 * cérebro realizar o perfil da tabela (a menos da quantização
 * int8 e do truncamento do decaimento — ver sonda 5). Com o
 * perfil linear (alfa = T), é o alinhamento medido na frente 2
 * (piorou 13/16 -> 12/16: o cérebro realiza o exponencial melhor
 * que o linear com esses pesos); com alfa aprendido, o perfil é
 * o que o treino encontrou — se alfa concentrar nas posições
 * recentes (que o cérebro representa bem) e zerar as antigas
 * (zero é representável), tabela e cérebro concordam. p = 0 é a
 * posição mais antiga, p = K-1 a mais recente. */
static double cg_razao_perfil(int p, int k, double alfa)
{
    double b_p = pow(0.85, (double)(k - p)) / cg_soma_dec(k);
    if (b_p <= 0.0)
        return 1.0;
    return alfa / b_p;
}

int cg_importar(CerebroGen *cg, Nucleo5 *n,
                const AutoregressiveNet *net, const Vocabulary *v,
                double escala, int modo_temporal)
{
    double s, a_ctx, b_vies, soma_dec;
    int k, c, j;
    size_t n_ativ;
    N5Bloco *bl;
    size_t li;

    if (!cg || !n || !net || !v)
        return -1;
    /* Só o modelo de caracteres mora no cérebro: vocabulário
     * fixo de 64, contexto e dimensão do arquivo. */
    if (!net->char_mode || vocab_size(v) != TOKENIZER_CHAR_VOCAB)
        return -1;
    k = net->context;
    if (k < 1 || k > 32 || net->dim < 1)
        return -1;
    /* A Ativação precisa alcançar o local do modelo (200); o
     * bloco 0 é estendido sozinho até o tamanho do modelo
     * (2.114 neurônios para K=16) — os 1.000 semeados não bastam
     * no modo por posição. Os neurônios novos nascem com
     * sinapses zeradas e só passam a existir quando a importação
     * escreve neles. */
    n_ativ = n5_n_neuronios_regiao(n, N5_ATIVACAO);
    if (n_ativ < (size_t)CG_BASE_ATIVACAO)
        return -1;
    if (n5_estender_bloco0(n, N5_ATIVACAO,
                           (size_t)(CG_BASE_ATIVACAO +
                                    cg_n_modelo_neuronios(k))) != 0)
        return -1;
    bl = cg_bloco_ativacao(n, CG_BASE_ATIVACAO, &li);
    if (!bl || bl->n_neuronios < (size_t)(CG_BASE_ATIVACAO +
                                         cg_n_modelo_neuronios(k)))
        return -1;
    s = escala > 0.0 ? escala : CG_ESCALA_PADRAO;
    soma_dec = cg_soma_dec(k);
    if (modo_temporal) {
        /* Temporal: o decaimento soma soma_dec; o viés entra no
         * último passo (decai 0,85) e precisa pesar o mesmo que
         * os dots juntos: B = S/0,85. */
        a_ctx = s / soma_dec;
        b_vies = s / 0.85;
    } else {
        /* Uniforme: uma só injeção, sem decaimento — o perfil
         * posicional da tabela é realizado só pela escala da
         * sinapse (a_p = S * alfa_p, ver o laço de contexto).
         * O viés pesa S (uma vez, como no logit). */
        a_ctx = s;
        b_vies = s;
    }

    /* Contexto: cada par ((posição p, caractere c), saída j) tem
     * uma sinapse, com o peso aprendido W_j . emb[c]. Os dois
     * modos realizam o perfil posicional da tabela (pos_w): o
     * temporal, pela escala por posição (cg_razao_perfil, que
     * desfaz o decaimento) e o momento do disparo; o uniforme,
     * só pela escala (a_p = S * alfa_p), numa única injeção sem
     * decaimento. A fatia 0 cobre as saídas 0..31 e a fatia 1
     * as saídas 32..63. */
    {
        int p;
        for (p = 0; p < k; p++) {
            double a_p = modo_temporal
                             ? a_ctx * cg_razao_perfil(
                                           p, k,
                                           (double)ar_pos_peso(net, p))
                             : a_ctx * (double)ar_pos_peso(net, p);
            for (c = 0; c < TOKENIZER_CHAR_VOCAB; c++) {
                int f;
                for (f = 0; f < 2; f++) {
                    int neur = cg_neuronio_contexto(c, f, p);
                    int sidx;
                    for (sidx = 0; sidx < 32; sidx++) {
                        int d;
                        double dot = 0.0;
                        j = f * 32 + sidx;
                        for (d = 0; d < net->dim; d++)
                            dot += (double)net->w[j * net->dim + d] *
                                   (double)net->emb[c * net->dim + d];
                        if (cg_escrever_sinapse(
                                n, neur, sidx, cg_neuronio_saida(j, k),
                                cg_qpeso(4.0 * a_p * dot)) != 0)
                            return -1;
                    }
                }
            }
        }
    }
    /* Viés: os dois neurônios de viés cobrem as 64 saídas (32
     * cada), com o bias_j da tabela. */
    {
        int f;
        for (f = 0; f < 2; f++) {
            int neur = cg_neuronio_vies(f, k);
            int sidx;
            for (sidx = 0; sidx < 32; sidx++) {
                j = f * 32 + sidx;
                if (cg_escrever_sinapse(n, neur, sidx,
                                        cg_neuronio_saida(j, k),
                                        cg_qpeso(4.0 * b_vies *
                                                 (double)net->bias[j])) != 0)
                    return -1;
            }
        }
    }
    /* Estado inicial dos neurônios do modelo: potencial zero;
     * saídas com limiar máximo (+32) e sem energia (não disparam
     * — o potencial é a leitura); contexto e viés com energia
     * cheia e limiar zero (o estímulo 64 dispara). Os traços já
     * foram zerados junto com as sinapses. */
    {
        int t;
        int nctx = cg_ctx_neuronios(k);
        int nmod = cg_n_modelo_neuronios(k);
        for (t = 0; t < nmod; t++) {
            int local = CG_BASE_ATIVACAO + t;
            N5Bloco *b2;
            size_t l2;
            b2 = cg_bloco_ativacao(n, (size_t)local, &l2);
            if (!b2)
                return -1;
            b2->v[l2] = 0;
            b2->fl[l2] &= (uint8_t)~(N5_FL_PRE | N5_FL_DISPAROU |
                                     N5_FL_REPOUSO);
            if (t >= nctx && t < nctx + CG_OUT_NEURONIOS) {
                b2->th[l2] = CG_LIMIAR_SAIDA;
                b2->e[l2] = 0;
            } else {
                b2->th[l2] = 0;
                b2->e[l2] = 255;
            }
        }
    }
    cg->n = n;
    cg->importado = 1;
    cg->modo_temporal = modo_temporal ? 1 : 0;
    cg->escala = s;
    cg->contexto = k;
    /* Calibração (frente 2): o softmax usa T = S por padrão (os
     * potenciais valem ~S x logit); ABR_CEREBRO_SOFTMAX_T
     * sobrescreve. A amostragem é argmax por padrão (1,0);
     * ABR_CEREBRO_TEMP > 1,0 sorteia entre as 3 maiores. */
    cg->temp_softmax = CG_SOFTMAX_T_PADRAO;
    {
        const char *t = getenv("ABR_CEREBRO_SOFTMAX_T");
        if (t) {
            double tv = atof(t);
            if (tv > 0.0)
                cg->temp_softmax = tv;
        }
    }
    cg->temp_amostragem = 1.0;
    {
        const char *t = getenv("ABR_CEREBRO_TEMP");
        if (t) {
            double tv = atof(t);
            if (tv >= 1.0)
                cg->temp_amostragem = tv;
        }
    }
    cg->passos = 0;
    cg->disparos = 0;
    cg->disparos_esperados = 0;
    cg->maior_v = 0;
    cg->menor_v = 0;
    cg->n_saturados = 0;
    return 0;
}

int cg_ler_peso(const CerebroGen *cg, int token_ctx, int token_out)
{
    N5Bloco *bl;
    size_t li;
    int neur, fatia, sidx;
    size_t t;
    if (!cg || !cg->importado || !cg->n || token_ctx < 0 ||
        token_ctx >= TOKENIZER_CHAR_VOCAB || token_out < 0 ||
        token_out >= TOKENIZER_CHAR_VOCAB)
        return -1000;
    fatia = token_out / 32;
    sidx = token_out % 32;
    /* O peso é o mesmo em todas as posições: lê a posição 0. */
    neur = cg_neuronio_contexto(token_ctx, fatia, 0);
    bl = cg_bloco_ativacao(cg->n, (size_t)neur, &li);
    if (!bl)
        return -1000;
    t = li * (size_t)N5_DENS_ATIVACAO + (size_t)sidx;
    if (bl->tgt[t] != (uint16_t)cg_neuronio_saida(token_out,
                                                  cg->contexto))
        return -1000;
    return (int)bl->w[t];
}

/* --- calibração: softmax sobre os potenciais (frente 2) --- */

int cg_softmax_potenciais(const int *v, double temp, float *out_p)
{
    double t, mx, soma = 0.0;
    int j;
    if (!v || !out_p)
        return -1;
    t = temp > 0.0 ? temp : CG_SOFTMAX_T_PADRAO;
    mx = (double)v[0];
    for (j = 1; j < TOKENIZER_CHAR_VOCAB - 1; j++)
        if ((double)v[j] > mx)
            mx = (double)v[j];
    for (j = 0; j < TOKENIZER_CHAR_VOCAB - 1; j++) {
        double e = exp(((double)v[j] - mx) / t);
        out_p[j] = (float)e;
        soma += e;
    }
    if (soma <= 0.0)
        return -1;
    for (j = 0; j < TOKENIZER_CHAR_VOCAB - 1; j++)
        out_p[j] = (float)((double)out_p[j] / soma);
    return 0;
}

void cg_set_temp_softmax(CerebroGen *cg, double temp)
{
    if (!cg)
        return;
    cg->temp_softmax = temp > 0.0 ? temp : CG_SOFTMAX_T_PADRAO;
}

/* Potencial da saída do token j (definida adiante, na pontuação). */
static int cg_potencial_saida(CerebroGen *cg, int token);

int cg_ler_potenciais(const CerebroGen *cg, int *out_v)
{
    CerebroGen *nc = (CerebroGen *)cg;
    int j;
    if (!cg || !cg->importado || !cg->n || !out_v)
        return -1;
    for (j = 1; j < TOKENIZER_CHAR_VOCAB; j++)
        out_v[j - 1] = cg_potencial_saida(nc, j);
    return 0;
}

/* --- pontuação --- */

/* Zera o estado transitório antes de uma pontuação: limpa os
 * flags de passo (PRE/disparo/repouso) de TODO o núcleo — um
 * disparo da reconstrução anterior não pode vazar para a
 * pontuação — esvazia a fileira (só os neurônios do modelo entram
 * nela, pela injeção) e zera potencial/energia/limiar dos 194
 * neurônios do modelo (saídas: energia 0 e limiar +32, para
 * acumularem sem disparar; contexto/viés: energia cheia, limiar
 * 0). Sem isso, um espelho com potencial acumulado (da
 * reconstrução ou de uma pontuação anterior) dispararia no meio
 * da pontuação e suas sinapses aleatórias cairiam nas saídas —
 * a mesma fala daria respostas diferentes entre duas rodadas.
 * O potencial/energia dos demais neurônios é preservado (só a
 * fileira é esvaziada): a pontuação não apaga o núcleo vivo, só
 * não deixa ele falar junto. */
static void cg_zerar_para_pontuar(CerebroGen *cg)
{
    Nucleo5 *n = cg->n;
    int r;
    size_t b, i;
    for (r = 0; r < N5_N_REGIOES; r++) {
        for (b = 0; b < n->regiao[r].n_blocos; b++) {
            N5Bloco *bl = &n->regiao[r].blocos[b];
            for (i = 0; i < bl->n_neuronios; i++)
                bl->fl[i] &= (uint8_t)~(N5_FL_PRE | N5_FL_DISPAROU |
                                        N5_FL_REPOUSO | N5_FL_ATIVO);
        }
    }
    n->n_ativos = 0;
    {
        int t;
        int nctx = cg_ctx_neuronios(cg->contexto);
        int nmod = cg_n_modelo_neuronios(cg->contexto);
        for (t = 0; t < nmod; t++) {
            int local = CG_BASE_ATIVACAO + t;
            N5Bloco *bl;
            size_t li;
            bl = cg_bloco_ativacao(n, (size_t)local, &li);
            if (!bl)
                continue;
            bl->v[li] = 0;
            bl->fl[li] &= (uint8_t)~(N5_FL_PRE | N5_FL_DISPAROU |
                                     N5_FL_REPOUSO);
            if (t >= nctx && t < nctx + CG_OUT_NEURONIOS) {
                bl->th[li] = CG_LIMIAR_SAIDA;
                bl->e[li] = 0;
            } else {
                bl->th[li] = 0;
                bl->e[li] = 255;
            }
        }
    }
}

/* Potencial da saída do token j. */
static int cg_potencial_saida(CerebroGen *cg, int token)
{
    N5Bloco *bl;
    size_t li;
    bl = cg_bloco_ativacao(cg->n,
                           (size_t)cg_neuronio_saida(token,
                                                     cg->contexto),
                           &li);
    if (!bl)
        return 0;
    return (int)bl->v[li];
}

/* Lê as saídas e preenche o passo (top-3 por potencial, sem o
 * <bos>). Devolve o token escolhido ou -1 (sem sinal: todos os
 * potenciais zerados). */
static int cg_ler_saidas(CerebroGen *cg, CGPasso *passo)
{
    int v[TOKENIZER_CHAR_VOCAB];
    int j, k, kk;
    int top[3];
    int topv[3];
    int maior = -1000000, menor = 1000000;
    size_t sat = 0;

    memset(passo, 0, sizeof *passo);
    for (j = 1; j < TOKENIZER_CHAR_VOCAB; j++) {
        v[j] = cg_potencial_saida(cg, j);
        if (v[j] > maior)
            maior = v[j];
        if (v[j] < menor)
            menor = v[j];
        if (v[j] == 127 || v[j] == -128)
            sat++;
    }
    cg->maior_v = maior;
    cg->menor_v = menor;
    cg->n_saturados = sat;
    if (maior == 0 && menor == 0)
        return -1;
    for (k = 0; k < 3; k++) {
        top[k] = -1;
        topv[k] = -1000000;
    }
    for (j = 1; j < TOKENIZER_CHAR_VOCAB; j++) {
        for (k = 0; k < 3; k++) {
            if (v[j] > topv[k]) {
                for (kk = 2; kk > k; kk--) {
                    top[kk] = top[kk - 1];
                    topv[kk] = topv[kk - 1];
                }
                top[k] = j;
                topv[k] = v[j];
                break;
            }
        }
    }
    passo->token_escolhido = top[0];
    passo->v_escolhido = topv[0];
    passo->n_cand = 0;
    /* Softmax sobre os potenciais (frente 2): a probabilidade
     * exibida e a da amostragem. É monótono no potencial, então
     * o argmax e o top-3 são os mesmos da leitura mín-máx antiga
     * — só a forma da distribuição muda. */
    {
        float sp[TOKENIZER_CHAR_VOCAB - 1];
        double t = cg->temp_softmax > 0.0 ? cg->temp_softmax
                                          : CG_SOFTMAX_T_PADRAO;
        if (cg_softmax_potenciais(&v[1], t, sp) != 0) {
            int q;
            for (q = 0; q < TOKENIZER_CHAR_VOCAB - 1; q++)
                sp[q] = 1.0f / (float)(TOKENIZER_CHAR_VOCAB - 1);
        }
        for (k = 0; k < 3 && top[k] >= 0; k++)
            passo->cand_prob[k] = sp[top[k] - 1];
        passo->prob_chosen = sp[top[0] - 1];
    }
    for (k = 0; k < 3 && top[k] >= 0; k++) {
        const char *ch = tokenizer_char_at(top[k] - 2);
        passo->cand_token[k] = top[k];
        passo->cand_v[k] = topv[k];
        if (ch) {
            strncpy(passo->cand_ch[k], ch, sizeof(passo->cand_ch[k]) - 1);
            passo->cand_ch[k][sizeof(passo->cand_ch[k]) - 1] = '\0';
        } else {
            passo->cand_ch[k][0] = '\0';
        }
        passo->n_cand++;
    }
    {
        const char *ch = tokenizer_char_at(top[0] - 2);
        if (ch) {
            strncpy(passo->chosen, ch, sizeof(passo->chosen) - 1);
            passo->chosen[sizeof(passo->chosen) - 1] = '\0';
        }
    }
    return top[0];
}

int cg_pontuar(CerebroGen *cg, const int *ctx_ids, size_t n_ctx,
               CGPasso *passo)
{
    int win[32];
    int k, i, escolhido;
    uint64_t disp_antes, passos_antes;
    Nucleo5 *n;

    if (!cg || !cg->importado || !cg->n || !passo)
        return -1;
    k = cg->contexto;
    if (k < 1 || k > 32)
        return -1;
    n = cg->n;
    /* Janela: os últimos K ids, com <bos> à esquerda quando o
     * contexto é curto. win[0] é o mais antigo, win[K-1] o mais
     * recente. */
    for (i = 0; i < k; i++)
        win[i] = AR_BOS_ID;
    if (ctx_ids && n_ctx > 0) {
        size_t m = n_ctx > (size_t)k ? (size_t)k : n_ctx;
        size_t t;
        for (t = 0; t < m; t++)
            win[k - 1 - (int)t] = ctx_ids[n_ctx - 1 - t];
    }
    cg_zerar_para_pontuar(cg);
    disp_antes = n->disparos;
    passos_antes = n->passos;
    /* Pontes desligadas durante a pontuação (ver sem_pontes): a
     * geração é um cálculo isolado do modelo — as pontes só
     * voltam depois da leitura. */
    n5_sem_pontes(n, 1);
    /* Disparos esperados por caractere: 2 neurônios por POSIÇÃO
     * da janela (cada ocorrência dispara uma vez, mesmo repetida
     * — são neurônios diferentes) + 2 do viés. */
    cg->disparos_esperados = (uint64_t)(2 * k + 2);

    if (cg->modo_temporal) {
        /* Temporal: um caractere por passo, do mais antigo ao
         * mais recente — o decaimento vira o peso de recência.
         * O viés entra com o último caractere (decai só 0,85). */
        for (i = 0; i < k; i++) {
            int f;
            for (f = 0; f < 2; f++)
                n5_injetar(n, N5_ATIVACAO,
                           (size_t)cg_neuronio_contexto(win[i], f, i),
                           CG_ESTIMULO);
            if (i == k - 1) {
                int f2;
                for (f2 = 0; f2 < 2; f2++)
                    n5_injetar(n, N5_ATIVACAO,
                               (size_t)cg_neuronio_vies(f2, k),
                               CG_ESTIMULO);
            }
            n5_passo(n);
        }
        n5_passo(n); /* propaga o último caractere */
    } else {
        /* Uniforme: todos os caracteres do contexto juntos, mais
         * o viés; um passo para dispararem, outro para propagar. */
        for (i = 0; i < k; i++) {
            int f;
            for (f = 0; f < 2; f++)
                n5_injetar(n, N5_ATIVACAO,
                           (size_t)cg_neuronio_contexto(win[i], f, i),
                           CG_ESTIMULO);
        }
        {
            int f;
            for (f = 0; f < 2; f++)
                n5_injetar(n, N5_ATIVACAO,
                           (size_t)cg_neuronio_vies(f, k), CG_ESTIMULO);
        }
        n5_passo(n);
        n5_passo(n);
    }
    /* Pontes de volta: fora da pontuação, o núcleo funciona
     * normalmente. */
    n5_sem_pontes(n, 0);
    cg->passos = n->passos - passos_antes;
    cg->disparos = n->disparos - disp_antes;
    escolhido = cg_ler_saidas(cg, passo);
    return escolhido;
}

/* --- amostragem (frente 2) --- */

/* PRNG determinístico (xorshift32), igual ao do conversar: o
 * sorteio com temperatura precisa ser reproduzível — o mesmo
 * prompt gera a mesma sequência, sempre. */
static unsigned int cg_rand(unsigned int *state)
{
    unsigned int x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

/* Sorteia entre as 3 candidatas do passo com peso p^(1/temp)
 * sobre as probs softmax. temp <= 1,0 = argmax (devolve -1: nada
 * a sortear). O passo passa a mostrar a sorteada (token, potencial
 * e prob). Devolve o token escolhido ou -1. */
static int cg_amostrar_top3(CerebroGen *cg, CGPasso *passo,
                             unsigned int *rng)
{
    int k, n = passo->n_cand;
    double w[3], soma = 0.0, r;
    if (n <= 1 || cg->temp_amostragem <= 1.0)
        return -1;
    for (k = 0; k < n; k++) {
        double p = (double)passo->cand_prob[k];
        w[k] = p > 0.0 ? pow(p, 1.0 / cg->temp_amostragem) : 0.0;
        soma += w[k];
    }
    if (soma <= 0.0)
        return -1;
    r = (double)(cg_rand(rng) % 1000000u) / 1000000.0 * soma;
    for (k = 0; k < n; k++) {
        r -= w[k];
        if (r <= 0.0) {
            const char *ch;
            passo->token_escolhido = passo->cand_token[k];
            passo->v_escolhido = passo->cand_v[k];
            passo->prob_chosen = passo->cand_prob[k];
            ch = tokenizer_char_at(passo->cand_token[k] - 2);
            if (ch) {
                strncpy(passo->chosen, ch, sizeof(passo->chosen) - 1);
                passo->chosen[sizeof(passo->chosen) - 1] = '\0';
            }
            return passo->cand_token[k];
        }
    }
    return passo->cand_token[n - 1];
}

int cg_gerar(CerebroGen *cg, const int *prompt_ids, size_t n_prompt,
             int max_tokens, int *out_ids,
             GenStep *steps, size_t max_steps, size_t *out_n_steps)
{
    int *hist;
    size_t hist_n = 0, hist_cap;
    int gerados = 0;
    size_t n_steps = 0;
    uint64_t total_passos = 0, total_disp = 0;
    size_t total_sat = 0;
    int maior_v = 0, menor_v = 0;
    int t;
    /* Semente determinística (FNV-1a do prompt, como no
     * conversar): a amostragem é reproduzível. */
    unsigned int rng = 2166136261u;

    if (!cg || !cg->importado || !prompt_ids || n_prompt == 0 ||
        max_tokens < 1 || !out_ids)
        return -1;
    hist_cap = n_prompt + (size_t)max_tokens + 2;
    hist = (int *)malloc(hist_cap * sizeof(int));
    if (!hist)
        return -1;
    for (t = 0; (size_t)t < n_prompt; t++)
        hist[hist_n++] = prompt_ids[t];
    {
        size_t i;
        for (i = 0; i < n_prompt; i++) {
            rng ^= (unsigned int)(prompt_ids[i] + 0x9e3779b9u);
            rng *= 16777619u;
        }
    }

    for (t = 0; t < max_tokens; t++) {
        CGPasso passo;
        int escolhido = cg_pontuar(cg, hist, hist_n, &passo);
        if (escolhido < 0)
            break;
        /* Amostragem (frente 2): com temp > 1,0 sorteia entre as
         * 3 maiores com peso p^(1/temp) sobre as probs softmax;
         * com temp 1,0 é o argmax de sempre — o caminho padrão
         * não muda. */
        if (cg->temp_amostragem > 1.0 && passo.n_cand > 1) {
            int amostrado = cg_amostrar_top3(cg, &passo, &rng);
            if (amostrado >= 0)
                escolhido = amostrado;
        }
        /* Totais da geração (o diagnóstico do ChatReply): passos,
         * disparos, potenciais extremos e saturações, somados
         * sobre todos os caracteres gerados. */
        total_passos += cg->passos;
        total_disp += cg->disparos;
        total_sat += cg->n_saturados;
        if (gerados == 0) {
            maior_v = cg->maior_v;
            menor_v = cg->menor_v;
        } else {
            if (cg->maior_v > maior_v)
                maior_v = cg->maior_v;
            if (cg->menor_v < menor_v)
                menor_v = cg->menor_v;
        }
        if (escolhido == AR_FIM_ID)
            break; /* fim da sequência: não entra na saída */
        out_ids[gerados++] = escolhido;
        hist[hist_n++] = escolhido;
        if (steps && n_steps < max_steps) {
            GenStep *st = &steps[n_steps];
            int k;
            memset(st, 0, sizeof *st);
            strncpy(st->chosen, passo.chosen, sizeof(st->chosen) - 1);
            st->prob_chosen = passo.prob_chosen;
            st->n_cand = passo.n_cand;
            for (k = 0; k < passo.n_cand && k < GEN_TOP_N; k++) {
                strncpy(st->cand_word[k], passo.cand_ch[k],
                        sizeof(st->cand_word[k]) - 1);
                st->cand_prob[k] = passo.cand_prob[k];
            }
            n_steps++;
        }
    }
    free(hist);
    if (out_n_steps)
        *out_n_steps = n_steps;
    cg->passos = total_passos;
    cg->disparos = total_disp;
    cg->maior_v = maior_v;
    cg->menor_v = menor_v;
    cg->n_saturados = total_sat;
    return gerados;
}

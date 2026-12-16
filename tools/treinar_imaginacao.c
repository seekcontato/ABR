/* ABR — Assistente Bioinspirado Reativo
 * tools/treinar_imaginacao.c — treinador do modelo de imaginação.
 *
 * Lê o dataset de cenas próprias gerado por
 * tools/treinar_imaginacao.py (formato ABRIMAGD: magic, n_cenas,
 * grade; por cena: n_conceitos, 4 ids de conceito, grade 24x24),
 * treina a rede 132->128->128->16 do zero com Adam em lote
 * (backprop completo escrito aqui, entrada one-hot esparsa) e
 * grava imaginacao.bin via cognition/modelo_imaginacao.c.
 * Mede perda/acerto de célula em cenas de teste nunca treinadas.
 *
 * Uso:
 *   cc -std=c11 -Wall -Wextra -O2 -I. -o /tmp/treinar_imaginacao \
 *      tools/treinar_imaginacao.c cognition/modelo_imaginacao.c -lm
 *   /tmp/treinar_imaginacao treino.bin teste.bin imaginacao.bin \
 *      [epocas] [seed]
 *
 * C11 só stdlib: compila e roda no Termux do telefone também.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cognition/modelo_imaginacao.h"

#define LOTE 2048

typedef struct {
    int n_cenas;
    uint8_t *grades;   /* n_cenas * IMAG_CELULAS */
    uint8_t *n_cond;   /* n_cenas */
    uint8_t *cond;     /* n_cenas * 4 */
} Dataset;

static uint64_t rng_estado = 1;
static uint64_t rng_next(void)
{
    uint64_t x = rng_estado;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    rng_estado = x;
    return x * 0x2545F4914F6CDD1DULL;
}

static int ler_dataset(const char *path, Dataset *ds)
{
    FILE *f = fopen(path, "rb");
    char magic[8];
    uint32_t campos[2];
    int i;
    if (!f)
        return -1;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "ABRIMAGD", 8) != 0 ||
        fread(campos, sizeof(uint32_t), 2, f) != 2 ||
        campos[1] != IMAG_GRADE || campos[0] == 0 ||
        campos[0] > 100000) {
        fclose(f);
        return -1;
    }
    ds->n_cenas = (int)campos[0];
    ds->grades = (uint8_t *)malloc((size_t)ds->n_cenas * IMAG_CELULAS);
    ds->n_cond = (uint8_t *)malloc((size_t)ds->n_cenas);
    ds->cond = (uint8_t *)malloc((size_t)ds->n_cenas * 4);
    if (!ds->grades || !ds->n_cond || !ds->cond) {
        fclose(f);
        return -1;
    }
    for (i = 0; i < ds->n_cenas; i++) {
        if (fread(&ds->n_cond[i], 1, 1, f) != 1 ||
            fread(ds->cond + i * 4, 1, 4, f) != 4 ||
            fread(ds->grades + (size_t)i * IMAG_CELULAS, 1,
                  IMAG_CELULAS, f) != IMAG_CELULAS) {
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

static void liberar_dataset(Dataset *ds)
{
    free(ds->grades);
    free(ds->n_cond);
    free(ds->cond);
    memset(ds, 0, sizeof(*ds));
}

/* Amostra = cena * IMAG_CELULAS + posição. Forward de um lote
 * guardando h1/h2; devolve perda/acerto somados do lote. */
static float h1_lote[LOTE][IMAG_OCULTO];
static float h2_lote[LOTE][IMAG_OCULTO2];
static float dlogits_lote[LOTE][IMAG_PALETA_N];
static int alvo_lote[LOTE];
static int prev_lote[LOTE][4]; /* contexto (com dropout no treino) */
static float peso_classe[IMAG_PALETA_N];
static int treinar_com_dropout = 0;
static int cena_lote[LOTE];
static int pos_lote[LOTE];

static void forward_lote(ModeloImaginacao *m, const Dataset *ds,
                         const int *amostras, int b,
                         double *perda, long *acertos)
{
    const float *W1 = m->pesos + IMAG_OFF_W1;
    const float *b1 = m->pesos + IMAG_OFF_B1;
    const float *W2 = m->pesos + IMAG_OFF_W2;
    const float *b2 = m->pesos + IMAG_OFF_B2;
    const float *W3 = m->pesos + IMAG_OFF_W3;
    const float *b3 = m->pesos + IMAG_OFF_B3;
    int i, j, k;
    for (i = 0; i < b; i++) {
        int cena = amostras[i] / IMAG_CELULAS;
        int pos = amostras[i] % IMAG_CELULAS;
        int x = pos % IMAG_GRADE, y = pos / IMAG_GRADE;
        const uint8_t *grade = ds->grades + (size_t)cena * IMAG_CELULAS;
        int prev[4];
        float logits[IMAG_PALETA_N];
        float maior, soma_e = 0.0f;
        cena_lote[i] = cena;
        pos_lote[i] = pos;
        alvo_lote[i] = grade[pos];
        prev[0] = x > 0 ? grade[pos - 1] : IMAG_PALETA_N;
        prev[1] = y > 0 ? grade[pos - IMAG_GRADE] : IMAG_PALETA_N;
        prev[2] = (x > 0 && y > 0) ? grade[pos - IMAG_GRADE - 1]
                                   : IMAG_PALETA_N;
        prev[3] = (x < IMAG_GRADE - 1 && y > 0)
                      ? grade[pos - IMAG_GRADE + 1]
                      : IMAG_PALETA_N;
        /* Dropout do contexto anterior (só no treino): sem isto o
         * modelo se apoia nas células anteriores e na geração
         * greedy nunca "entra" na forma (sol/flor somem). Apagar
         * 30% do contexto força conceito+posição a mandar. */
        if (treinar_com_dropout) {
            for (k = 0; k < 4; k++)
                if (rng_next() % 100 < 30)
                    prev[k] = IMAG_PALETA_N;
        }
        for (k = 0; k < 4; k++)
            prev_lote[i][k] = prev[k];
        for (j = 0; j < IMAG_OCULTO; j++)
            h1_lote[i][j] = b1[j];
        {
            int nc = ds->n_cond[cena];
            float escala = (float)(1.0 / sqrt((double)nc));
            int base = IMAG_CONCEITOS_N + 2 * IMAG_GRADE;
            for (k = 0; k < nc; k++) {
                const float *linha =
                    W1 + ds->cond[cena * 4 + k] * IMAG_OCULTO;
                for (j = 0; j < IMAG_OCULTO; j++)
                    h1_lote[i][j] += escala * linha[j];
            }
            {
                const float *lx =
                    W1 + (IMAG_CONCEITOS_N + x) * IMAG_OCULTO;
                const float *ly =
                    W1 + (IMAG_CONCEITOS_N + IMAG_GRADE + y) *
                             IMAG_OCULTO;
                for (j = 0; j < IMAG_OCULTO; j++)
                    h1_lote[i][j] += lx[j] + ly[j];
            }
            for (k = 0; k < 4; k++) {
                const float *linha =
                    W1 + (base + k * (IMAG_PALETA_N + 1) + prev[k]) *
                             IMAG_OCULTO;
                for (j = 0; j < IMAG_OCULTO; j++)
                    h1_lote[i][j] += linha[j];
            }
        }
        for (j = 0; j < IMAG_OCULTO; j++)
            h1_lote[i][j] = tanhf(h1_lote[i][j]);
        for (j = 0; j < IMAG_OCULTO2; j++)
            h2_lote[i][j] = b2[j];
        for (k = 0; k < IMAG_OCULTO; k++) {
            float a = h1_lote[i][k];
            const float *linha = W2 + k * IMAG_OCULTO2;
            for (j = 0; j < IMAG_OCULTO2; j++)
                h2_lote[i][j] += a * linha[j];
        }
        for (j = 0; j < IMAG_OCULTO2; j++)
            h2_lote[i][j] = tanhf(h2_lote[i][j]);
        for (j = 0; j < IMAG_PALETA_N; j++)
            logits[j] = b3[j];
        for (k = 0; k < IMAG_OCULTO2; k++) {
            float a = h2_lote[i][k];
            const float *linha = W3 + k * IMAG_PALETA_N;
            for (j = 0; j < IMAG_PALETA_N; j++)
                logits[j] += a * linha[j];
        }
        maior = logits[0];
        for (j = 1; j < IMAG_PALETA_N; j++)
            if (logits[j] > maior)
                maior = logits[j];
        {
            int melhor = 0;
            for (j = 0; j < IMAG_PALETA_N; j++) {
                dlogits_lote[i][j] = expf(logits[j] - maior);
                soma_e += dlogits_lote[i][j];
                if (logits[j] > logits[melhor])
                    melhor = j;
            }
            if (melhor == alvo_lote[i])
                (*acertos)++;
            *perda += (double)maior + log((double)soma_e) -
                      (double)logits[alvo_lote[i]];
        }
        for (j = 0; j < IMAG_PALETA_N; j++)
            dlogits_lote[i][j] /= soma_e;
        dlogits_lote[i][alvo_lote[i]] -= 1.0f;
    }
}

static void backward_lote(ModeloImaginacao *m, const Dataset *ds, int b,
                          float *grads)
{
    const float *W2 = m->pesos + IMAG_OFF_W2;
    const float *W3 = m->pesos + IMAG_OFF_W3;
    float *gW1 = grads + IMAG_OFF_W1;
    float *gb1 = grads + IMAG_OFF_B1;
    float *gW2 = grads + IMAG_OFF_W2;
    float *gb2 = grads + IMAG_OFF_B2;
    float *gW3 = grads + IMAG_OFF_W3;
    float *gb3 = grads + IMAG_OFF_B3;
    float escala_lote = 1.0f / (float)b;
    int i, j, k;
    for (i = 0; i < b; i++) {
        float dh2[IMAG_OCULTO2], dh1[IMAG_OCULTO];
        int cena = cena_lote[i], pos = pos_lote[i];
        int x = pos % IMAG_GRADE, y = pos / IMAG_GRADE;
        int prev[4];
        (void)ds;
        for (k = 0; k < 4; k++)
            prev[k] = prev_lote[i][k];
        /* peso por classe: cor rara (amarelo do sol, rosa da
         * flor) não pode ser engolida pelo fundo dominante */
        for (j = 0; j < IMAG_PALETA_N; j++) {
            dlogits_lote[i][j] *=
                escala_lote * peso_classe[alvo_lote[i]];
            gb3[j] += dlogits_lote[i][j];
        }
        for (k = 0; k < IMAG_OCULTO2; k++) {
            float s = 0.0f;
            float a = h2_lote[i][k];
            for (j = 0; j < IMAG_PALETA_N; j++) {
                gW3[k * IMAG_PALETA_N + j] += a * dlogits_lote[i][j];
                s += dlogits_lote[i][j] * W3[k * IMAG_PALETA_N + j];
            }
            dh2[k] = s * (1.0f - h2_lote[i][k] * h2_lote[i][k]);
            gb2[k] += dh2[k];
        }
        for (k = 0; k < IMAG_OCULTO; k++) {
            float s = 0.0f;
            float a = h1_lote[i][k];
            float *glinha = gW2 + k * IMAG_OCULTO2;
            const float *linha = W2 + k * IMAG_OCULTO2;
            for (j = 0; j < IMAG_OCULTO2; j++) {
                glinha[j] += a * dh2[j];
                s += dh2[j] * linha[j];
            }
            dh1[k] = s * (1.0f - h1_lote[i][k] * h1_lote[i][k]);
            gb1[k] += dh1[k];
        }
        {
            int nc = ds->n_cond[cena];
            float escala = (float)(1.0 / sqrt((double)nc));
            int base = IMAG_CONCEITOS_N + 2 * IMAG_GRADE;
            int linhas[6];
            linhas[0] = IMAG_CONCEITOS_N + x;
            linhas[1] = IMAG_CONCEITOS_N + IMAG_GRADE + y;
            for (k = 0; k < 4; k++)
                linhas[2 + k] = base + k * (IMAG_PALETA_N + 1) + prev[k];
            for (k = 0; k < 6; k++) {
                float *glinha = gW1 + linhas[k] * IMAG_OCULTO;
                for (j = 0; j < IMAG_OCULTO; j++)
                    glinha[j] += dh1[j];
            }
            for (k = 0; k < nc; k++) {
                float *glinha =
                    gW1 + ds->cond[cena * 4 + k] * IMAG_OCULTO;
                for (j = 0; j < IMAG_OCULTO; j++)
                    glinha[j] += escala * dh1[j];
            }
        }
    }
}

static int avaliar(ModeloImaginacao *m, const Dataset *ds,
                   double *perda, double *acerto)
{
    int total = ds->n_cenas * IMAG_CELULAS;
    int *amostras = (int *)malloc(sizeof(int) * LOTE);
    double soma_perda = 0.0;
    long acertos = 0;
    int ini, i;
    if (!amostras)
        return -1;
    for (ini = 0; ini < total; ini += LOTE) {
        int b = total - ini < LOTE ? total - ini : LOTE;
        for (i = 0; i < b; i++)
            amostras[i] = ini + i;
        forward_lote(m, ds, amostras, b, &soma_perda, &acertos);
    }
    free(amostras);
    *perda = soma_perda / total;
    *acerto = (double)acertos / total;
    return 0;
}

int main(int argc, char **argv)
{
    Dataset treino, teste;
    ModeloImaginacao m;
    int epocas = 18, ep, i;
    uint64_t seed = 20261216ULL;
    int total, *ordem;
    float *grads, *adam_m, *adam_v;
    long passo = 0;
    double perda_teste, acerto_teste;
    clock_t t0 = clock();
    if (argc < 4) {
        fprintf(stderr,
                "uso: %s treino.bin teste.bin imaginacao.bin "
                "[epocas] [seed]\n",
                argv[0]);
        return 2;
    }
    if (argc > 4)
        epocas = atoi(argv[4]);
    if (argc > 5)
        seed = strtoull(argv[5], NULL, 10);
    if (epocas < 1)
        epocas = 1;
    if (ler_dataset(argv[1], &treino) != 0 ||
        ler_dataset(argv[2], &teste) != 0) {
        fprintf(stderr, "erro: dataset invalido\n");
        return 1;
    }
    rng_estado = seed ? seed : 1;
    if (imaginacao_init_aleatorio(&m, seed + 1) != 0)
        return 1;
    if (avaliar(&m, &teste, &perda_teste, &acerto_teste) == 0)
        printf("antes do treino (teste): perda %.4f "
               "acerto-celula %.1f%%\n",
               perda_teste, acerto_teste * 100.0);
    {
        long contagem[IMAG_PALETA_N] = {0};
        long tot = (long)treino.n_cenas * IMAG_CELULAS;
        int c;
        for (i = 0; i < tot; i++)
            contagem[treino.grades[i]]++;
        for (c = 0; c < IMAG_PALETA_N; c++) {
            double w = contagem[c]
                           ? sqrt((double)tot /
                                  (IMAG_PALETA_N * (double)contagem[c]))
                           : 1.0;
            if (w < 0.5) w = 0.5;
            if (w > 4.0) w = 4.0;
            peso_classe[c] = (float)w;
        }
        printf("pesos por classe (cor rara pesa mais):");
        for (c = 0; c < IMAG_PALETA_N; c++)
            printf(" %s=%.2f", imag_paleta_nomes[c], peso_classe[c]);
        printf("\n");
    }
    total = treino.n_cenas * IMAG_CELULAS;
    ordem = (int *)malloc(sizeof(int) * (size_t)total);
    grads = (float *)calloc(IMAG_N_PESOS, sizeof(float));
    adam_m = (float *)calloc(IMAG_N_PESOS, sizeof(float));
    adam_v = (float *)calloc(IMAG_N_PESOS, sizeof(float));
    if (!ordem || !grads || !adam_m || !adam_v)
        return 1;
    for (i = 0; i < total; i++)
        ordem[i] = i;
    treinar_com_dropout = 1;
    for (ep = 0; ep < epocas; ep++) {
        double soma_perda = 0.0;
        long acertos = 0;
        int ini;
        double lr = 0.003 * pow(0.30, epocas > 1
                                          ? (double)ep / (epocas - 1)
                                          : 0.0);
        for (i = total - 1; i > 0; i--) {
            int t = (int)(rng_next() % (uint64_t)(i + 1));
            int tmp = ordem[i];
            ordem[i] = ordem[t];
            ordem[t] = tmp;
        }
        for (ini = 0; ini < total; ini += LOTE) {
            int b = total - ini < LOTE ? total - ini : LOTE;
            size_t p;
            memset(grads, 0, IMAG_N_PESOS * sizeof(float));
            forward_lote(&m, &treino, ordem + ini, b, &soma_perda,
                         &acertos);
            backward_lote(&m, &treino, b, grads);
            passo++;
            {
                double corr_m = 1.0 - pow(0.9, (double)passo);
                double corr_v = 1.0 - pow(0.999, (double)passo);
                for (p = 0; p < IMAG_N_PESOS; p++) {
                    double g = grads[p];
                    double mh, vh;
                    adam_m[p] = (float)(0.9 * adam_m[p] + 0.1 * g);
                    adam_v[p] =
                        (float)(0.999 * adam_v[p] + 0.001 * g * g);
                    mh = adam_m[p] / corr_m;
                    vh = adam_v[p] / corr_v;
                    m.pesos[p] -=
                        (float)(lr * mh / (sqrt(vh) + 1e-8));
                }
            }
        }
        printf("epoca %2d/%d perda %.4f acerto-celula %.1f%% "
               "lr %.5f (%.0fs)\n",
               ep + 1, epocas, soma_perda / total,
               100.0 * (double)acertos / total, lr,
               (double)(clock() - t0) / CLOCKS_PER_SEC);
        fflush(stdout);
    }
    treinar_com_dropout = 0;
    if (avaliar(&m, &teste, &perda_teste, &acerto_teste) != 0)
        return 1;
    printf("depois do treino (teste, cenas nunca vistas): "
           "perda %.4f acerto-celula %.1f%%\n",
           perda_teste, acerto_teste * 100.0);
    m.cenas_treino = (uint32_t)treino.n_cenas;
    m.perda_teste = (float)perda_teste;
    m.acerto_teste = (float)acerto_teste;
    if (imaginacao_salvar(&m, argv[3]) != 0) {
        fprintf(stderr, "erro: nao salvou %s\n", argv[3]);
        return 1;
    }
    printf("checkpoint %s: %d pesos, %d cenas de treino, %.0fs\n",
           argv[3], IMAG_N_PESOS, treino.n_cenas,
           (double)(clock() - t0) / CLOCKS_PER_SEC);
    free(ordem);
    free(grads);
    free(adam_m);
    free(adam_v);
    liberar_dataset(&treino);
    liberar_dataset(&teste);
    imaginacao_liberar(&m);
    return 0;
}

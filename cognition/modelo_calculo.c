/* ABR — Artificial Brain Runtime
 * cognition/modelo_calculo.c — Modelo de cálculo (fase 1 dos
 * quatro modelos pequenos). Ver modelo_calculo.h pro desenho.
 *
 * Rede: MLP pequena própria (entrada esparsa one-hot de
 * operação/dígito x/dígito y/vai-um -> camada oculta leaky-ReLU
 * -> duas cabeças softmax: dígito do resultado e vai-um que
 * sai). Treino por backprop + Adam em mini-lotes sobre passos
 * de dígito sintéticos gerados aqui mesmo. O cálculo de uma
 * expressão compõe os passos da unidade pra cima, com o vai-um
 * explícito entre dígitos — é o procedimento que a rede aprende,
 * e ele generaliza pra comprimentos nunca vistos como expressão.
 *
 * Conferente exato, extração de conta em texto livre e veredito
 * pro gate ficam neste mesmo arquivo: a peça é uma só.
 */
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "modelo_calculo.h"

/* ---------------- dimensões da rede ----------------
 * Entrada one-hot esparsa (4 índices ativos por passo):
 *   [0..3]    operação (+, -, × dígito, ÷ longa)
 *   [4..93]   x: dígito 0..9 (+,-,×) ou valor 0..89 (÷ longa:
 *             resto anterior ×10 + dígito que desce)
 *   [94..103] y: dígito 0..9 (+,-,×) ou divisor 1..9 (÷)
 *   [104..112] vai-um que entra: 0..1 (+,-), 0..8 (×), 0 (÷)
 * Saída: [0..9] dígito do resultado, [10..18] vai-um/resto
 * que sai (0..1 em +/-, 0..8 em × e no resto da ÷). */
#define MC_IN   113
#define MC_H    160
#define MC_OUT  19
#define MC_IDX_X 4
#define MC_IDX_Y 94
#define MC_IDX_C 104

#define MC_OFF_W1 0
#define MC_OFF_B1 (MC_IN * MC_H)
#define MC_OFF_W2 (MC_OFF_B1 + MC_H)
#define MC_OFF_B2 (MC_OFF_W2 + MC_H * MC_OUT)
#define MC_NPARAM (MC_OFF_B2 + MC_OUT)

#define MC_EPOCAS_PADRAO 600
#define MC_LOTE 64

struct ModeloCalculo {
    float *w;        /* todos os parâmetros, layout acima      */
    float *adam_m;   /* estado do Adam (só durante o treino)   */
    float *adam_v;
    long   adam_t;
    int    epocas_treinadas;
    long   exemplos_treinados;
};

/* ---------------- utilidades ---------------- */

static uint32_t mc_rng(uint32_t *estado)
{
    uint32_t x = *estado;
    if (x == 0) x = 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *estado = x;
    return x;
}

static double mc_randf(uint32_t *estado) /* [0,1) */
{
    return (double)(mc_rng(estado) >> 8) / 16777216.0;
}

static uint32_t mc_crc32(const unsigned char *dados, size_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int k;
    for (i = 0; i < n; i++) {
        crc ^= dados[i];
        for (k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return crc ^ 0xFFFFFFFFu;
}

static void mc_anexa(char *buf, size_t tam, const char *trecho)
{
    size_t usado = strlen(buf), livre;
    if (usado + 1 >= tam) return;
    livre = tam - usado - 1;
    strncat(buf, trecho, livre);
}

static void mc_anexa_fmt(char *buf, size_t tam, const char *fmt,
                         long long v1, long long v2, long long v3)
{
    char tmp[160];
    snprintf(tmp, sizeof tmp, fmt, v1, v2, v3);
    mc_anexa(buf, tam, tmp);
}

long mc_parametros(const ModeloCalculo *mc)
{
    return mc ? (long)MC_NPARAM : 0;
}

/* ---------------- criação ---------------- */

ModeloCalculo *mc_criar(unsigned semente)
{
    ModeloCalculo *mc = (ModeloCalculo *)calloc(1, sizeof *mc);
    uint32_t rng = (uint32_t)semente * 2654435761u + 12345u;
    int i;
    double esc1, esc2;
    if (!mc) return NULL;
    mc->w = (float *)calloc((size_t)MC_NPARAM, sizeof(float));
    if (!mc->w) { free(mc); return NULL; }
    /* He: entrada tem 4 ativos; oculta tem MC_H entradas. */
    esc1 = sqrt(2.0 / 4.0);
    esc2 = sqrt(2.0 / (double)MC_H);
    for (i = 0; i < MC_IN * MC_H; i++)
        mc->w[MC_OFF_W1 + i] = (float)((mc_randf(&rng) * 2.0 - 1.0) * esc1);
    for (i = 0; i < MC_H * MC_OUT; i++)
        mc->w[MC_OFF_W2 + i] = (float)((mc_randf(&rng) * 2.0 - 1.0) * esc2);
    return mc;
}

void mc_liberar(ModeloCalculo *mc)
{
    if (!mc) return;
    free(mc->w);
    free(mc->adam_m);
    free(mc->adam_v);
    free(mc);
}

/* ---------------- passo de dígito: a rede ---------------- */

typedef struct {
    int op, x, y, carry_in;
    int digito, carry_out; /* gabarito (treino) */
} McPasso;

/* Gera TODOS os passos locais possíveis. O conjunto é finito e
 * pequeno (1750): treinar nele inteiro é treinar o procedimento
 * completo; expressão nova é composição nova de passos. */
static int mc_gerar_passos(McPasso *passos, int maximo)
{
    int n = 0, a, b, c, dv, rem, d;
    for (a = 0; a < 10; a++) for (b = 0; b < 10; b++) for (c = 0; c < 2; c++) {
        int s = a + b + c;
        if (n < maximo) passos[n] = (McPasso){ MC_OP_SOMA, a, b, c, s % 10, s / 10 };
        n++;
        d = a - b - c;
        if (n < maximo)
            passos[n] = (McPasso){ MC_OP_SUB, a, b, c,
                                   ((d % 10) + 10) % 10, d < 0 ? 1 : 0 };
        n++;
    }
    for (a = 0; a < 10; a++) for (b = 0; b < 10; b++) for (c = 0; c < 9; c++) {
        int s = a * b + c;
        if (n < maximo) passos[n] = (McPasso){ MC_OP_MUL, a, b, c, s % 10, s / 10 };
        n++;
    }
    for (dv = 1; dv < 10; dv++) for (rem = 0; rem < dv; rem++)
        for (d = 0; d < 10; d++) {
            int v = rem * 10 + d;
            if (n < maximo)
                passos[n] = (McPasso){ MC_OP_DIV, v, dv, 0, v / dv, v % dv };
            n++;
        }
    return n;
}

/* Forward de um passo. h/z/logits são buffers do chamador. */
static void mc_forward(const ModeloCalculo *mc, int op, int x, int y,
                       int carry_in, float *z, float *h, float *logits)
{
    const float *w1 = mc->w + MC_OFF_W1;
    const float *b1 = mc->w + MC_OFF_B1;
    const float *w2 = mc->w + MC_OFF_W2;
    const float *b2 = mc->w + MC_OFF_B2;
    int idx[4];
    int j, k, o;
    idx[0] = op;
    idx[1] = MC_IDX_X + x;
    idx[2] = MC_IDX_Y + y;
    idx[3] = MC_IDX_C + carry_in;
    for (j = 0; j < MC_H; j++) {
        float soma = b1[j];
        for (k = 0; k < 4; k++)
            soma += w1[idx[k] * MC_H + j];
        z[j] = soma;
        h[j] = soma > 0.0f ? soma : 0.01f * soma;
    }
    for (o = 0; o < MC_OUT; o++) {
        float soma = b2[o];
        for (j = 0; j < MC_H; j++)
            soma += h[j] * w2[j * MC_OUT + o];
        logits[o] = soma;
    }
}

static int mc_argmax(const float *v, int n)
{
    int i, melhor = 0;
    for (i = 1; i < n; i++)
        if (v[i] > v[melhor]) melhor = i;
    return melhor;
}

/* Um passo calculado PELA REDE: devolve dígito e vai-um que sai. */
static void mc_passo_rede(const ModeloCalculo *mc, int op, int x, int y,
                          int carry_in, int *digito, int *carry_out)
{
    float z[MC_H], h[MC_H], logits[MC_OUT];
    mc_forward(mc, op, x, y, carry_in, z, h, logits);
    *digito = mc_argmax(logits, 10);
    *carry_out = mc_argmax(logits + 10, 9);
}

/* ---------------- treino ---------------- */

int mc_treinar(ModeloCalculo *mc, int epocas, double taxa,
               unsigned semente, McTreinoStats *stats)
{
    McPasso *passos;
    int *ordem;
    float *grad;
    uint32_t rng;
    int n, ep, i;
    double perda = 0.0;
    if (!mc) return 0;
    if (epocas <= 0) epocas = MC_EPOCAS_PADRAO;
    if (taxa <= 0.0) taxa = 0.01;
    passos = (McPasso *)malloc(sizeof(McPasso) * 4096);
    ordem = (int *)malloc(sizeof(int) * 4096);
    grad = (float *)calloc((size_t)MC_NPARAM, sizeof(float));
    if (!mc->adam_m)
        mc->adam_m = (float *)calloc((size_t)MC_NPARAM, sizeof(float));
    if (!mc->adam_v)
        mc->adam_v = (float *)calloc((size_t)MC_NPARAM, sizeof(float));
    if (!passos || !ordem || !grad || !mc->adam_m || !mc->adam_v) {
        free(passos); free(ordem); free(grad);
        return 0;
    }
    n = mc_gerar_passos(passos, 4096);
    for (i = 0; i < n; i++) ordem[i] = i;
    rng = (uint32_t)semente * 2246822519u + 3266489917u;

    for (ep = 0; ep < epocas; ep++) {
        int ini;
        /* embaralha (Fisher-Yates) */
        for (i = n - 1; i > 0; i--) {
            int j = (int)(mc_rng(&rng) % (uint32_t)(i + 1));
            int tmp = ordem[i]; ordem[i] = ordem[j]; ordem[j] = tmp;
        }
        perda = 0.0;
        for (ini = 0; ini < n; ini += MC_LOTE) {
            int fim = ini + MC_LOTE < n ? ini + MC_LOTE : n;
            int lote = fim - ini, s, p;
            double b1c, b2c;
            memset(grad, 0, sizeof(float) * (size_t)MC_NPARAM);
            for (s = ini; s < fim; s++) {
                const McPasso *ps = &passos[ordem[s]];
                float z[MC_H], h[MC_H], logits[MC_OUT];
                float glog[MC_OUT], gh[MC_H];
                int idx[4], j, k, o;
                idx[0] = ps->op;
                idx[1] = MC_IDX_X + ps->x;
                idx[2] = MC_IDX_Y + ps->y;
                idx[3] = MC_IDX_C + ps->carry_in;
                mc_forward(mc, ps->op, ps->x, ps->y, ps->carry_in,
                           z, h, logits);
                /* softmax + entropia cruzada nas duas cabeças */
                for (o = 0; o < MC_OUT; o++) glog[o] = 0.0f;
                {
                    int cab;
                    for (cab = 0; cab < 2; cab++) {
                        int base = cab == 0 ? 0 : 10;
                        int tam = cab == 0 ? 10 : 9;
                        int alvo = cab == 0 ? ps->digito : ps->carry_out;
                        float maior = logits[base], soma = 0.0f;
                        for (o = 1; o < tam; o++)
                            if (logits[base + o] > maior) maior = logits[base + o];
                        for (o = 0; o < tam; o++) {
                            glog[base + o] = expf(logits[base + o] - maior);
                            soma += glog[base + o];
                        }
                        perda += -log((double)(glog[base + alvo] / soma) + 1e-12);
                        for (o = 0; o < tam; o++)
                            glog[base + o] /= soma * (float)lote;
                        glog[base + alvo] -= 1.0f / (float)lote;
                    }
                }
                /* backprop: W2, b2, oculta, W1 (linhas ativas), b1 */
                for (j = 0; j < MC_H; j++) gh[j] = 0.0f;
                for (j = 0; j < MC_H; j++) {
                    float *gw2 = grad + MC_OFF_W2 + j * MC_OUT;
                    const float *w2 = mc->w + MC_OFF_W2 + j * MC_OUT;
                    for (o = 0; o < MC_OUT; o++) {
                        gw2[o] += h[j] * glog[o];
                        gh[j] += w2[o] * glog[o];
                    }
                }
                for (o = 0; o < MC_OUT; o++)
                    grad[MC_OFF_B2 + o] += glog[o];
                for (j = 0; j < MC_H; j++) {
                    float gz = gh[j] * (z[j] > 0.0f ? 1.0f : 0.01f);
                    grad[MC_OFF_B1 + j] += gz;
                    for (k = 0; k < 4; k++)
                        grad[MC_OFF_W1 + idx[k] * MC_H + j] += gz;
                }
            }
            /* passo Adam sobre todos os parâmetros */
            mc->adam_t++;
            b1c = 1.0 - pow(0.9, (double)mc->adam_t);
            b2c = 1.0 - pow(0.999, (double)mc->adam_t);
            for (p = 0; p < MC_NPARAM; p++) {
                double g = grad[p];
                double m = 0.9 * mc->adam_m[p] + 0.1 * g;
                double v = 0.999 * mc->adam_v[p] + 0.001 * g * g;
                mc->adam_m[p] = (float)m;
                mc->adam_v[p] = (float)v;
                mc->w[p] -= (float)(taxa * (m / b1c) /
                                    (sqrt(v / b2c) + 1e-8));
            }
        }
        mc->epocas_treinadas++;
        mc->exemplos_treinados += n;
    }

    if (stats) {
        int certos = 0;
        stats->epocas = epocas;
        stats->exemplos = (long)epocas * n;
        stats->perda_final = perda / (2.0 * n);
        for (i = 0; i < n; i++) {
            int dig, car;
            mc_passo_rede(mc, passos[i].op, passos[i].x, passos[i].y,
                          passos[i].carry_in, &dig, &car);
            if (dig == passos[i].digito && car == passos[i].carry_out)
                certos++;
        }
        stats->acuracia_passo = (double)certos / (double)n;
    }
    free(passos);
    free(ordem);
    free(grad);
    return 1;
}

/* ---------------- checkpoint ----------------
 * Formato (little-endian da máquina, como os outros .bin do
 * projeto): magic "ABRCALC1" | versão u32 | MC_IN u32 | MC_H
 * u32 | MC_OUT u32 | nparam u32 | épocas u32 | exemplos u64 |
 * crc32 u32 (do payload de pesos) | pesos float[nparam]. */
#define MC_MAGIC "ABRCALC1"
#define MC_VERSAO 1u

int mc_salvar(const ModeloCalculo *mc, const char *caminho)
{
    FILE *f;
    uint32_t cab[6];
    uint64_t exemplos;
    uint32_t crc;
    if (!mc || !caminho) return 0;
    f = fopen(caminho, "wb");
    if (!f) return 0;
    cab[0] = MC_VERSAO;
    cab[1] = MC_IN;
    cab[2] = MC_H;
    cab[3] = MC_OUT;
    cab[4] = MC_NPARAM;
    cab[5] = (uint32_t)mc->epocas_treinadas;
    exemplos = (uint64_t)mc->exemplos_treinados;
    crc = mc_crc32((const unsigned char *)mc->w,
                   sizeof(float) * (size_t)MC_NPARAM);
    if (fwrite(MC_MAGIC, 1, 8, f) != 8 ||
        fwrite(cab, sizeof(uint32_t), 6, f) != 6 ||
        fwrite(&exemplos, sizeof exemplos, 1, f) != 1 ||
        fwrite(&crc, sizeof crc, 1, f) != 1 ||
        fwrite(mc->w, sizeof(float), (size_t)MC_NPARAM, f) !=
            (size_t)MC_NPARAM) {
        fclose(f);
        return 0;
    }
    return fclose(f) == 0;
}

ModeloCalculo *mc_carregar(const char *caminho, McErro *erro)
{
    FILE *f;
    char magic[8];
    uint32_t cab[6], crc_lido, crc_real;
    uint64_t exemplos;
    ModeloCalculo *mc;
    long tamanho_esperado;
    if (erro) *erro = MC_ERRO_NENHUM;
    if (!caminho) { if (erro) *erro = MC_ERRO_AUSENTE; return NULL; }
    f = fopen(caminho, "rb");
    if (!f) { if (erro) *erro = MC_ERRO_AUSENTE; return NULL; }
    tamanho_esperado = 8 + 24 + 8 + 4 +
                       (long)sizeof(float) * MC_NPARAM;
    fseek(f, 0, SEEK_END);
    if (ftell(f) != tamanho_esperado) {
        fclose(f);
        if (erro) *erro = MC_ERRO_CORROMPIDO;
        return NULL;
    }
    fseek(f, 0, SEEK_SET);
    if (fread(magic, 1, 8, f) != 8 ||
        memcmp(magic, MC_MAGIC, 8) != 0 ||
        fread(cab, sizeof(uint32_t), 6, f) != 6 ||
        cab[0] != MC_VERSAO || cab[1] != MC_IN || cab[2] != MC_H ||
        cab[3] != MC_OUT || cab[4] != MC_NPARAM ||
        fread(&exemplos, sizeof exemplos, 1, f) != 1 ||
        fread(&crc_lido, sizeof crc_lido, 1, f) != 1) {
        fclose(f);
        if (erro) *erro = MC_ERRO_CORROMPIDO;
        return NULL;
    }
    mc = mc_criar(1);
    if (!mc) {
        fclose(f);
        if (erro) *erro = MC_ERRO_MEMORIA;
        return NULL;
    }
    if (fread(mc->w, sizeof(float), (size_t)MC_NPARAM, f) !=
        (size_t)MC_NPARAM) {
        fclose(f);
        mc_liberar(mc);
        if (erro) *erro = MC_ERRO_CORROMPIDO;
        return NULL;
    }
    fclose(f);
    crc_real = mc_crc32((const unsigned char *)mc->w,
                        sizeof(float) * (size_t)MC_NPARAM);
    if (crc_real != crc_lido) {
        mc_liberar(mc);
        if (erro) *erro = MC_ERRO_CORROMPIDO;
        return NULL;
    }
    mc->epocas_treinadas = (int)cab[5];
    mc->exemplos_treinados = (long)exemplos;
    return mc;
}

/* ---------------- conferente exato ---------------- */

int mc_conferir_exato(long long a, McOperacao op, long long b,
                      long long *resultado, long long *resto)
{
    long long r = 0, resto_v = 0;
    switch (op) {
    case MC_OP_SOMA:
        if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
            return 0;
        r = a + b;
        break;
    case MC_OP_SUB:
        if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b))
            return 0;
        r = a - b;
        break;
    case MC_OP_MUL:
        if (a == INT64_MIN || b == INT64_MIN) {
            if (!((a == INT64_MIN && (b == 0 || b == 1)) ||
                  (b == INT64_MIN && (a == 0 || a == 1))))
                return 0;
        } else if (a != 0) {
            long long aa = a > 0 ? a : -a;
            if (b > INT64_MAX / aa || b < INT64_MIN / aa)
                return 0;
        }
        r = a * b;
        break;
    case MC_OP_DIV:
        if (b == 0) return 0;
        if (a == INT64_MIN && b == -1) return 0;
        r = a / b;
        resto_v = a % b;
        break;
    default:
        return 0;
    }
    if (resultado) *resultado = r;
    if (resto) *resto = resto_v;
    return 1;
}

/* ---------------- cálculo pela rede, dígito a dígito ---------------- */

static int mc_digitos_de(long long v, int *digitos) /* unidade primeiro */
{
    int n = 0;
    unsigned long long u = v < 0 ? (unsigned long long)(-(v + 1)) + 1u
                                 : (unsigned long long)v;
    if (u == 0) { digitos[0] = 0; return 1; }
    while (u > 0) { digitos[n++] = (int)(u % 10u); u /= 10u; }
    return n;
}

static long long mc_valor_dos_digitos(const int *digitos, int n, int neg)
{
    long long v = 0;
    int i;
    /* Rede sem treino/corrompida pode gerar dígitos demais: o
     * valor satura em vez de transbordar (o conferente exato
     * diverge e corrige; nunca é UB nem crash no host). */
    for (i = n - 1; i >= 0; i--) {
        if (v > (INT64_MAX - 9) / 10)
            v = INT64_MAX;
        else
            v = v * 10 + digitos[i];
    }
    return neg ? -v : v;
}

/* Soma de dois vetores de dígitos pela rede (vai-um explícito).
 * Devolve nº de dígitos do resultado. */
static int mc_soma_digitos(const ModeloCalculo *mc, const int *da, int na,
                           const int *db, int nb, int *out,
                           char *passo, size_t passo_tam, int narrar)
{
    int n = na > nb ? na : nb, i, carry = 0;
    /* Teto de dígitos: rede sem treino pode nunca zerar o
     * vai-um — sem teto, o loop estoura o buffer do chamador. */
    for (i = 0; (i < n || carry) && i < 23; i++) {
        int x = i < na ? da[i] : 0;
        int y = i < nb ? db[i] : 0;
        int dig, sai;
        mc_passo_rede(mc, MC_OP_SOMA, x, y, carry, &dig, &sai);
        if (narrar && passo) {
            if (i > 0) mc_anexa(passo, passo_tam, "; ");
            mc_anexa_fmt(passo, passo_tam, "%lld+%lld", x, y, 0);
            if (carry) mc_anexa_fmt(passo, passo_tam, "+%lld", carry, 0, 0);
            mc_anexa_fmt(passo, passo_tam, " escreve %lld", dig, 0, 0);
            if (sai) mc_anexa_fmt(passo, passo_tam, " vai %lld", sai, 0, 0);
        }
        out[i] = dig;
        carry = sai > 0 ? 1 : 0; /* soma: vai-um é 0 ou 1 */
    }
    return i;
}

int mc_calcular_op(const ModeloCalculo *mc, long long a, McOperacao op,
                   long long b, McResultado *resultado)
{
    int da[20], db[20], out[24];
    int na, nb, nout = 0, neg = 0, i;
    if (!resultado) return 0;
    memset(resultado, 0, sizeof *resultado);
    if (!mc) {
        snprintf(resultado->passo_a_passo, sizeof resultado->passo_a_passo,
                 "modelo de cálculo desligado (sem calculo.bin)");
        return 0;
    }
    na = mc_digitos_de(a, da);
    nb = mc_digitos_de(b, db);

    if (op == MC_OP_SOMA || op == MC_OP_SUB) {
        /* Sinais: reduz a soma/subtração de magnitudes. */
        int mesmo_sinal = (a < 0) == (b < 0);
        int somar = (op == MC_OP_SOMA) == mesmo_sinal;
        if (na > 9 || nb > 9) goto fora;
        if (somar) {
            neg = (a < 0);
            {
                char cab[64];
                snprintf(cab, sizeof cab, "%lld %s %lld: ", a,
                         op == MC_OP_SOMA ? "+" : "-", b);
                mc_anexa(resultado->passo_a_passo,
                         sizeof resultado->passo_a_passo, cab);
            }
            nout = mc_soma_digitos(mc, da, na, db, nb, out,
                                   resultado->passo_a_passo,
                                   sizeof resultado->passo_a_passo, 1);
        } else {
            /* subtração de magnitudes: maior menos menor, com
               empréstimo (borrow) explícito passo a passo */
            const int *maior = da, *menor = db;
            int nmaior = na, nmenor = nb, borrow = 0;
            long long ma = a < 0 ? -a : a, mb = b < 0 ? -b : b;
            if (ma < mb) {
                maior = db; menor = da; nmaior = nb; nmenor = na;
            }
            neg = (op == MC_OP_SOMA) ? (ma < mb ? (b < 0) : (a < 0))
                                     : (ma < mb ? !(a < 0) : (a < 0));
            if (ma == mb) neg = 0;
            {
                char cab[64];
                snprintf(cab, sizeof cab, "%lld %s %lld: ", a,
                         op == MC_OP_SOMA ? "+" : "-", b);
                mc_anexa(resultado->passo_a_passo,
                         sizeof resultado->passo_a_passo, cab);
            }
            for (i = 0; i < nmaior; i++) {
                int x = maior[i];
                int y = i < nmenor ? menor[i] : 0;
                int dig, sai;
                mc_passo_rede(mc, MC_OP_SUB, x, y, borrow, &dig, &sai);
                if (i > 0)
                    mc_anexa(resultado->passo_a_passo,
                             sizeof resultado->passo_a_passo, "; ");
                mc_anexa_fmt(resultado->passo_a_passo,
                             sizeof resultado->passo_a_passo,
                             "%lld-%lld", x, y, 0);
                if (borrow)
                    mc_anexa_fmt(resultado->passo_a_passo,
                                 sizeof resultado->passo_a_passo,
                                 "-%lld", borrow, 0, 0);
                mc_anexa_fmt(resultado->passo_a_passo,
                             sizeof resultado->passo_a_passo,
                             " escreve %lld", dig, 0, 0);
                if (sai)
                    mc_anexa(resultado->passo_a_passo,
                             sizeof resultado->passo_a_passo, " empresta 1");
                out[i] = dig;
                borrow = sai > 0 ? 1 : 0; /* empréstimo é 0 ou 1 */
            }
            nout = nmaior;
        }
        while (nout > 1 && out[nout - 1] == 0) nout--;
        resultado->resultado = mc_valor_dos_digitos(out, nout, neg);
        resultado->dentro_do_alcance = 1;
        mc_anexa_fmt(resultado->passo_a_passo,
                     sizeof resultado->passo_a_passo,
                     "; resultado %lld", resultado->resultado, 0, 0);
        return 1;
    }

    if (op == MC_OP_MUL) {
        int acc[24], nacc = 1, j;
        if (na > 6 || nb > 6) goto fora;
        neg = (a < 0) != (b < 0);
        acc[0] = 0;
        mc_anexa_fmt(resultado->passo_a_passo,
                     sizeof resultado->passo_a_passo,
                     "%lldx%lld: ", a, b, 0);
        for (j = 0; j < nb; j++) {
            /* parcial: a × dígito de b, vai-um explícito */
            int parcial[24], np = 0, carry = 0;
            int soma_out[24];
            if (db[j] == 0) continue;
            for (i = 0; i < j; i++) parcial[np++] = 0;
            for (i = 0; (i < na || carry) && np < 23; i++) {
                int x = i < na ? da[i] : 0;
                int dig, sai;
                mc_passo_rede(mc, MC_OP_MUL, x, db[j], carry, &dig, &sai);
                if (j == 0 && i < na) {
                    if (i > 0)
                        mc_anexa(resultado->passo_a_passo,
                                 sizeof resultado->passo_a_passo, "; ");
                    mc_anexa_fmt(resultado->passo_a_passo,
                                 sizeof resultado->passo_a_passo,
                                 "%lldx%lld", x, db[j], 0);
                    if (carry)
                        mc_anexa_fmt(resultado->passo_a_passo,
                                     sizeof resultado->passo_a_passo,
                                     "+%lld", carry, 0, 0);
                    mc_anexa_fmt(resultado->passo_a_passo,
                                 sizeof resultado->passo_a_passo,
                                 " escreve %lld", dig, 0, 0);
                    if (sai)
                        mc_anexa_fmt(resultado->passo_a_passo,
                                     sizeof resultado->passo_a_passo,
                                     " vai %lld", sai, 0, 0);
                }
                parcial[np++] = dig;
                carry = sai;
            }
            nacc = mc_soma_digitos(mc, acc, nacc, parcial, np,
                                   soma_out, NULL, 0, 0);
            memcpy(acc, soma_out, sizeof(int) * (size_t)nacc);
        }
        while (nacc > 1 && acc[nacc - 1] == 0) nacc--;
        resultado->resultado = mc_valor_dos_digitos(acc, nacc, neg);
        resultado->dentro_do_alcance = 1;
        mc_anexa_fmt(resultado->passo_a_passo,
                     sizeof resultado->passo_a_passo,
                     "; resultado %lld", resultado->resultado, 0, 0);
        return 1;
    }

    if (op == MC_OP_DIV) {
        int q[20], nq = 0, resto = 0;
        long long divisor = b < 0 ? -b : b;
        if (b == 0) {
            snprintf(resultado->passo_a_passo,
                     sizeof resultado->passo_a_passo,
                     "não dá para dividir por zero");
            return 0;
        }
        if (divisor > 9 || na > 9) goto fora;
        neg = (a < 0) != (b < 0);
        mc_anexa_fmt(resultado->passo_a_passo,
                     sizeof resultado->passo_a_passo,
                     "%lld/%lld: ", a, b, 0);
        /* divisão longa: do dígito mais alto pra baixo */
        for (i = na - 1; i >= 0; i--) {
            int v = resto * 10 + da[i];
            int dig, sai;
            mc_passo_rede(mc, MC_OP_DIV, v, (int)divisor, 0, &dig, &sai);
            if (nq > 0 || dig > 0 || i == 0) {
                if (nq > 0)
                    mc_anexa(resultado->passo_a_passo,
                             sizeof resultado->passo_a_passo, "; ");
                mc_anexa_fmt(resultado->passo_a_passo,
                             sizeof resultado->passo_a_passo,
                             "%lld/%lld escreve %lld", v, divisor, dig);
                mc_anexa_fmt(resultado->passo_a_passo,
                             sizeof resultado->passo_a_passo,
                             " resto %lld", sai, 0, 0);
                q[nq++] = dig; /* mais alto primeiro */
            }
            resto = sai;
        }
        {
            long long valor = 0;
            for (i = 0; i < nq; i++) valor = valor * 10 + q[i];
            resultado->resultado = neg ? -valor : valor;
            resultado->resto = (a < 0) ? -resto : resto;
        }
        resultado->dentro_do_alcance = 1;
        mc_anexa_fmt(resultado->passo_a_passo,
                     sizeof resultado->passo_a_passo,
                     "; resultado %lld", resultado->resultado, 0, 0);
        if (resultado->resto != 0)
            mc_anexa_fmt(resultado->passo_a_passo,
                         sizeof resultado->passo_a_passo,
                         " resto %lld", resultado->resto, 0, 0);
        return 1;
    }

fora:
    snprintf(resultado->passo_a_passo, sizeof resultado->passo_a_passo,
             "fora do alcance da rede de cálculo (admito, não invento)");
    return 0;
}

int mc_calcular(const ModeloCalculo *mc, long long a, char op,
                long long b, McResultado *resultado)
{
    McOperacao mop;
    switch (op) {
    case '+': mop = MC_OP_SOMA; break;
    case '-': mop = MC_OP_SUB; break;
    case '*': case 'x': case 'X': mop = MC_OP_MUL; break;
    case '/': mop = MC_OP_DIV; break;
    default:
        if (resultado) {
            memset(resultado, 0, sizeof *resultado);
            snprintf(resultado->passo_a_passo,
                     sizeof resultado->passo_a_passo,
                     "operador desconhecido");
        }
        return 0;
    }
    return mc_calcular_op(mc, a, mop, b, resultado);
}

/* ---------------- extração de conta em texto livre ---------------- */

/* Lê um inteiro (com sinal opcional) em s[*pos]. Devolve 1 se leu. */
static int mc_le_numero(const char *s, size_t *pos, long long *valor,
                        int *decimal, double *valor_decimal, int *casas)
{
    size_t i = *pos;
    int neg = 0, digitos = 0;
    long long v = 0;
    double frac = 0.0, escala = 0.1;
    if (decimal) *decimal = 0;
    if (casas) *casas = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (s[i] == '-' && isdigit((unsigned char)s[i + 1])) { neg = 1; i++; }
    else if (s[i] == '+') i++;
    while (isdigit((unsigned char)s[i])) {
        if (v > (INT64_MAX - 9) / 10) return 0; /* grande demais */
        v = v * 10 + (s[i] - '0');
        i++;
        digitos++;
    }
    if (digitos == 0) return 0;
    /* decimal com vírgula/ponto seguido de dígito: marca e pula */
    if ((s[i] == ',' || s[i] == '.') &&
        isdigit((unsigned char)s[i + 1])) {
        if (decimal) *decimal = 1;
        i++;
        while (isdigit((unsigned char)s[i])) {
            frac += (s[i] - '0') * escala;
            escala *= 0.1;
            if (casas) (*casas)++;
            i++;
        }
    }
    *valor = neg ? -v : v;
    if (valor_decimal)
        *valor_decimal = neg ? -((double)v + frac) : (double)v + frac;
    *pos = i;
    return 1;
}

static int mc_comeca_com(const char *s, const char *prefixo)
{
    return strncmp(s, prefixo, strlen(prefixo)) == 0;
}

/* Operador em s[*pos]: símbolo ou palavra pt-BR. */
static int mc_le_operador(const char *s, size_t *pos, McOperacao *op)
{
    size_t i = *pos;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (s[i] == '+') { *op = MC_OP_SOMA; *pos = i + 1; return 1; }
    if (s[i] == '-' && (isdigit((unsigned char)s[i + 1]) ||
                        s[i + 1] == ' ')) {
        *op = MC_OP_SUB; *pos = i + 1; return 1;
    }
    if (s[i] == '*' || s[i] == 'x' || s[i] == 'X') {
        /* 'x' solto só vale entre números (já estamos entre eles) */
        *op = MC_OP_MUL; *pos = i + 1; return 1;
    }
    if (s[i] == '/') { *op = MC_OP_DIV; *pos = i + 1; return 1; }
    /* × e ÷ em UTF-8 */
    if ((unsigned char)s[i] == 0xC3 && (unsigned char)s[i + 1] == 0x97) {
        *op = MC_OP_MUL; *pos = i + 2; return 1;
    }
    if ((unsigned char)s[i] == 0xC3 && (unsigned char)s[i + 1] == 0xB7) {
        *op = MC_OP_DIV; *pos = i + 2; return 1;
    }
    if (mc_comeca_com(s + i, "vezes")) { *op = MC_OP_MUL; *pos = i + 5; return 1; }
    if (mc_comeca_com(s + i, "dividido por")) { *op = MC_OP_DIV; *pos = i + 12; return 1; }
    if (mc_comeca_com(s + i, "mais")) { *op = MC_OP_SOMA; *pos = i + 4; return 1; }
    if (mc_comeca_com(s + i, "menos")) { *op = MC_OP_SUB; *pos = i + 5; return 1; }
    return 0;
}

int mc_extrair_conta(const char *texto, McContaExtraida *conta)
{
    size_t i, len;
    if (!texto || !conta) return 0;
    memset(conta, 0, sizeof *conta);
    len = strlen(texto);
    for (i = 0; i < len; i++) {
        size_t pos = i, depois_op, depois_b;
        long long a, b;
        McOperacao op;
        /* começo de número: dígito não precedido de dígito/letra,
           ou '-' colado em dígito sem dígito antes */
        if (isdigit((unsigned char)texto[i])) {
            if (i > 0 && (isalnum((unsigned char)texto[i - 1]) ||
                          texto[i - 1] == ',' || texto[i - 1] == '.'))
                continue;
        } else if (texto[i] == '-' &&
                   isdigit((unsigned char)texto[i + 1]) &&
                   (i == 0 || texto[i - 1] == ' ' || texto[i - 1] == '(')) {
            /* ok, número negativo abrindo a conta */
        } else {
            continue;
        }
        {
            int dec_a = 0;
            if (!mc_le_numero(texto, &pos, &a, &dec_a, NULL, NULL) ||
                dec_a)
                continue; /* operando decimal: fora desta peça */
        }
        depois_op = pos;
        if (!mc_le_operador(texto, &depois_op, &op)) continue;
        depois_b = depois_op;
        {
            int dec_b = 0;
            if (!mc_le_numero(texto, &depois_b, &b, &dec_b, NULL, NULL) ||
                dec_b)
                continue;
        }
        /* achou operando operador operando */
        conta->achou = 1;
        conta->a = a;
        conta->b = b;
        conta->op = op;
        conta->inicio = i;
        conta->fim = depois_b;
        /* alegado opcional: '=' ou 'é' ou 'dá' + número */
        {
            size_t p = depois_b;
            while (texto[p] == ' ' || texto[p] == '\t') p++;
            if (texto[p] == '=' ||
                mc_comeca_com(texto + p, "é") ||
                mc_comeca_com(texto + p, "dá") ||
                mc_comeca_com(texto + p, "da ")) {
                size_t q = p + (texto[p] == '=' ? 1 :
                                mc_comeca_com(texto + p, "dá") ? 3 : 2);
                long long alegado;
                int decimal = 0, casas = 0;
                double valor_decimal = 0.0;
                size_t ini_num = q;
                while (texto[ini_num] == ' ' || texto[ini_num] == '\t')
                    ini_num++;
                if (mc_le_numero(texto, &q, &alegado, &decimal,
                                 &valor_decimal, &casas)) {
                    conta->tem_alegado = 1;
                    conta->alegado = alegado;
                    conta->alegado_decimal = decimal;
                    conta->alegado_valor = valor_decimal;
                    conta->alegado_casas = casas;
                    conta->inicio_alegado = ini_num;
                    conta->fim_alegado = q;
                    conta->fim = q;
                }
            }
        }
        return 1;
    }
    return 0;
}

/* ---------------- veredito pro gate ---------------- */

static const char *mc_simbolo(McOperacao op)
{
    switch (op) {
    case MC_OP_SOMA: return "+";
    case MC_OP_SUB: return "-";
    case MC_OP_MUL: return "x";
    case MC_OP_DIV: return "/";
    }
    return "?";
}

McVeredito mc_verificar_resposta(const ModeloCalculo *mc,
                                 const char *resposta,
                                 McVerificacao *verificacao)
{
    McResultado rede;
    if (!verificacao) return MC_VEREDITO_NAO_SEI;
    memset(verificacao, 0, sizeof *verificacao);
    verificacao->veredito = MC_VEREDITO_NAO_SEI;
    if (!resposta || !mc_extrair_conta(resposta, &verificacao->conta)) {
        verificacao->veredito = MC_VEREDITO_SEM_CONTA;
        snprintf(verificacao->explicacao, sizeof verificacao->explicacao,
                 "nenhuma conta na resposta; nada pra conferir");
        return verificacao->veredito;
    }
    {
        McContaExtraida *c = &verificacao->conta;
        verificacao->rede_calculou =
            mc_calcular_op(mc, c->a, c->op, c->b, &rede);
        if (verificacao->rede_calculou) {
            verificacao->resultado_rede = rede.resultado;
            verificacao->resto_rede = rede.resto;
        }
        verificacao->exato_calculou =
            mc_conferir_exato(c->a, c->op, c->b,
                              &verificacao->resultado_exato,
                              &verificacao->resto_exato);
        verificacao->rede_concordou =
            verificacao->rede_calculou && verificacao->exato_calculou &&
            verificacao->resultado_rede == verificacao->resultado_exato &&
            verificacao->resto_rede == verificacao->resto_exato;

        /* divisão por zero: admite, nunca um número */
        if (c->op == MC_OP_DIV && c->b == 0) {
            verificacao->veredito = MC_VEREDITO_CORRIGE;
            snprintf(verificacao->explicacao,
                     sizeof verificacao->explicacao,
                     "divisão por zero não existe; a resposta tem que "
                     "admitir isso em vez de afirmar um número");
            snprintf(verificacao->texto_corrigido,
                     sizeof verificacao->texto_corrigido,
                     "%lld / 0 não dá para calcular, Senhor: não se "
                     "divide por zero.", c->a);
            return verificacao->veredito;
        }
        if (!verificacao->exato_calculou) {
            verificacao->veredito = MC_VEREDITO_NAO_SEI;
            snprintf(verificacao->explicacao,
                     sizeof verificacao->explicacao,
                     "conta fora do que consigo conferir com segurança; "
                     "admito a incerteza em vez de inventar");
            return verificacao->veredito;
        }
        if (!c->tem_alegado) {
            /* nada foi afirmado: só garante que rede e exato fecham */
            verificacao->veredito = MC_VEREDITO_CONFERE;
            snprintf(verificacao->explicacao,
                     sizeof verificacao->explicacao,
                     "conta sem resultado afirmado (%lld %s %lld = %lld); "
                     "nada errado pra corrigir",
                     c->a, mc_simbolo(c->op), c->b,
                     verificacao->resultado_exato);
            return verificacao->veredito;
        }
        /* há número alegado: ele tem que bater com o exato
           (na divisão, alegado decimal é conferido contra o
           quociente exato quando a divisão fecha; se sobra resto,
           o inteiro alegado só confere se declarar o resto —
           aqui, sem resto declarado, corrige mostrando o resto) */
        {
            int alegado_certo;
            if (c->alegado_decimal) {
                double exato_real = (double)verificacao->resultado_exato +
                    (c->op == MC_OP_DIV
                         ? (double)verificacao->resto_exato / (double)c->b
                         : 0.0);
                double tolerancia = 0.5;
                int k;
                for (k = 0; k < c->alegado_casas; k++) tolerancia *= 0.1;
                alegado_certo =
                    fabs(c->alegado_valor - exato_real) <=
                    tolerancia + 1e-9;
            } else {
                alegado_certo =
                    c->alegado == verificacao->resultado_exato &&
                    verificacao->resto_exato == 0;
            }
            if (alegado_certo) {
                verificacao->veredito = MC_VEREDITO_CONFERE;
                snprintf(verificacao->explicacao,
                         sizeof verificacao->explicacao,
                         "%lld %s %lld = %lld confere%s",
                         c->a, mc_simbolo(c->op), c->b, c->alegado,
                         verificacao->rede_calculou
                             ? (verificacao->rede_concordou
                                    ? " (rede dígito a dígito e conferente "
                                      "exato concordam)"
                                    : " (conferente exato confirma; a rede "
                                      "divergiu e foi barrada pelo freio)")
                             : (mc ? " (só o conferente exato; conta fora "
                                      "do alcance da rede)"
                                   : " (só o conferente exato; rede "
                                      "desligada)"));
                return verificacao->veredito;
            }
            /* errado: corrige trocando só o número alegado */
            verificacao->veredito = MC_VEREDITO_CORRIGE;
            {
                char certo[64];
                size_t ini = c->inicio_alegado, fim = c->fim_alegado;
                size_t tam = strlen(resposta);
                if (verificacao->resto_exato != 0)
                    snprintf(certo, sizeof certo, "%lld resto %lld",
                             verificacao->resultado_exato,
                             verificacao->resto_exato);
                else
                    snprintf(certo, sizeof certo, "%lld",
                             verificacao->resultado_exato);
                snprintf(verificacao->texto_corrigido,
                         sizeof verificacao->texto_corrigido,
                         "%.*s%s%.*s",
                         (int)ini, resposta, certo,
                         (int)(tam - fim), resposta + fim);
            }
            snprintf(verificacao->explicacao,
                     sizeof verificacao->explicacao,
                     "número errado na resposta: %lld %s %lld é %lld%s, "
                     "não %lld; corrigido antes de sair",
                     c->a, mc_simbolo(c->op), c->b,
                     verificacao->resultado_exato,
                     verificacao->resto_exato != 0 ? " (com resto)" : "",
                     c->alegado);
            return verificacao->veredito;
        }
    }
}

/* ABR — Assistente Bioinspirado Reativo
 * cognition/modelo_imaginacao.c — ver modelo_imaginacao.h.
 *
 * Rede: MLP 132 -> 128 -> 128 -> 16 (tanh), entrada one-hot
 * esparsa (conceitos ponderados, posição, 4 cores anteriores).
 * Geração autoregressiva célula a célula em ordem de leitura.
 * Treino em lote: tools/treinar_imaginacao.c (Adam) sobre cenas
 * próprias de tools/treinar_imaginacao.py. Aqui ficam geração,
 * análise, sonho/pesadelo e o passo pequeno de consolidação
 * (backprop completo sobre uma grade, com teto de lr/épocas).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cognition/modelo_imaginacao.h"

const char *const imag_paleta_nomes[IMAG_PALETA_N] = {
    "preto", "azul-noite", "azul", "ciano", "verde-escuro", "verde",
    "amarelo", "laranja", "vermelho", "rosa", "roxo", "marrom",
    "cinza", "branco", "areia", "azul-claro"
};
const uint8_t imag_paleta_rgb[IMAG_PALETA_N][3] = {
    {10, 10, 18}, {20, 30, 90}, {40, 90, 200}, {80, 200, 220},
    {20, 90, 40}, {60, 180, 80}, {240, 210, 60}, {240, 140, 40},
    {220, 50, 50}, {240, 150, 180}, {130, 70, 180}, {120, 75, 45},
    {140, 140, 150}, {245, 245, 240}, {230, 190, 140}, {150, 210, 240}
};
const char *const imag_conceitos[IMAG_CONCEITOS_N] = {
    "gato", "janela", "noite", "dia", "sol", "lua", "estrela",
    "casa", "arvore", "mar", "flor", "coracao", "montanha",
    "chuva", "fogo", "peixe"
};
/* índices da paleta usados no sonho/na análise */
enum {
    COR_PRETO = 0, COR_AZUL_NOITE, COR_AZUL, COR_CIANO,
    COR_VERDE_ESC, COR_VERDE, COR_AMARELO, COR_LARANJA,
    COR_VERMELHO, COR_ROSA, COR_ROXO, COR_MARROM, COR_CINZA,
    COR_BRANCO, COR_AREIA, COR_AZUL_CLARO
};

/* ---------------- utilidades ---------------- */

static uint64_t rng_next(uint64_t *estado)
{
    uint64_t x = *estado ? *estado : 0x9E3779B97F4A7C15ULL;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *estado = x;
    return x * 0x2545F4914F6CDD1DULL;
}

static double rng_uniforme(uint64_t *estado) /* [0,1) */
{
    return (double)(rng_next(estado) >> 11) / 9007199254740992.0;
}

static double clampd(double v, double lo, double hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint64_t fnv1a64(const unsigned char *dados, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= dados[i];
        h *= 1099511628211ULL;
    }
    return h;
}

const char *imaginacao_conceito_nome(int id)
{
    if (id < 0 || id >= IMAG_CONCEITOS_N)
        return "?";
    return imag_conceitos[id];
}

int imaginacao_init_aleatorio(ModeloImaginacao *m, uint64_t seed)
{
    uint64_t rng = seed ? seed : 1;
    size_t i;
    if (!m)
        return -1;
    memset(m, 0, sizeof(*m));
    m->pesos = (float *)calloc(IMAG_N_PESOS, sizeof(float));
    if (!m->pesos)
        return -1;
    m->n_pesos = IMAG_N_PESOS;
    /* He aproximado: soma de uniformes ~ gaussiana */
    for (i = 0; i < IMAG_N_PESOS; i++) {
        double escala;
        double s = rng_uniforme(&rng) + rng_uniforme(&rng) +
                   rng_uniforme(&rng) - 1.5;
        if (i < (size_t)IMAG_OFF_B1)
            escala = sqrt(2.0 / IMAG_ENTRADA);
        else if (i >= (size_t)IMAG_OFF_W2 && i < (size_t)IMAG_OFF_B2)
            escala = sqrt(2.0 / IMAG_OCULTO);
        else if (i >= (size_t)IMAG_OFF_W3 && i < (size_t)IMAG_OFF_B3)
            escala = 0.5 * sqrt(2.0 / IMAG_OCULTO2);
        else
            escala = 0.0; /* vieses começam em zero */
        m->pesos[i] = (float)(s * escala);
    }
    m->carregado = 1;
    return 0;
}

void imaginacao_liberar(ModeloImaginacao *m)
{
    if (!m)
        return;
    free(m->pesos);
    memset(m, 0, sizeof(*m));
}

/* ---------------- checkpoint ---------------- */
/* Formato: magic "ABRIMAG1" | u32 versao, grade, paleta, conceitos,
 * n_pesos, cenas_treino | f32 perda_teste, acerto_teste |
 * pesos float32 | u64 checksum FNV-1a de tudo antes dele. */
#define IMAG_CAB_BYTES 40

int imaginacao_salvar(const ModeloImaginacao *m, const char *path)
{
    unsigned char cab[IMAG_CAB_BYTES];
    uint32_t campos[6];
    float metricas[2];
    uint64_t soma;
    FILE *f;
    if (!m || !m->carregado || !path)
        return -1;
    memset(cab, 0, sizeof(cab));
    memcpy(cab, "ABRIMAG1", 8);
    campos[0] = 1;
    campos[1] = IMAG_GRADE;
    campos[2] = IMAG_PALETA_N;
    campos[3] = IMAG_CONCEITOS_N;
    campos[4] = (uint32_t)m->n_pesos;
    campos[5] = m->cenas_treino;
    metricas[0] = m->perda_teste;
    metricas[1] = m->acerto_teste;
    memcpy(cab + 8, campos, sizeof(campos));
    memcpy(cab + 8 + sizeof(campos), metricas, sizeof(metricas));
    f = fopen(path, "wb");
    if (!f)
        return -1;
    if (fwrite(cab, 1, sizeof(cab), f) != sizeof(cab) ||
        fwrite(m->pesos, sizeof(float), m->n_pesos, f) != m->n_pesos) {
        fclose(f);
        return -1;
    }
    /* checksum sobre cabeçalho + pesos */
    {
        uint64_t h = fnv1a64(cab, sizeof(cab));
        const unsigned char *p = (const unsigned char *)m->pesos;
        size_t i, n = m->n_pesos * sizeof(float);
        for (i = 0; i < n; i++) {
            h ^= p[i];
            h *= 1099511628211ULL;
        }
        soma = h;
    }
    if (fwrite(&soma, sizeof(soma), 1, f) != 1) {
        fclose(f);
        return -1;
    }
    return fclose(f) == 0 ? 0 : -1;
}

int imaginacao_carregar(ModeloImaginacao *m, const char *path)
{
    unsigned char cab[IMAG_CAB_BYTES];
    uint32_t campos[6];
    float metricas[2];
    uint64_t soma_lida, h;
    FILE *f;
    long tamanho;
    if (!m || !path)
        return -1;
    memset(m, 0, sizeof(*m));
    f = fopen(path, "rb");
    if (!f)
        return 1; /* sem arquivo: peça desligada, honesto */
    if (fseek(f, 0, SEEK_END) != 0 || (tamanho = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    if (tamanho != (long)(IMAG_CAB_BYTES +
                          IMAG_N_PESOS * sizeof(float) + 8) ||
        fread(cab, 1, sizeof(cab), f) != sizeof(cab) ||
        memcmp(cab, "ABRIMAG1", 8) != 0) {
        fclose(f);
        return -1;
    }
    memcpy(campos, cab + 8, sizeof(campos));
    memcpy(metricas, cab + 8 + sizeof(campos), sizeof(metricas));
    if (campos[0] != 1 || campos[1] != IMAG_GRADE ||
        campos[2] != IMAG_PALETA_N || campos[3] != IMAG_CONCEITOS_N ||
        campos[4] != IMAG_N_PESOS) {
        fclose(f);
        return -1;
    }
    m->pesos = (float *)malloc(IMAG_N_PESOS * sizeof(float));
    if (!m->pesos) {
        fclose(f);
        return -1;
    }
    if (fread(m->pesos, sizeof(float), IMAG_N_PESOS, f) !=
            (size_t)IMAG_N_PESOS ||
        fread(&soma_lida, sizeof(soma_lida), 1, f) != 1) {
        fclose(f);
        imaginacao_liberar(m);
        return -1;
    }
    fclose(f);
    h = fnv1a64(cab, sizeof(cab));
    {
        const unsigned char *p = (const unsigned char *)m->pesos;
        size_t i, n = IMAG_N_PESOS * sizeof(float);
        for (i = 0; i < n; i++) {
            h ^= p[i];
            h *= 1099511628211ULL;
        }
    }
    if (h != soma_lida) {
        imaginacao_liberar(m);
        return -1; /* corrompido: avisa, não usa */
    }
    m->n_pesos = IMAG_N_PESOS;
    m->cenas_treino = campos[5];
    m->perda_teste = metricas[0];
    m->acerto_teste = metricas[1];
    m->carregado = 1;
    return 0;
}

/* ---------------- conceitos no texto ---------------- */

static char dobrar_acento(unsigned char c2)
{
    /* segundo byte de sequência UTF-8 C3 xx (latim-1) */
    if ((c2 >= 0x80 && c2 <= 0x85) || (c2 >= 0xA0 && c2 <= 0xA5))
        return 'a';
    if ((c2 >= 0x88 && c2 <= 0x8B) || (c2 >= 0xA8 && c2 <= 0xAB))
        return 'e';
    if ((c2 >= 0x8C && c2 <= 0x8F) || (c2 >= 0xAC && c2 <= 0xAF))
        return 'i';
    if ((c2 >= 0x92 && c2 <= 0x96) || (c2 >= 0xB2 && c2 <= 0xB6))
        return 'o';
    if ((c2 >= 0x99 && c2 <= 0x9C) || (c2 >= 0xB9 && c2 <= 0xBC))
        return 'u';
    if (c2 == 0x87 || c2 == 0xA7)
        return 'c';
    if (c2 == 0x91 || c2 == 0xB1)
        return 'n';
    return 0;
}

static int conceito_da_palavra(const char *palavra)
{
    static const struct { const char *alias; int id; } aliases[] = {
        {"gatos", 0}, {"gatinho", 0}, {"gatinha", 0}, {"janelas", 1},
        {"estrelas", 6}, {"casas", 7}, {"arvores", 8}, {"flores", 10},
        {"coracoes", 11}, {"montanhas", 12}, {"peixes", 15},
        {"luar", 5}, {"ensolarado", 4}, {"noturno", 2},
    };
    size_t i;
    for (i = 0; i < IMAG_CONCEITOS_N; i++)
        if (strcmp(palavra, imag_conceitos[i]) == 0)
            return (int)i;
    for (i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++)
        if (strcmp(palavra, aliases[i].alias) == 0)
            return aliases[i].id;
    return -1;
}

static int palavra_vazia(const char *p)
{
    static const char *const vazias[] = {
        "o", "a", "os", "as", "um", "uma", "de", "do", "da", "dos",
        "das", "em", "no", "na", "nos", "nas", "com", "e", "que",
        "imagina", "imagine", "imaginar", "desenha", "desenhar",
        "sonha", "sonhei", "sonho", "quero", "ver", "meu", "minha",
        "senhor", "abr", "por", "favor", "pra", "para", "ao", "aos",
        "foi", "era", "estava", "tinha", "muito", "bem", "hoje",
        "ontem", "amanha", "agora", "depois", "antes", "sobre",
    };
    size_t i;
    for (i = 0; i < sizeof(vazias) / sizeof(vazias[0]); i++)
        if (strcmp(p, vazias[i]) == 0)
            return 1;
    return 0;
}

int imaginacao_parse_conceitos(const char *texto, int *ids, int max,
                               int *desconhecidas)
{
    char palavra[40];
    int n = 0, desc = 0, len = 0;
    size_t i;
    if (desconhecidas)
        *desconhecidas = 0;
    if (!texto || !ids || max <= 0)
        return 0;
    for (i = 0;; i++) {
        unsigned char c = (unsigned char)texto[i];
        char ch = 0;
        if (c == 0xC3 && texto[i + 1]) {
            ch = dobrar_acento((unsigned char)texto[i + 1]);
            if (ch)
                i++;
        } else if (c >= 'A' && c <= 'Z') {
            ch = (char)(c - 'A' + 'a');
        } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            ch = (char)c;
        }
        if (ch) {
            if (len < (int)sizeof(palavra) - 1)
                palavra[len++] = ch;
            continue;
        }
        if (len > 0) {
            int id, j, ja = 0;
            palavra[len] = '\0';
            len = 0;
            id = conceito_da_palavra(palavra);
            if (id >= 0) {
                for (j = 0; j < n; j++)
                    if (ids[j] == id)
                        ja = 1;
                if (!ja && n < max)
                    ids[n++] = id;
            } else if (!palavra_vazia(palavra)) {
                desc++;
            }
        }
        if (c == '\0')
            break;
    }
    if (desconhecidas)
        *desconhecidas = desc;
    return n;
}

/* ---------------- forward de uma célula ---------------- */

/* cond: pesos por conceito (16). prev: 4 cores anteriores
 * (0..15, ou 16 = fora da grade). logits: 16 saídas. */
static void forward_celula(const ModeloImaginacao *m,
                           const float cond[IMAG_CONCEITOS_N],
                           int x, int y, const int prev[4],
                           float h1[IMAG_OCULTO],
                           float h2[IMAG_OCULTO2],
                           float logits[IMAG_PALETA_N])
{
    const float *W1 = m->pesos + IMAG_OFF_W1;
    const float *b1 = m->pesos + IMAG_OFF_B1;
    const float *W2 = m->pesos + IMAG_OFF_W2;
    const float *b2 = m->pesos + IMAG_OFF_B2;
    const float *W3 = m->pesos + IMAG_OFF_W3;
    const float *b3 = m->pesos + IMAG_OFF_B3;
    int i, j, k;
    for (j = 0; j < IMAG_OCULTO; j++)
        h1[j] = b1[j];
    for (i = 0; i < IMAG_CONCEITOS_N; i++) {
        if (cond[i] == 0.0f)
            continue;
        for (j = 0; j < IMAG_OCULTO; j++)
            h1[j] += cond[i] * W1[i * IMAG_OCULTO + j];
    }
    {
        const float *linha_x = W1 + (IMAG_CONCEITOS_N + x) * IMAG_OCULTO;
        const float *linha_y =
            W1 + (IMAG_CONCEITOS_N + IMAG_GRADE + y) * IMAG_OCULTO;
        int base = IMAG_CONCEITOS_N + 2 * IMAG_GRADE;
        for (j = 0; j < IMAG_OCULTO; j++)
            h1[j] += linha_x[j] + linha_y[j];
        for (k = 0; k < 4; k++) {
            const float *linha =
                W1 + (base + k * (IMAG_PALETA_N + 1) + prev[k]) *
                         IMAG_OCULTO;
            for (j = 0; j < IMAG_OCULTO; j++)
                h1[j] += linha[j];
        }
    }
    for (j = 0; j < IMAG_OCULTO; j++)
        h1[j] = tanhf(h1[j]);
    for (j = 0; j < IMAG_OCULTO2; j++)
        h2[j] = b2[j];
    for (k = 0; k < IMAG_OCULTO; k++) {
        float a = h1[k];
        const float *linha = W2 + k * IMAG_OCULTO2;
        for (j = 0; j < IMAG_OCULTO2; j++)
            h2[j] += a * linha[j];
    }
    for (j = 0; j < IMAG_OCULTO2; j++)
        h2[j] = tanhf(h2[j]);
    for (j = 0; j < IMAG_PALETA_N; j++)
        logits[j] = b3[j];
    for (k = 0; k < IMAG_OCULTO2; k++) {
        float a = h2[k];
        const float *linha = W3 + k * IMAG_PALETA_N;
        for (j = 0; j < IMAG_PALETA_N; j++)
            logits[j] += a * linha[j];
    }
}

static void prev_da_grade(const uint8_t *grade, int x, int y, int prev[4])
{
    prev[0] = x > 0 ? grade[y * IMAG_GRADE + x - 1] : IMAG_PALETA_N;
    prev[1] = y > 0 ? grade[(y - 1) * IMAG_GRADE + x] : IMAG_PALETA_N;
    prev[2] = (x > 0 && y > 0)
                  ? grade[(y - 1) * IMAG_GRADE + x - 1]
                  : IMAG_PALETA_N;
    prev[3] = (x < IMAG_GRADE - 1 && y > 0)
                  ? grade[(y - 1) * IMAG_GRADE + x + 1]
                  : IMAG_PALETA_N;
}

static int gerar_cond(ModeloImaginacao *m,
                      const float cond[IMAG_CONCEITOS_N],
                      double temperatura, uint64_t seed,
                      uint8_t grade[IMAG_CELULAS])
{
    uint64_t rng = seed ? seed : 0x1234567ULL;
    float h1[IMAG_OCULTO], h2[IMAG_OCULTO2], logits[IMAG_PALETA_N];
    int x, y, j;
    if (!m || !m->carregado || !grade)
        return -1;
    memset(grade, 0, IMAG_CELULAS);
    for (y = 0; y < IMAG_GRADE; y++) {
        for (x = 0; x < IMAG_GRADE; x++) {
            int prev[4], escolha = 0;
            prev_da_grade(grade, x, y, prev);
            forward_celula(m, cond, x, y, prev, h1, h2, logits);
            if (temperatura <= 0.0) {
                for (j = 1; j < IMAG_PALETA_N; j++)
                    if (logits[j] > logits[escolha])
                        escolha = j;
            } else {
                double soma = 0.0, r, acum = 0.0;
                double prob[IMAG_PALETA_N];
                float maior = logits[0];
                for (j = 1; j < IMAG_PALETA_N; j++)
                    if (logits[j] > maior)
                        maior = logits[j];
                for (j = 0; j < IMAG_PALETA_N; j++) {
                    prob[j] = exp(((double)logits[j] - maior) /
                                  temperatura);
                    soma += prob[j];
                }
                r = rng_uniforme(&rng) * soma;
                escolha = IMAG_PALETA_N - 1;
                for (j = 0; j < IMAG_PALETA_N; j++) {
                    acum += prob[j];
                    if (r <= acum) {
                        escolha = j;
                        break;
                    }
                }
            }
            grade[y * IMAG_GRADE + x] = (uint8_t)escolha;
        }
    }
    return 0;
}

static void cond_dos_ids(const int *ids, int n,
                         float cond[IMAG_CONCEITOS_N])
{
    int i;
    float escala = n > 0 ? (float)(1.0 / sqrt((double)n)) : 0.0f;
    memset(cond, 0, sizeof(float) * IMAG_CONCEITOS_N);
    for (i = 0; i < n; i++)
        if (ids[i] >= 0 && ids[i] < IMAG_CONCEITOS_N)
            cond[ids[i]] += escala;
}

int imaginacao_gerar_ids(ModeloImaginacao *m, const int *ids, int n,
                         double temperatura, uint64_t seed,
                         uint8_t grade[IMAG_CELULAS])
{
    float cond[IMAG_CONCEITOS_N];
    if (!ids || n <= 0)
        return -2;
    cond_dos_ids(ids, n, cond);
    return gerar_cond(m, cond, temperatura, seed, grade);
}

int imaginacao_gerar(ModeloImaginacao *m, const char *texto,
                     double temperatura, uint64_t seed,
                     uint8_t grade[IMAG_CELULAS])
{
    int ids[IMAG_CONCEITOS_N];
    int n = imaginacao_parse_conceitos(texto, ids, IMAG_CONCEITOS_N,
                                       NULL);
    if (n <= 0)
        return -2; /* honesto: não sei imaginar isso */
    return imaginacao_gerar_ids(m, ids, n, temperatura, seed, grade);
}

double imaginacao_perda(ModeloImaginacao *m, const int *ids, int n,
                        const uint8_t grade[IMAG_CELULAS])
{
    float cond[IMAG_CONCEITOS_N];
    float h1[IMAG_OCULTO], h2[IMAG_OCULTO2], logits[IMAG_PALETA_N];
    double soma = 0.0;
    int x, y, j;
    if (!m || !m->carregado || !ids || n <= 0 || !grade)
        return -1.0;
    cond_dos_ids(ids, n, cond);
    for (y = 0; y < IMAG_GRADE; y++) {
        for (x = 0; x < IMAG_GRADE; x++) {
            int prev[4], alvo = grade[y * IMAG_GRADE + x];
            double maior, soma_e = 0.0;
            prev_da_grade(grade, x, y, prev);
            forward_celula(m, cond, x, y, prev, h1, h2, logits);
            maior = logits[0];
            for (j = 1; j < IMAG_PALETA_N; j++)
                if (logits[j] > maior)
                    maior = logits[j];
            for (j = 0; j < IMAG_PALETA_N; j++)
                soma_e += exp((double)logits[j] - maior);
            soma += maior + log(soma_e) - (double)logits[alvo];
        }
    }
    return soma / IMAG_CELULAS;
}

int imaginacao_treinar_grade(ModeloImaginacao *m, const int *ids, int n,
                             const uint8_t grade[IMAG_CELULAS],
                             double lr, int epocas,
                             double *perda_antes, double *perda_depois)
{
    /* Gradiente em LOTE sobre a grade inteira: acumula as 576
     * células e dá um passo médio por época. SGD célula a célula
     * foi medido e rejeitado: 576 passos sequenciais por época
     * derivam os pesos e a geração greedy quebra (o gato some)
     * mesmo treinando na própria cena gerada. */
    float cond[IMAG_CONCEITOS_N];
    float *grads;
    int ep, i, j, k;
    uint64_t rng = 0xC0FFEEULL;
    if (!m || !m->carregado || !ids || n <= 0 || !grade)
        return -1;
    if (lr <= 0.0)
        lr = 0.02;
    if (lr > 0.2)
        lr = 0.2; /* teto: consolidação, não atropelo */
    if (epocas < 1)
        epocas = 1;
    if (epocas > 50)
        epocas = 50;
    grads = (float *)calloc(IMAG_N_PESOS, sizeof(float));
    if (!grads)
        return -1;
    cond_dos_ids(ids, n, cond);
    if (perda_antes)
        *perda_antes = imaginacao_perda(m, ids, n, grade);
    for (ep = 0; ep < epocas; ep++) {
        float *gW1 = grads + IMAG_OFF_W1;
        float *gb1 = grads + IMAG_OFF_B1;
        float *gW2 = grads + IMAG_OFF_W2;
        float *gb2 = grads + IMAG_OFF_B2;
        float *gW3 = grads + IMAG_OFF_W3;
        float *gb3 = grads + IMAG_OFF_B3;
        const float *W2 = m->pesos + IMAG_OFF_W2;
        const float *W3 = m->pesos + IMAG_OFF_W3;
        memset(grads, 0, IMAG_N_PESOS * sizeof(float));
        for (i = 0; i < IMAG_CELULAS; i++) {
            int x = i % IMAG_GRADE, y = i / IMAG_GRADE;
            int prev[4], alvo = grade[i], pk;
            float h1[IMAG_OCULTO], h2[IMAG_OCULTO2];
            float logits[IMAG_PALETA_N], dlogits[IMAG_PALETA_N];
            float dh2[IMAG_OCULTO2], dh1[IMAG_OCULTO];
            double maior, soma_e = 0.0;
            prev_da_grade(grade, x, y, prev);
            /* dropout do contexto anterior, igual ao treinador em
             * lote: sem ele a consolidação reforça o atalho
             * "copia a célula anterior" e a geração greedy nunca
             * entra na forma */
            for (pk = 0; pk < 4; pk++)
                if (rng_uniforme(&rng) < 0.30)
                    prev[pk] = IMAG_PALETA_N;
            forward_celula(m, cond, x, y, prev, h1, h2, logits);
            maior = logits[0];
            for (j = 1; j < IMAG_PALETA_N; j++)
                if (logits[j] > maior)
                    maior = logits[j];
            for (j = 0; j < IMAG_PALETA_N; j++) {
                dlogits[j] = (float)exp((double)logits[j] - maior);
                soma_e += dlogits[j];
            }
            for (j = 0; j < IMAG_PALETA_N; j++)
                dlogits[j] = (float)(dlogits[j] / soma_e /
                                     IMAG_CELULAS);
            dlogits[alvo] -= (float)(1.0 / IMAG_CELULAS);
            for (k = 0; k < IMAG_OCULTO2; k++) {
                float s = 0.0f;
                for (j = 0; j < IMAG_PALETA_N; j++) {
                    gW3[k * IMAG_PALETA_N + j] += h2[k] * dlogits[j];
                    s += dlogits[j] * W3[k * IMAG_PALETA_N + j];
                }
                dh2[k] = s * (1.0f - h2[k] * h2[k]);
                gb2[k] += dh2[k];
            }
            for (j = 0; j < IMAG_PALETA_N; j++)
                gb3[j] += dlogits[j];
            for (k = 0; k < IMAG_OCULTO; k++) {
                float s = 0.0f;
                for (j = 0; j < IMAG_OCULTO2; j++) {
                    gW2[k * IMAG_OCULTO2 + j] += h1[k] * dh2[j];
                    s += dh2[j] * W2[k * IMAG_OCULTO2 + j];
                }
                dh1[k] = s * (1.0f - h1[k] * h1[k]);
                gb1[k] += dh1[k];
            }
            {
                int base = IMAG_CONCEITOS_N + 2 * IMAG_GRADE;
                int linhas[6];
                linhas[0] = IMAG_CONCEITOS_N + x;
                linhas[1] = IMAG_CONCEITOS_N + IMAG_GRADE + y;
                for (k = 0; k < 4; k++)
                    linhas[2 + k] =
                        base + k * (IMAG_PALETA_N + 1) + prev[k];
                for (k = 0; k < 6; k++)
                    for (j = 0; j < IMAG_OCULTO; j++)
                        gW1[linhas[k] * IMAG_OCULTO + j] += dh1[j];
                for (k = 0; k < IMAG_CONCEITOS_N; k++) {
                    if (cond[k] == 0.0f)
                        continue;
                    for (j = 0; j < IMAG_OCULTO; j++)
                        gW1[k * IMAG_OCULTO + j] += cond[k] * dh1[j];
                }
            }
        }
        for (i = 0; i < IMAG_N_PESOS; i++)
            m->pesos[i] -= (float)(lr * grads[i]);
    }
    free(grads);
    if (perda_depois)
        *perda_depois = imaginacao_perda(m, ids, n, grade);
    return 0;
}

/* ---------------- análise / saídas ---------------- */

void imaginacao_analisar(const uint8_t grade[IMAG_CELULAS],
                         ImagAnalise *out)
{
    int i, x, y, c;
    double soma_lum = 0.0, cx = 0.0, cy = 0.0, peso = 0.0;
    int bordas = 0, pares = 0, iguais_espelho = 0;
    if (!grade || !out)
        return;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < IMAG_CELULAS; i++) {
        c = grade[i] < IMAG_PALETA_N ? grade[i] : 0;
        const uint8_t *rgb = imag_paleta_rgb[c];
        double lum = (0.299 * rgb[0] + 0.587 * rgb[1] +
                      0.114 * rgb[2]) / 255.0;
        out->fracao[c] += 1.0 / IMAG_CELULAS;
        soma_lum += lum;
        cx += lum * (i % IMAG_GRADE);
        cy += lum * (i / IMAG_GRADE);
        peso += lum;
    }
    out->luminancia = soma_lum / IMAG_CELULAS;
    out->fracao_escura = out->fracao[COR_PRETO] +
                         out->fracao[COR_AZUL_NOITE];
    out->centroide_x = peso > 0 ? cx / peso : IMAG_GRADE / 2.0;
    out->centroide_y = peso > 0 ? cy / peso : IMAG_GRADE / 2.0;
    for (y = 0; y < IMAG_GRADE; y++) {
        for (x = 0; x < IMAG_GRADE; x++) {
            uint8_t v = grade[y * IMAG_GRADE + x];
            if (x + 1 < IMAG_GRADE) {
                pares++;
                if (grade[y * IMAG_GRADE + x + 1] != v)
                    bordas++;
            }
            if (y + 1 < IMAG_GRADE) {
                pares++;
                if (grade[(y + 1) * IMAG_GRADE + x] != v)
                    bordas++;
            }
            if (grade[y * IMAG_GRADE + (IMAG_GRADE - 1 - x)] == v)
                iguais_espelho++;
        }
    }
    out->bordas = pares ? (double)bordas / pares : 0.0;
    out->simetria = (double)iguais_espelho / IMAG_CELULAS;
    for (i = 0; i < 3; i++) {
        int melhor = -1;
        for (c = 0; c < IMAG_PALETA_N; c++) {
            int ja = 0, j;
            for (j = 0; j < i; j++)
                if (out->dominante[j] == c)
                    ja = 1;
            if (!ja && (melhor < 0 ||
                        out->fracao[c] > out->fracao[melhor]))
                melhor = c;
        }
        out->dominante[i] = melhor;
    }
}

int imaginacao_escrever_ppm(const char *path,
                            const uint8_t grade[IMAG_CELULAS],
                            int escala)
{
    FILE *f;
    int x, y, sx, sy;
    if (!path || !grade)
        return -1;
    if (escala < 1)
        escala = 1;
    if (escala > 64)
        escala = 64;
    f = fopen(path, "wb");
    if (!f)
        return -1;
    fprintf(f, "P6\n%d %d\n255\n", IMAG_GRADE * escala,
            IMAG_GRADE * escala);
    for (y = 0; y < IMAG_GRADE; y++)
        for (sy = 0; sy < escala; sy++)
            for (x = 0; x < IMAG_GRADE; x++) {
                const uint8_t *rgb =
                    imag_paleta_rgb[grade[y * IMAG_GRADE + x] %
                                    IMAG_PALETA_N];
                for (sx = 0; sx < escala; sx++)
                    fwrite(rgb, 1, 3, f);
            }
    return fclose(f) == 0 ? 0 : -1;
}

int imaginacao_escrever_ascii(const char *path,
                              const uint8_t grade[IMAG_CELULAS])
{
    static const char simbolos[IMAG_PALETA_N] = {
        ' ', '.', 'b', 'c', 'g', 'G', 'Y', 'O',
        'R', 'p', 'x', 'm', '+', '#', 'a', '-'
    };
    FILE *f;
    int x, y, c;
    if (!path || !grade)
        return -1;
    f = fopen(path, "w");
    if (!f)
        return -1;
    fprintf(f, "# grade imaginada 24x24 — legenda:");
    for (c = 0; c < IMAG_PALETA_N; c++)
        fprintf(f, " %c=%s", simbolos[c], imag_paleta_nomes[c]);
    fprintf(f, "\n");
    for (y = 0; y < IMAG_GRADE; y++) {
        for (x = 0; x < IMAG_GRADE; x++)
            fputc(simbolos[grade[y * IMAG_GRADE + x] % IMAG_PALETA_N],
                  f);
        fputc('\n', f);
    }
    return fclose(f) == 0 ? 0 : -1;
}

/* ---------------- sonho / pesadelo ---------------- */

/* Fonte 3x5 própria (a-z), 5 linhas de 3 bits. */
static const uint8_t fonte3x5[26][5] = {
    {2,5,7,5,5}, /* a */ {6,5,6,5,6}, /* b */ {3,4,4,4,3}, /* c */
    {6,5,5,5,6}, /* d */ {7,4,6,4,7}, /* e */ {7,4,6,4,4}, /* f */
    {3,4,5,5,3}, /* g */ {5,5,7,5,5}, /* h */ {7,2,2,2,7}, /* i */
    {3,1,1,5,2}, /* j */ {5,6,4,6,5}, /* k */ {4,4,4,4,7}, /* l */
    {5,7,5,5,5}, /* m */ {5,7,7,7,5}, /* n */ {2,5,5,5,2}, /* o */
    {6,5,6,4,4}, /* p */ {2,5,5,6,3}, /* q */ {6,5,6,5,5}, /* r */
    {3,4,2,1,6}, /* s */ {7,2,2,2,2}, /* t */ {5,5,5,5,7}, /* u */
    {5,5,5,5,2}, /* v */ {5,5,7,7,5}, /* w */ {5,5,2,5,5}, /* x */
    {5,5,2,2,2}, /* y */ {7,1,2,4,7}  /* z */
};

static int mascara_palavra(const char *palavra, int x, int y)
{
    size_t len = strlen(palavra);
    int gap, largura, altura = 10, x0, y0, lx, ly;
    size_t li;
    if (len == 0)
        return 0;
    gap = (int)(len * 4 - 1) <= IMAG_GRADE ? 1 : 0;
    largura = (int)len * 3 + (int)(len - 1) * gap;
    if (largura > IMAG_GRADE)
        largura = IMAG_GRADE;
    x0 = (IMAG_GRADE - largura) / 2;
    y0 = (IMAG_GRADE - altura) / 2;
    if (x < x0 || x >= x0 + largura || y < y0 || y >= y0 + altura)
        return 0;
    lx = x - x0;
    ly = (y - y0) / 2; /* cada linha da fonte vira 2 da grade */
    li = (size_t)(lx / (3 + gap));
    if (li >= len)
        return 0;
    lx = lx % (3 + gap);
    if (lx >= 3)
        return 0;
    if (palavra[li] < 'a' || palavra[li] > 'z')
        return 0;
    return (fonte3x5[palavra[li] - 'a'][ly] >> (2 - lx)) & 1;
}

static double hash_celula(uint64_t seed, int quadro, int pos)
{
    uint64_t h = seed ^ (uint64_t)(quadro + 1) * 0x9E3779B97F4A7C15ULL ^
                 (uint64_t)(pos + 1) * 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27;
    h *= 0x94D049BB133111EBULL;
    h ^= h >> 31;
    return (double)(h >> 11) / 9007199254740992.0;
}

static uint8_t remapear_cor(uint8_t cor, double valencia, double sorteio)
{
    if (valencia < -0.25) {
        double s = clampd(-valencia, 0.0, 1.0);
        if (sorteio > s * 0.85)
            return cor;
        switch (cor) {
        case COR_AZUL_CLARO: case COR_AZUL: return COR_AZUL_NOITE;
        case COR_VERDE: return COR_VERDE_ESC;
        case COR_AMARELO: case COR_ROSA: return COR_LARANJA;
        case COR_BRANCO: return COR_CINZA;
        case COR_AREIA: return COR_MARROM;
        case COR_CIANO: return COR_AZUL;
        case COR_LARANJA: return COR_VERMELHO;
        default: return cor;
        }
    }
    if (valencia > 0.25) {
        if (sorteio > valencia * 0.4)
            return cor;
        switch (cor) {
        case COR_PRETO: return COR_AZUL_NOITE;
        case COR_AZUL_NOITE: return COR_AZUL;
        case COR_VERDE_ESC: return COR_VERDE;
        case COR_CINZA: return COR_BRANCO;
        default: return cor;
        }
    }
    return cor;
}

static const char *nome_emocao_valencia(double v, int pesadelo)
{
    if (pesadelo)
        return v < -0.6 ? "medo" : "tristeza";
    if (v >= 0.5)
        return "alegria";
    if (v >= 0.15)
        return "calma";
    if (v > -0.15)
        return "estranhamento";
    return "tristeza";
}

int imaginacao_sonhar(ModeloImaginacao *m,
                      const ImagFragmento *fragmentos, int n_fragmentos,
                      int n_quadros, uint64_t seed, ImagSonho *out)
{
    int ordem[IMAG_FRAGMENTOS_MAX];
    int ids_frag[IMAG_FRAGMENTOS_MAX][IMAG_CONCEITOS_N];
    int n_ids_frag[IMAG_FRAGMENTOS_MAX];
    int usados = 0, i, j, f;
    double soma_val = 0.0, soma_sal = 0.0, sal_max = 0.0;
    int conceito_principal = -1;
    char lista_conceitos[256] = "";
    if (!m || !m->carregado || !fragmentos || n_fragmentos <= 0 || !out)
        return -1;
    if (n_fragmentos > IMAG_FRAGMENTOS_MAX)
        n_fragmentos = IMAG_FRAGMENTOS_MAX;
    if (n_quadros < 2)
        n_quadros = 2;
    if (n_quadros > IMAG_SONHO_QUADROS_MAX)
        n_quadros = IMAG_SONHO_QUADROS_MAX;
    memset(out, 0, sizeof(*out));
    out->conceito_final = -1;
    /* fragmentos com conceito conhecido, por saliência */
    for (i = 0; i < n_fragmentos; i++) {
        int n = imaginacao_parse_conceitos(fragmentos[i].texto,
                                           ids_frag[usados],
                                           IMAG_CONCEITOS_N, NULL);
        if (n <= 0)
            continue; /* sem conceito conhecido: não inventa */
        n_ids_frag[usados] = n;
        ordem[usados] = i;
        usados++;
    }
    if (usados == 0)
        return -2;
    /* ordena por saliência (insertion sort, poucos fragmentos) */
    for (i = 1; i < usados; i++) {
        int oi = ordem[i];
        int tmp_ids[IMAG_CONCEITOS_N], tmp_n = n_ids_frag[i];
        memcpy(tmp_ids, ids_frag[i], sizeof(tmp_ids));
        j = i - 1;
        while (j >= 0 &&
               fragmentos[ordem[j]].saliencia <
                   fragmentos[oi].saliencia) {
            ordem[j + 1] = ordem[j];
            memcpy(ids_frag[j + 1], ids_frag[j], sizeof(tmp_ids));
            n_ids_frag[j + 1] = n_ids_frag[j];
            j--;
        }
        ordem[j + 1] = oi;
        memcpy(ids_frag[j + 1], tmp_ids, sizeof(tmp_ids));
        n_ids_frag[j + 1] = tmp_n;
    }
    if (usados > 3)
        usados = 3; /* sonho remonta até 3 fragmentos por vez */
    for (i = 0; i < usados; i++) {
        double sal = clampd(fragmentos[ordem[i]].saliencia, 0.05, 1.0);
        soma_val += clampd(fragmentos[ordem[i]].valencia, -1.0, 1.0) *
                    sal;
        soma_sal += sal;
        if (sal > sal_max)
            sal_max = sal;
        for (j = 0; j < n_ids_frag[i]; j++) {
            const char *nome = imag_conceitos[ids_frag[i][j]];
            if (!strstr(lista_conceitos, nome)) {
                if (lista_conceitos[0])
                    strncat(lista_conceitos, "+",
                            sizeof(lista_conceitos) -
                                strlen(lista_conceitos) - 1);
                strncat(lista_conceitos, nome,
                        sizeof(lista_conceitos) -
                            strlen(lista_conceitos) - 1);
            }
        }
    }
    out->valencia_media = soma_sal > 0 ? soma_val / soma_sal : 0.0;
    out->pesadelo = out->valencia_media < -0.25;
    out->n_quadros = n_quadros;
    conceito_principal = ids_frag[0][0];
    out->conceito_final = conceito_principal;
    snprintf(out->palavra_final, sizeof(out->palavra_final), "%s",
             imag_conceitos[conceito_principal]);
    out->deformacao = out->pesadelo
                          ? 1.2 + 1.4 * clampd(-out->valencia_media,
                                               0.0, 1.0)
                          : 0.5 + 0.5 * sal_max;

    for (f = 0; f < n_quadros; f++) {
        double t = n_quadros > 1 ? (double)f / (n_quadros - 1) : 0.0;
        float cond[IMAG_CONCEITOS_N];
        uint8_t cena[IMAG_CELULAS];
        double morph = clampd((t - 0.55) / 0.45, 0.0, 1.0);
        int x, y;
        memset(cond, 0, sizeof(cond));
        /* interpola a condição entre fragmentos (remontagem) */
        if (usados == 1) {
            float c0[IMAG_CONCEITOS_N];
            cond_dos_ids(ids_frag[0], n_ids_frag[0], c0);
            for (j = 0; j < IMAG_CONCEITOS_N; j++)
                cond[j] = c0[j];
        } else {
            double pos = t * (usados - 1);
            int seg = (int)pos;
            double frac;
            float ca[IMAG_CONCEITOS_N], cb[IMAG_CONCEITOS_N];
            if (seg >= usados - 1) {
                seg = usados - 2;
                frac = 1.0;
            } else {
                frac = pos - seg;
            }
            frac = frac * frac * (3.0 - 2.0 * frac); /* smoothstep */
            cond_dos_ids(ids_frag[seg], n_ids_frag[seg], ca);
            cond_dos_ids(ids_frag[seg + 1], n_ids_frag[seg + 1], cb);
            for (j = 0; j < IMAG_CONCEITOS_N; j++)
                cond[j] = (float)((1.0 - frac) * ca[j] + frac * cb[j]);
        }
        /* tinta emocional na condição */
        if (out->pesadelo) {
            double s = clampd(-out->valencia_media, 0.0, 1.0);
            cond[2] += (float)(0.7 * s);  /* noite */
            cond[14] += (float)(0.3 * s); /* fogo */
        } else if (out->valencia_media > 0.25) {
            cond[3] += (float)(0.5 * out->valencia_media);  /* dia */
            cond[4] += (float)(0.25 * out->valencia_media); /* sol */
        }
        if (gerar_cond(m, cond, 0.0, seed + (uint64_t)f, cena) != 0)
            return -1;
        /* deforma (warp senoidal), remapeia cor, fragmenta e
         * forma a palavra nos quadros finais */
        for (y = 0; y < IMAG_GRADE; y++) {
            for (x = 0; x < IMAG_GRADE; x++) {
                int pos = y * IMAG_GRADE + x;
                double amp = out->deformacao * (0.4 + 0.6 * t);
                int sx = x + (int)lround(amp * sin(y * 0.7 + f * 1.3));
                int sy = y + (int)lround(amp * cos(x * 0.6 - f * 1.1));
                uint8_t cor;
                double sorteio = hash_celula(seed, f, pos);
                if (sx < 0) sx = 0;
                if (sx >= IMAG_GRADE) sx = IMAG_GRADE - 1;
                if (sy < 0) sy = 0;
                if (sy >= IMAG_GRADE) sy = IMAG_GRADE - 1;
                cor = cena[sy * IMAG_GRADE + sx];
                cor = remapear_cor(cor, out->valencia_media, sorteio);
                if (out->pesadelo &&
                    sorteio < 0.10 * clampd(-out->valencia_media,
                                            0.0, 1.0))
                    cor = COR_PRETO; /* fragmentação do pesadelo */
                if (morph > 0.0) {
                    double sorteio2 = hash_celula(seed ^ 0xABCDEFULL,
                                                  f, pos);
                    if (mascara_palavra(out->palavra_final, x, y)) {
                        if (sorteio2 < morph)
                            cor = out->pesadelo ? COR_VERMELHO
                                                : COR_AMARELO;
                    } else if (sorteio2 < morph * 0.75) {
                        cor = out->pesadelo ? COR_PRETO
                                            : COR_AZUL_NOITE;
                    }
                }
                out->quadros[f][pos] = cor;
            }
        }
    }
    /* métricas medidas */
    {
        double soma_lum = 0.0, soma_esc = 0.0, soma_verm = 0.0;
        double soma_mud = 0.0;
        for (f = 0; f < n_quadros; f++) {
            ImagAnalise an;
            imaginacao_analisar(out->quadros[f], &an);
            soma_lum += an.luminancia;
            soma_esc += an.fracao_escura;
            soma_verm += an.fracao[COR_VERMELHO] + an.fracao[COR_ROXO];
            if (f > 0) {
                int dif = 0;
                for (i = 0; i < IMAG_CELULAS; i++)
                    if (out->quadros[f][i] != out->quadros[f - 1][i])
                        dif++;
                soma_mud += (double)dif / IMAG_CELULAS;
            }
        }
        out->luminancia_media = soma_lum / n_quadros;
        out->fracao_escura = soma_esc / n_quadros;
        out->fracao_vermelha = soma_verm / n_quadros;
        out->mudanca_media = n_quadros > 1
                                 ? soma_mud / (n_quadros - 1)
                                 : 0.0;
    }
    out->saliencia_aprendizado =
        clampd(0.3 + 0.5 * fabs(out->valencia_media) + 0.2 * sal_max,
               0.0, 1.0);
    {
        ImagAnalise an;
        imaginacao_analisar(out->quadros[n_quadros - 1], &an);
        snprintf(out->resumo, sizeof(out->resumo),
                 "%s com %s; emocao %s (valencia %+.2f); os quadros "
                 "deformaram e formaram a palavra '%s'; cor "
                 "dominante no fim: %s; luminancia media %.2f, "
                 "fracao escura %.2f. Remontagem interna de "
                 "fragmentos da memoria, nao sonho humano.",
                 out->pesadelo ? "pesadelo" : "sonhei",
                 lista_conceitos,
                 nome_emocao_valencia(out->valencia_media,
                                      out->pesadelo),
                 out->valencia_media, out->palavra_final,
                 imag_paleta_nomes[an.dominante[0]],
                 out->luminancia_media, out->fracao_escura);
        snprintf(out->aprendizado, sizeof(out->aprendizado),
                 "guardar como episodio de origem sonho (saliencia "
                 "%.2f); reforcar a associacao %s; consolidar a "
                 "forma '%s' com passo pequeno de treino; se o "
                 "fragmento repetir, o hipocampo retreina em lote "
                 "pequeno medido.",
                 out->saliencia_aprendizado, lista_conceitos,
                 out->palavra_final);
    }
    return 0;
}

int imaginacao_sonho_aprender(ModeloImaginacao *m, const ImagSonho *sonho,
                              double *perda_antes, double *perda_depois)
{
    /* Âncoras de replay: cenas que a imaginação já sabe desenhar.
     * Consolidar o sonho sem replay apaga o resto (esquecimento
     * catastrófico medido: o gato de dia sumia); o sono de verdade
     * mistura o novo com replay do antigo, e aqui também. */
    static const int ancoras[][3] = {
        {0, 3, -1},   /* gato dia */
        {4, 3, -1},   /* sol dia */
        {7, 8, 3},    /* casa arvore dia */
        {9, 15, -1},  /* mar peixe */
        {5, 2, 6},    /* lua noite estrela */
    };
    int ids[2];
    int n = 0, i, r;
    double antes = 0.0;
    if (!m || !sonho || sonho->conceito_final < 0 ||
        sonho->n_quadros <= 0)
        return -1;
    ids[n++] = sonho->conceito_final;
    /* O quadro final é escuro (palavra sobre fundo de sonho):
     * consolidar sob conceito+noite, não só sob o conceito —
     * senão ensina "gato = fundo escuro". */
    if (sonho->conceito_final != 2)
        ids[n++] = 2; /* noite */
    antes = imaginacao_perda(m, ids, n,
                             sonho->quadros[sonho->n_quadros - 1]);
    if (perda_antes)
        *perda_antes = antes;
    /* gera as âncoras ANTES de mexer nos pesos (depois do passo
     * do sonho elas já nasceriam quebradas e o replay reforçaria
     * o estrago) */
    {
        uint8_t cenas_ancora[5][IMAG_CELULAS];
        int ok_ancora[5];
        for (i = 0; i < 5; i++) {
            int aids[3], an = 0, j;
            for (j = 0; j < 3; j++)
                if (ancoras[i][j] >= 0)
                    aids[an++] = ancoras[i][j];
            ok_ancora[i] = imaginacao_gerar_ids(
                               m, aids, an, 0.0, 1, cenas_ancora[i]) == 0;
        }
        r = imaginacao_treinar_grade(
            m, ids, n, sonho->quadros[sonho->n_quadros - 1], 0.005, 1,
            NULL, NULL);
        if (r != 0)
            return r;
        for (i = 0; i < 5; i++) {
            int aids[3], an = 0, j;
            if (!ok_ancora[i])
                continue;
            for (j = 0; j < 3; j++)
                if (ancoras[i][j] >= 0)
                    aids[an++] = ancoras[i][j];
            imaginacao_treinar_grade(m, aids, an, cenas_ancora[i],
                                     0.02, 1, NULL, NULL);
        }
    }
    if (perda_depois)
        *perda_depois = imaginacao_perda(
            m, ids, n, sonho->quadros[sonho->n_quadros - 1]);
    return 0;
}

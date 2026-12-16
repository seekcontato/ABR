/* ABR — cognition/aprendizado.c: funil de compreensão do
 * hipocampo que retreina. Ver aprendizado.h.
 *
 * Implementação sem dependência de arquivo: vocabulário,
 * bigramas, conceitos, pendências e gavetas por pessoa vivem
 * em memória com tetos declarados. A comparação de palavras
 * dobra maiúsculas e acentos latinos (mesma regra do
 * tokenizador/conceitos): "Mitocôndria" e "mitocondria" são a
 * mesma palavra; a lacuna é nomeada como apareceu no texto. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cognition/aprendizado.h"
#include "language/tokenizer.h"

#define MAX_VOCAB 4096
#define MAX_BIGRAMAS 8192
#define MAX_CONCEITOS 512
#define MAX_PENDENCIAS 64
#define MAX_PESSOAS 32
#define MAX_FATOS 64
#define MAX_EPISODIOS 128
#define MAX_CHAVE 64
#define MAX_VALOR 256
#define MAX_PALAVRAS_TEXTO 512

typedef struct {
    char de[APREND_MAX_PALAVRA];
    char para[APREND_MAX_PALAVRA];
    unsigned vezes;
} Bigrama;

typedef struct {
    char pessoa[APREND_MAX_PESSOA]; /* "" = global/sem dono */
    char texto[APREND_MAX_TEXTO];
    char lacunas[APREND_MAX_LACUNAS][APREND_MAX_PALAVRA];
    size_t n_lacunas;
    unsigned visitas; /* revisitas no sono */
} Pendencia;

typedef struct {
    char chave[MAX_CHAVE];
    char valor[MAX_VALOR];
} Fato;

typedef struct {
    char nome[APREND_MAX_PESSOA];
    Fato fatos[MAX_FATOS];
    size_t n_fatos;
    char episodios[MAX_EPISODIOS][APREND_MAX_TEXTO];
    size_t n_episodios;
} Pessoa;

struct Aprendizado {
    char vocab[MAX_VOCAB][APREND_MAX_PALAVRA];
    size_t n_vocab;
    char conceitos[MAX_CONCEITOS][APREND_MAX_PALAVRA];
    size_t n_conceitos;
    Bigrama bigramas[MAX_BIGRAMAS];
    size_t n_bigramas;
    Pendencia pendencias[MAX_PENDENCIAS];
    size_t n_pendencias;
    Pessoa pessoas[MAX_PESSOAS];
    size_t n_pessoas;
    size_t n_absorvidos;
    size_t n_descartados;
};

/* Palavras de ligação: conhecidas por construção, não contam
 * como desconhecidas nem como conceito faltante. */
static const char *const LIGACAO[] = {
    "a", "o", "as", "os", "um", "uma", "uns", "umas", "de", "do",
    "da", "dos", "das", "em", "no", "na", "nos", "nas", "por",
    "pelo", "pela", "para", "pra", "com", "sem", "e", "ou", "que",
    "se", "como", "mais", "muito", "muita", "ja", "nao", "sim",
    "eu", "voce", "ele", "ela", "nos", "meu", "minha", "seu",
    "sua", "isso", "isto", "aquilo", "este", "esta", "esse",
    "essa", "ao", "aos", "ser", "estar", "foi", "sao", "era",
    "tem", "ter", "quando", "onde", "tambem", "mas", "entao",
    "porque", "sobre", "entre", "depois", "antes", "agora",
    "aqui", "ali", "la", "so", "bem", "mal", "dia", NULL
};

/* Dobra um codepoint latino acentuado pra letra base ASCII.
 * Entrada: bytes UTF-8 do caractere; saída: letra ou 0. */
static char dobrar_latino(const unsigned char *s, size_t *consumo)
{
    *consumo = 1;
    if (s[0] < 0x80)
        return (char)s[0];
    if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        unsigned cp = ((unsigned)(s[0] & 0x1F) << 6) |
                      (unsigned)(s[1] & 0x3F);
        *consumo = 2;
        if ((cp >= 0xC0 && cp <= 0xC5) || (cp >= 0xE0 && cp <= 0xE5))
            return 'a';
        if (cp == 0xC7 || cp == 0xE7) return 'c';
        if ((cp >= 0xC8 && cp <= 0xCB) || (cp >= 0xE8 && cp <= 0xEB))
            return 'e';
        if ((cp >= 0xCC && cp <= 0xCF) || (cp >= 0xEC && cp <= 0xEF))
            return 'i';
        if (cp == 0xD1 || cp == 0xF1) return 'n';
        if ((cp >= 0xD2 && cp <= 0xD6) || (cp >= 0xF2 && cp <= 0xF6))
            return 'o';
        if ((cp >= 0xD9 && cp <= 0xDC) || (cp >= 0xF9 && cp <= 0xFC))
            return 'u';
        if (cp == 0xDD || cp == 0xFD || cp == 0xFF) return 'y';
        return 0;
    }
    /* Emoji/outro: consome a sequência UTF-8 inteira. */
    if ((s[0] & 0xF0) == 0xE0) *consumo = 3;
    else if ((s[0] & 0xF8) == 0xF0) *consumo = 4;
    return 0;
}

static int eh_letra_dobrada(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

/* Uma palavra do texto: forma dobrada (comparação) + forma
 * original (pra nomear a lacuna como o Sergio escreveu). */
typedef struct {
    char dobrada[APREND_MAX_PALAVRA];
    char original[APREND_MAX_PALAVRA];
    int fim_frase; /* palavra fecha uma frase (. ! ? ou \n) */
} Palavra;

/* Quebra o texto em palavras dobradas. Retorna quantas. */
static size_t quebrar(const char *texto, Palavra *out, size_t max)
{
    size_t n = 0;
    const unsigned char *s = (const unsigned char *)texto;
    if (!texto)
        return 0;
    while (*s && n < max) {
        size_t consumo = 1;
        char c = dobrar_latino(s, &consumo);
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (!eh_letra_dobrada(c)) {
            if ((*s == '.' || *s == '!' || *s == '?' || *s == '\n') &&
                n > 0)
                out[n - 1].fim_frase = 1;
            s += consumo;
            continue;
        }
        Palavra *p = &out[n];
        size_t d = 0, o = 0;
        p->fim_frase = 0;
        while (*s) {
            size_t cons = 1;
            char ch = dobrar_latino(s, &cons);
            if (ch >= 'A' && ch <= 'Z')
                ch = (char)(ch - 'A' + 'a');
            if (!eh_letra_dobrada(ch))
                break;
            if (d + 1 < APREND_MAX_PALAVRA)
                p->dobrada[d++] = ch;
            for (size_t k = 0; k < cons && o + 1 < APREND_MAX_PALAVRA; k++)
                p->original[o++] = (char)s[k];
            s += cons;
        }
        p->dobrada[d] = '\0';
        p->original[o] = '\0';
        if (d > 0)
            n++;
    }
    if (n > 0)
        out[n - 1].fim_frase = 1;
    return n;
}

static void dobrar_texto(const char *in, char *out, size_t cap)
{
    Palavra p[1];
    if (quebrar(in, p, 1) == 1)
        snprintf(out, cap, "%s", p[0].dobrada);
    else if (cap > 0)
        out[0] = '\0';
}

static int eh_ligacao(const char *dobrada)
{
    for (size_t i = 0; LIGACAO[i]; i++)
        if (strcmp(LIGACAO[i], dobrada) == 0)
            return 1;
    return 0;
}

static int aprend_vocab_contem(const Aprendizado *a, const char *dobrada)
{
    for (size_t i = 0; i < a->n_vocab; i++)
        if (strcmp(a->vocab[i], dobrada) == 0)
            return 1;
    for (size_t i = 0; i < a->n_conceitos; i++)
        if (strcmp(a->conceitos[i], dobrada) == 0)
            return 1;
    return 0;
}

static int aprend_vocab_add(Aprendizado *a, const char *dobrada)
{
    if (!dobrada[0] || aprend_vocab_contem(a, dobrada))
        return 0;
    if (a->n_vocab >= MAX_VOCAB)
        return -1;
    snprintf(a->vocab[a->n_vocab++], APREND_MAX_PALAVRA, "%s", dobrada);
    return 0;
}

static void bigrama_add(Aprendizado *a, const char *de,
                        const char *para)
{
    for (size_t i = 0; i < a->n_bigramas; i++) {
        if (strcmp(a->bigramas[i].de, de) == 0 &&
            strcmp(a->bigramas[i].para, para) == 0) {
            a->bigramas[i].vezes++;
            return;
        }
    }
    if (a->n_bigramas >= MAX_BIGRAMAS)
        return;
    Bigrama *b = &a->bigramas[a->n_bigramas++];
    snprintf(b->de, APREND_MAX_PALAVRA, "%s", de);
    snprintf(b->para, APREND_MAX_PALAVRA, "%s", para);
    b->vezes = 1;
}

/* Previsão interna da prova de conclusão: continuação mais
 * frequente já absorvida depois de `de`. NULL sem base. */
static const char *bigrama_prever(const Aprendizado *a,
                                  const char *de)
{
    const char *melhor = NULL;
    unsigned melhor_vezes = 0;
    for (size_t i = 0; i < a->n_bigramas; i++) {
        if (strcmp(a->bigramas[i].de, de) == 0 &&
            a->bigramas[i].vezes > melhor_vezes) {
            melhor = a->bigramas[i].para;
            melhor_vezes = a->bigramas[i].vezes;
        }
    }
    return melhor;
}

Aprendizado *aprendizado_criar(void)
{
    return (Aprendizado *)calloc(1, sizeof(Aprendizado));
}

void aprendizado_liberar(Aprendizado *a)
{
    free(a);
}

int aprendizado_ensinar_palavra(Aprendizado *a, const char *palavra)
{
    if (!a || !palavra)
        return -1;
    char dobrada[APREND_MAX_PALAVRA];
    dobrar_texto(palavra, dobrada, sizeof(dobrada));
    if (!dobrada[0])
        return -1;
    return aprend_vocab_add(a, dobrada);
}

int aprendizado_registrar_conceito(Aprendizado *a, const char *nome,
                                   const char *definicao)
{
    if (!a || !nome)
        return -1;
    char dobrada[APREND_MAX_PALAVRA];
    dobrar_texto(nome, dobrada, sizeof(dobrada));
    if (!dobrada[0])
        return -1;
    int existe = 0;
    for (size_t i = 0; i < a->n_conceitos; i++)
        if (strcmp(a->conceitos[i], dobrada) == 0)
            existe = 1;
    if (!existe) {
        if (a->n_conceitos >= MAX_CONCEITOS)
            return -1;
        snprintf(a->conceitos[a->n_conceitos++],
                 APREND_MAX_PALAVRA, "%s", dobrada);
    }
    aprend_vocab_add(a, dobrada);
    if (definicao) {
        Palavra palavras[MAX_PALAVRAS_TEXTO];
        size_t n = quebrar(definicao, palavras, MAX_PALAVRAS_TEXTO);
        for (size_t i = 0; i < n; i++)
            aprend_vocab_add(a, palavras[i].dobrada);
    }
    return 0;
}

int aprendizado_conhece_conceito(const Aprendizado *a,
                                 const char *nome)
{
    if (!a || !nome)
        return 0;
    char dobrada[APREND_MAX_PALAVRA];
    dobrar_texto(nome, dobrada, sizeof(dobrada));
    for (size_t i = 0; i < a->n_conceitos; i++)
        if (strcmp(a->conceitos[i], dobrada) == 0)
            return 1;
    return 0;
}

int aprendizado_semear_frase(Aprendizado *a, const char *frase)
{
    if (!a || !frase)
        return -1;
    Palavra palavras[MAX_PALAVRAS_TEXTO];
    size_t n = quebrar(frase, palavras, MAX_PALAVRAS_TEXTO);
    for (size_t i = 0; i < n; i++) {
        aprend_vocab_add(a, palavras[i].dobrada);
        if (i > 0 && !palavras[i - 1].fim_frase)
            bigrama_add(a, palavras[i - 1].dobrada,
                        palavras[i].dobrada);
    }
    return 0;
}

int aprendizado_avaliar(const Aprendizado *a, const char *texto,
                        const AprendizadoModelo *modelo,
                        AprendizadoAvaliacao *out)
{
    if (!a || !texto || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    out->conclusao = -1.0;

    Palavra palavras[MAX_PALAVRAS_TEXTO];
    size_t n = quebrar(texto, palavras, MAX_PALAVRAS_TEXTO);
    if (n == 0) {
        snprintf(out->motivo, sizeof(out->motivo),
                 "conteúdo vazio: nada pra entender");
        return 0;
    }

    /* Medida 2: desconhecidas + conceitos faltantes nomeados. */
    for (size_t i = 0; i < n; i++) {
        const char *d = palavras[i].dobrada;
        if (eh_ligacao(d))
            continue;
        out->n_palavras++;
        if (aprend_vocab_contem(a, d))
            continue;
        out->n_desconhecidas++;
        if (strlen(d) >= 5) {
            int ja = 0;
            for (size_t j = 0; j < out->n_lacunas; j++) {
                char lac[APREND_MAX_PALAVRA];
                dobrar_texto(out->lacunas[j], lac, sizeof(lac));
                if (strcmp(lac, d) == 0)
                    ja = 1;
            }
            if (!ja && out->n_lacunas < APREND_MAX_LACUNAS)
                snprintf(out->lacunas[out->n_lacunas++],
                         APREND_MAX_PALAVRA, "%s",
                         palavras[i].original);
        }
    }
    out->taxa_desconhecidas = out->n_palavras
        ? (double)out->n_desconhecidas / (double)out->n_palavras
        : 0.0;

    /* Medida 1: loss do modelo, ou proxy declarado. */
    double loss_max = 2.5;
    out->loss_e_proxy = 1;
    if (modelo && modelo->loss) {
        double l = modelo->loss(modelo->ctx, texto);
        if (l >= 0.0) {
            out->loss = l;
            out->loss_e_proxy = 0;
        }
        if (modelo->loss_max > 0.0)
            loss_max = modelo->loss_max;
    }
    if (out->loss_e_proxy) {
        out->loss = -log(1.0 - out->taxa_desconhecidas * 0.95);
        if (out->loss == 0.0)
            out->loss = 0.0; /* sem -0.00 no relatorio */
    }

    /* Medida 3: prova de conclusão — esconde a última palavra
     * de cada frase com >=5 palavras e tenta completar. Só
     * conta prova com base (bigrama conhecido ou callback);
     * sem base, conclusão fica "não medida", não reprova. */
    size_t inicio = 0;
    for (size_t i = 0; i < n; i++) {
        if (!palavras[i].fim_frase)
            continue;
        if (i + 1 - inicio >= 5) {
            const char *esperada = palavras[i].dobrada;
            const char *anterior = palavras[i - 1].dobrada;
            char prevista[APREND_MAX_PALAVRA];
            prevista[0] = '\0';
            int tem_previsao = 0;
            if (modelo && modelo->completar) {
                /* Prefixo textual: frase sem a última palavra. */
                char prefixo[APREND_MAX_TEXTO];
                size_t pos = 0;
                prefixo[0] = '\0';
                for (size_t j = inicio; j < i; j++) {
                    int w = snprintf(prefixo + pos,
                                     sizeof(prefixo) - pos, "%s%s",
                                     j > inicio ? " " : "",
                                     palavras[j].original);
                    if (w < 0 || (size_t)w >= sizeof(prefixo) - pos)
                        break;
                    pos += (size_t)w;
                }
                if (modelo->completar(modelo->ctx, prefixo,
                                      prevista,
                                      sizeof(prevista)) == 0) {
                    char dobrada[APREND_MAX_PALAVRA];
                    dobrar_texto(prevista, dobrada, sizeof(dobrada));
                    snprintf(prevista, sizeof(prevista), "%s",
                             dobrada);
                    tem_previsao = prevista[0] != '\0';
                }
            }
            if (!tem_previsao) {
                const char *p = bigrama_prever(a, anterior);
                if (p) {
                    snprintf(prevista, sizeof(prevista), "%s", p);
                    tem_previsao = 1;
                }
            }
            if (tem_previsao) {
                out->conclusao_provas++;
                if (strcmp(prevista, esperada) == 0)
                    out->conclusao_acertos++;
            }
        }
        inicio = i + 1;
    }
    if (out->conclusao_provas > 0)
        out->conclusao = (double)out->conclusao_acertos /
                         (double)out->conclusao_provas;

    /* Combinação declarada + veredito (pende pra pendência). */
    double familiar = 1.0 - out->taxa_desconhecidas;
    if (out->conclusao >= 0.0)
        out->compreensao = 0.6 * familiar + 0.4 * out->conclusao;
    else
        out->compreensao = familiar;

    int loss_ok = out->loss_e_proxy || out->loss <= loss_max;
    int conclusao_ok = out->conclusao < 0.0 ||
                       out->conclusao >= 0.34;
    out->entendeu = out->n_lacunas == 0 &&
                    out->taxa_desconhecidas <= 0.25 &&
                    conclusao_ok && loss_ok;
    if (out->entendeu)
        snprintf(out->motivo, sizeof(out->motivo),
                 "entendeu: desconhecidas %.0f%%, conclusão %s, "
                 "loss %.2f%s",
                 out->taxa_desconhecidas * 100.0,
                 out->conclusao >= 0.0 ? "medida" : "sem base",
                 out->loss, out->loss_e_proxy ? " (proxy)" : "");
    else if (out->n_lacunas > 0)
        snprintf(out->motivo, sizeof(out->motivo),
                 "não entendeu: conceito faltante '%s' "
                 "(%zu lacuna(s), desconhecidas %.0f%%)",
                 out->lacunas[0], out->n_lacunas,
                 out->taxa_desconhecidas * 100.0);
    else if (!loss_ok)
        snprintf(out->motivo, sizeof(out->motivo),
                 "não entendeu: loss %.2f acima do teto %.2f",
                 out->loss, loss_max);
    else if (!conclusao_ok)
        snprintf(out->motivo, sizeof(out->motivo),
                 "não entendeu: prova de conclusão %.0f%% "
                 "(%zu/%zu)",
                 out->conclusao * 100.0, out->conclusao_acertos,
                 out->conclusao_provas);
    else
        snprintf(out->motivo, sizeof(out->motivo),
                 "não entendeu: desconhecidas %.0f%%",
                 out->taxa_desconhecidas * 100.0);
    return 0;
}

/* Absorve de fato: vocabulário + bigramas + lote contado. */
static void absorver(Aprendizado *a, const char *texto)
{
    aprendizado_semear_frase(a, texto);
    a->n_absorvidos++;
}

static int pendencia_guardar(Aprendizado *a, const char *pessoa,
                             const char *texto,
                             const AprendizadoAvaliacao *av)
{
    const char *dono = pessoa ? pessoa : "";
    for (size_t i = 0; i < a->n_pendencias; i++) {
        if (strcmp(a->pendencias[i].pessoa, dono) == 0 &&
            strcmp(a->pendencias[i].texto, texto) == 0) {
            a->pendencias[i].n_lacunas = av->n_lacunas;
            for (size_t j = 0; j < av->n_lacunas; j++)
                snprintf(a->pendencias[i].lacunas[j],
                         APREND_MAX_PALAVRA, "%s", av->lacunas[j]);
            return 0; /* já pendente: atualiza a lacuna */
        }
    }
    if (a->n_pendencias >= MAX_PENDENCIAS)
        return -1;
    Pendencia *p = &a->pendencias[a->n_pendencias++];
    memset(p, 0, sizeof(*p));
    snprintf(p->pessoa, APREND_MAX_PESSOA, "%s", dono);
    snprintf(p->texto, APREND_MAX_TEXTO, "%s", texto);
    p->n_lacunas = av->n_lacunas;
    for (size_t j = 0; j < av->n_lacunas; j++)
        snprintf(p->lacunas[j], APREND_MAX_PALAVRA, "%s",
                 av->lacunas[j]);
    return 0;
}

AprendizadoResultado aprendizado_receber(
    Aprendizado *a, const char *pessoa, const char *texto,
    const AprendizadoModelo *modelo, AprendizadoAvaliacao *out)
{
    return aprendizado_receber_retreinando(a, pessoa, texto, modelo,
                                           NULL, out, NULL, NULL);
}

AprendizadoResultado aprendizado_receber_retreinando(
    Aprendizado *a, const char *pessoa, const char *texto,
    const AprendizadoModelo *modelo,
    const AprendizadoRetreino *retreino,
    AprendizadoAvaliacao *out,
    double *matriz_antes, double *matriz_depois)
{
    if (!a || !texto)
        return APREND_ERRO;
    AprendizadoAvaliacao av;
    if (aprendizado_avaliar(a, texto, modelo, &av) != 0)
        return APREND_ERRO;
    if (out)
        *out = av;
    if (!av.entendeu) {
        /* Não entendeu: pendência nomeada, NENHUM treino. */
        if (pendencia_guardar(a, pessoa, texto, &av) != 0)
            return APREND_ERRO;
        return APREND_PENDENCIA;
    }
    if (retreino && retreino->matriz && retreino->treinar_lote &&
        retreino->copiar && retreino->restaurar) {
        void *copia = retreino->copiar(retreino->ctx);
        if (!copia)
            return APREND_ERRO;
        double antes = retreino->matriz(retreino->ctx);
        int treinou = retreino->treinar_lote(retreino->ctx, texto);
        double depois = retreino->matriz(retreino->ctx);
        if (matriz_antes) *matriz_antes = antes;
        if (matriz_depois) *matriz_depois = depois;
        if (treinou != 0 ||
            depois < antes - retreino->tolerancia) {
            /* Regrediu (ou falhou): restaura a cópia, descarta
             * o lote, checkpoint anterior continua. */
            retreino->restaurar(retreino->ctx, copia);
            if (retreino->liberar_copia)
                retreino->liberar_copia(retreino->ctx, copia);
            a->n_descartados++;
            return APREND_DESCARTADO_REGRESSAO;
        }
        if (retreino->liberar_copia)
            retreino->liberar_copia(retreino->ctx, copia);
    }
    absorver(a, texto);
    return APREND_ABSORVIDO;
}

size_t aprendizado_revisitar_pendencias(
    Aprendizado *a, const AprendizadoModelo *modelo)
{
    if (!a)
        return 0;
    size_t concluidas = 0;
    size_t i = 0;
    while (i < a->n_pendencias) {
        AprendizadoAvaliacao av;
        a->pendencias[i].visitas++;
        if (aprendizado_avaliar(a, a->pendencias[i].texto, modelo,
                                &av) == 0 && av.entendeu) {
            char texto[APREND_MAX_TEXTO];
            snprintf(texto, sizeof(texto), "%s",
                     a->pendencias[i].texto);
            /* Remove deslocando o resto (ordem preservada). */
            for (size_t j = i + 1; j < a->n_pendencias; j++)
                a->pendencias[j - 1] = a->pendencias[j];
            a->n_pendencias--;
            absorver(a, texto);
            concluidas++;
        } else {
            a->pendencias[i].n_lacunas = av.n_lacunas;
            for (size_t j = 0; j < av.n_lacunas; j++)
                snprintf(a->pendencias[i].lacunas[j],
                         APREND_MAX_PALAVRA, "%s", av.lacunas[j]);
            i++;
        }
    }
    return concluidas;
}

size_t aprendizado_n_pendencias(const Aprendizado *a,
                                const char *pessoa)
{
    if (!a)
        return 0;
    if (!pessoa)
        return a->n_pendencias;
    size_t n = 0;
    for (size_t i = 0; i < a->n_pendencias; i++)
        if (strcmp(a->pendencias[i].pessoa, pessoa) == 0)
            n++;
    return n;
}

size_t aprendizado_n_absorvidos(const Aprendizado *a)
{
    return a ? a->n_absorvidos : 0;
}

size_t aprendizado_n_descartados(const Aprendizado *a)
{
    return a ? a->n_descartados : 0;
}

int aprendizado_resposta_honesta(const Aprendizado *a,
                                 const char *pessoa,
                                 char *out, size_t out_cap)
{
    if (!a || !out || out_cap == 0)
        return -1;
    for (size_t i = 0; i < a->n_pendencias; i++) {
        const Pendencia *p = &a->pendencias[i];
        if (pessoa && strcmp(p->pessoa, pessoa) != 0)
            continue; /* pendência alheia não se revela */
        if (p->n_lacunas > 0)
            snprintf(out, out_cap,
                     "li, mas ainda não entendi a parte de %s; "
                     "guardei pra concluir depois",
                     p->lacunas[0]);
        else
            snprintf(out, out_cap,
                     "li, mas ainda não entendi esse conteúdo; "
                     "guardei pra concluir depois");
        return 0;
    }
    return -1;
}

/* ---- Gavetas por pessoa ---- */
static Pessoa *pessoa_achar(Aprendizado *a, const char *nome,
                            int criar)
{
    if (!nome || !nome[0])
        return NULL;
    for (size_t i = 0; i < a->n_pessoas; i++)
        if (strcmp(a->pessoas[i].nome, nome) == 0)
            return &a->pessoas[i];
    if (!criar || a->n_pessoas >= MAX_PESSOAS)
        return NULL;
    Pessoa *p = &a->pessoas[a->n_pessoas++];
    memset(p, 0, sizeof(*p));
    snprintf(p->nome, APREND_MAX_PESSOA, "%s", nome);
    return p;
}

static const Pessoa *pessoa_consultar(const Aprendizado *a,
                                      const char *nome)
{
    if (!a || !nome)
        return NULL;
    for (size_t i = 0; i < a->n_pessoas; i++)
        if (strcmp(a->pessoas[i].nome, nome) == 0)
            return &a->pessoas[i];
    return NULL;
}

int aprendizado_registrar_fato(Aprendizado *a, const char *pessoa,
                               const char *chave, const char *valor)
{
    if (!a || !chave || !valor)
        return -1;
    Pessoa *p = pessoa_achar(a, pessoa, 1);
    if (!p)
        return -1;
    for (size_t i = 0; i < p->n_fatos; i++) {
        if (strcmp(p->fatos[i].chave, chave) == 0) {
            snprintf(p->fatos[i].valor, MAX_VALOR, "%s", valor);
            return 0;
        }
    }
    if (p->n_fatos >= MAX_FATOS)
        return -1;
    snprintf(p->fatos[p->n_fatos].chave, MAX_CHAVE, "%s", chave);
    snprintf(p->fatos[p->n_fatos].valor, MAX_VALOR, "%s", valor);
    p->n_fatos++;
    return 0;
}

int aprendizado_registrar_episodio(Aprendizado *a,
                                   const char *pessoa,
                                   const char *texto)
{
    if (!a || !texto)
        return -1;
    Pessoa *p = pessoa_achar(a, pessoa, 1);
    if (!p || p->n_episodios >= MAX_EPISODIOS)
        return -1;
    snprintf(p->episodios[p->n_episodios++], APREND_MAX_TEXTO,
             "%s", texto);
    return 0;
}

int aprendizado_consultar_fato(const Aprendizado *a,
                               const char *pessoa,
                               const char *chave,
                               char *out, size_t out_cap)
{
    /* Só a gaveta de quem pergunta. Fato que existe apenas na
     * gaveta de outra pessoa retorna igual a fato inexistente:
     * nem confirma nem nega (privacidade). */
    const Pessoa *p = pessoa_consultar(a, pessoa);
    if (!p || !chave || !out || out_cap == 0)
        return -1;
    for (size_t i = 0; i < p->n_fatos; i++) {
        if (strcmp(p->fatos[i].chave, chave) == 0) {
            snprintf(out, out_cap, "%s", p->fatos[i].valor);
            return 0;
        }
    }
    return -1;
}

size_t aprendizado_buscar_memoria(const Aprendizado *a,
                                  const char *pessoa,
                                  const char *termo)
{
    const Pessoa *p = pessoa_consultar(a, pessoa);
    if (!p || !termo || !termo[0])
        return 0;
    char alvo[APREND_MAX_PALAVRA];
    dobrar_texto(termo, alvo, sizeof(alvo));
    if (!alvo[0])
        return 0;
    size_t achados = 0;
    for (size_t i = 0; i < p->n_episodios; i++) {
        Palavra palavras[MAX_PALAVRAS_TEXTO];
        size_t n = quebrar(p->episodios[i], palavras,
                           MAX_PALAVRAS_TEXTO);
        for (size_t j = 0; j < n; j++)
            if (strcmp(palavras[j].dobrada, alvo) == 0) {
                achados++;
                break;
            }
    }
    for (size_t i = 0; i < p->n_fatos; i++) {
        char valor[APREND_MAX_PALAVRA];
        dobrar_texto(p->fatos[i].valor, valor, sizeof(valor));
        if (strcmp(valor, alvo) == 0)
            achados++;
    }
    return achados;
}

AprendizadoGate aprendizado_gate(const Aprendizado *a,
                                 const char *pessoa,
                                 const char *chave,
                                 const char *valor_proposto)
{
    char valor[MAX_VALOR];
    if (!valor_proposto ||
        aprendizado_consultar_fato(a, pessoa, chave, valor,
                                   sizeof(valor)) != 0)
        return APREND_GATE_NAO_SEI;
    char esperado[MAX_VALOR], proposto[MAX_VALOR];
    /* Comparação dobrada palavra a palavra (acento/caixa não
     * mudam o fato); texto inteiro normalizado por espaços. */
    Palavra pe[32], pp[32];
    size_t ne = quebrar(valor, pe, 32);
    size_t np = quebrar(valor_proposto, pp, 32);
    size_t pos_e = 0, pos_p = 0;
    esperado[0] = proposto[0] = '\0';
    for (size_t i = 0; i < ne && pos_e + 1 < sizeof(esperado); i++) {
        int w = snprintf(esperado + pos_e, sizeof(esperado) - pos_e,
                         "%s ", pe[i].dobrada);
        if (w < 0) break;
        pos_e += (size_t)w < sizeof(esperado) - pos_e
                     ? (size_t)w : sizeof(esperado) - pos_e - 1;
    }
    for (size_t i = 0; i < np && pos_p + 1 < sizeof(proposto); i++) {
        int w = snprintf(proposto + pos_p, sizeof(proposto) - pos_p,
                         "%s ", pp[i].dobrada);
        if (w < 0) break;
        pos_p += (size_t)w < sizeof(proposto) - pos_p
                     ? (size_t)w : sizeof(proposto) - pos_p - 1;
    }
    return strcmp(esperado, proposto) == 0 ? APREND_GATE_CERTO
                                           : APREND_GATE_ERRADO;
}

/* ---- Adaptador AtencaoNet ---- */
static int codificar(const char *texto, int **out_ids,
                     size_t *out_n)
{
    size_t cap = strlen(texto) + 2;
    int *ids = (int *)malloc(cap * sizeof(int));
    if (!ids)
        return -1;
    ids[0] = TOKENIZER_CHAR_BOS_ID;
    int n = tokenizer_encode_char(texto, ids + 1, cap - 2);
    if (n < 0) {
        free(ids);
        return -1;
    }
    ids[1 + n] = TOKENIZER_CHAR_FIM_ID;
    *out_ids = ids;
    *out_n = (size_t)n + 2;
    return 0;
}

static double atencao_matriz(void *ctx)
{
    AprendizadoAtencao *cfg = (AprendizadoAtencao *)ctx;
    if (!cfg->prova)
        return 0.0; /* sem prova: matriz neutra declarada */
    int *ids = NULL;
    size_t n = 0;
    if (codificar(cfg->prova, &ids, &n) != 0)
        return -1e9;
    double perda = atn_perda(cfg->net, ids, n);
    free(ids);
    return perda < 0.0 ? -1e9 : -perda;
}

static int atencao_treinar(void *ctx, const char *texto)
{
    AprendizadoAtencao *cfg = (AprendizadoAtencao *)ctx;
    int *ids = NULL;
    size_t n = 0;
    if (codificar(texto, &ids, &n) != 0)
        return -1;
    int epocas = cfg->epocas > 0 ? cfg->epocas : 3;
    double lr = cfg->lr > 0.0 ? cfg->lr : 0.001;
    double perda = atn_treinar_fluxo(cfg->net, ids, n, epocas, lr);
    free(ids);
    return perda < 0.0 ? -1 : 0;
}

static void *atencao_copiar(void *ctx)
{
    AprendizadoAtencao *cfg = (AprendizadoAtencao *)ctx;
    size_t bytes = atn_n_params(cfg->net) * sizeof(float);
    float *copia = (float *)malloc(bytes);
    if (copia)
        memcpy(copia, atn_params(cfg->net), bytes);
    return copia;
}

static void atencao_restaurar(void *ctx, void *copia)
{
    AprendizadoAtencao *cfg = (AprendizadoAtencao *)ctx;
    size_t bytes = atn_n_params(cfg->net) * sizeof(float);
    memcpy(atn_params(cfg->net), copia, bytes);
    /* Adam do lote descartado junto: retomar treino recomeça o
     * otimizador (mesma regra da carga de checkpoint). */
    free(cfg->net->adam_m);
    free(cfg->net->adam_v);
    cfg->net->adam_m = cfg->net->adam_v = NULL;
    cfg->net->adam_t = 0;
}

static void atencao_liberar(void *ctx, void *copia)
{
    (void)ctx;
    free(copia);
}

int aprendizado_retreino_atencao(AprendizadoAtencao *cfg,
                                 AprendizadoRetreino *out)
{
    if (!cfg || !cfg->net || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    out->ctx = cfg;
    out->matriz = atencao_matriz;
    out->treinar_lote = atencao_treinar;
    out->copiar = atencao_copiar;
    out->restaurar = atencao_restaurar;
    out->liberar_copia = atencao_liberar;
    out->tolerancia = 0.0;
    return 0;
}

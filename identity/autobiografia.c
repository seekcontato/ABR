/* ABR — Artificial Brain Runtime
 * identity/autobiografia.c — Memória autobiográfica sobre o
 * hipocampo real (portado da v1.0.0 local em 2026-12-13,
 * adaptado; ver autobiografia.h)
 *
 * Contagem e recuperação dos episódios do anel do hipocampo
 * (cognition/cerebro_humano.h), ordenados por tick. Nada aqui
 * inventa: o resumo só repete o que está registrado.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "autobiografia.h"

/* Episódio sensorial da VM: a resposta gravada pelo tick da VM
 * começa assim (vm/vm.c). É metadado de origem, não conversa. */
#define BIO_PREFIX_SENSORIAL "episodio de "

/* Palavras sem tema próprio: não entram na contagem de temas
 * recorrentes. */
static const char *BIO_STOPWORDS[] = {
    "o", "a", "os", "as", "um", "uma", "de", "do", "da", "dos",
    "das", "e", "é", "em", "no", "na", "nos", "nas", "por",
    "para", "com", "se", "que", "ao", "aos", "ou", "mas", "já",
    "há", "lhe", "me", "te", "este", "esta", "isto", "isso",
    "esse", "essa", "não", "nao", "sim", "eu", "ele", "ela",
    "você", "voce", "está", "esta", "são", "sao", "ser", "ter",
    "como", "quando", "onde", "porque", "mais", "muito",
    "bem", "senhor", "abr", "episodio", "via", "plugin", NULL
};

static int is_word_byte(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c >= 0x80;
}

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2). */
static char *lower_dup_local(const char *s)
{
    size_t i, len;
    char *out;
    if (!s)
        return NULL;
    len = strlen(s);
    out = (char *)malloc(len + 1);
    if (!out)
        return NULL;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') {
            out[i] = (char)(c + ('a' - 'A'));
        } else if (c == 0xC3 && i + 1 < len) {
            unsigned char c2 = (unsigned char)s[i + 1];
            if (c2 >= 0x80 && c2 <= 0x9E && c2 != 0x97) {
                out[i] = (char)c;
                out[i + 1] = (char)(c2 + 0x20);
                i++;
            } else {
                out[i] = (char)c;
            }
        } else {
            out[i] = (char)c;
        }
    }
    out[len] = '\0';
    return out;
}

static int eh_stopword(const char *palavra)
{
    int i;
    for (i = 0; BIO_STOPWORDS[i]; i++) {
        if (strcmp(palavra, BIO_STOPWORDS[i]) == 0)
            return 1;
    }
    return 0;
}

/* Índices dos episódios do anel em ordem de tick (mais antigo
 * primeiro): o anel substitui o mais velho, então a ordem na
 * memória não é a ordem da história. Retorna quantos há. */
static size_t ordem_episodios(const CerebroHumano *ch,
                              size_t *idx, size_t max_idx)
{
    size_t n = 0, i, j;
    if (!ch)
        return 0;
    for (i = 0; i < ch->hip.n && i < CH_MAX_EPISODIOS && n < max_idx;
         i++) {
        if (ch->hip.eps[i].fala[0] == '\0' &&
            ch->hip.eps[i].resposta[0] == '\0')
            continue;
        idx[n++] = i;
    }
    /* Ordenação simples por tick (anel de no máximo 256). */
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (ch->hip.eps[idx[j]].tick < ch->hip.eps[idx[i]].tick) {
                size_t tmp = idx[i];
                idx[i] = idx[j];
                idx[j] = tmp;
            }
        }
    }
    return n;
}

/* "fala -> resposta" truncado para o resumo. */
static void formatar_episodio(const ChEpisodio *ep, char *out,
                              size_t out_size)
{
    snprintf(out, out_size, "%s -> %s", ep->fala, ep->resposta);
}

/* Conta uma palavra nos temas (empate mantém a ordem de
 * aparição — a ordenação final é estável). Como na v1.0.0, só
 * os BIO_TOP_MAX primeiros temas distintos são acompanhados:
 * tema que aparece tarde demais não entra na lista. */
static void contar_tema(BioResumo *r, const char *palavra, size_t len)
{
    char dobrada[BIO_WORD_MAX];
    size_t i;
    if (len < 3 || len >= sizeof(dobrada))
        return;
    memcpy(dobrada, palavra, len);
    dobrada[len] = '\0';
    {
        char *dob = lower_dup_local(dobrada);
        if (!dob)
            return;
        snprintf(dobrada, sizeof(dobrada), "%s", dob);
        free(dob);
    }
    if (eh_stopword(dobrada))
        return;
    for (i = 0; i < r->n_temas; i++) {
        if (strcmp(r->temas[i].word, dobrada) == 0) {
            r->temas[i].count++;
            return;
        }
    }
    if (r->n_temas < BIO_TOP_MAX) {
        snprintf(r->temas[r->n_temas].word,
                 sizeof(r->temas[r->n_temas].word), "%s", dobrada);
        r->temas[r->n_temas].count = 1;
        r->n_temas++;
    }
}

static void contar_temas_texto(BioResumo *r, const char *texto)
{
    size_t pos = 0, len = strlen(texto);
    while (pos < len) {
        size_t inicio, wlen = 0;
        if (!is_word_byte((unsigned char)texto[pos])) {
            pos++;
            continue;
        }
        inicio = pos;
        while (pos < len && is_word_byte((unsigned char)texto[pos])) {
            pos++;
            wlen++;
        }
        contar_tema(r, texto + inicio, wlen);
    }
}

static void ordenar_temas(BioResumo *r)
{
    size_t i, j;
    for (i = 0; i < r->n_temas; i++) {
        for (j = i + 1; j < r->n_temas; j++) {
            if (r->temas[j].count > r->temas[i].count) {
                BioTema tmp = r->temas[i];
                r->temas[i] = r->temas[j];
                r->temas[j] = tmp;
            }
        }
    }
}

int bio_contar_log(const char *log_path)
{
    FILE *f;
    char linha[2048];
    int n = 0;
    if (!log_path)
        return -1;
    f = fopen(log_path, "rb");
    if (!f)
        return -1;
    while (fgets(linha, sizeof(linha), f)) {
        if (strncmp(linha, "Senhor: ", 8) == 0)
            n++;
    }
    fclose(f);
    return n;
}

size_t bio_resumo(const CerebroHumano *ch, const char *log_path,
                  BioResumo *out)
{
    size_t idx[CH_MAX_EPISODIOS];
    size_t n_ep, i;
    int n_log;
    double soma_sal = 0.0;
    if (!ch || !out)
        return 0;
    memset(out, 0, sizeof(*out));
    n_ep = ordem_episodios(ch, idx, CH_MAX_EPISODIOS);
    out->n_episodios = n_ep;
    for (i = 0; i < n_ep; i++) {
        const ChEpisodio *ep = &ch->hip.eps[idx[i]];
        if (strncmp(ep->resposta, BIO_PREFIX_SENSORIAL,
                    strlen(BIO_PREFIX_SENSORIAL)) == 0)
            out->n_sensoriais++;
        else
            out->n_conversas++;
        soma_sal += ep->saliencia;
        if (i == 0)
            formatar_episodio(ep, out->primeiro, sizeof(out->primeiro));
        formatar_episodio(ep, out->ultimo, sizeof(out->ultimo));
        contar_temas_texto(out, ep->fala);
        contar_temas_texto(out, ep->resposta);
    }
    if (n_ep > 0)
        out->saliencia_media = soma_sal / (double)n_ep;
    ordenar_temas(out);
    n_log = bio_contar_log(log_path);
    if (n_log >= 0) {
        out->log_lido = 1;
        out->n_turnos_log = (size_t)n_log;
    }
    return n_ep;
}

void bio_definir_vm(BioResumo *r, size_t n_associacoes,
                    const char *de, const char *para, double peso)
{
    if (!r)
        return;
    r->n_associacoes_vm = n_associacoes;
    snprintf(r->assoc_forte_de, sizeof(r->assoc_forte_de), "%s",
             de ? de : "");
    snprintf(r->assoc_forte_para, sizeof(r->assoc_forte_para), "%s",
             para ? para : "");
    r->assoc_forte_peso = peso;
}

int bio_texto(const BioResumo *r, char *out, size_t out_size)
{
    size_t pos = 0, i;
    int n;
    if (!r || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    if (r->n_episodios == 0) {
        n = snprintf(out, out_size,
                     "Não tenho episódios registrados no hipocampo "
                     "ainda — não há nada para lembrar.");
        if (n < 0 || (size_t)n >= out_size)
            return -1;
        pos = (size_t)n;
    } else {
        n = snprintf(out + pos, out_size - pos,
                     "No meu hipocampo há %d episódio(s) registrado(s) "
                     "(%d de conversa",
                     (int)r->n_episodios, (int)r->n_conversas);
        if (n < 0 || (size_t)n >= out_size - pos)
            return -1;
        pos += (size_t)n;
        if (r->n_sensoriais > 0) {
            n = snprintf(out + pos, out_size - pos,
                         ", %d sensoriais da VM",
                         (int)r->n_sensoriais);
            if (n < 0 || (size_t)n >= out_size - pos)
                return -1;
            pos += (size_t)n;
        }
        n = snprintf(out + pos, out_size - pos,
                     "; o anel guarda os %d mais recentes). "
                     "O primeiro registrado foi '%s'. "
                     "O último foi '%s'.",
                     CH_MAX_EPISODIOS, r->primeiro, r->ultimo);
        if (n < 0 || (size_t)n >= out_size - pos)
            return -1;
        pos += (size_t)n;
        if (r->n_temas > 0) {
            n = snprintf(out + pos, out_size - pos,
                         " Os temas mais frequentes foram: ");
            if (n < 0 || (size_t)n >= out_size - pos)
                return -1;
            pos += (size_t)n;
            for (i = 0; i < r->n_temas; i++) {
                n = snprintf(out + pos, out_size - pos, "%s%s (%d)",
                             i ? ", " : "", r->temas[i].word,
                             (int)r->temas[i].count);
                if (n < 0 || (size_t)n >= out_size - pos)
                    return -1;
                pos += (size_t)n;
            }
            n = snprintf(out + pos, out_size - pos, ".");
            if (n < 0 || (size_t)n >= out_size - pos)
                return -1;
            pos += (size_t)n;
        }
    }
    if (r->n_associacoes_vm > 0) {
        if (r->assoc_forte_de[0] != '\0')
            n = snprintf(out + pos, out_size - pos,
                         " Na VM, aprendi %d associação(ões); a mais "
                         "forte é %s -> %s (peso %.2f).",
                         (int)r->n_associacoes_vm, r->assoc_forte_de,
                         r->assoc_forte_para, r->assoc_forte_peso);
        else
            n = snprintf(out + pos, out_size - pos,
                         " Na VM, aprendi %d associação(ões).",
                         (int)r->n_associacoes_vm);
        if (n < 0 || (size_t)n >= out_size - pos)
            return -1;
        pos += (size_t)n;
    }
    if (r->log_lido && r->n_turnos_log > 0) {
        n = snprintf(out + pos, out_size - pos,
                     " No log de conversas, há %d falas do Senhor "
                     "registradas.",
                     (int)r->n_turnos_log);
        if (n < 0 || (size_t)n >= out_size - pos)
            return -1;
        pos += (size_t)n;
    }
    return 0;
}

int bio_lembra(const CerebroHumano *ch, const char *tema,
               char *out, size_t out_size)
{
    char *tema_dobrado = NULL;
    size_t idx[CH_MAX_EPISODIOS];
    size_t n_ep, i, achados = 0, listados = 0, pos = 0;
    int n;
    if (!ch || !tema || !tema[0] || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    tema_dobrado = lower_dup_local(tema);
    if (!tema_dobrado)
        return -1;
    n_ep = ordem_episodios(ch, idx, CH_MAX_EPISODIOS);
    for (i = 0; i < n_ep; i++) {
        const ChEpisodio *ep = &ch->hip.eps[idx[i]];
        char junto[BIO_EP_MAX + 256];
        char *dobrado;
        formatar_episodio(ep, junto, sizeof(junto));
        dobrado = lower_dup_local(junto);
        if (!dobrado)
            continue;
        if (strstr(dobrado, tema_dobrado) != NULL)
            achados++;
        free(dobrado);
    }
    if (achados == 0) {
        n = snprintf(out, out_size,
                     "Não lembro de nada sobre '%s' no hipocampo.",
                     tema);
        free(tema_dobrado);
        return (n < 0 || (size_t)n >= out_size) ? -1 : 0;
    }
    n = snprintf(out, out_size,
                 "Sobre '%s', eu lembro de %d episódio(s) no "
                 "hipocampo: ",
                 tema, (int)achados);
    if (n < 0 || (size_t)n >= out_size) {
        free(tema_dobrado);
        return -1;
    }
    pos = (size_t)n;
    for (i = 0; i < n_ep && listados < BIO_LEMBRA_MAX; i++) {
        const ChEpisodio *ep = &ch->hip.eps[idx[i]];
        char junto[BIO_EP_MAX + 256];
        char *dobrado;
        formatar_episodio(ep, junto, sizeof(junto));
        dobrado = lower_dup_local(junto);
        if (!dobrado)
            continue;
        if (strstr(dobrado, tema_dobrado) != NULL) {
            listados++;
            n = snprintf(out + pos, out_size - pos, "%s'%s'",
                         listados > 1 ? "; " : "", junto);
            free(dobrado);
            if (n < 0 || (size_t)n >= out_size - pos)
                break;
            pos += (size_t)n;
        } else {
            free(dobrado);
        }
    }
    free(tema_dobrado);
    n = snprintf(out + pos, out_size - pos, ".");
    if (n < 0 || (size_t)n >= out_size - pos)
        return -1;
    return (int)achados;
}

/* Tira os espaços e a pontuação final de um tema extraído. */
static void aparar_tema(char *s)
{
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '?' || s[len - 1] == '.' ||
                       s[len - 1] == '!'))
        s[--len] = '\0';
    while (*s == ' ' || *s == '\t')
        memmove(s, s + 1, strlen(s));
}

int bio_eh_pergunta(const char *fala, char *tema, size_t tema_size)
{
    char *dobrada;
    int tipo = 0;
    if (!fala || !tema || tema_size == 0)
        return 0;
    tema[0] = '\0';
    dobrada = lower_dup_local(fala);
    if (!dobrada)
        return 0;

    /* Resumo: pergunta sobre a própria história, sem tema. */
    if (strstr(dobrada, "lembra de mim") != NULL ||
        strstr(dobrada, "lembra da gente") != NULL ||
        strstr(dobrada, "a gente já conversou") != NULL ||
        strstr(dobrada, "a gente ja conversou") != NULL ||
        strstr(dobrada, "a gente conversou") != NULL ||
        strstr(dobrada, "que a gente conversou") != NULL ||
        strstr(dobrada, "sua autobiografia") != NULL ||
        strstr(dobrada, "sua história") != NULL ||
        strstr(dobrada, "sua historia") != NULL) {
        tipo = 2;
    } else if (strstr(dobrada, "lembra de ") != NULL ||
               strstr(dobrada, "lembra do ") != NULL ||
               strstr(dobrada, "lembra da ") != NULL) {
        /* Tema: o que vem depois de "lembra de/do/da". */
        const char *p = strstr(dobrada, "lembra de ");
        size_t off = 10;
        if (!p) {
            p = strstr(dobrada, "lembra do ");
            off = 10;
        }
        if (!p) {
            p = strstr(dobrada, "lembra da ");
            off = 10;
        }
        if (p) {
            snprintf(tema, tema_size, "%s", p + off);
            aparar_tema(tema);
            /* "mim" é resumo, não tema; artigo solto não é tema. */
            if (strcmp(tema, "mim") == 0 || tema[0] == '\0')
                tipo = 2;
            else
                tipo = 1;
        }
    } else if (strstr(dobrada, "o que você lembra") != NULL ||
               strstr(dobrada, "o que voce lembra") != NULL) {
        /* "o que você lembra?" — sem "de", é o resumo. */
        tipo = 2;
    }
    free(dobrada);
    return tipo;
}

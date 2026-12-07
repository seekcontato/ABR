/* ABR — Artificial Brain Runtime
 * mental/environment.c — Ambiente mental (PLANO.md §9, etapa 11)
 *
 * A avaliação de hipóteses (ver environment.h e MODELO.md §18.3):
 * regras simples e documentadas, sem julgamento de verdade — o
 * ambiente só confere o que dá para conferir com a base:
 *
 *   usa_fatos      — o texto contém o nome do conceito ou uma
 *                    palavra (3+ bytes) da definição, das
 *                    propriedades ou das relações dele;
 *   sem_contradição — o texto não diz "<nome> é <categoria de
 *                    outro conceito>" (ex.: "a Terra é uma
 *                    estrela" contradiz a base, porque Estrela é
 *                    a categoria do Sol);
 *   confiança_ok   — a confiança da fonte passou do mínimo
 *                    (0.5 estrito, 0.4 conversa livre);
 *   não_vazio      — o texto tem ao menos uma palavra.
 *
 * Fato da base é sempre aceito (nota 1.0). Uma pergunta sobre algo
 * que não existe na base nunca passa (não há fato para conferir).
 * Conversa livre sem afirmação sobre conceito usa a regra leve:
 * basta não estar vazia e ter confiança suficiente.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "environment.h"

/* ---------------- dobra (minúsculas) ---------------- */

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2). */
static char *lower_dup(const char *s)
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

/* 1 se `a` e `b` são iguais sem diferenciar maiúsculas/minúsculas
 * e acentos. */
static int folded_equal(const char *a, const char *b)
{
    char *la, *lb;
    int eq;
    if (!a || !b)
        return 0;
    la = lower_dup(a);
    lb = lower_dup(b);
    if (!la || !lb) {
        free(la);
        free(lb);
        return 0;
    }
    eq = strcmp(la, lb) == 0;
    free(la);
    free(lb);
    return eq;
}

/* ---------------- utilitários de texto ---------------- */

/* 1 se `c` é separador de palavra (espaço ou pontuação). */
static int is_sep(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
           c == '.' || c == ',' || c == ';' || c == ':' ||
           c == '?' || c == '!' || c == '"' || c == '\'' ||
           c == '(' || c == ')';
}

/* 1 se o texto tem ao menos uma palavra (letra, dígito ou byte
 * >= 0x80 — parte de um caractere UTF-8). */
static int has_word(const char *s)
{
    size_t i;
    if (!s)
        return 0;
    for (i = 0; s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c >= 0x80)
            return 1;
    }
    return 0;
}

/* 1 se alguma palavra (3+ bytes) de `fonte` aparece em
 * `folded_text` (já dobrado). As palavras são separadas por
 * espaço/pontuação; palavras curtas demais não contam (artigos e
 * preposições batem em tudo). */
static int any_fact_word_in(const char *fonte, const char *folded_text)
{
    size_t i = 0, len;
    if (!fonte || !folded_text)
        return 0;
    len = strlen(fonte);
    while (i < len) {
        size_t wlen = 0, j;
        char word[128];
        char *lw;
        int found;
        while (i < len && is_sep((unsigned char)fonte[i]))
            i++;
        while (i < len && !is_sep((unsigned char)fonte[i]) && wlen < 127)
            word[wlen++] = fonte[i++];
        word[wlen] = '\0';
        if (wlen < 3)
            continue;
        lw = lower_dup(word);
        if (!lw)
            continue;
        found = strstr(folded_text, lw) != NULL;
        free(lw);
        if (found)
            return 1;
        /* A palavra pode estar partida no fim do buffer de 127
         * bytes; avança o resto dela. */
        for (j = i; j < len && !is_sep((unsigned char)fonte[j]); j++)
            ;
        i = j;
    }
    return 0;
}

/* ---------------- usa_fatos ---------------- */

/* 1 se o texto (já dobrado) usa fatos do conceito: contém o nome
 * dele ou uma palavra (3+ bytes) da definição, das propriedades
 * ou das relações. */
static int uses_facts(const Concept *c, const char *folded_text)
{
    size_t i;
    char *lname;
    int found;
    if (!c || !folded_text)
        return 0;
    lname = lower_dup(c->name);
    if (!lname)
        return 0;
    found = strstr(folded_text, lname) != NULL;
    free(lname);
    if (found)
        return 1;
    if (c->definition && any_fact_word_in(c->definition, folded_text))
        return 1;
    for (i = 0; i < c->n_properties; i++) {
        if (any_fact_word_in(c->properties[i], folded_text))
            return 1;
    }
    for (i = 0; i < c->n_relations; i++) {
        char *lr = lower_dup(c->relations[i]);
        if (!lr)
            continue;
        found = strlen(lr) >= 3 && strstr(folded_text, lr) != NULL;
        free(lr);
        if (found)
            return 1;
    }
    return 0;
}

/* Primeiro conceito cujo nome aparece no texto dobrado (ou NULL).
 * É o conceito sobre o qual a hipótese está afirmando algo. */
static const Concept *mentioned_concept(const KnowledgeBase *kb,
                                        const char *folded_text)
{
    size_t i;
    if (!kb || !folded_text)
        return NULL;
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *c = &kb->concepts[i];
        char *lname = lower_dup(c->name);
        int found = 0;
        if (!lname)
            continue;
        found = strstr(folded_text, lname) != NULL;
        free(lname);
        if (found)
            return c;
    }
    return NULL;
}

/* ---------------- contradição ---------------- */

/* Artigos e preposições que podem ficar entre "é" e a categoria
 * ("a Terra é *uma* estrela", "o Sol é *o* centro..."). */
static const char *MENT_ARTICLES[] = {
    "um", "uma", "o", "a", "os", "as", "de", "do", "da", "dos", "das",
    NULL
};

/* Lê a próxima palavra de `p` (dobrada) em `word` (até 63 bytes)
 * e devolve o ponteiro depois dela (ou NULL se não há palavra). */
static const char *next_word(const char *p, char *word, size_t word_size)
{
    size_t wlen = 0;
    if (!p || !word || word_size == 0)
        return NULL;
    while (*p && is_sep((unsigned char)*p))
        p++;
    if (!*p)
        return NULL;
    while (*p && !is_sep((unsigned char)*p) && wlen + 1 < word_size)
        word[wlen++] = *p++;
    word[wlen] = '\0';
    return p;
}

/* 1 se o texto (já dobrado) diz "<nome> é <categoria de outro
 * conceito>" — ex.: "a terra é uma estrela" (Estrela é a
 * categoria do Sol, não da Terra). Escreve a categoria errada em
 * `wrong_cat` (até 63 bytes) quando acha. A checagem é estreita
 * por desenho: só o padrão "é <artigo?> <palavra>" depois do nome
 * do conceito, e só contra categorias que existem na base. */
static int has_contradiction(const KnowledgeBase *kb,
                             const char *folded_text, char *wrong_cat,
                             size_t wrong_cat_size)
{
    size_t i, j;
    if (!kb || !folded_text)
        return 0;
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *c = &kb->concepts[i];
        char *lname = lower_dup(c->name);
        const char *pos;
        if (!lname)
            continue;
        pos = folded_text;
        while ((pos = strstr(pos, lname)) != NULL) {
            const char *p = pos + strlen(lname);
            /* " é " — espaço + é (0xC3 0xA9) + espaço. */
            if (p[0] == ' ' && (unsigned char)p[1] == 0xC3 &&
                (unsigned char)p[2] == 0xA9 && p[3] == ' ') {
                char word[64];
                const char *q = p + 4;
                int contradiz = 0;
                word[0] = '\0';
                /* Pula artigos ("uma estrela", "o centro"). */
                for (;;) {
                    const char *nq;
                    int is_article = 0;
                    size_t k;
                    nq = next_word(q, word, sizeof(word));
                    if (!nq) {
                        word[0] = '\0';
                        break;
                    }
                    for (k = 0; MENT_ARTICLES[k]; k++) {
                        if (strcmp(word, MENT_ARTICLES[k]) == 0) {
                            is_article = 1;
                            break;
                        }
                    }
                    if (!is_article)
                        break;
                    q = nq;
                }
                if (word[0] != '\0') {
                    /* A categoria do próprio conceito não é
                     * contradição — é fato ("a Terra é um planeta",
                     * e Planeta é a categoria da Terra, mesmo que
                     * Marte também seja Planeta). */
                    if (c->category && folded_equal(word, c->category))
                        contradiz = 0;
                    else {
                        for (j = 0; j < kb->n_concepts; j++) {
                            const Concept *d = &kb->concepts[j];
                            if (d == c || !d->category)
                                continue;
                            if (folded_equal(word, d->category)) {
                                contradiz = 1;
                                break;
                            }
                        }
                    }
                }
                if (contradiz) {
                    if (wrong_cat && wrong_cat_size > 0)
                        snprintf(wrong_cat, wrong_cat_size, "%s", word);
                    free(lname);
                    return 1;
                }
            }
            pos += strlen(lname);
        }
        free(lname);
    }
    return 0;
}

/* ---------------- API ---------------- */

const char *ment_state_name(MentState state)
{
    switch (state) {
    case MENT_CALMO: return "calmo";
    case MENT_CURIOSO: return "curioso";
    case MENT_INSEGURO: return "inseguro";
    default: return "confuso";
    }
}

const char *ment_hyp_kind_name(MentHypKind kind)
{
    switch (kind) {
    case MENT_HIP_FATO: return "fato";
    case MENT_HIP_INFERENCIA: return "inferência";
    default: return "modelo";
    }
}

MentState ment_state_for(double confidence, int n_rejected,
                         int used_inference, int accepted_any)
{
    if (!accepted_any)
        return MENT_CONFUSO;
    if (n_rejected > 0)
        return MENT_INSEGURO;
    if (used_inference || confidence < 0.9)
        return MENT_CURIOSO;
    return MENT_CALMO;
}

int ment_eval_hypothesis(const KnowledgeBase *kb,
                         const Concept *target,
                         const char *target_name,
                         const char *text, double confidence,
                         MentHypKind kind, MentEval *eval)
{
    char *folded = NULL;
    const Concept *ref = NULL;
    char wrong_cat[64] = "";
    int light = 0;
    double score;

    if (!eval)
        return 0;
    memset(eval, 0, sizeof(*eval));
    eval->score = 0.0;
    eval->accepted = 0;
    eval->sem_contradicao = 1;

    if (!text)
        text = "";

    /* Fato da base é sempre aceito: ele veio da base, não foi
     * inventado. */
    if (kind == MENT_HIP_FATO) {
        eval->score = 1.0;
        eval->accepted = 1;
        eval->usa_fatos = 1;
        eval->sem_contradicao = 1;
        eval->confianca_ok = 1;
        eval->nao_vazio = has_word(text) ? 1 : 0;
        snprintf(eval->motivo, sizeof(eval->motivo),
                 "fato da base — confiável");
        return 1;
    }

    eval->nao_vazio = has_word(text) ? 1 : 0;
    folded = lower_dup(text);
    if (!folded) {
        snprintf(eval->motivo, sizeof(eval->motivo),
                 "rejeitada: sem memória para avaliar");
        return 0;
    }

    /* Sobre o que a hipótese afirma? O conceito perguntado. Se a
     * pergunta foi sobre algo que não existe na base, nenhuma
     * frase sobre outra coisa responde — usa_fatos é 0. Só na
     * conversa livre (sem alvo perguntado) vale procurar o
     * conceito mencionado no texto. */
    if (target) {
        ref = target;
        eval->usa_fatos = uses_facts(ref, folded) ? 1 : 0;
    } else if (target_name && target_name[0]) {
        /* Perguntou por algo que não existe na base: não há fato
         * para conferir — gerar seria inventar. */
        eval->usa_fatos = 0;
    } else {
        ref = mentioned_concept(kb, folded);
        if (ref) {
            eval->usa_fatos = uses_facts(ref, folded) ? 1 : 0;
        } else {
            /* Conversa livre sem afirmação sobre conceito: não há
             * fato para conferir — vale a regra leve. */
            light = 1;
            eval->usa_fatos = 1;
        }
    }

    if (kb && has_contradiction(kb, folded, wrong_cat, sizeof(wrong_cat)))
        eval->sem_contradicao = 0;

    eval->confianca_ok =
        confidence >= (light ? MENT_MIN_CONF_LIGHT : MENT_MIN_CONF)
        ? 1 : 0;

    score = 0.5;
    if (eval->usa_fatos)
        score += 0.25;
    if (eval->confianca_ok)
        score += 0.15;
    if (!eval->sem_contradicao)
        score -= 0.5;
    if (!eval->nao_vazio)
        score -= 0.3;
    if (score < 0.0)
        score = 0.0;
    if (score > 1.0)
        score = 1.0;
    eval->score = score;

    if (eval->nao_vazio && eval->sem_contradicao &&
        eval->usa_fatos && eval->confianca_ok &&
        score >= MENT_ACCEPT_SCORE) {
        eval->accepted = 1;
        if (light) {
            snprintf(eval->motivo, sizeof(eval->motivo),
                     "aceita: conversa livre, sem afirmação sobre conceito (nota %.2f)",
                     score);
        } else {
            snprintf(eval->motivo, sizeof(eval->motivo),
                     "aceita: usa fatos, sem contradição (nota %.2f)",
                     score);
        }
    } else if (!eval->nao_vazio) {
        snprintf(eval->motivo, sizeof(eval->motivo),
                 "rejeitada: vazia");
    } else if (!eval->sem_contradicao) {
        snprintf(eval->motivo, sizeof(eval->motivo),
                 "rejeitada: contradiz a base ('%s')", wrong_cat);
    } else if (!eval->usa_fatos) {
        snprintf(eval->motivo, sizeof(eval->motivo),
                 "rejeitada: não usa fatos da base");
    } else if (!eval->confianca_ok) {
        snprintf(eval->motivo, sizeof(eval->motivo),
                 "rejeitada: confiança %.2f abaixo do mínimo",
                 confidence);
    } else {
        snprintf(eval->motivo, sizeof(eval->motivo),
                 "rejeitada: nota %.2f abaixo de %.2f",
                 score, MENT_ACCEPT_SCORE);
    }

    free(folded);
    return eval->accepted;
}

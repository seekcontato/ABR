/* ABR — Artificial Brain Runtime
 * cognition/reasoning.c — Inferências (PLANO.md §8, etapa 10)
 *
 * Ver reasoning.h e MODELO.md §16.4 para as regras: R1
 * (propriedade transitiva por relação, confiança 0.5) e R5
 * (menção na definição, confiança 0.7).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "reasoning.h"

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

/* 1 se o conceito tem a relação (sem diferenciar maiúsculas/
 * minúsculas e acentos). */
static int has_relation(const Concept *c, const char *name)
{
    size_t i;
    if (!c || !name)
        return 0;
    for (i = 0; i < c->n_relations; i++) {
        if (folded_equal(c->relations[i], name))
            return 1;
    }
    return 0;
}
static int lower_contains(const char *palheiro, const char *agulha)
{
    char *lh, *la;
    int found;
    if (!palheiro || !agulha)
        return 0;
    lh = lower_dup(palheiro);
    la = lower_dup(agulha);
    if (!lh || !la) {
        free(lh);
        free(la);
        return 0;
    }
    found = strstr(lh, la) != NULL;
    free(lh);
    free(la);
    return found;
}

/* 1 se o conceito já tem a propriedade (sem diferenciar
 * maiúsculas/minúsculas e acentos). */
static int has_property(const Concept *c, const char *prop)
{
    size_t i;
    char *lp, *lc;
    int found = 0;
    if (!c || !prop)
        return 0;
    lp = lower_dup(prop);
    if (!lp)
        return 0;
    for (i = 0; i < c->n_properties; i++) {
        lc = lower_dup(c->properties[i]);
        if (lc && strcmp(lc, lp) == 0)
            found = 1;
        free(lc);
        if (found)
            break;
    }
    free(lp);
    return found;
}

/* Adiciona um pensamento de inferência a `out`. Retorna 1 se
 * adicionou. */
static int add_inference(CogThought *out, size_t *n, size_t max_out,
                         double confidence, const char *fmt,
                         const char *a, const char *b, const char *d)
{
    if (*n >= max_out)
        return 0;
    out[*n].kind = COG_PENS_INFERENCIA;
    out[*n].confidence = confidence;
    if (d)
        snprintf(out[*n].text, sizeof(out[*n].text), fmt, a, b, d);
    else if (b)
        snprintf(out[*n].text, sizeof(out[*n].text), fmt, a, b);
    else
        snprintf(out[*n].text, sizeof(out[*n].text), fmt, a);
    (*n)++;
    return 1;
}

size_t cog_infer(const KnowledgeBase *kb, const Concept *c,
                 CogThought *out, size_t max_out)
{
    size_t n = 0, i, j;
    if (!kb || !c || !out || max_out == 0)
        return 0;

    /* R1: propriedade transitiva por relação. */
    for (i = 0; i < c->n_relations; i++) {
        const Concept *b = kb_find((KnowledgeBase *)kb, c->relations[i]);
        if (!b)
            continue;
        for (j = 0; j < b->n_properties; j++) {
            /* Propriedade que A já tem é fato, não inferência. */
            if (has_property(c, b->properties[j]))
                continue;
            add_inference(out, &n, max_out, 0.5,
                          "%s se relaciona com %s (por meio de %s)",
                          c->name, b->properties[j], b->name);
            if (n >= max_out)
                return n;
        }
    }

    /* R2: categoria compartilhada. */
    if (c->category) {
        for (i = 0; i < kb->n_concepts; i++) {
            const Concept *b = &kb->concepts[i];
            if (b == c || !b->category)
                continue;
            if (folded_equal(b->category, c->category)) {
                add_inference(out, &n, max_out, 0.6,
                              "%s e %s são da mesma categoria (%s)",
                              c->name, b->name, c->category);
                if (n >= max_out)
                    return n;
            }
        }
    }

    /* R3: relação reversa como fato — B relaciona A, então A
     * relaciona B (a relação está escrita na base, por isso a
     * confiança é a maior entre as inferências). */
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *b = &kb->concepts[i];
        if (b == c)
            continue;
        if (has_relation(b, c->name)) {
            /* Quatro nomes no texto — monta antes, porque
             * add_inference só aceita três argumentos. */
            char texto[512];
            snprintf(texto, sizeof(texto),
                     "%s se relaciona com %s (%s também se relaciona com %s)",
                     c->name, b->name, b->name, c->name);
            add_inference(out, &n, max_out, 0.8, "%s", texto, NULL, NULL);
            if (n >= max_out)
                return n;
        }
    }

    /* R4: propriedade comum. */
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *b = &kb->concepts[i];
        size_t k;
        if (b == c)
            continue;
        for (k = 0; k < b->n_properties; k++) {
            if (has_property(c, b->properties[k])) {
                add_inference(out, &n, max_out, 0.6,
                              "%s e %s têm %s em comum",
                              c->name, b->name, b->properties[k]);
                if (n >= max_out)
                    return n;
            }
        }
    }

    /* R5: menção na definição de outro conceito. */
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *d = &kb->concepts[i];
        if (d == c || !d->definition)
            continue;
        if (lower_contains(d->definition, c->name)) {
            add_inference(out, &n, max_out, 0.7,
                          "%s menciona %s na definição",
                          d->name, c->name, NULL);
            if (n >= max_out)
                return n;
        }
    }

    return n;
}

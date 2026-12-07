/* ABR — Artificial Brain Runtime
 * cognition/association.c — Ativação de associações (PLANO.md §8, etapa 10)
 *
 * Ver association.h e MODELO.md §16.3 para o modelo: reversas
 * (profundidade 1, confiança 0.7), transitivas (profundidade 2,
 * confiança 0.4) e da memória associativa (profundidade 1,
 * confiança 0.6). Nomes repetidos entram uma só vez, na menor
 * profundidade.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "association.h"

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2): ASCII
 * A-Z -> a-z e UTF-8 latino À-Þ (0xC3 0x80..0x9E, exceto ×) ->
 * à-þ (segundo byte + 0x20). Retorna cópia alocada ou NULL. */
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

/* 1 se a e b são iguais ignorando maiúsculas/minúsculas e acentos. */
static int name_equal(const char *a, const char *b)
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

/* Adiciona uma ligação a `out` (sem repetir nomes: se o nome já
 * está lá, fica a menor profundidade). Retorna 1 se adicionou. */
static int add_link(CogLink *out, size_t *n, size_t max_out,
                    const char *name, double confidence, int depth,
                    int from_memory)
{
    size_t i;
    if (*n >= max_out || !name || !*name)
        return 0;
    for (i = 0; i < *n; i++) {
        if (name_equal(out[i].name, name))
            return 0;
    }
    snprintf(out[*n].name, sizeof(out[*n].name), "%s", name);
    out[*n].confidence = confidence;
    out[*n].depth = depth;
    out[*n].from_memory = from_memory;
    (*n)++;
    return 1;
}

size_t cog_activate(const KnowledgeBase *kb, Memory *mem,
                    const char *target, CogLink *out, size_t max_out)
{
    const Concept *rel[64];
    const MemAssoc *assoc[64];
    size_t n = 0, n_rel, n_assoc, i, j;
    const Concept *c;

    if (!kb || !target || !*target || !out || max_out == 0)
        return 0;

    /* Reversas (profundidade 1): quem relaciona o alvo. */
    n_rel = kb_related_to(kb, target, rel, 64);
    for (i = 0; i < n_rel; i++) {
        if (name_equal(rel[i]->name, target))
            continue;
        add_link(out, &n, max_out, rel[i]->name, 0.7, 1, 0);
    }

    /* Transitivas (profundidade 2): o que os relacionados
     * relacionam. Passa pelos conceitos que o alvo relaciona e
     * pelos que relacionam o alvo. O próprio alvo nunca entra
     * (uma ligação de volta para ele mesmo não diz nada). */
    c = kb_find((KnowledgeBase *)kb, target);
    if (c) {
        for (i = 0; i < c->n_relations; i++) {
            const Concept *b = kb_find((KnowledgeBase *)kb,
                                       c->relations[i]);
            if (!b)
                continue;
            for (j = 0; j < b->n_relations; j++) {
                if (name_equal(b->relations[j], target))
                    continue;
                add_link(out, &n, max_out, b->relations[j], 0.4, 2, 0);
            }
        }
    }
    for (i = 0; i < n_rel; i++) {
        for (j = 0; j < rel[i]->n_relations; j++) {
            if (name_equal(rel[i]->relations[j], target))
                continue;
            add_link(out, &n, max_out, rel[i]->relations[j], 0.4, 2, 0);
        }
    }

    /* Da memória associativa (profundidade 1). */
    if (mem) {
        n_assoc = mem_recall_assoc(mem, target, assoc, 64);
        for (i = 0; i < n_assoc; i++) {
            if (name_equal(assoc[i]->to, target))
                continue;
            add_link(out, &n, max_out, assoc[i]->to, 0.6, 1, 1);
        }
    }

    return n;
}

/* ABR — Artificial Brain Runtime
 * language/semantic.c — Via semântica da linguagem (PLANO.md §18.4,
 * portado da v1.0.0 local em 2026-12-13; CEREBRO-COMPLETO.md §9)
 *
 * Camada fina por cima do motor cognitivo: nada aqui aprende nem
 * decide sozinho — tudo vem do `cog_ask`, do `cog_activate` e da
 * base. O que o módulo acrescenta é o NOME e o RESUMO: a pergunta
 * vira tipo + alvo + conceito + fatos + associações, em vez de só
 * uma resposta em texto.
 */
#include <stdio.h>
#include <string.h>
#include "semantic.h"

CogQType sem_interpret(const char *fala, char *target, size_t target_size)
{
    return cog_parse_question(fala, target, target_size);
}

size_t sem_links(const KnowledgeBase *kb, Memory *mem,
                 const char *target, CogLink *out, size_t max_out)
{
    return cog_activate(kb, mem, target, out, max_out);
}

int sem_ask(CogEngine *eng, const char *fala, SemResult *out)
{
    CogAnswer ans;
    CogLink links[16];
    size_t i;

    if (!eng || !fala || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (cog_ask(eng, fala, &ans) != 0)
        return -1;

    out->type = ans.type;
    snprintf(out->target, sizeof(out->target), "%s", ans.target);
    out->concept = ans.concept;
    out->found = ans.found;
    out->identidade = ans.identidade;
    out->bio = ans.bio;
    out->confidence = ans.confidence;
    snprintf(out->answer, sizeof(out->answer), "%s", ans.answer);

    /* Fatos: os pensamentos que vieram da base ou da memória. */
    for (i = 0; i < ans.n_thoughts; i++) {
        if (ans.thoughts[i].kind == COG_PENS_FATO ||
            ans.thoughts[i].kind == COG_PENS_MEMORIA)
            out->n_fatos++;
    }

    /* Associações ativadas a partir do conceito (só quando há um). */
    if (ans.concept && eng->kb)
        out->n_links = cog_activate(eng->kb, eng->mem, ans.concept->name,
                                    links, 16);
    return 0;
}

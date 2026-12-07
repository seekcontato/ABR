/* ABR — Artificial Brain Runtime
 * cognition/association.h — Ativação de associações (PLANO.md §8, etapa 10)
 *
 * Dado o conceito perguntado, ativa as associações que levam até
 * ele e a partir dele:
 *
 *   - reversas (profundidade 1): os conceitos que relacionam o alvo
 *     (kb_related_to) — ex.: Sol e Lua relacionam a Terra;
 *   - transitivas (profundidade 2): o que os relacionados relacionam
 *     (ex.: Terra -> Sol -> Lua: "Lua por meio de Sol");
 *   - da memória (profundidade 1): o que a memória associativa
 *     lembra a partir do alvo (mem_recall_assoc).
 *
 * As relações diretas do próprio conceito não entram aqui: elas já
 * aparecem como pensamento de fato no fluxo do motor cognitivo
 * (thinking.c). Cada ligação tem uma confiança (ver MODELO.md §16):
 * reversa 0.7, transitiva 0.4, memória 0.6.
 *
 * Nomes repetidos entram uma só vez (fica a menor profundidade).
 * A comparação de nomes não diferencia maiúsculas/minúsculas nem
 * acentos latinos (mesma regra do tokenizador, MODELO.md §11.2).
 */
#ifndef ABR_COG_ASSOCIATION_H
#define ABR_COG_ASSOCIATION_H

#include <stddef.h>
#include "knowledge/concept.h"
#include "memory/memory.h"

#define COG_LINK_NAME_MAX 128   /* maior nome de ligação, em bytes */

/* Uma ligação ativada a partir do conceito perguntado. */
typedef struct {
    char name[COG_LINK_NAME_MAX]; /* nome do conceito/palavra ligada */
    double confidence;            /* confiança (ver MODELO.md §16) */
    int depth;                    /* 1 = direta/reversa, 2 = transitiva */
    int from_memory;              /* 1 = veio da memória associativa */
} CogLink;

/* Ativa as associações do alvo (conceito perguntado): reversas,
 * transitivas e da memória. Preenche `out` (até max_out) e retorna
 * quantas ativou. Retorna 0 se o alvo é vazio/NULL ou não há nada
 * para ativar. */
size_t cog_activate(const KnowledgeBase *kb, Memory *mem,
                    const char *target, CogLink *out, size_t max_out);

#endif /* ABR_COG_ASSOCIATION_H */

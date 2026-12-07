/* ABR — Artificial Brain Runtime
 * cognition/reasoning.h — Inferências (PLANO.md §8, etapa 10)
 *
 * Regras simples e documentadas de inferência sobre a base de
 * conhecimento (ver MODELO.md §16.4). Uma inferência é um
 * pensamento novo, combinado a partir de fatos — nunca um fato:
 * ela sempre carrega a confiança da regra e é marcada como
 * sugestão na resposta final.
 *
 *   R1 (propriedade transitiva por relação, confiança 0.5):
 *     A relaciona B e B tem a propriedade P
 *       -> "A se relaciona com P (por meio de B)"
 *     Ex.: Terra relaciona Sol, Sol tem Luz
 *       -> "Terra se relaciona com Luz (por meio de Sol)".
 *     Propriedades que A já tem não geram inferência (são fatos).
 *
 *   R2 (categoria compartilhada, confiança 0.6):
 *     A e B têm a mesma categoria C
 *       -> "A e B são da mesma categoria (C)"
 *     Ex.: Terra e Marte são da mesma categoria (Planeta).
 *
 *   R3 (relação reversa como fato, confiança 0.8):
 *     B relaciona A
 *       -> "A se relaciona com B (B também se relaciona com A)"
 *     Ex.: Marte relaciona Terra
 *       -> "Terra se relaciona com Marte (Marte também se
 *       relaciona com Terra)".
 *     A confiança é a maior entre as inferências porque a relação
 *     está escrita na base — só é lida ao contrário.
 *
 *   R4 (propriedade comum, confiança 0.6):
 *     A e B têm a propriedade P
 *       -> "A e B têm P em comum"
 *     Ex.: Terra e Marte têm solo em comum.
 *
 *   R5 (menção na definição, confiança 0.7):
 *     a definição de B menciona A
 *       -> "B menciona A na definição"
 *     Ex.: a definição da Lua menciona a Terra
 *       -> "Lua menciona Terra na definição".
 *
 * O encadeamento (inferência sobre inferência, nível 2) não vive
 * aqui: é o ambiente mental (`mental/simulation.c`) que aplica R1
 * sobre as ligações derivadas de R2/R3/R4 (ver MODELO.md §18).
 */
#ifndef ABR_COG_REASONING_H
#define ABR_COG_REASONING_H

#include <stddef.h>
#include "thinking.h"

/* Aplica as regras de inferência sobre o conceito `c` e devolve os
 * pensamentos gerados (em `out`, até max_out). Retorna quantos
 * gerou. Retorna 0 se a base ou o conceito é NULL. */
size_t cog_infer(const KnowledgeBase *kb, const Concept *c,
                 CogThought *out, size_t max_out);

#endif /* ABR_COG_REASONING_H */

/* ABR — Artificial Brain Runtime
 * core/reconstrucao.h — Mecanismo de reconstrução (v1.0.0, modo único)
 *
 * Antes de responder, o modelo NÃO consulta a tabela
 * instantaneamente: ele analisa a fala e RECONSTRÓI as palavras
 * lá dentro dos neurônios.
 *
 *   1. estimular: cada palavra de conteúdo da fala injeta um
 *      estímulo num neurônio (o neurônio é escolhido por hash da
 *      palavra — a mesma palavra sempre acorda o mesmo neurônio)
 *      e o rotula com ela. O estímulo é forte (REC_VALOR_ESTIMULO
 *      acima do limiar): o neurônio dispara de verdade, e o sinal
 *      se espalha pelas sinapses para os vizinhos;
 *   2. processar: a fileira ativa roda REC_PASSOS passos — os
 *      neurônios integram, disparam, e a plasticidade Hebbiana
 *      reforça quem disparou junto. É o pensamento acontecendo,
 *      não um relatório depois;
 *   3. reconstruir: as palavras dos neurônios que MAIS dispararam
 *      nesta reconstrução voltam para a geração — são os "melhores
 *      neurônios" escolhendo a melhor palavra. A palavra
 *      reconstruída não é a mesma palavra da fala: é a palavra que
 *      o núcleo encontrou ao processar a fala.
 *
 * A reconstrução não inventa: só devolve palavras que já existem
 * no vocabulário e que o núcleo ativou. Palavra que o modelo nunca
 * viu (fora do vocabulário) não estimula nada — e é por isso que o
 * "não sei" honesto continua existindo para ela.
 */
#ifndef ABR_RECONSTRUCAO_H
#define ABR_RECONSTRUCAO_H

#include <stddef.h>
#include <stdint.h>
#include "brain.h"

#define REC_PASSOS 4            /* passos da fileira por reconstrução */
#define REC_VALOR_ESTIMULO 2.0  /* estímulo por palavra (acima do limiar 1,0) */
#define REC_MAX_PALAVRAS 32     /* maior conjunto de palavras reconstruídas */

/* O resultado de uma reconstrução. */
typedef struct {
    size_t estimulados;     /* neurônios estimulados pelas palavras */
    size_t ativos;          /* neurônios na fileira após os passos */
    uint64_t disparos;      /* disparos durante os passos */
    int palavras[REC_MAX_PALAVRAS]; /* ids das palavras reconstruídas
                                     * (vocabulário, sem duplicatas) */
    size_t n_palavras;
} RecResultado;

/* Reconstrói as palavras da fala dentro do núcleo: estimula,
 * processa e devolve as palavras dos neurônios que mais
 * dispararam. Sem neurônios (núcleo vazio) ou sem palavras, o
 * resultado fica zerado. */
void rec_reconstruir(Brain *b, const int *word_ids, size_t n_ids,
                     int n_passos, RecResultado *out);

#endif /* ABR_RECONSTRUCAO_H */

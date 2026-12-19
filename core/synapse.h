/* ABR — Artificial Brain Runtime
 * core/synapse.h — Sinapse (PLANO.md §3.2)
 *
 * Uma sinapse liga um neurônio de origem a um de destino, com peso,
 * força, direção, histórico de uso, plasticidade e estado da conexão.
 * A matemática está documentada em MODELO.md §5–§6.
 */
#ifndef ABR_SYNAPSE_H
#define ABR_SYNAPSE_H

#include <stdint.h>

#define SYNAPSE_WEIGHT_MIN -1.0  /* peso mínimo (inibição máxima) */
#define SYNAPSE_WEIGHT_MAX 1.0   /* peso máximo (excitação máxima) */
#define SYNAPSE_ETA 0.05         /* taxa de plasticidade (Hebb) */
#define SYNAPSE_LTD_FACTOR 0.25  /* fração de eta usada no enfraquecimento */

typedef struct {
    int from;           /* neurônio de origem */
    int to;             /* neurônio de destino */
    double weight;      /* peso sináptico, em [-1, 1] */
    double plasticity;  /* taxa de aprendizagem desta sinapse (eta) */
    int direction;      /* direção do sinal: 1 = from -> to */
    int active;         /* estado da conexão: 1 = ativa, 0 = inativa */
    uint64_t use_count; /* histórico de utilização (transmissões) */
    uint64_t last_step; /* última transmissão ou passo de criação */
} Synapse;

/* Inicializa a sinapse (direção from -> to, plasticidade padrão).
 * Peso não finito resulta em sinapse inativa com peso zero. */
void synapse_init(Synapse *s, int from, int to, double weight);

/* Força da conexão: |peso|. */
double synapse_strength(const Synapse *s);

/* Sinal transmitido: peso * ativação pré-sináptica, ou 0 se a sinapse
 * estiver inativa. Não altera contadores. */
double synapse_output(const Synapse *s, double pre_activation);

/* Plasticidade Hebbiana (ver MODELO.md §6):
 * - pré e pós ativos: fortalece (LTP);
 * - pré ativo e pós inativo: enfraquece em direção a 0 (LTD);
 * - pré inativo: nada muda.
 * O peso fica sempre em [-1, 1]. */
void synapse_hebb(Synapse *s, int pre_fired, int post_fired);

#endif /* ABR_SYNAPSE_H */

/* ABR — Artificial Brain Runtime
 * core/life.h — Sistema Neural Vivo (PLANO.md §4)
 *
 * O SNL cuida da dinâmica contínua do cérebro por cima do Núcleo Neural:
 * ciclos de atividade e repouso, recuperação extra de energia e fadiga
 * quando a rede descansa, e adaptação estrutural leve (sinapses sem uso
 * enfraquecem e, se ficarem fracas demais, são desativadas).
 * A matemática está documentada em MODELO.md §10.
 *
 * O SNL é só o mecanismo: quem conta os ciclos e decide quando repousar
 * é o scheduler (runtime/scheduler.h).
 */
#ifndef ABR_LIFE_H
#define ABR_LIFE_H

#include <stdint.h>
#include "brain.h"

/* Constantes do SNL (ver MODELO.md §10). */
#define LIFE_REST_ENERGY 0.10   /* energia extra recuperada por ciclo de repouso */
#define LIFE_REST_FATIGUE 0.90  /* fator de decaimento da fadiga no repouso */
#define LIFE_DECAY_UNUSED 0.90  /* fator de enfraquecimento por ciclo sem uso */
#define LIFE_IDLE_STEPS 5       /* passos sem uso até a sinapse começar a enfraquecer */
#define LIFE_MIN_WEIGHT 0.10    /* abaixo de |peso| a sinapse é desativada */

typedef struct {
    uint64_t rest_cycles;  /* ciclos de repouso aplicados */
    uint64_t decayed;      /* sinapses enfraquecidas por desuso */
    uint64_t pruned;       /* sinapses desativadas por desuso */
} Life;

/* Inicializa o estado do SNL (tudo zerado). */
void life_init(Life *l);

/* Ciclo de repouso: todos os neurônios recuperam energia extra e a
 * fadiga cai mais rápido. Não dispara neurônios nem propaga sinais. */
void life_rest(Life *l, Brain *b);

/* Manutenção estrutural: sinapses ativas sem transmitir há mais de
 * idle_steps enfraquecem (peso *= 0.90 por ciclo) e são desativadas
 * quando |peso| fica abaixo de min_weight. */
void life_maintenance(Life *l, Brain *b, uint64_t idle_steps, double min_weight);

#endif /* ABR_LIFE_H */

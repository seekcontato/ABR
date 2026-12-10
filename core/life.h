/* ABR — Artificial Brain Runtime
 * core/life.h — Sistema Neural Vivo (PLANO.md §4)
 *
 * O SNL cuida da dinâmica contínua do cérebro por cima do Núcleo Neural:
 * ciclos de atividade e repouso, recuperação extra de energia e fadiga
 * quando a rede descansa, e adaptação estrutural leve (sinapses sem uso
 * enfraquecem e, se ficarem fracas demais, são desativadas).
 * Cuida também do desenvolvimento do núcleo vivo: neurônios novos
 * nascem em lotes pequenos conforme a rede aprende (até um teto), e
 * neurônios velhos que nunca dispararam são substituídos por neurônios
 * novos que herdam suas conexões.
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

/* Desenvolvimento do núcleo vivo: nascimento gradual e substituição. */
#define LIFE_BIRTH_BATCH 2      /* neurônios novos por ciclo de desenvolvimento */
#define LIFE_BIRTH_LINKS 3      /* sinapses criadas para cada neurônio novo */
#define LIFE_BIRTH_WEIGHT 0.1   /* peso inicial das sinapses de um recém-nascido */
#define LIFE_MAX_NEURONS 5000000 /* horizonte do núcleo: 5 milhões de neurônios (decisão do Sergio, 2026-12-09 — teto; a semeadura continua 2.000 e o crescimento é gradual, em lotes, para nunca estourar a RAM do celular) */
#define LIFE_DEFAULT_NEURONS 2000 /* população padrão do núcleo (decisão do Sergio, 2026-12-08) */
#define LIFE_WEAK_MIN_AGE 200   /* idade mínima para um neurônio ser "fraco" */

typedef struct {
    uint64_t rest_cycles;  /* ciclos de repouso aplicados */
    uint64_t decayed;      /* sinapses enfraquecidas por desuso */
    uint64_t pruned;       /* sinapses desativadas por desuso */
    uint64_t born;         /* neurônios nascidos no desenvolvimento */
    uint64_t replaced;     /* neurônios fracos substituídos com herança */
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

/* Desenvolvimento do núcleo vivo, um ciclo de cada vez:
 * - Substituição: no máximo um neurônio "fraco" (idade acima de
 *   LIFE_WEAK_MIN_AGE e nenhum disparo na vida) é aposentado e um
 *   neurônio novo nasce no lugar dele, herdando região, especialização
 *   e todas as sinapses ativas (mesmo peso e plasticidade). O velho
 *   não sai do array (os índices não mudam): fica inerte.
 * - Nascimento: se a rede estiver abaixo de LIFE_MAX_NEURONS, nascem
 *   até LIFE_BIRTH_BATCH neurônios novos (especialização GERAL, na
 *   região com mais neurônios), cada um ligado a poucos neurônios
 *   existentes com peso LIFE_BIRTH_WEIGHT. */
void life_develop(Life *l, Brain *b);

/* Semeadura: faz o núcleo nascer até a população alvo (target <= 0
 * usa LIFE_DEFAULT_NEURONS), sempre pelas regras de nascimento —
 * cada neurônio novo já nasce ligado por sinapses. Nunca passa de
 * LIFE_MAX_NEURONS. */
void life_seed(Life *l, Brain *b, int target);

#endif /* ABR_LIFE_H */

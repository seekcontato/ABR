/* ABR — Artificial Brain Runtime
 * runtime/scheduler.h — Scheduler cooperativo (PLANO.md §12)
 *
 * O scheduler coordena os ciclos do Sistema Neural Vivo por cima do
 * Núcleo Neural. Cada ciclo executa as fases em ordem de prioridade:
 *
 *   1. ENTRADA    — os estímulos enfileirados entram na rede;
 *   2. PASSO      — um passo completo do cérebro (brain_step);
 *   3. VIDA       — manutenção estrutural do SNL (desuso de sinapses);
 *   4. REPOUSO    — se não houve atividade nem entrada, o ciclo é de
 *                   repouso: recuperação extra de energia e fadiga.
 *
 * O scheduler não cria threads: é cooperativo, um ciclo por vez, com
 * baixo consumo de CPU — adequado ao Termux/Android.
 */
#ifndef ABR_SCHEDULER_H
#define ABR_SCHEDULER_H

#include <stddef.h>
#include <stdint.h>
#include "core/brain.h"
#include "core/life.h"

#define SCHEDULER_INPUT_QUEUE 64  /* estímulos enfileirados por ciclo */

typedef struct {
    int neuron_id;
    double value;
} SchedInput;

typedef struct {
    Brain *brain;      /* o cérebro coordenado (não é dono dele) */
    Life life;         /* estado do Sistema Neural Vivo */
    SchedInput queue[SCHEDULER_INPUT_QUEUE];
    size_t n_queued;   /* estímulos esperando na fila */
    size_t dropped;    /* estímulos descartados por fila cheia */
    uint64_t cycles;   /* ciclos executados */
    uint64_t rest_cycles; /* ciclos de repouso */
    int rest_mode;     /* 1 = o último ciclo foi de repouso */
} Scheduler;

/* Inicializa o scheduler sobre um cérebro já criado. */
void scheduler_init(Scheduler *s, Brain *brain);

/* Enfileira um estímulo externo (entra na rede no próximo ciclo).
 * Retorna 0, ou -1 se a fila estiver cheia (o estímulo é descartado). */
int scheduler_inject(Scheduler *s, int neuron_id, double value);

/* Um ciclo completo: entrada -> passo -> vida -> repouso (se ocioso). */
void scheduler_cycle(Scheduler *s);

/* Roda N ciclos seguidos. */
void scheduler_run(Scheduler *s, int cycles);

#endif /* ABR_SCHEDULER_H */

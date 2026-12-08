/* ABR — Artificial Brain Runtime
 * runtime/scheduler.c — Scheduler cooperativo (PLANO.md §12, MODELO.md §10)
 */
#include "scheduler.h"

void scheduler_init(Scheduler *s, Brain *brain)
{
    s->brain = brain;
    life_init(&s->life);
    s->n_queued = 0;
    s->dropped = 0;
    s->cycles = 0;
    s->rest_cycles = 0;
    s->rest_mode = 0;
}

int scheduler_inject(Scheduler *s, int neuron_id, double value)
{
    if (s->n_queued >= SCHEDULER_INPUT_QUEUE) {
        s->dropped++;
        return -1;
    }
    s->queue[s->n_queued].neuron_id = neuron_id;
    s->queue[s->n_queued].value = value;
    s->n_queued++;
    return 0;
}

void scheduler_cycle(Scheduler *s)
{
    size_t i;
    int had_input = s->n_queued > 0;

    /* 1. ENTRADA — os estímulos enfileirados entram na rede. */
    for (i = 0; i < s->n_queued; i++)
        brain_inject(s->brain, s->queue[i].neuron_id, s->queue[i].value);
    s->n_queued = 0;

    /* 2. PASSO — um passo completo do cérebro. */
    brain_step(s->brain);

    /* 3. VIDA — manutenção estrutural (sinapses sem uso enfraquecem)
     * e desenvolvimento do núcleo vivo (nascem neurônios novos em
     * lotes pequenos; fracos são substituídos com herança). */
    life_maintenance(&s->life, s->brain, LIFE_IDLE_STEPS, LIFE_MIN_WEIGHT);
    life_develop(&s->life, s->brain);

    /* 4. REPOUSO — rede quieta e sem entrada: descansa e recupera. */
    if (!had_input && brain_activity(s->brain) == 0.0) {
        life_rest(&s->life, s->brain);
        s->rest_cycles++;
        s->rest_mode = 1;
    } else {
        s->rest_mode = 0;
    }

    s->cycles++;
}

void scheduler_run(Scheduler *s, int cycles)
{
    int i;
    for (i = 0; i < cycles; i++)
        scheduler_cycle(s);
}

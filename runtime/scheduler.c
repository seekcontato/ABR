/* ABR — Artificial Brain Runtime
 * runtime/scheduler.c — Scheduler cooperativo (PLANO.md §12, MODELO.md §10)
 */
#include <math.h>

#include "scheduler.h"

void scheduler_init(Scheduler *s, Brain *brain)
{
    if (!s)
        return;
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
    size_t i;
    double projected;
    if (!s || !s->brain || neuron_id < 0 ||
        (size_t)neuron_id >= s->brain->web.n_neurons ||
        !isfinite(value))
        return -1;
    projected = s->brain->web.neurons[neuron_id].input_acc;
    if (!isfinite(projected))
        return -1;
    for (i = 0; i < s->n_queued; i++) {
        if (s->queue[i].neuron_id != neuron_id)
            continue;
        projected += s->queue[i].value;
        if (!isfinite(projected))
            return -1;
    }
    if (!isfinite(projected + value))
        return -1;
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
    int had_input = 0;
    int had_firing;
    if (!s || !s->brain)
        return;

    /* 1. ENTRADA — os estímulos enfileirados entram na rede. */
    for (i = 0; i < s->n_queued; i++) {
        if (brain_inject(s->brain, s->queue[i].neuron_id,
                         s->queue[i].value) == 0)
            had_input = 1;
    }
    s->n_queued = 0;

    /* 2. PASSO — um passo completo do cérebro. */
    brain_step(s->brain);
    had_firing = brain_activity(s->brain) > 0.0;

    /* 3. VIDA — manutenção estrutural a cada passo; desenvolvimento
     * só quando houve disparo (nascimentos e substituições). */
    life_maintenance(&s->life, s->brain, LIFE_IDLE_STEPS, LIFE_MIN_WEIGHT);
    if (had_firing)
        life_develop(&s->life, s->brain);

    /* 4. REPOUSO — rede quieta e sem entrada: descansa e recupera. */
    if (!had_input && !had_firing) {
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
    if (!s || !s->brain || cycles <= 0)
        return;
    for (i = 0; i < cycles; i++)
        scheduler_cycle(s);
}

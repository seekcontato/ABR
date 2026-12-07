/* ABR — Artificial Brain Runtime
 * core/life.c — Sistema Neural Vivo (PLANO.md §4, MODELO.md §10)
 */
#include "life.h"

void life_init(Life *l)
{
    l->rest_cycles = 0;
    l->decayed = 0;
    l->pruned = 0;
}

void life_rest(Life *l, Brain *b)
{
    size_t i;
    l->rest_cycles++;
    for (i = 0; i < b->web.n_neurons; i++) {
        Neuron *n = &b->web.neurons[i];
        n->energy += LIFE_REST_ENERGY;
        if (n->energy > NEURON_ENERGY_MAX)
            n->energy = NEURON_ENERGY_MAX;
        n->fatigue *= LIFE_REST_FATIGUE;
    }
}

void life_maintenance(Life *l, Brain *b, uint64_t idle_steps, double min_weight)
{
    size_t i;
    for (i = 0; i < b->web.n_synapses; i++) {
        Synapse *s = &b->web.synapses[i];
        if (!s->active)
            continue;
        /* Sinapse sem uso: o último passo em que transmitiu está longe. */
        if (b->step_count - s->last_step <= idle_steps)
            continue;
        s->weight *= LIFE_DECAY_UNUSED;
        l->decayed++;
        if (synapse_strength(s) < min_weight) {
            s->active = 0;
            l->pruned++;
        }
    }
}

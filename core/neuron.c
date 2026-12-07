/* ABR — Artificial Brain Runtime
 * core/neuron.c — Neurônio (PLANO.md §3.1, MODELO.md §1–§4)
 */
#include "neuron.h"

void neuron_init(Neuron *n, int id, int spec)
{
    n->id = id;
    n->potential = 0.0;
    n->threshold = NEURON_THRESHOLD;
    n->activation = 0.0;
    n->energy = NEURON_ENERGY_MAX;
    n->fatigue = 0.0;
    n->resting = 0;
    n->refractory = 0;
    n->age = 0;
    n->fired_count = 0;
    n->specialization = spec;
    n->region = -1;
    n->input_acc = 0.0;
}

void neuron_add_input(Neuron *n, double value)
{
    n->input_acc += value;
}

double neuron_effective_threshold(const Neuron *n)
{
    return n->threshold + NEURON_FATIGUE_THRESHOLD_EFFECT * n->fatigue;
}

int neuron_state(const Neuron *n)
{
    if (n->fatigue > 0.7 || n->energy < NEURON_ENERGY_MIN_FIRE)
        return NEURON_FATIGUED;
    if (n->activation > 0.0)
        return NEURON_ACTIVE;
    return NEURON_RESTING;
}

int neuron_is_resting(const Neuron *n)
{
    return n->resting;
}

const char *neuron_spec_name(int spec)
{
    switch (spec) {
    case NEURON_SPEC_ENTRADA: return "entrada";
    case NEURON_SPEC_SAIDA: return "saida";
    case NEURON_SPEC_MEMORIA: return "memoria";
    case NEURON_SPEC_GERAL:
    default: return "geral";
    }
}

void neuron_step(Neuron *n)
{
    n->age++;

    /* Período refratário: descansa, o estímulo é descartado, o potencial
     * decai, a energia recupera e a fadiga diminui. */
    if (n->refractory > 0) {
        n->refractory--;
        n->resting = 1;
        n->activation = 0.0;
        n->potential *= NEURON_DECAY;
        n->input_acc = 0.0;
        if (n->energy < NEURON_ENERGY_MAX) {
            n->energy += NEURON_ENERGY_RECOVERY;
            if (n->energy > NEURON_ENERGY_MAX)
                n->energy = NEURON_ENERGY_MAX;
        }
        n->fatigue *= NEURON_FATIGUE_DECAY;
        return;
    }

    n->resting = 0;

    /* Integração: V = decay * V + estímulos acumulados. */
    n->potential = n->potential * NEURON_DECAY + n->input_acc;
    n->input_acc = 0.0;

    /* Disparo: potencial acima do limiar efetivo e energia suficiente. */
    if (n->potential >= neuron_effective_threshold(n) &&
        n->energy >= NEURON_ENERGY_MIN_FIRE) {
        n->activation = 1.0;
        n->fired_count++;
        n->potential = 0.0;
        n->energy -= NEURON_ENERGY_COST;
        if (n->energy < 0.0)
            n->energy = 0.0;
        n->fatigue += NEURON_FATIGUE_PER_FIRE;
        if (n->fatigue > 1.0)
            n->fatigue = 1.0;
        n->refractory = 1;
        n->resting = 0;
        return;
    }

    /* Sem disparo: descansa — recupera energia e reduz a fadiga. */
    n->activation = 0.0;
    if (n->energy < NEURON_ENERGY_MAX) {
        n->energy += NEURON_ENERGY_RECOVERY;
        if (n->energy > NEURON_ENERGY_MAX)
            n->energy = NEURON_ENERGY_MAX;
    }
    n->fatigue *= NEURON_FATIGUE_DECAY;
}

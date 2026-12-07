/* ABR — Artificial Brain Runtime
 * core/brain.c — Núcleo Neural (PLANO.md §3.3, MODELO.md §7–§8)
 *
 * Um passo completo de simulação:
 *   1. propagar os sinais pelas sinapses (ativações do passo anterior);
 *   2. atualizar cada neurônio (integrar, disparar ou descansar);
 *   3. plasticidade Hebbiana (o pré disparou no passo anterior e o
 *      pós disparou agora -> fortalece; pré chegou e pós não -> enfraquece);
 *   4. regulação homeostática da atividade.
 */
#include <stdlib.h>
#include "brain.h"

/* Regulação (MODELO.md §8). */
#define BRAIN_ACTIVITY_HIGH 0.8   /* acima disso, eleva os limiares */
#define BRAIN_ACTIVITY_LOW 0.1    /* abaixo disso, reduz os limiares */
#define BRAIN_THRESHOLD_UP 0.05   /* quanto o limiar sobe por passo */
#define BRAIN_THRESHOLD_DOWN 0.02 /* quanto o limiar desce por passo */

void brain_init(Brain *b)
{
    web_init(&b->web);
    b->step_count = 0;
    b->total_firings = 0;
    b->activity = 0.0;
    b->prev_activation = NULL;
    b->prev_cap = 0;
}

void brain_free(Brain *b)
{
    web_free(&b->web);
    free(b->prev_activation);
    b->prev_activation = NULL;
    b->prev_cap = 0;
}

int brain_add_region(Brain *b, const char *name)
{
    return web_add_region(&b->web, name);
}

int brain_add_neuron(Brain *b, int region, int spec)
{
    int id = web_add_neuron(&b->web, region, spec);
    if (id < 0)
        return -1;
    /* Garante o rascunho de ativações do tamanho da rede. */
    if ((size_t)id >= b->prev_cap) {
        size_t ncap = b->prev_cap ? b->prev_cap * 2 : 8;
        while (ncap <= (size_t)id)
            ncap *= 2;
        double *p = (double *)realloc(b->prev_activation, ncap * sizeof(double));
        if (!p)
            return -1;
        b->prev_activation = p;
        b->prev_cap = ncap;
    }
    return id;
}

int brain_connect(Brain *b, int from, int to, double weight)
{
    return web_connect(&b->web, from, to, weight);
}

int brain_inject(Brain *b, int id, double value)
{
    Neuron *n = web_neuron(&b->web, id);
    if (!n)
        return -1;
    neuron_add_input(n, value);
    return 0;
}

double brain_activity(const Brain *b)
{
    return b->activity;
}

void brain_regulate(Brain *b)
{
    double delta = 0.0;
    if (b->activity > BRAIN_ACTIVITY_HIGH)
        delta = BRAIN_THRESHOLD_UP;
    else if (b->activity < BRAIN_ACTIVITY_LOW)
        delta = -BRAIN_THRESHOLD_DOWN;
    if (delta == 0.0)
        return;
    size_t i;
    for (i = 0; i < b->web.n_neurons; i++) {
        Neuron *n = &b->web.neurons[i];
        n->threshold += delta;
        if (n->threshold > NEURON_THRESHOLD_MAX)
            n->threshold = NEURON_THRESHOLD_MAX;
        if (n->threshold < NEURON_THRESHOLD_MIN)
            n->threshold = NEURON_THRESHOLD_MIN;
    }
}

void brain_step(Brain *b)
{
    size_t i;
    uint64_t fired = 0;

    /* 1. Propaga os sinais (ativações do passo anterior). */
    web_propagate(&b->web, b->step_count + 1);

    /* 2. Guarda as ativações atuais: são o "pré" da plasticidade
     * (o sinal que chegou neste passo foi disparado no passo anterior). */
    for (i = 0; i < b->web.n_neurons; i++)
        b->prev_activation[i] = b->web.neurons[i].activation;

    /* 3. Atualiza cada neurônio. */
    for (i = 0; i < b->web.n_neurons; i++) {
        neuron_step(&b->web.neurons[i]);
        if (b->web.neurons[i].activation > 0.0)
            fired++;
    }
    b->total_firings += fired;
    b->activity = b->web.n_neurons > 0
        ? (double)fired / (double)b->web.n_neurons
        : 0.0;

    /* 4. Plasticidade Hebbiana nas sinapses. */
    for (i = 0; i < b->web.n_synapses; i++) {
        Synapse *s = &b->web.synapses[i];
        Neuron *pre = web_neuron(&b->web, s->from);
        Neuron *post = web_neuron(&b->web, s->to);
        if (!pre || !post)
            continue;
        int pre_fired = b->prev_activation[s->from] > 0.0;
        int post_fired = post->activation > 0.0;
        synapse_hebb(s, pre_fired, post_fired);
    }

    /* 5. Regulação da atividade. */
    brain_regulate(b);

    b->step_count++;
}

/* ABR — Artificial Brain Runtime
 * core/neural_web.c — Rede neural (PLANO.md §3.4)
 */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "neural_web.h"

static int grow(void **arr, size_t *cap, size_t need, size_t item_size)
{
    if (need <= *cap)
        return 0;
    size_t ncap = *cap ? *cap * 2 : 8;
    while (ncap < need)
        ncap *= 2;
    void *p = realloc(*arr, ncap * item_size);
    if (!p)
        return -1;
    *arr = p;
    *cap = ncap;
    return 0;
}

void web_init(NeuralWeb *web)
{
    web->neurons = NULL;
    web->n_neurons = 0;
    web->cap_neurons = 0;
    web->synapses = NULL;
    web->n_synapses = 0;
    web->cap_synapses = 0;
    web->regions = NULL;
    web->n_regions = 0;
    web->cap_regions = 0;
    web->out_head = NULL;
    web->cap_out_head = 0;
    web->syn_next_out = NULL;
    web->cap_syn_next_out = 0;
}

void web_free(NeuralWeb *web)
{
    free(web->neurons);
    free(web->synapses);
    free(web->regions);
    free(web->out_head);
    free(web->syn_next_out);
    web_init(web);
}

int web_add_region(NeuralWeb *web, const char *name)
{
    if (!name || !*name)
        return -1;
    if (grow((void **)&web->regions, &web->cap_regions,
             web->n_regions + 1, sizeof(Region)) != 0)
        return -1;
    Region *r = &web->regions[web->n_regions];
    memset(r, 0, sizeof(*r));
    strncpy(r->name, name, WEB_REGION_NAME_LEN - 1);
    r->name[WEB_REGION_NAME_LEN - 1] = '\0';
    r->id = (int)web->n_regions;
    web->n_regions++;
    return r->id;
}

int web_add_neuron(NeuralWeb *web, int region_id, int spec)
{
    if (region_id < 0 || (size_t)region_id >= web->n_regions)
        return -1;
    if (grow((void **)&web->neurons, &web->cap_neurons,
             web->n_neurons + 1, sizeof(Neuron)) != 0)
        return -1;
    if (grow((void **)&web->out_head, &web->cap_out_head,
             web->n_neurons + 1, sizeof(int)) != 0)
        return -1;
    int id = (int)web->n_neurons;
    neuron_init(&web->neurons[web->n_neurons], id, spec);
    web->neurons[web->n_neurons].region = region_id;
    web->out_head[id] = -1;
    web->n_neurons++;
    return id;
}

int web_connect(NeuralWeb *web, int from, int to, double weight)
{
    if (!isfinite(weight))
        return -1;
    if (from < 0 || (size_t)from >= web->n_neurons)
        return -1;
    if (to < 0 || (size_t)to >= web->n_neurons)
        return -1;
    if (from == to)
        return -1;
    if (grow((void **)&web->synapses, &web->cap_synapses,
             web->n_synapses + 1, sizeof(Synapse)) != 0)
        return -1;
    if (grow((void **)&web->syn_next_out, &web->cap_syn_next_out,
             web->n_synapses + 1, sizeof(int)) != 0)
        return -1;
    synapse_init(&web->synapses[web->n_synapses], from, to, weight);
    /* Encadeia na lista de saída da origem (inserção na cabeça, O(1)). */
    web->syn_next_out[web->n_synapses] = web->out_head[from];
    web->out_head[from] = (int)web->n_synapses;
    web->n_synapses++;
    return (int)(web->n_synapses - 1);
}

Neuron *web_neuron(NeuralWeb *web, int id)
{
    if (id < 0 || (size_t)id >= web->n_neurons)
        return NULL;
    return &web->neurons[id];
}

Synapse *web_synapse(NeuralWeb *web, size_t index)
{
    if (index >= web->n_synapses)
        return NULL;
    return &web->synapses[index];
}

/* A região de um neurônio é a região que estava ativa quando ele foi
 * criado (anotada em Neuron.region por web_add_neuron). */
int web_neuron_region(NeuralWeb *web, int neuron_id)
{
    if (neuron_id < 0 || (size_t)neuron_id >= web->n_neurons)
        return -1;
    return web->neurons[neuron_id].region;
}

size_t web_count_local_synapses(NeuralWeb *web)
{
    size_t n = 0;
    size_t i;
    for (i = 0; i < web->n_synapses; i++) {
        Synapse *s = &web->synapses[i];
        if (web_neuron_region(web, s->from) == web_neuron_region(web, s->to))
            n++;
    }
    return n;
}

size_t web_count_inter_synapses(NeuralWeb *web)
{
    return web->n_synapses - web_count_local_synapses(web);
}

void web_propagate(NeuralWeb *web, uint64_t step)
{
    size_t i;
    for (i = 0; i < web->n_synapses; i++) {
        Synapse *s = &web->synapses[i];
        Neuron *pre = web_neuron(web, s->from);
        Neuron *post = web_neuron(web, s->to);
        if (!pre || !post)
            continue;
        if (pre->activation == 0.0)
            continue;
        double out = synapse_output(s, pre->activation);
        if (out != 0.0) {
            neuron_add_input(post, out);
            s->use_count++;
            s->last_step = step;
        }
    }
}

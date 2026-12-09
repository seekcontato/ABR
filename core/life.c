/* ABR — Artificial Brain Runtime
 * core/life.c — Sistema Neural Vivo (PLANO.md §4, MODELO.md §10)
 */
#include "life.h"

/* Refratário do neurônio aposentado: tão longo que, na prática, ele
 * nunca mais sai do repouso (um neurônio comum tem refractory 0 ou 1).
 * É também a marca de "já aposentado" usada pelas buscas abaixo. */
#define LIFE_RETIRED_REFRACTORY 1000000000

static int life_is_retired(const Neuron *n)
{
    return n->refractory > 1;
}

void life_init(Life *l)
{
    l->rest_cycles = 0;
    l->decayed = 0;
    l->pruned = 0;
    l->born = 0;
    l->replaced = 0;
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

/* Região com mais neurônios (desempate: a de menor id). Sem regiões,
 * retorna -1; sem neurônios, retorna a região 0. */
static int life_majority_region(const Brain *b)
{
    size_t r, i;
    int best = -1;
    size_t best_count = 0;

    if (b->web.n_regions == 0)
        return -1;
    for (r = 0; r < b->web.n_regions; r++) {
        size_t count = 0;
        for (i = 0; i < b->web.n_neurons; i++)
            if (b->web.neurons[i].region == (int)r)
                count++;
        if (best < 0 || count > best_count) {
            best = (int)r;
            best_count = count;
        }
    }
    return best;
}

/* Substituição com herança: aposenta o primeiro neurônio fraco e faz
 * nascer um novo que herda região, especialização e sinapses ativas. */
static void life_replace_weak(Life *l, Brain *b)
{
    size_t i, n_syn;
    int weak = -1, fresh;

    for (i = 0; i < b->web.n_neurons; i++) {
        Neuron *n = &b->web.neurons[i];
        if (n->age > LIFE_WEAK_MIN_AGE && n->fired_count == 0 &&
            !life_is_retired(n)) {
            weak = (int)i;
            break;
        }
    }
    if (weak < 0)
        return;

    fresh = brain_add_neuron(b, b->web.neurons[weak].region,
                             b->web.neurons[weak].specialization);
    if (fresh < 0)
        return;

    /* Herança: cada sinapse ativa do fraco renasce ligada ao novo, com
     * o mesmo peso e a mesma plasticidade; a antiga é desativada.
     * (Os índices são re-acessados a cada volta: brain_connect pode
     * realocar o array de sinapses.) */
    n_syn = b->web.n_synapses;
    for (i = 0; i < n_syn; i++) {
        Synapse *s = &b->web.synapses[i];
        int from, to, idx;
        double w, eta;
        uint64_t used, last;

        if (!s->active)
            continue;
        if (s->from != weak && s->to != weak)
            continue;
        from = (s->from == weak) ? fresh : s->from;
        to = (s->to == weak) ? fresh : s->to;
        w = s->weight;
        eta = s->plasticity;
        used = s->use_count;
        last = s->last_step;
        idx = brain_connect(b, from, to, w);
        if (idx >= 0) {
            Synapse *ns = &b->web.synapses[idx];
            ns->plasticity = eta;
            ns->use_count = used;
            ns->last_step = last;
        }
        b->web.synapses[i].active = 0;
    }

    /* Aposentadoria: o velho fica inerte, sem sair do array. */
    {
        Neuron *n = &b->web.neurons[weak];
        n->threshold = NEURON_THRESHOLD_MAX;
        n->resting = 1;
        n->energy = 0.0;
        n->activation = 0.0;
        n->potential = 0.0;
        n->input_acc = 0.0;
        n->refractory = LIFE_RETIRED_REFRACTORY;
    }
    l->replaced++;
}

/* Nascimento: um lote pequeno de neurônios novos, ligados aos que já
 * existiam (nunca a um aposentado). Escolhas determinísticas a partir
 * de step_count e dos contadores — nada de rand(). */
static void life_birth(Life *l, Brain *b)
{
    size_t existing = b->web.n_neurons;
    size_t room, batch, k;
    int region;

    if (existing >= (size_t)LIFE_MAX_NEURONS)
        return;
    region = life_majority_region(b);
    if (region < 0)
        return;
    room = (size_t)LIFE_MAX_NEURONS - existing;
    batch = LIFE_BIRTH_BATCH;
    if (room < batch)
        batch = room;

    for (k = 0; k < batch; k++) {
        int id = brain_add_neuron(b, region, NEURON_SPEC_GERAL);
        size_t link;

        if (id < 0)
            return;
        l->born++;
        if (existing == 0)
            continue;
        for (link = 0; link < LIFE_BIRTH_LINKS; link++) {
            uint64_t h = b->step_count + (uint64_t)id * 31u
                       + (uint64_t)link * 17u + l->born;
            size_t tries;
            int other = (int)(h % existing);
            /* Não liga em neurônio aposentado: pula para o próximo. */
            for (tries = 0; tries < existing; tries++) {
                if (!life_is_retired(&b->web.neurons[other]))
                    break;
                other = (int)(((size_t)other + 1) % existing);
            }
            if (life_is_retired(&b->web.neurons[other]))
                continue;
            if (link % 2 == 0)
                brain_connect(b, other, id, LIFE_BIRTH_WEIGHT);
            else
                brain_connect(b, id, other, LIFE_BIRTH_WEIGHT);
        }
    }
}

void life_develop(Life *l, Brain *b)
{
    life_replace_weak(l, b);
    life_birth(l, b);
}

/* Semeadura: nasce em lotes até a população alvo. Para no alvo, no
 * teto, ou se um lote não fizer a rede crescer (ex.: sem regiões). */
void life_seed(Life *l, Brain *b, int target)
{
    size_t want;

    if (target <= 0)
        target = LIFE_DEFAULT_NEURONS;
    want = (size_t)target;
    if (want > (size_t)LIFE_MAX_NEURONS)
        want = (size_t)LIFE_MAX_NEURONS;
    while (b->web.n_neurons < want) {
        size_t before = b->web.n_neurons;
        life_birth(l, b);
        if (b->web.n_neurons == before)
            break;
    }
}

/* ABR — Artificial Brain Runtime
 * core/brain.c — Núcleo Neural (PLANO.md §3.3, MODELO.md §7–§8)
 *
 * Um passo completo de simulação:
 *   1. propagar os sinais pelas sinapses (ativações do passo anterior);
 *   2. atualizar cada neurônio (integrar, disparar ou descansar);
 *   3. plasticidade Hebbiana (o pré disparou no passo anterior e o
 *      pós disparou agora -> fortalece; pré chegou e pós não -> enfraquece);
 *   4. regulação homeostática da atividade.
 *
 * ATIVAÇÃO INTELIGENTE (ESPARSA): o passo NÃO varre a população
 * inteira. Existe uma FILEIRA de neurônios ativos (a "gaveta" aberta
 * do momento): só eles são propagados, atualizados, regulados e
 * participam da plasticidade. Um neurônio entra na fileira quando
 * recebe injeção, recebe entrada sináptica != 0 ou dispara; sai após
 * BRAIN_ACTIVE_WINDOW passos sem disparar nem receber entrada.
 * Fora da fileira, o neurônio fica DORMENTE e CONGELADO: potencial,
 * energia, fadiga, limiar e idade não mudam, e ele não custa nada
 * por passo — com a fileira vazia, o passo é ~grátis mesmo com
 * milhões de dormentes. Todas as varreduras do passo custam
 * O(ativos), nunca O(população).
 */
#include <stdlib.h>
#include <string.h>
#include <math.h>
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
    b->active_stamp = NULL;
    b->stamp_cap = 0;
    b->active_list = NULL;
    b->n_active = 0;
    b->cap_active = 0;
    b->in_active = NULL;
    b->in_cap = 0;
    b->word_label = NULL;
    b->word_cap = 0;
}

void brain_free(Brain *b)
{
    web_free(&b->web);
    free(b->prev_activation);
    b->prev_activation = NULL;
    b->prev_cap = 0;
    free(b->active_stamp);
    b->active_stamp = NULL;
    b->stamp_cap = 0;
    free(b->active_list);
    b->active_list = NULL;
    b->n_active = 0;
    b->cap_active = 0;
    free(b->in_active);
    b->in_active = NULL;
    b->in_cap = 0;
    free(b->word_label);
    b->word_label = NULL;
    b->word_cap = 0;
}

int brain_add_region(Brain *b, const char *name)
{
    return web_add_region(&b->web, name);
}

/* Garante que os rascunhos por neurônio (ativações anteriores,
 * carimbos e marcas da fileira) tenham capacidade para o índice id,
 * zerando as posições novas dos carimbos e das marcas. */
static int brain_grow_scratch(Brain *b, int id)
{
    if ((size_t)id >= b->prev_cap) {
        size_t ncap = b->prev_cap ? b->prev_cap * 2 : 8;
        double *p;
        while (ncap <= (size_t)id)
            ncap *= 2;
        p = (double *)realloc(b->prev_activation, ncap * sizeof(double));
        if (!p)
            return -1;
        b->prev_activation = p;
        b->prev_cap = ncap;
    }
    if ((size_t)id >= b->stamp_cap) {
        size_t ncap = b->stamp_cap ? b->stamp_cap * 2 : 8;
        uint64_t *p;
        while (ncap <= (size_t)id)
            ncap *= 2;
        p = (uint64_t *)realloc(b->active_stamp, ncap * sizeof(uint64_t));
        if (!p)
            return -1;
        memset(p + b->stamp_cap, 0,
               (ncap - b->stamp_cap) * sizeof(uint64_t));
        b->active_stamp = p;
        b->stamp_cap = ncap;
    }
    if ((size_t)id >= b->in_cap) {
        size_t ncap = b->in_cap ? b->in_cap * 2 : 8;
        unsigned char *p;
        while (ncap <= (size_t)id)
            ncap *= 2;
        p = (unsigned char *)realloc(b->in_active, ncap * sizeof(unsigned char));
        if (!p)
            return -1;
        memset(p + b->in_cap, 0, (ncap - b->in_cap) * sizeof(unsigned char));
        b->in_active = p;
        b->in_cap = ncap;
    }
    /* Rótulos de palavras: -1 = sem rótulo. */
    if ((size_t)id >= b->word_cap) {
        size_t ncap = b->word_cap ? b->word_cap * 2 : 8;
        int *p;
        while (ncap <= (size_t)id)
            ncap *= 2;
        p = (int *)realloc(b->word_label, ncap * sizeof(int));
        if (!p)
            return -1;
        {
            size_t k;
            for (k = b->word_cap; k < ncap; k++)
                p[k] = -1;
        }
        b->word_label = p;
        b->word_cap = ncap;
    }
    return 0;
}

int brain_add_neuron(Brain *b, int region, int spec)
{
    int id = web_add_neuron(&b->web, region, spec);
    if (id < 0)
        return -1;
    if (brain_grow_scratch(b, id) != 0)
        return -1;
    return id;
}

int brain_connect(Brain *b, int from, int to, double weight)
{
    int idx = web_connect(&b->web, from, to, weight);
    if (idx >= 0)
        b->web.synapses[idx].last_step = b->step_count;
    return idx;
}

void brain_touch(Brain *b, int id)
{
    if (id < 0 || (size_t)id >= b->web.n_neurons)
        return;
    /* O carimbo usa o número do passo em curso (entre passos, o
     * próximo): quem é tocado agora está ativo neste passo. */
    b->active_stamp[id] = b->step_count + 1;
    if (b->in_active[id])
        return;
    if (b->n_active >= b->cap_active) {
        size_t ncap = b->cap_active ? b->cap_active * 2 : 8;
        int *p = (int *)realloc(b->active_list, ncap * sizeof(int));
        if (!p)
            return;
        b->active_list = p;
        b->cap_active = ncap;
    }
    b->active_list[b->n_active++] = id;
    b->in_active[id] = 1;
}

size_t brain_active_count(const Brain *b)
{
    return b->n_active;
}

int brain_set_word_label(Brain *b, int id, int word_id)
{
    if (!b || id < 0 || (size_t)id >= b->web.n_neurons)
        return -1;
    if (brain_grow_scratch(b, id) != 0)
        return -1;
    b->word_label[id] = word_id;
    return 0;
}

int brain_word_label(const Brain *b, int id)
{
    if (!b || id < 0 || (size_t)id >= b->web.n_neurons)
        return -1;
    if ((size_t)id >= b->word_cap)
        return -1;
    return b->word_label[id];
}

int brain_inject(Brain *b, int id, double value)
{
    Neuron *n;
    if (!b || !isfinite(value))
        return -1;
    n = web_neuron(&b->web, id);
    if (!n)
        return -1;
    neuron_add_input(n, value);
    brain_touch(b, id);
    return 0;
}

double brain_activity(const Brain *b)
{
    return b->activity;
}

/* Expira da fileira quem não dispara nem recebe entrada há mais de
 * BRAIN_ACTIVE_WINDOW passos. Custa O(ativos): é uma compactação da
 * própria lista, sem tocar na população dormente. */
static void brain_expire_active(Brain *b, uint64_t step)
{
    size_t r, w = 0;
    for (r = 0; r < b->n_active; r++) {
        int id = b->active_list[r];
        if (step - b->active_stamp[id] <= BRAIN_ACTIVE_WINDOW) {
            b->active_list[w++] = id;
        } else {
            b->in_active[id] = 0;
        }
    }
    b->n_active = w;
}

void brain_regulate(Brain *b)
{
    double delta = 0.0;
    size_t i;
    if (b->activity > BRAIN_ACTIVITY_HIGH)
        delta = BRAIN_THRESHOLD_UP;
    else if (b->activity < BRAIN_ACTIVITY_LOW)
        delta = -BRAIN_THRESHOLD_DOWN;
    if (delta == 0.0)
        return;
    /* Só a fileira é regulada: o limiar de um neurônio dormente fica
     * congelado até ele voltar a ser ativado. */
    for (i = 0; i < b->n_active; i++) {
        Neuron *n = &b->web.neurons[b->active_list[i]];
        n->threshold += delta;
        if (n->threshold > NEURON_THRESHOLD_MAX)
            n->threshold = NEURON_THRESHOLD_MAX;
        if (n->threshold < NEURON_THRESHOLD_MIN)
            n->threshold = NEURON_THRESHOLD_MIN;
    }
}

void brain_step(Brain *b)
{
    size_t i, n_sources;
    uint64_t step = b->step_count + 1;
    uint64_t fired = 0;

    /* 0. Expira da fileira quem está quieto há mais que a janela. */
    brain_expire_active(b, step);

    /* 1. Propaga os sinais (ativações do passo anterior): só as
     * sinapses cuja ORIGEM disparou — quem tem activation > 0 está
     * necessariamente na fileira. O destino que recebe entrada != 0
     * entra na fileira. (A varredura completa continua disponível
     * em web_propagate para uso direto da rede.) */
    n_sources = b->n_active;
    for (i = 0; i < n_sources; i++) {
        int id = b->active_list[i];
        Neuron *pre = &b->web.neurons[id];
        int sidx;
        if (pre->activation == 0.0)
            continue;
        for (sidx = b->web.out_head[id]; sidx >= 0;
             sidx = b->web.syn_next_out[sidx]) {
            Synapse *s = &b->web.synapses[sidx];
            Neuron *post = &b->web.neurons[s->to];
            double out = synapse_output(s, pre->activation);
            if (out != 0.0) {
                neuron_add_input(post, out);
                s->use_count++;
                s->last_step = step;
                brain_touch(b, s->to);
            }
        }
    }

    /* 2. Guarda as ativações atuais da fileira: são o "pré" da
     * plasticidade (o sinal que chegou neste passo foi disparado no
     * passo anterior). Dormentes têm ativação 0 por invariante. */
    for (i = 0; i < b->n_active; i++) {
        int id = b->active_list[i];
        b->prev_activation[id] = b->web.neurons[id].activation;
    }

    /* 3. Atualiza cada neurônio DA FILEIRA. Disparar renova o
     * carimbo: quem dispara permanece na fileira. */
    for (i = 0; i < b->n_active; i++) {
        int id = b->active_list[i];
        Neuron *n = &b->web.neurons[id];
        neuron_step(n);
        if (n->activation > 0.0) {
            fired++;
            b->active_stamp[id] = step;
        }
    }
    b->total_firings += fired;
    b->activity = b->web.n_neurons > 0
        ? (double)fired / (double)b->web.n_neurons
        : 0.0;

    /* 4. Plasticidade Hebbiana: só sinapses cuja origem disparou no
     * passo anterior (nas demais, o Hebb é no-op por definição:
     * pré inativo -> nada muda). */
    for (i = 0; i < b->n_active; i++) {
        int id = b->active_list[i];
        int sidx;
        if (b->prev_activation[id] <= 0.0)
            continue;
        for (sidx = b->web.out_head[id]; sidx >= 0;
             sidx = b->web.syn_next_out[sidx]) {
            Synapse *s = &b->web.synapses[sidx];
            Neuron *post = &b->web.neurons[s->to];
            synapse_hebb(s, 1, post->activation > 0.0);
        }
    }

    /* 5. Regulação da atividade (só a fileira). */
    brain_regulate(b);

    b->step_count++;
}

/* ABR — Artificial Brain Runtime
 * core/synapse.c — Sinapse (PLANO.md §3.2, MODELO.md §5–§6)
 */
#include <math.h>

#include "synapse.h"

static double clamp_weight(double w)
{
    if (!isfinite(w))
        return 0.0;
    if (w > SYNAPSE_WEIGHT_MAX)
        return SYNAPSE_WEIGHT_MAX;
    if (w < SYNAPSE_WEIGHT_MIN)
        return SYNAPSE_WEIGHT_MIN;
    return w;
}

void synapse_init(Synapse *s, int from, int to, double weight)
{
    s->from = from;
    s->to = to;
    s->weight = clamp_weight(weight);
    s->plasticity = SYNAPSE_ETA;
    s->direction = 1;
    s->active = isfinite(weight);
    s->use_count = 0;
    s->last_step = 0;
}

double synapse_strength(const Synapse *s)
{
    if (!s || !isfinite(s->weight))
        return 0.0;
    return s->weight < 0.0 ? -s->weight : s->weight;
}

double synapse_output(const Synapse *s, double pre_activation)
{
    if (!s || !s->active || !isfinite(s->weight) ||
        !isfinite(pre_activation))
        return 0.0;
    return s->weight * pre_activation;
}

void synapse_hebb(Synapse *s, int pre_fired, int post_fired)
{
    double eta = s->plasticity;

    if (pre_fired && post_fired) {
        /* LTP: fortalece na direção do sinal que já existe.
         * Peso positivo cresce em direção a +1; negativo, em direção a -1;
         * peso zero vira excitatório. */
        if (s->weight >= 0.0)
            s->weight += eta * (1.0 - s->weight);
        else
            s->weight -= eta * (1.0 + s->weight);
    } else if (pre_fired && !post_fired) {
        /* LTD: o sinal chegou e não provocou disparo — enfraquece
         * em direção a 0. */
        s->weight -= SYNAPSE_LTD_FACTOR * eta * s->weight;
    }
    /* Pré inativo: nada muda. */
    s->weight = clamp_weight(s->weight);
}

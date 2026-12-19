/* ABR — Artificial Brain Runtime
 * core/neural_web.h — Rede neural (PLANO.md §3.4)
 *
 * A rede guarda neurônios organizados em regiões especializadas e as
 * sinapses entre eles. Conexões dentro da mesma região são locais;
 * entre regiões diferentes, são inter-regionais. A propagação usa as
 * ativações do passo anterior (o sinal leva um passo para atravessar
 * uma sinapse).
 */
#ifndef ABR_NEURAL_WEB_H
#define ABR_NEURAL_WEB_H

#include <stddef.h>
#include "neuron.h"
#include "synapse.h"

#define WEB_REGION_NAME_LEN 32

typedef struct {
    char name[WEB_REGION_NAME_LEN];
    int id;
} Region;

typedef struct {
    Neuron *neurons;
    size_t n_neurons;
    size_t cap_neurons;
    Synapse *synapses;
    size_t n_synapses;
    size_t cap_synapses;
    Region *regions;
    size_t n_regions;
    size_t cap_regions;
    /* Lista de adjacência de saída (para a propagação esparsa do
     * cérebro): out_head[n] é o índice da primeira sinapse de saída
     * do neurônio n (ou -1); syn_next_out[s] é a próxima sinapse com
     * a mesma origem da sinapse s (ou -1). Mantidas por web_connect. */
    int *out_head;
    size_t cap_out_head;
    int *syn_next_out;
    size_t cap_syn_next_out;
} NeuralWeb;

/* Inicializa uma rede vazia. */
void web_init(NeuralWeb *web);

/* Libera a memória da rede. */
void web_free(NeuralWeb *web);

/* Cria uma região especializada ("entrada", "processamento", ...).
 * Retorna o id da região, ou -1 em caso de erro. */
int web_add_region(NeuralWeb *web, const char *name);

/* Cria um neurônio numa região. Retorna o id do neurônio, ou -1. */
int web_add_neuron(NeuralWeb *web, int region_id, int spec);

/* Conecta dois neurônios. Retorna o índice da sinapse, ou -1 se os ids
 * forem inválidos, from == to ou o peso não for finito. */
int web_connect(NeuralWeb *web, int from, int to, double weight);

/* Busca um neurônio pelo id (NULL se não existir). */
Neuron *web_neuron(NeuralWeb *web, int id);

/* Busca uma sinapse pelo índice (NULL se não existir). */
Synapse *web_synapse(NeuralWeb *web, size_t index);

/* Região de um neurônio (id da região, ou -1). */
int web_neuron_region(NeuralWeb *web, int neuron_id);

/* Quantas sinapses são locais (mesma região) e inter-regionais. */
size_t web_count_local_synapses(NeuralWeb *web);
size_t web_count_inter_synapses(NeuralWeb *web);

/* Propagação: cada sinapse ativa transmite peso * ativação do neurônio
 * de origem (ativação do passo anterior) para o destino. Atualiza o
 * contador de uso das sinapses que transmitiram. */
void web_propagate(NeuralWeb *web, uint64_t step);

#endif /* ABR_NEURAL_WEB_H */

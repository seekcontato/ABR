/* ABR — Artificial Brain Runtime
 * core/brain.h — Núcleo Neural (PLANO.md §3.3)
 *
 * O cérebro junta a rede e coordena um passo completo de simulação:
 * receber sinais, acumular estímulos, ativar neurônios, propagar,
 * atualizar estados, modificar conexões (Hebb) e regular a atividade.
 */
#ifndef ABR_BRAIN_H
#define ABR_BRAIN_H

#include <stdint.h>
#include "neural_web.h"

typedef struct {
    NeuralWeb web;
    uint64_t step_count;   /* passos de simulação executados */
    uint64_t total_firings; /* disparos totais desde o início */
    double activity;       /* fração de neurônios ativos no último passo */
    double *prev_activation; /* rascunho: ativações do passo anterior */
    size_t prev_cap;
} Brain;

/* Inicializa um cérebro vazio. */
void brain_init(Brain *b);

/* Libera a memória do cérebro. */
void brain_free(Brain *b);

/* Atalhos para a rede: região, neurônio, conexão. */
int brain_add_region(Brain *b, const char *name);
int brain_add_neuron(Brain *b, int region, int spec);
int brain_connect(Brain *b, int from, int to, double weight);

/* Injeta um estímulo externo num neurônio. Retorna 0 ou -1 (id inválido). */
int brain_inject(Brain *b, int id, double value);

/* Um passo completo de simulação (ver MODELO.md §7). */
void brain_step(Brain *b);

/* Regulação homeostática: atividade alta demais eleva os limiares,
 * atividade baixa demais reduz os limiares (ver MODELO.md §8). */
void brain_regulate(Brain *b);

/* Fração de neurônios ativos no último passo (0..1). */
double brain_activity(const Brain *b);

#endif /* ABR_BRAIN_H */

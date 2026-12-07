/* ABR — Artificial Brain Runtime
 * core/neuron.h — Neurônio (PLANO.md §3.1)
 *
 * Um neurônio tem potencial interno (V), limiar de disparo, energia,
 * fadiga, repouso, idade neural, histórico de atividade e especialização.
 * A matemática está documentada em MODELO.md e implementada em neuron.c.
 */
#ifndef ABR_NEURON_H
#define ABR_NEURON_H

#include <stdint.h>

/* Constantes do modelo (ver MODELO.md §1–§4). */
#define NEURON_DECAY 0.85            /* decaimento do potencial por passo */
#define NEURON_THRESHOLD 1.0         /* limiar base de disparo */
#define NEURON_THRESHOLD_MIN 0.5     /* piso do limiar (regulação) */
#define NEURON_THRESHOLD_MAX 2.0     /* teto do limiar (regulação) */
#define NEURON_ENERGY_MAX 1.0        /* energia máxima */
#define NEURON_ENERGY_MIN_FIRE 0.2   /* energia mínima para disparar */
#define NEURON_ENERGY_COST 0.15      /* energia gasta por disparo */
#define NEURON_ENERGY_RECOVERY 0.05  /* energia recuperada por passo em repouso */
#define NEURON_FATIGUE_PER_FIRE 0.10 /* fadiga ganha por disparo */
#define NEURON_FATIGUE_DECAY 0.95    /* decaimento da fadiga por passo sem disparo */
#define NEURON_FATIGUE_THRESHOLD_EFFECT 0.5 /* quanto a fadiga eleva o limiar */

/* Especialização funcional do neurônio. */
typedef enum {
    NEURON_SPEC_GERAL = 0,
    NEURON_SPEC_ENTRADA = 1,
    NEURON_SPEC_SAIDA = 2,
    NEURON_SPEC_MEMORIA = 3
} NeuronSpec;

/* Estado atual do neurônio. */
typedef enum {
    NEURON_RESTING = 0,  /* em repouso */
    NEURON_ACTIVE = 1,   /* disparou neste passo */
    NEURON_FATIGUED = 2  /* fadigado ou sem energia para disparar */
} NeuronState;

typedef struct {
    int id;                /* identificador único na rede */
    double potential;      /* V — potencial interno */
    double threshold;      /* limiar base de disparo (theta) */
    double activation;     /* 1.0 se disparou neste passo, 0.0 caso contrário */
    double energy;         /* 0..1 — energia disponível */
    double fatigue;        /* 0..1 — fadiga acumulada */
    int resting;           /* 1 = em período refratário neste passo */
    int refractory;        /* passos restantes de repouso obrigatório */
    uint64_t age;          /* idade neural (passos vividos) */
    uint64_t fired_count;  /* histórico de atividade (disparos totais) */
    int specialization;    /* NeuronSpec */
    int region;            /* id da região a que pertence (-1 = nenhuma) */
    double input_acc;      /* estímulos acumulados neste passo */
} Neuron;

/* Inicializa o neurônio com os valores padrão do modelo. */
void neuron_init(Neuron *n, int id, int spec);

/* Acumula um estímulo (externo ou sináptico) para o próximo passo. */
void neuron_add_input(Neuron *n, double value);

/* Um passo de simulação: integra, dispara ou descansa, atualiza energia
 * e fadiga. Ver MODELO.md §1–§4. */
void neuron_step(Neuron *n);

/* Limiar efetivo neste momento: theta + 0.5 * fadiga. */
double neuron_effective_threshold(const Neuron *n);

/* Estado atual (repouso / ativo / fatigado). */
int neuron_state(const Neuron *n);

/* 1 se o neurônio está em período refratário, 0 caso contrário. */
int neuron_is_resting(const Neuron *n);

/* Nome da especialização ("geral", "entrada", "saida", "memoria"). */
const char *neuron_spec_name(int spec);

#endif /* ABR_NEURON_H */

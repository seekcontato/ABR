/* ABR — Artificial Brain Runtime
 * tests/teste_unidade.c — Suíte de testes da v0.1.0 (sem framework externo)
 *
 * Cada CHECA é uma checagem contada. Roda com `make test`.
 */
#include <stdio.h>
#include <string.h>
#include "core/brain.h"

static int checks_ok = 0;
static int checks_fail = 0;

#define CHECA(cond) do { \
    if (cond) { checks_ok++; printf("ok: %s\n", #cond); } \
    else { checks_fail++; printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static int approx(double a, double b)
{
    double d = a - b;
    if (d < 0.0)
        d = -d;
    return d < 1e-9;
}

/* ---------------- Neurônio ---------------- */

static void teste_neuron(void)
{
    Neuron n;

    neuron_init(&n, 3, NEURON_SPEC_ENTRADA);
    CHECA(n.id == 3);
    CHECA(approx(n.potential, 0.0));
    CHECA(approx(n.threshold, 1.0));
    CHECA(approx(n.energy, 1.0));
    CHECA(approx(n.fatigue, 0.0));
    CHECA(approx(n.activation, 0.0));
    CHECA(n.age == 0);
    CHECA(n.fired_count == 0);
    CHECA(n.specialization == NEURON_SPEC_ENTRADA);
    CHECA(n.region == -1);
    CHECA(n.resting == 0);
    CHECA(neuron_state(&n) == NEURON_RESTING);

    /* Abaixo do limiar: acumula, não dispara. */
    neuron_add_input(&n, 0.5);
    neuron_step(&n);
    CHECA(approx(n.potential, 0.5));
    CHECA(approx(n.activation, 0.0));
    CHECA(n.age == 1);

    /* Acima do limiar: dispara, zera o potencial, gasta energia. */
    neuron_add_input(&n, 1.0);
    neuron_step(&n);
    CHECA(approx(n.activation, 1.0));
    CHECA(n.fired_count == 1);
    CHECA(approx(n.potential, 0.0));
    CHECA(approx(n.energy, 0.85));
    CHECA(approx(n.fatigue, 0.10));
    CHECA(neuron_state(&n) == NEURON_ACTIVE);

    /* Período refratário: nem com estímulo forte dispara. */
    neuron_add_input(&n, 5.0);
    neuron_step(&n);
    CHECA(approx(n.activation, 0.0));
    CHECA(n.resting == 1);
    CHECA(approx(n.energy, 0.90));
    CHECA(approx(n.fatigue, 0.095));

    /* Depois do refratário, dispara de novo (limiar efetivo com fadiga). */
    neuron_add_input(&n, 1.1);
    neuron_step(&n);
    CHECA(approx(n.activation, 1.0));
    CHECA(n.fired_count == 2);

    /* Decaimento do potencial sem estímulo. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    neuron_add_input(&n, 0.5);
    neuron_step(&n);
    CHECA(approx(n.potential, 0.5));
    neuron_step(&n);
    CHECA(approx(n.potential, 0.425));
    neuron_step(&n);
    CHECA(approx(n.potential, 0.36125));
    CHECA(n.age == 3);

    /* Fadiga eleva o limiar efetivo. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    n.fatigue = 1.0;
    CHECA(approx(neuron_effective_threshold(&n), 1.5));
    neuron_add_input(&n, 1.2);
    neuron_step(&n);
    CHECA(approx(n.activation, 0.0));
    neuron_add_input(&n, 2.0);
    neuron_step(&n);
    CHECA(approx(n.activation, 1.0));

    /* Sem energia, não dispara. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    n.energy = 0.1;
    neuron_add_input(&n, 5.0);
    neuron_step(&n);
    CHECA(approx(n.activation, 0.0));
    CHECA(approx(n.energy, 0.15));
    CHECA(neuron_state(&n) == NEURON_FATIGUED);

    /* Recuperação de energia em repouso. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    neuron_add_input(&n, 1.5);
    neuron_step(&n);
    CHECA(approx(n.energy, 0.85));
    neuron_step(&n);
    CHECA(approx(n.energy, 0.90));
    neuron_step(&n);
    CHECA(approx(n.energy, 0.95));

    /* Fadiga alta = estado fatigado. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    n.fatigue = 0.8;
    CHECA(neuron_state(&n) == NEURON_FATIGUED);

    /* Nomes das especializações. */
    CHECA(strcmp(neuron_spec_name(NEURON_SPEC_ENTRADA), "entrada") == 0);
    CHECA(strcmp(neuron_spec_name(NEURON_SPEC_SAIDA), "saida") == 0);
    CHECA(strcmp(neuron_spec_name(NEURON_SPEC_MEMORIA), "memoria") == 0);
    CHECA(strcmp(neuron_spec_name(NEURON_SPEC_GERAL), "geral") == 0);
}

/* ---------------- Sinapse ---------------- */

static void teste_synapse(void)
{
    Synapse s;

    synapse_init(&s, 0, 1, 0.5);
    CHECA(s.from == 0);
    CHECA(s.to == 1);
    CHECA(approx(s.weight, 0.5));
    CHECA(approx(synapse_strength(&s), 0.5));
    CHECA(s.active == 1);
    CHECA(s.direction == 1);
    CHECA(s.use_count == 0);
    CHECA(approx(s.plasticity, 0.05));

    synapse_init(&s, 0, 1, -0.7);
    CHECA(approx(synapse_strength(&s), 0.7));

    /* Transmissão. */
    synapse_init(&s, 0, 1, 0.5);
    CHECA(approx(synapse_output(&s, 1.0), 0.5));
    CHECA(approx(synapse_output(&s, 0.0), 0.0));
    s.active = 0;
    CHECA(approx(synapse_output(&s, 1.0), 0.0));

    /* Hebb LTP: pré e pós ativos fortalecem. */
    synapse_init(&s, 0, 1, 0.5);
    synapse_hebb(&s, 1, 1);
    CHECA(approx(s.weight, 0.525));
    synapse_hebb(&s, 1, 1);
    CHECA(approx(s.weight, 0.54875));

    /* LTP com peso negativo fortalece a inibição. */
    synapse_init(&s, 0, 1, -0.5);
    synapse_hebb(&s, 1, 1);
    CHECA(approx(s.weight, -0.525));

    /* LTP com peso zero vira excitatório. */
    synapse_init(&s, 0, 1, 0.0);
    synapse_hebb(&s, 1, 1);
    CHECA(approx(s.weight, 0.05));

    /* Hebb LTD: pré ativo e pós inativo enfraquece em direção a 0. */
    synapse_init(&s, 0, 1, 0.5);
    synapse_hebb(&s, 1, 0);
    CHECA(approx(s.weight, 0.49375));
    synapse_init(&s, 0, 1, -0.5);
    synapse_hebb(&s, 1, 0);
    CHECA(approx(s.weight, -0.49375));

    /* Pré inativo: nada muda. */
    synapse_init(&s, 0, 1, 0.5);
    synapse_hebb(&s, 0, 1);
    CHECA(approx(s.weight, 0.5));

    /* O peso nunca passa de [-1, 1]. */
    synapse_init(&s, 0, 1, 0.99);
    int i;
    for (i = 0; i < 200; i++)
        synapse_hebb(&s, 1, 1);
    CHECA(s.weight <= 1.0);
    CHECA(s.weight > 0.99);
    synapse_init(&s, 0, 1, -0.99);
    for (i = 0; i < 200; i++)
        synapse_hebb(&s, 1, 1);
    CHECA(s.weight >= -1.0);
    CHECA(s.weight < -0.99);
}

/* ---------------- Rede ---------------- */

static void teste_web(void)
{
    NeuralWeb web;
    web_init(&web);
    CHECA(web.n_neurons == 0);
    CHECA(web.n_synapses == 0);
    CHECA(web.n_regions == 0);

    CHECA(web_add_region(&web, "") == -1);
    int r_in = web_add_region(&web, "entrada");
    int r_proc = web_add_region(&web, "processamento");
    CHECA(r_in == 0);
    CHECA(r_proc == 1);

    CHECA(web_add_neuron(&web, 5, NEURON_SPEC_GERAL) == -1);
    int a = web_add_neuron(&web, r_in, NEURON_SPEC_ENTRADA);
    int b = web_add_neuron(&web, r_in, NEURON_SPEC_ENTRADA);
    int c = web_add_neuron(&web, r_proc, NEURON_SPEC_GERAL);
    int d = web_add_neuron(&web, r_proc, NEURON_SPEC_GERAL);
    CHECA(a == 0);
    CHECA(b == 1);
    CHECA(c == 2);
    CHECA(d == 3);
    CHECA(web_neuron_region(&web, 0) == 0);
    CHECA(web_neuron_region(&web, 2) == 1);
    CHECA(web_neuron_region(&web, 99) == -1);
    CHECA(web_neuron(&web, 99) == NULL);
    CHECA(web_synapse(&web, 99) == NULL);

    CHECA(web_connect(&web, 99, 1, 0.5) == -1);
    CHECA(web_connect(&web, 0, 99, 0.5) == -1);
    CHECA(web_connect(&web, 0, 0, 0.5) == -1);
    CHECA(web_connect(&web, a, b, 0.8) == 0);
    CHECA(web_connect(&web, c, d, 0.8) == 1);
    CHECA(web_connect(&web, a, c, 0.8) == 2);
    CHECA(web_count_local_synapses(&web) == 2);
    CHECA(web_count_inter_synapses(&web) == 1);

    /* Propagação: o sinal atravessa a sinapse em um passo. */
    NeuralWeb w2;
    web_init(&w2);
    int r = web_add_region(&w2, "teste");
    int x = web_add_neuron(&w2, r, NEURON_SPEC_ENTRADA);
    int y = web_add_neuron(&w2, r, NEURON_SPEC_SAIDA);
    web_connect(&w2, x, y, 1.0);
    web_neuron(&w2, x)->activation = 1.0;
    web_propagate(&w2, 7);
    CHECA(approx(web_neuron(&w2, y)->input_acc, 1.0));
    CHECA(web_synapse(&w2, 0)->use_count == 1);
    CHECA(web_synapse(&w2, 0)->last_step == 7);
    neuron_step(web_neuron(&w2, y));
    CHECA(approx(web_neuron(&w2, y)->activation, 1.0));

    /* Sinapse inativa não transmite. */
    web_init(&w2);
    r = web_add_region(&w2, "teste");
    x = web_add_neuron(&w2, r, NEURON_SPEC_ENTRADA);
    y = web_add_neuron(&w2, r, NEURON_SPEC_SAIDA);
    web_connect(&w2, x, y, 1.0);
    web_synapse(&w2, 0)->active = 0;
    web_neuron(&w2, x)->activation = 1.0;
    web_propagate(&w2, 1);
    CHECA(approx(web_neuron(&w2, y)->input_acc, 0.0));
    CHECA(web_synapse(&w2, 0)->use_count == 0);

    /* Pré inativo não transmite. */
    web_synapse(&w2, 0)->active = 1;
    web_neuron(&w2, x)->activation = 0.0;
    web_propagate(&w2, 2);
    CHECA(approx(web_neuron(&w2, y)->input_acc, 0.0));

    web_free(&web);
    web_free(&w2);
}

/* ---------------- Cérebro ---------------- */

static void teste_brain(void)
{
    Brain b;
    brain_init(&b);
    CHECA(b.step_count == 0);
    CHECA(approx(brain_activity(&b), 0.0));

    CHECA(brain_add_neuron(&b, 5, NEURON_SPEC_GERAL) == -1);
    int r_in = brain_add_region(&b, "entrada");
    int r_proc = brain_add_region(&b, "processamento");
    int r_out = brain_add_region(&b, "saida");
    int n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n2 = brain_add_neuron(&b, r_out, NEURON_SPEC_SAIDA);
    CHECA(n0 == 0);
    CHECA(n1 == 1);
    CHECA(n2 == 2);
    CHECA(brain_connect(&b, n0, n1, 1.0) == 0);
    CHECA(brain_connect(&b, n1, n2, 1.0) == 1);

    CHECA(brain_inject(&b, 99, 2.0) == -1);
    CHECA(brain_inject(&b, n0, 2.0) == 0);

    /* Passo 1: só a entrada dispara. */
    brain_step(&b);
    CHECA(b.step_count == 1);
    CHECA(b.total_firings == 1);
    CHECA(approx(web_neuron(&b.web, n0)->activation, 1.0));
    CHECA(approx(web_neuron(&b.web, n1)->activation, 0.0));
    CHECA(approx(brain_activity(&b), 1.0 / 3.0));

    /* Passo 2: o sinal chega ao processamento. */
    brain_step(&b);
    CHECA(approx(web_neuron(&b.web, n1)->activation, 1.0));
    CHECA(approx(web_neuron(&b.web, n0)->activation, 0.0));

    /* Passo 3: o sinal chega à saída. */
    brain_step(&b);
    CHECA(approx(web_neuron(&b.web, n2)->activation, 1.0));

    /* Hebb: duas entradas convergindo fortalecem a sinapse usada. */
    Brain b2;
    brain_init(&b2);
    int r = brain_add_region(&b2, "entrada");
    int rp = brain_add_region(&b2, "proc");
    int a0 = brain_add_neuron(&b2, r, NEURON_SPEC_ENTRADA);
    int a1 = brain_add_neuron(&b2, r, NEURON_SPEC_ENTRADA);
    int a2 = brain_add_neuron(&b2, rp, NEURON_SPEC_GERAL);
    brain_connect(&b2, a0, a2, 0.6);
    brain_connect(&b2, a1, a2, 0.6);
    brain_inject(&b2, a0, 2.0);
    brain_inject(&b2, a1, 2.0);
    brain_step(&b2);
    brain_step(&b2);
    CHECA(approx(web_neuron(&b2.web, a2)->activation, 1.0));
    CHECA(approx(web_synapse(&b2.web, 0)->weight, 0.62));
    CHECA(approx(web_synapse(&b2.web, 1)->weight, 0.62));
    CHECA(b2.total_firings == 3);

    /* Regulação: atividade alta eleva os limiares. */
    Brain b3;
    brain_init(&b3);
    r = brain_add_region(&b3, "tudo");
    int i;
    for (i = 0; i < 4; i++)
        brain_add_neuron(&b3, r, NEURON_SPEC_GERAL);
    for (i = 0; i < 4; i++)
        brain_inject(&b3, i, 2.0);
    brain_step(&b3);
    CHECA(approx(brain_activity(&b3), 1.0));
    for (i = 0; i < 4; i++)
        CHECA(approx(web_neuron(&b3.web, i)->threshold, 1.05));

    /* Regulação: atividade baixa reduz os limiares. */
    Brain b4;
    brain_init(&b4);
    r = brain_add_region(&b4, "tudo");
    brain_add_neuron(&b4, r, NEURON_SPEC_GERAL);
    brain_add_neuron(&b4, r, NEURON_SPEC_GERAL);
    brain_step(&b4);
    CHECA(approx(brain_activity(&b4), 0.0));
    CHECA(approx(web_neuron(&b4.web, 0)->threshold, 0.98));
    CHECA(approx(web_neuron(&b4.web, 1)->threshold, 0.98));

    /* Atividade parcial. */
    Brain b5;
    brain_init(&b5);
    r = brain_add_region(&b5, "tudo");
    for (i = 0; i < 4; i++)
        brain_add_neuron(&b5, r, NEURON_SPEC_GERAL);
    brain_inject(&b5, 0, 2.0);
    brain_step(&b5);
    CHECA(approx(brain_activity(&b5), 0.25));

    brain_free(&b);
    brain_free(&b2);
    brain_free(&b3);
    brain_free(&b4);
    brain_free(&b5);
}

int main(void)
{
    printf("ABR — testes da v0.1.0\n\n");
    teste_neuron();
    teste_synapse();
    teste_web();
    teste_brain();
    printf("\n%d ok, %d falharam\n", checks_ok, checks_fail);
    if (checks_fail == 0) {
        printf("todos os testes passaram\n");
        return 0;
    }
    return 1;
}

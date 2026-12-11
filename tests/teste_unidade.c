/* ABR — Artificial Brain Runtime
 * tests/teste_unidade.c — Suíte de testes da v0.9.3 (sem framework externo)
 *
 * Cada CHECA é uma checagem contada. Roda com `make test`.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/brain.h"
#include "core/cerebro_geracao.h"
#include "core/life.h"
#include "core/reconstrucao.h"
#include "core/nucleo5.h"
#include "core/nucleo_memoria.h"
#include "runtime/scheduler.h"
#include "language/tokenizer.h"
#include "language/vocabulary.h"
#include "language/generation.h"
#include "language/giria.h"
#include "network/autoregressive.h"
#include "training/continuous.h"
#include "training/autonomo.h"
#include "knowledge/concept.h"
#include "memory/memory.h"
#include "cognition/thinking.h"
#include "cognition/reasoning.h"
#include "cognition/conversa.h"
#include "cognition/calculo.h"
#include "cognition/cerebro_humano.h"
#include "mental/simulation.h"
#include "web/server.h"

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

/* Arquivos temporários dos testes: no diretório atual, não em /tmp
 * (que não existe no Termux por padrão). Removidos ao fim da suíte
 * (e no início, caso uma execução anterior tenha sido interrompida). */
static const char *tmp_teste_arquivos[] = {
    "abr_teste_v030.bin",
    "abr_lixo.bin",
    "abr_teste_ckpt.bin",
    "abr_teste_v1.bin",
    "abr_teste_v1_resave.bin",
    "abr_teste_conceitos.txt",
    "abr_teste_hipocampo.bin",
    "abr_teste_conceitos2.txt",
    "abr_teste_memoria.txt",
    "abr_teste_memoria2.txt",
    "abr_teste_memoria_ruim.txt",
    "abr_teste_conversas.txt",
    "abr_teste_modelo.bin",
    "abr_teste_modelo.bin.tmp",
    "abr_teste_char.bin",
    "abr_teste_nucleo.bin",
    "abr_teste_nucleo_trunc.bin",
    "abr_teste_cerebro.bin",
    "abr_teste_posw.bin",
    "abr_teste_v3.bin",
    "abr_teste_mlp.bin",
    "abr_teste_mlp_cerebro.bin",
    NULL
};

static void limpa_temporarios_teste(void)
{
    int i;
    for (i = 0; tmp_teste_arquivos[i]; i++)
        remove(tmp_teste_arquivos[i]);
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

    /* Regulação esparsa (decisão do Sergio, 2026-12-08): neurônio
     * nunca estimulado está DORMENTE e CONGELADO — a regulação
     * homeostática só alcança a fileira ativa. Sem estímulo, o
     * limiar NÃO se move (antes: regulação global baixava a 0.98). */
    Brain b4;
    brain_init(&b4);
    r = brain_add_region(&b4, "tudo");
    brain_add_neuron(&b4, r, NEURON_SPEC_GERAL);
    brain_add_neuron(&b4, r, NEURON_SPEC_GERAL);
    brain_step(&b4);
    CHECA(approx(brain_activity(&b4), 0.0));
    CHECA(brain_active_count(&b4) == 0);
    CHECA(approx(web_neuron(&b4.web, 0)->threshold, 1.0));
    CHECA(approx(web_neuron(&b4.web, 1)->threshold, 1.0));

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

/* ---------------- Sistema Neural Vivo ---------------- */

static void teste_life(void)
{
    Life l;
    Brain b;
    life_init(&l);
    CHECA(l.rest_cycles == 0);
    CHECA(l.decayed == 0);
    CHECA(l.pruned == 0);

    /* Repouso: energia extra e fadiga menor. */
    brain_init(&b);
    int r = brain_add_region(&b, "tudo");
    int n0 = brain_add_neuron(&b, r, NEURON_SPEC_GERAL);
    Neuron *n = web_neuron(&b.web, n0);
    n->energy = 0.5;
    n->fatigue = 0.8;
    life_rest(&l, &b);
    CHECA(l.rest_cycles == 1);
    CHECA(approx(n->energy, 0.6));   /* 0.5 + 0.10 */
    CHECA(approx(n->fatigue, 0.72)); /* 0.8 * 0.90 */

    /* Repouso não passa de energia 1.0. */
    n->energy = 0.95;
    life_rest(&l, &b);
    CHECA(approx(n->energy, 1.0));
    CHECA(l.rest_cycles == 2);

    /* Manutenção: sinapse usada recentemente não enfraquece.
     * (O peso cai de 0.8 para 0.79 pelo LTD de Hebb no passo 2, não
     * pela manutenção: pré disparou e pós não.) */
    Brain b2;
    brain_init(&b2);
    Life l2;
    life_init(&l2);
    r = brain_add_region(&b2, "tudo");
    int a = brain_add_neuron(&b2, r, NEURON_SPEC_ENTRADA);
    int c = brain_add_neuron(&b2, r, NEURON_SPEC_GERAL);
    brain_connect(&b2, a, c, 0.8);
    brain_inject(&b2, a, 2.0);
    brain_step(&b2);   /* a dispara */
    brain_step(&b2);   /* o sinal chega a c: last_step = 2 */
    Synapse *s = web_synapse(&b2.web, 0);
    CHECA(s->last_step == 2);
    CHECA(approx(s->weight, 0.79));
    life_maintenance(&l2, &b2, LIFE_IDLE_STEPS, LIFE_MIN_WEIGHT);
    CHECA(approx(s->weight, 0.79));   /* usada há 0 passos: nada muda */
    CHECA(l2.decayed == 0);

    /* Sinapse sem uso por 6 passos enfraquece 10%. */
    int i;
    for (i = 0; i < 6; i++)
        brain_step(&b2);
    /* step_count = 8; last_step = 2 -> 8-2 = 6 > 5 */
    life_maintenance(&l2, &b2, LIFE_IDLE_STEPS, LIFE_MIN_WEIGHT);
    CHECA(approx(s->weight, 0.711));  /* 0.79 * 0.90 */
    CHECA(l2.decayed == 1);
    CHECA(s->active == 1);

    /* Desuso contínuo poda a sinapse quando |peso| < 0.10. */
    for (i = 0; i < 40; i++) {
        brain_step(&b2);
        life_maintenance(&l2, &b2, LIFE_IDLE_STEPS, LIFE_MIN_WEIGHT);
        if (!s->active)
            break;
    }
    CHECA(s->active == 0);
    CHECA(l2.pruned == 1);

    /* Sinapse inativa não é tocada de novo. */
    uint64_t decayed_antes = l2.decayed;
    life_maintenance(&l2, &b2, LIFE_IDLE_STEPS, LIFE_MIN_WEIGHT);
    CHECA(l2.decayed == decayed_antes);
    CHECA(l2.pruned == 1);

    brain_free(&b);
    brain_free(&b2);
}

static void teste_life_desenvolvimento(void)
{
    Life l;
    Brain b;
    life_init(&l);
    CHECA(l.born == 0);
    CHECA(l.replaced == 0);

    /* Nascimento: a rede cresce em lotes pequenos e o recém-nascido
     * nasce ligado aos neurônios que já existiam. */
    brain_init(&b);
    int r = brain_add_region(&b, "tudo");
    int n0 = brain_add_neuron(&b, r, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r, NEURON_SPEC_GERAL);
    brain_connect(&b, n0, n1, 0.5);
    life_develop(&l, &b);
    CHECA(b.web.n_neurons == 2 + LIFE_BIRTH_BATCH);
    CHECA(l.born == LIFE_BIRTH_BATCH);
    CHECA(l.replaced == 0);
    {
        size_t i, ligacoes = 0;
        for (i = 0; i < b.web.n_synapses; i++) {
            Synapse *s = &b.web.synapses[i];
            if (s->active && (s->from == 2 || s->to == 2))
                ligacoes++;
        }
        CHECA(ligacoes == LIFE_BIRTH_LINKS);
    }
    life_develop(&l, &b);
    CHECA(b.web.n_neurons == 2 + 2 * LIFE_BIRTH_BATCH);
    CHECA(l.born == 2 * LIFE_BIRTH_BATCH);
    brain_free(&b);

    /* Teto: o crescimento para em LIFE_MAX_NEURONS.
     * Materializar 5M de neurônios só para o teste custaria ~1,2 GB
     * (e quebraria o `make test` no celular), então o teste coloca a
     * rede "no teto" e verifica que a semeadura não faz nascer mais
     * ninguém: com a população no teto, life_seed não entra no laço
     * de nascimento — e life_birth retorna antes de tocar nos arrays
     * quando existing >= LIFE_MAX_NEURONS. O valor do teto em si é
     * pinado em teste_brain_esparso. */
    {
        Life l2;
        Brain b2;
        size_t real_n;
        life_init(&l2);
        brain_init(&b2);
        r = brain_add_region(&b2, "tudo");
        brain_add_neuron(&b2, r, NEURON_SPEC_GERAL);
        real_n = b2.web.n_neurons;
        b2.web.n_neurons = (size_t)LIFE_MAX_NEURONS; /* rede "no teto" */
        life_seed(&l2, &b2, LIFE_MAX_NEURONS + 100); /* alvo acima do teto */
        CHECA(b2.web.n_neurons == (size_t)LIFE_MAX_NEURONS); /* nada nasceu */
        CHECA(l2.born == 0);
        b2.web.n_neurons = real_n; /* devolve antes de liberar */
        brain_free(&b2);
    }

    /* Substituição com herança: o fraco (velho e sem disparos) é
     * aposentado e o novo herda região, especialização e sinapses. */
    {
        Life l3;
        Brain b3;
        size_t i;
        int herda_in = 0, herda_out = 0;
        life_init(&l3);
        brain_init(&b3);
        r = brain_add_region(&b3, "tudo");
        int a = brain_add_neuron(&b3, r, NEURON_SPEC_ENTRADA);
        int fraco = brain_add_neuron(&b3, r, NEURON_SPEC_GERAL);
        int c = brain_add_neuron(&b3, r, NEURON_SPEC_SAIDA);
        brain_connect(&b3, a, fraco, 0.6);
        brain_connect(&b3, fraco, c, -0.4);
        web_neuron(&b3.web, fraco)->age = LIFE_WEAK_MIN_AGE + 1;

        life_develop(&l3, &b3);
        CHECA(l3.replaced == 1);
        CHECA(b3.web.n_neurons == 3 + 1 + LIFE_BIRTH_BATCH);
        /* O substituto é o primeiro neurônio criado no ciclo (id 3). */
        CHECA(b3.web.neurons[3].region == r);
        CHECA(b3.web.neurons[3].specialization == NEURON_SPEC_GERAL);
        for (i = 0; i < b3.web.n_synapses; i++) {
            Synapse *s = &b3.web.synapses[i];
            if (!s->active)
                continue;
            if (s->from == a && s->to == 3 && approx(s->weight, 0.6))
                herda_in = 1;
            if (s->from == 3 && s->to == c && approx(s->weight, -0.4))
                herda_out = 1;
        }
        CHECA(herda_in == 1);   /* a -> novo, mesmo peso */
        CHECA(herda_out == 1);  /* novo -> c, mesmo peso */
        /* As sinapses antigas do fraco foram desativadas. */
        CHECA(web_synapse(&b3.web, 0)->active == 0);
        CHECA(web_synapse(&b3.web, 1)->active == 0);
        /* O velho ficou inerte, sem sair do array. */
        CHECA(approx(web_neuron(&b3.web, fraco)->threshold,
                     NEURON_THRESHOLD_MAX));
        CHECA(web_neuron(&b3.web, fraco)->energy == 0.0);
        CHECA(web_neuron(&b3.web, fraco)->resting == 1);
        /* E não é substituído de novo no ciclo seguinte. */
        life_develop(&l3, &b3);
        CHECA(l3.replaced == 1);
        brain_free(&b3);
    }
}

/* ---------------- Scheduler ---------------- */

static void teste_scheduler(void)
{
    Brain b;
    Scheduler s;
    brain_init(&b);
    int r_in = brain_add_region(&b, "entrada");
    int r_out = brain_add_region(&b, "saida");
    int n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r_out, NEURON_SPEC_SAIDA);
    brain_connect(&b, n0, n1, 1.0);

    scheduler_init(&s, &b);
    CHECA(s.brain == &b);
    CHECA(s.cycles == 0);
    CHECA(s.rest_cycles == 0);
    CHECA(s.n_queued == 0);
    CHECA(s.dropped == 0);

    /* Estímulo enfileirado entra no próximo ciclo (ENTRADA antes do PASSO). */
    CHECA(scheduler_inject(&s, n0, 2.0) == 0);
    CHECA(s.n_queued == 1);
    scheduler_cycle(&s);
    CHECA(s.cycles == 1);
    CHECA(approx(web_neuron(&b.web, n0)->activation, 1.0));
    CHECA(s.rest_mode == 0);

    /* Ciclo 2: o sinal chega a n1; ciclo 3: nada dispara -> repouso. */
    scheduler_cycle(&s);
    CHECA(approx(web_neuron(&b.web, n1)->activation, 1.0));
    CHECA(s.rest_mode == 0);
    scheduler_cycle(&s);
    CHECA(s.rest_mode == 1);
    CHECA(s.rest_cycles == 1);
    CHECA(s.life.rest_cycles == 1);

    /* Fila cheia descarta e conta. */
    int i;
    for (i = 0; i < SCHEDULER_INPUT_QUEUE; i++)
        scheduler_inject(&s, n0, 0.1);
    CHECA(s.n_queued == SCHEDULER_INPUT_QUEUE);
    CHECA(scheduler_inject(&s, n0, 0.1) == -1);
    CHECA(s.dropped == 1);
    scheduler_cycle(&s);  /* drena a fila: 64 x 0.1 = 6.4 em n0 */
    CHECA(s.n_queued == 0);
    CHECA(approx(web_neuron(&b.web, n0)->activation, 1.0));

    /* scheduler_run roda N ciclos. */
    uint64_t antes = s.cycles;
    scheduler_run(&s, 5);
    CHECA(s.cycles == antes + 5);

    brain_free(&b);
}

/* ---------------- Vocabulário ---------------- */

static void teste_life_semeadura(void)
{
    Brain b;
    Life l;
    int r;

    life_init(&l);
    brain_init(&b);
    r = brain_add_region(&b, "tudo");
    CHECA(r >= 0);
    life_seed(&l, &b, LIFE_DEFAULT_NEURONS);
    CHECA(b.web.n_neurons == (size_t)LIFE_DEFAULT_NEURONS);
    CHECA(l.born == (uint64_t)LIFE_DEFAULT_NEURONS);
    /* Cada neurônio (menos o primeiro) nasce com sinapses. */
    CHECA(b.web.n_synapses >= (size_t)(LIFE_DEFAULT_NEURONS - 1));
    /* A semeadura padrão (2.000) NÃO é mais o teto: com o horizonte
     * de 5 milhões (LIFE_MAX_NEURONS), desenvolver faz nascer mais
     * um lote — o crescimento continua em lotes rumo ao teto. */
    life_develop(&l, &b);
    CHECA(b.web.n_neurons == (size_t)LIFE_DEFAULT_NEURONS + LIFE_BIRTH_BATCH);
    /* Crescimento gradual: mais 10 ciclos nascem 10 lotes de 2, sem
     * pulo e sem estouro — a população sobe aos poucos rumo ao teto. */
    {
        int c;
        for (c = 0; c < 10; c++)
            life_develop(&l, &b);
        CHECA(b.web.n_neurons == (size_t)LIFE_DEFAULT_NEURONS + 11 * LIFE_BIRTH_BATCH);
        CHECA(l.born == (uint64_t)LIFE_DEFAULT_NEURONS + 11 * LIFE_BIRTH_BATCH);
        CHECA(l.replaced == 0); /* ninguém fraco: idades zeradas */
    }
    brain_free(&b);
}

/* ---------------- Ativação inteligente (esparsa) ---------------- */

static void teste_brain_esparso(void)
{
    /* (c) Constantes dos 5 milhões: teto de 5M, semeadura de 2 mil. */
    CHECA(LIFE_MAX_NEURONS == 5000000);
    CHECA(LIFE_DEFAULT_NEURONS == 2000);

    /* (a) Dormente congelado: nunca tocado, o neurônio atravessa os
     * passos com potencial intacto e sem envelhecer. */
    {
        Brain b;
        int r, i;
        Neuron *n;
        brain_init(&b);
        r = brain_add_region(&b, "tudo");
        brain_add_neuron(&b, r, NEURON_SPEC_GERAL);
        n = web_neuron(&b.web, 0);
        n->potential = 0.7;
        for (i = 0; i < 10; i++)
            brain_step(&b);
        CHECA(approx(n->potential, 0.7));
        CHECA(n->age == 0);
        CHECA(brain_active_count(&b) == 0);
        brain_free(&b);
    }

    /* (b) A ativação se espalha ao vizinho pela sinapse e a fileira
     * esvazia após a janela sem novos estímulos. */
    {
        Brain b;
        int r, a, c, i;
        brain_init(&b);
        r = brain_add_region(&b, "tudo");
        a = brain_add_neuron(&b, r, NEURON_SPEC_ENTRADA);
        c = brain_add_neuron(&b, r, NEURON_SPEC_SAIDA);
        brain_connect(&b, a, c, 1.0);
        brain_inject(&b, a, 2.0);
        CHECA(brain_active_count(&b) == 1);
        brain_step(&b);   /* a dispara */
        CHECA(approx(web_neuron(&b.web, a)->activation, 1.0));
        brain_step(&b);   /* o sinal atravessa e c dispara */
        CHECA(approx(web_neuron(&b.web, c)->activation, 1.0));
        CHECA(brain_active_count(&b) == 2);
        for (i = 0; i < BRAIN_ACTIVE_WINDOW + 5; i++)
            brain_step(&b);
        CHECA(brain_active_count(&b) == 0);
        brain_free(&b);
    }

    /* (d) População grande dormente + estímulo pequeno: o passo é
     * correto, a fileira fica pequena e o dormente nem percebe. */
    {
        Brain b;
        Life l;
        int r, i;
        brain_init(&b);
        life_init(&l);
        r = brain_add_region(&b, "tudo");
        (void)r;
        life_seed(&l, &b, 5000);
        CHECA(b.web.n_neurons == 5000);
        brain_inject(&b, 2500, 2.0);
        for (i = 0; i < 5; i++)
            brain_step(&b);
        CHECA(b.total_firings == 1);          /* só o estimulado dispara (peso 0,1 não propaga) */
        CHECA(brain_active_count(&b) < 100);  /* fileira pequena */
        CHECA(web_neuron(&b.web, 4000)->age == 0);
        CHECA(approx(web_neuron(&b.web, 4000)->potential, 0.0));
        brain_free(&b);
    }

    /* (e) Janela larga (500): a fileira persiste por centenas de
     * passos sem novo estímulo e só esvazia após a janela. Com a
     * janela antiga (50), a fileira já estaria vazia no passo 60. */
    {
        Brain b;
        int r, a, c, i;
        brain_init(&b);
        r = brain_add_region(&b, "tudo");
        a = brain_add_neuron(&b, r, NEURON_SPEC_ENTRADA);
        c = brain_add_neuron(&b, r, NEURON_SPEC_SAIDA);
        brain_connect(&b, a, c, 1.0);
        brain_inject(&b, a, 2.0);
        brain_step(&b);   /* a dispara */
        brain_step(&b);   /* c dispara */
        CHECA(brain_active_count(&b) == 2);
        for (i = 0; i < 100; i++)
            brain_step(&b);
        CHECA(brain_active_count(&b) == 2);   /* janela de 500 segura */
        for (i = 0; i < BRAIN_ACTIVE_WINDOW + 5; i++)
            brain_step(&b);
        CHECA(brain_active_count(&b) == 0);   /* após a janela, esvazia */
        brain_free(&b);
    }
}

static void teste_vocab(void)
{
    Vocabulary v;
    vocab_init(&v, 0);
    CHECA(vocab_size(&v) == 0);
    CHECA(vocab_id(&v, "ola") == -1);
    CHECA(vocab_word(&v, 0) == NULL);

    CHECA(vocab_add(&v, "ola") == 0);
    CHECA(vocab_add(&v, "mundo") == 1);
    CHECA(vocab_add(&v, "ola") == 0);  /* repetida: mesmo id */
    CHECA(vocab_size(&v) == 2);
    CHECA(vocab_id(&v, "ola") == 0);
    CHECA(vocab_id(&v, "mundo") == 1);
    CHECA(vocab_id(&v, "xau") == -1);
    CHECA(strcmp(vocab_word(&v, 0), "ola") == 0);
    CHECA(strcmp(vocab_word(&v, 1), "mundo") == 0);
    CHECA(vocab_word(&v, 2) == NULL);
    CHECA(vocab_word(&v, -1) == NULL);
    CHECA(vocab_add(&v, "") == -1);
    CHECA(vocab_add(&v, NULL) == -1);

    /* Limite configurável. */
    Vocabulary v2;
    vocab_init(&v2, 2);
    CHECA(vocab_add(&v2, "a") == 0);
    CHECA(vocab_add(&v2, "b") == 1);
    CHECA(vocab_add(&v2, "c") == -1);
    CHECA(vocab_size(&v2) == 2);

    vocab_free(&v);
    vocab_free(&v2);
}

/* ---------------- Tokenizador ---------------- */

static void teste_tokenizer(void)
{
    Vocabulary v;
    int ids[16];
    char out[256];
    vocab_init(&v, 0);

    /* "Olá, mundo!" -> [olá, ",", mundo, "!"] */
    int n = tokenizer_encode(&v, "Olá, mundo!", ids, 16);
    CHECA(n == 4);
    CHECA(ids[0] == 0);
    CHECA(ids[1] == 1);
    CHECA(ids[2] == 2);
    CHECA(ids[3] == 3);
    CHECA(strcmp(vocab_word(&v, 0), "olá") == 0);
    CHECA(strcmp(vocab_word(&v, 1), ",") == 0);
    CHECA(strcmp(vocab_word(&v, 2), "mundo") == 0);
    CHECA(strcmp(vocab_word(&v, 3), "!") == 0);
    CHECA(tokenizer_decode(&v, ids, 4, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "olá, mundo!") == 0);

    /* Maiúsculas normalizam: mesma palavra, mesmo id. */
    n = tokenizer_encode(&v, "OLA Ola oLa", ids, 16);
    CHECA(n == 3);
    CHECA(ids[0] == ids[1]);
    CHECA(ids[1] == ids[2]);
    CHECA(vocab_size(&v) == 5);  /* olá, ",", mundo, "!", "ola" */

    /* Pontuação: cada sinal é um token; decode cola na palavra anterior. */
    n = tokenizer_encode(&v, "oi... tudo bem?", ids, 16);
    CHECA(n == 7);  /* oi . . . tudo bem ? */
    CHECA(tokenizer_decode(&v, ids, 7, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "oi... tudo bem?") == 0);

    /* Texto vazio não gera token. */
    CHECA(tokenizer_encode(&v, "", ids, 16) == 0);
    CHECA(tokenizer_encode(&v, "   ", ids, 16) == 0);
    CHECA(tokenizer_decode(&v, ids, 0, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "") == 0);

    /* Pontuação de abertura cola na palavra seguinte. */
    n = tokenizer_encode(&v, "(sim)", ids, 16);
    CHECA(n == 3);
    CHECA(tokenizer_decode(&v, ids, 3, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "(sim)") == 0);

    /* tokenizer_is_punct. */
    CHECA(tokenizer_is_punct(",") == 1);
    CHECA(tokenizer_is_punct("(") == 1);
    CHECA(tokenizer_is_punct("ola") == 0);
    CHECA(tokenizer_is_punct("") == 0);

    /* Vocabulário cheio: codificar falha. */
    Vocabulary v2;
    vocab_init(&v2, 2);
    CHECA(tokenizer_encode(&v2, "a b c", ids, 16) == -1);
    vocab_free(&v2);

    /* Vetor de saída pequeno demais: falha. */
    CHECA(tokenizer_encode(&v, "a b", ids, 1) == -1);

    /* Decodificar id inválido: falha. */
    int ruins[2] = {0, 999};
    CHECA(tokenizer_decode(&v, ruins, 2, out, sizeof(out)) == -1);

    /* Buffer de saída pequeno demais: falha. */
    char pequeno[4];
    CHECA(tokenizer_decode(&v, ids, 4, pequeno, sizeof(pequeno)) == -1);

    vocab_free(&v);
}

/* ---------------- Rede autorregressiva ---------------- */

static int argmax_f(const float *p, size_t n)
{
    int best = 0;
    size_t i;
    for (i = 1; i < n; i++)
        if (p[i] > p[best])
            best = (int)i;
    return best;
}

static void teste_autoregressivo(void)
{
    AutoregressiveNet net;
    Vocabulary v;
    float probs[64];
    double perda;
    int ids[32];
    int i;

    /* Init: padrões e crescimento das matrizes com o vocabulário. */
    CHECA(ar_init(&net, 0, 0, 0) == 0);
    CHECA(net.context == AR_CONTEXT);
    CHECA(net.dim == AR_DIM);
    CHECA(approx(net.lr, AR_LR_DEFAULT));
    CHECA(net.trained_tokens == 0);
    CHECA(net.epochs == 0);
    CHECA(ar_init(NULL, 0, 0, 0) == -1);
    CHECA(ar_ensure_vocab(NULL, 4) == -1);
    CHECA(ar_ensure_vocab(&net, 0) == -1);
    vocab_init(&v, 0);
    CHECA(ar_ensure_vocab(&net, 4) == 0);
    CHECA(net.vocab_cap >= 4);

    /* Treino de um padrão cíclico "a b c a b c ...": depois de "a"
     * vem "b", depois de "b" vem "c", depois de "c" vem "a". */
    perda = ar_train_text(&net, &v, "a b c a b c a b c a b c", 100);
    CHECA(perda > 0.0);
    CHECA(perda < 0.5);  /* uniforme seria ln(5) = 1.61 */
    CHECA(vocab_size(&v) == 5);  /* <bos>, <fim>, a, b, c */
    CHECA(vocab_id(&v, "<bos>") == 0);
    CHECA(vocab_id(&v, "<fim>") == 1);
    CHECA(net.epochs == 100);
    CHECA(net.trained_tokens > 0);

    /* Previsão: o argmax segue o padrão aprendido. */
    int ctx_a[1] = {2};  /* a */
    int ctx_b[1] = {3};  /* b */
    int ctx_c[1] = {4};  /* c */
    CHECA(ar_predict(&net, &v, ctx_a, 1, probs) == 0);
    CHECA(argmax_f(probs, 5) == 3);      /* depois de "a" vem "b" */
    CHECA(probs[3] > 0.5);
    CHECA(ar_predict(&net, &v, ctx_b, 1, probs) == 0);
    CHECA(argmax_f(probs, 5) == 4);      /* depois de "b" vem "c" */
    CHECA(ar_predict(&net, &v, ctx_c, 1, probs) == 0);
    CHECA(argmax_f(probs, 5) == 2);      /* depois de "c" vem "a" */

    /* As probabilidades somam 1 (tolerância de float32). */
    double soma = 0.0;
    for (i = 0; i < 5; i++)
        soma += probs[i];
    CHECA(fabs(soma - 1.0) < 1e-6);

    /* Treino muda as previsões: a perda cai com mais épocas. */
    AutoregressiveNet net2;
    Vocabulary v2;
    ar_init(&net2, 0, 0, 0);
    vocab_init(&v2, 0);
    double perda1 = ar_train_text(&net2, &v2, "a b c a b c a b c a b c", 1);
    double perda2 = ar_train_text(&net2, &v2, "a b c a b c a b c a b c", 50);
    CHECA(perda1 > 0.0);
    CHECA(perda2 > 0.0);
    CHECA(perda2 < perda1);

    /* Geração: só produz ids do vocabulário, e para em <fim> ou no
     * limite. Prompt "a": a rede treinada gera "b c a b c ...". */
    int prompt[1] = {2};
    int gerados = ar_generate(&net, &v, prompt, 1, 6, ids);
    CHECA(gerados > 0);
    CHECA(gerados <= 6);
    for (i = 0; i < gerados; i++)
        CHECA(ids[i] >= 0 && ids[i] < (int)vocab_size(&v));
    CHECA(ids[0] == 3);  /* primeiro gerado: "b" */

    /* Geração com contexto vazio ou limite inválido falha. */
    CHECA(ar_generate(&net, &v, prompt, 0, 6, ids) == -1);
    CHECA(ar_generate(&net, &v, prompt, 1, 0, ids) == -1);
    CHECA(ar_generate(NULL, &v, prompt, 1, 6, ids) == -1);

    /* Treino de texto vazio falha. */
    CHECA(ar_train_text(&net, &v, "", 10) < 0.0);
    CHECA(ar_train_text(NULL, &v, "a b", 10) < 0.0);

    /* Salvar/carregar preserva os pesos: mesmas probabilidades. */
    const char *tmp = "abr_teste_v030.bin";
    CHECA(ar_save(&net, &v, tmp) == 0);
    AutoregressiveNet net3;
    Vocabulary v3;
    ar_init(&net3, 0, 0, 0);
    vocab_init(&v3, 0);
    CHECA(ar_load(&net3, &v3, tmp) == 0);
    CHECA(net3.char_mode == 0);  /* modelo de palavras, formato atual */
    CHECA(vocab_size(&v3) == vocab_size(&v));
    CHECA(vocab_word(&v3, 2) && strcmp(vocab_word(&v3, 2), "a") == 0);
    CHECA(net3.context == net.context);
    CHECA(net3.dim == net.dim);
    CHECA(net3.epochs == net.epochs);
    float probs3[64];
    CHECA(ar_predict(&net3, &v3, ctx_a, 1, probs3) == 0);
    CHECA(ar_predict(&net, &v, ctx_a, 1, probs) == 0);
    int iguais = 1;
    for (i = 0; i < 5; i++)
        if (fabsf(probs[i] - probs3[i]) > 1e-5f)
            iguais = 0;
    CHECA(iguais);
    /* Geração idêntica depois da carga. */
    int ids3[32];
    int g3 = ar_generate(&net3, &v3, prompt, 1, 6, ids3);
    CHECA(g3 == gerados);
    int mesmos = 1;
    for (i = 0; i < gerados; i++)
        if (ids[i] != ids3[i])
            mesmos = 0;
    CHECA(mesmos);

    /* Carregar arquivo inexistente ou inválido falha. */
    AutoregressiveNet net4;
    Vocabulary v4;
    ar_init(&net4, 0, 0, 0);
    vocab_init(&v4, 0);
    CHECA(ar_load(&net4, &v4, "abr_nao_existe.bin") == -1);
    FILE *f = fopen("abr_lixo.bin", "wb");
    if (f) {
        fwrite("LIXO", 1, 4, f);
        fclose(f);
    }
    CHECA(ar_load(&net4, &v4, "abr_lixo.bin") == -1);
    CHECA(ar_save(&net, &v, "caminho/inexistente/x.bin") == -1);

    ar_free(&net);
    ar_free(&net2);
    ar_free(&net3);
    ar_free(&net4);
    vocab_free(&v);
    vocab_free(&v2);
    vocab_free(&v3);
    vocab_free(&v4);
}

/* ---------------- Modo caracteres ---------------- */

/* Conta os caracteres UTF-8 de uma string (não os bytes). */
static size_t conta_chars_utf8(const char *s)
{
    size_t n = 0, i = 0;
    while (s[i]) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80)
            i += 1;
        else if (c >= 0xC0 && c < 0xE0)
            i += 2;
        else if (c >= 0xE0 && c < 0xF0)
            i += 3;
        else if (c >= 0xF0 && c < 0xF8)
            i += 4;
        else
            i += 1;
        n++;
    }
    return n;
}

static void teste_modo_caracteres(void)
{
    Vocabulary v;
    int ids[256];
    char out[512];
    int n, i;

    /* O alfabeto tem 62 caracteres, nesta ordem. */
    CHECA(conta_chars_utf8(TOKENIZER_CHAR_ALPHABET) == 62);
    CHECA(TOKENIZER_CHAR_N == 62);
    CHECA(TOKENIZER_CHAR_VOCAB == 64);
    CHECA(tokenizer_char_index(" ") == 0);
    CHECA(tokenizer_char_index("\n") == 1);
    CHECA(tokenizer_char_index(".") == 2);
    CHECA(tokenizer_char_index("k") == 33);
    CHECA(tokenizer_char_index("ç") == 61);
    CHECA(tokenizer_char_index("%") == -1);
    CHECA(tokenizer_char_index("@") == -1);
    CHECA(tokenizer_char_index("") == -1);
    CHECA(tokenizer_char_at(0) && strcmp(tokenizer_char_at(0), " ") == 0);
    CHECA(tokenizer_char_at(61) && strcmp(tokenizer_char_at(61), "ç") == 0);
    CHECA(tokenizer_char_at(62) == NULL);
    CHECA(tokenizer_char_at(-1) == NULL);

    /* Codificar o alfabeto inteiro dá os 62 ids em ordem (2..63). */
    n = tokenizer_encode_char(TOKENIZER_CHAR_ALPHABET, ids, 256);
    CHECA(n == 62);
    for (i = 0; i < 62; i++)
        CHECA(ids[i] == 2 + i);

    /* Vocabulário fixo: 64 tokens, travado, idempotente. */
    vocab_init(&v, 0);
    CHECA(tokenizer_vocab_init_char(&v) == 0);
    CHECA(vocab_size(&v) == 64);
    CHECA(vocab_is_fixed(&v) == 1);
    CHECA(strcmp(vocab_word(&v, 0), "<bos>") == 0);
    CHECA(strcmp(vocab_word(&v, 1), "<fim>") == 0);
    CHECA(strcmp(vocab_word(&v, 2), " ") == 0);
    CHECA(strcmp(vocab_word(&v, 3), "\n") == 0);
    CHECA(vocab_id(&v, "k") == 35);  /* 2 + 33 */
    CHECA(vocab_add(&v, "nova") == -1);  /* fixo: recusa palavra nova */
    CHECA(vocab_add(&v, "k") == 35);     /* mas devolve a que existe */
    CHECA(vocab_size(&v) == 64);
    CHECA(tokenizer_vocab_init_char(&v) == 0);  /* idempotente */
    CHECA(vocab_size(&v) == 64);

    /* Round-trip: codifica e decodifica volta igual. */
    n = tokenizer_encode_char("oi, senhor!", ids, 256);
    CHECA(n == 11);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "oi, senhor!") == 0);

    /* Maiúsculas viram minúsculas (ASCII e acentuadas). */
    n = tokenizer_encode_char("Olá, SENHOR! Ç", ids, 256);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "olá, senhor! ç") == 0);

    /* Caractere fora do alfabeto é descartado. */
    n = tokenizer_encode_char("100% @casa", ids, 256);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "100 casa") == 0);

    /* "\n" e espaço são tokens. */
    n = tokenizer_encode_char("a\nb c", ids, 256);
    CHECA(n == 5);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "a\nb c") == 0);

    /* Texto vazio e só com lixo fora do alfabeto: 0 tokens. */
    CHECA(tokenizer_encode_char("", ids, 256) == 0);
    CHECA(tokenizer_encode_char("%@/", ids, 256) == 0);
    CHECA(tokenizer_encode_char(NULL, ids, 256) == -1);
    CHECA(tokenizer_decode_char(&v, ids, 0, out, sizeof(out)) == 0);
    {
        int ruins[2] = {64, 2};
        CHECA(tokenizer_decode_char(&v, ruins, 2, out, sizeof(out)) == -1);
    }
    vocab_free(&v);

    /* gen_tem_conteudo: "?" sozinho é vazio; "oi." tem conteúdo. */
    {
        Vocabulary w;
        int id_q, id_oi, id_ponto;
        vocab_init(&w, 0);
        id_q = vocab_add(&w, "?");
        id_oi = vocab_add(&w, "oi");
        id_ponto = vocab_add(&w, ".");
        {
            int so_q[1] = {id_q};
            int oi_ponto[2] = {id_oi, id_ponto};
            CHECA(gen_tem_conteudo(&w, so_q, 1) == 0);
            CHECA(gen_tem_conteudo(&w, oi_ponto, 2) == 1);
            CHECA(gen_tem_conteudo(&w, NULL, 0) == 0);
        }
        vocab_free(&w);
    }

    /* gen_cut_sentence_skip no modo caracteres: "\n" no começo é
     * separador (o modelo gera "\n" depois da fala completa) — pula
     * e a frase seguinte é a resposta. Sem isto, "oi." gerava
     * "\n" + resposta e o corte voltava 0 (o "não sei" do
     * conversar com o modelo char). "\n" no meio continua
     * cortando a frase. */
    {
        Vocabulary w;
        int ids[14];
        size_t off = 99, n;
        tokenizer_vocab_init_char(&w);
        /* "\n" + "oi, senhor." = 12 tokens; pula 1, corta 11. */
        tokenizer_encode_char("\noi, senhor.", ids, 14);
        n = gen_cut_sentence_skip(&w, ids, 12, &off);
        CHECA(off == 1);
        CHECA(n == 11);
        CHECA(gen_tem_conteudo(&w, ids + off, n) == 1);
        /* só "\n"s: nada aproveitável. */
        tokenizer_encode_char("\n\n", ids, 14);
        off = 99;
        n = gen_cut_sentence_skip(&w, ids, 2, &off);
        CHECA(n == 0);
        /* "\n" no meio corta (não pula): "oi" + "\n" + "tchau". */
        tokenizer_encode_char("oi\ntchau", ids, 14);
        n = gen_cut_sentence(&w, ids, 8);
        CHECA(n == 2);
        vocab_free(&w);
    }

    /* Treino, salvar e carregar no modo caracteres: o modo é
     * preservado no arquivo (v3) e o vocabulário continua fixo. */
    {
        AutoregressiveNet net, net2;
        Vocabulary v2;
        const char *tmp = "abr_teste_char.bin";
        double perda1, perda2;
        float probs[64];
        int prompt[2], gerados, g;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v2, 0);
        CHECA(net.context == AR_CHAR_CONTEXT);
        CHECA(net.dim == AR_CHAR_DIM);
        CHECA(net.char_mode == 1);
        perda1 = ar_train_text(&net, &v2,
                               "abcabcabcabcabcabcabcabcabcabc", 1);
        CHECA(perda1 > 0.0);
        perda2 = ar_train_text(&net, &v2,
                               "abcabcabcabcabcabcabcabcabcabc", 50);
        CHECA(perda2 > 0.0);
        CHECA(perda2 < perda1);  /* treino baixa a perda */
        CHECA(vocab_size(&v2) == 64);  /* não cresce */
        CHECA(vocab_is_fixed(&v2) == 1);
        CHECA(ar_save(&net, &v2, tmp) == 0);
        ar_init(&net2, 0, 0, 0);
        {
            Vocabulary v3;
            vocab_init(&v3, 0);
            CHECA(ar_load(&net2, &v3, tmp) == 0);
            CHECA(net2.char_mode == 1);
            CHECA(net2.context == AR_CHAR_CONTEXT);
            CHECA(net2.dim == AR_CHAR_DIM);
            CHECA(vocab_size(&v3) == 64);
            CHECA(vocab_is_fixed(&v3) == 1);
            CHECA(vocab_add(&v3, "nova") == -1);
            CHECA(strcmp(vocab_word(&v3, 35), "k") == 0);
            /* Previsões idênticas depois da carga. */
            prompt[0] = vocab_id(&v2, "a");
            prompt[1] = vocab_id(&v2, "b");
            CHECA(ar_predict(&net, &v2, prompt, 2, probs) == 0);
            {
                float probs2[64];
                int iguais = 1;
                CHECA(ar_predict(&net2, &v3, prompt, 2, probs2) == 0);
                for (i = 0; i < 64; i++)
                    if (fabsf(probs[i] - probs2[i]) > 1e-5f)
                        iguais = 0;
                CHECA(iguais);
            }
            /* Geração só produz ids do vocabulário fixo. */
            gerados = ar_generate(&net2, &v3, prompt, 2, 10, ids);
            CHECA(gerados >= 0);
            for (g = 0; g < gerados; g++)
                CHECA(ids[g] >= 0 && ids[g] < 64);
            vocab_free(&v3);
        }
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v2);
    }
}

/* ---------------- Treinamento contínuo ---------------- */

/* 1 se algum dos n ids é igual a id. */
static int tem_id(const int *ids, int n, int id)
{
    int i;
    for (i = 0; i < n; i++)
        if (ids[i] == id)
            return 1;
    return 0;
}

static void teste_continuo(void)
{
    /* Hash FNV-1a: determinístico, e textos diferentes dão hashes
     * diferentes (o hash vazio é a base do FNV). */
    CHECA(cont_hash("abc", 3) == cont_hash("abc", 3));
    CHECA(cont_hash("abc", 3) != cont_hash("abd", 3));
    CHECA(cont_hash("o gato", 6) != cont_hash("o cão", 5));
    CHECA(cont_hash("", 0) == 14695981039346656037ull);
    CHECA(cont_hash(NULL, 0) == 0);

    /* Registro de hashes no modelo. */
    AutoregressiveNet net;
    Vocabulary v;
    ar_init(&net, 0, 0, 0);
    vocab_init(&v, 0);
    CHECA(net.n_text_hashes == 0);
    CHECA(!ar_hash_has(&net, 12345ull));
    CHECA(ar_hash_add(&net, 12345ull) == 0);
    CHECA(ar_hash_has(&net, 12345ull));
    CHECA(ar_hash_add(&net, 12345ull) == 1);  /* já estava: não duplica */
    CHECA(net.n_text_hashes == 1);
    CHECA(ar_hash_add(NULL, 1) == -1);
    CHECA(!ar_hash_has(NULL, 1));

    /* Codificação com <bos>...<fim> (mesma do treino inicial). */
    size_t n_ids = 0;
    int *ids = cont_encode_text(&net, &v, "o gato dorme", &n_ids);
    CHECA(ids != NULL);
    CHECA(n_ids == 5);  /* <bos> o gato dorme <fim> */
    CHECA(ids[0] == AR_BOS_ID);
    CHECA(ids[n_ids - 1] == AR_FIM_ID);
    free(ids);
    CHECA(cont_encode_text(&net, &v, "", &n_ids) == NULL);
    CHECA(cont_encode_text(NULL, &v, "oi", &n_ids) == NULL);
    ar_free(&net);
    vocab_free(&v);

    /* Treino em blocos com checkpoint: 25 épocas salvam o modelo
     * depois das épocas 10, 20 e 25. */
    AutoregressiveNet net2;
    Vocabulary v2;
    ar_init(&net2, 0, 0, 0);
    vocab_init(&v2, 0);
    const char *tmp_ckpt = "abr_teste_ckpt.bin";
    remove(tmp_ckpt);
    size_t n2 = 0;
    int *ids2 = cont_encode_text(&net2, &v2, "a b c a b c a b c", &n2);
    CHECA(ids2 != NULL);
    double perda = cont_train_ids_chunked(&net2, &v2, ids2, n2, 25, tmp_ckpt);
    CHECA(perda > 0.0);
    CHECA(net2.epochs == 25);
    free(ids2);
    /* O checkpoint existe e carrega: é o modelo da época 25. */
    FILE *f = fopen(tmp_ckpt, "rb");
    CHECA(f != NULL);
    if (f)
        fclose(f);
    AutoregressiveNet net2b;
    Vocabulary v2b;
    ar_init(&net2b, 0, 0, 0);
    vocab_init(&v2b, 0);
    CHECA(ar_load(&net2b, &v2b, tmp_ckpt) == 0);
    CHECA(net2b.epochs == 25);
    CHECA(vocab_size(&v2b) == vocab_size(&v2));
    CHECA(cont_train_ids_chunked(&net2, &v2, NULL, 0, 5, NULL) < 0.0);
    CHECA(cont_train_ids_chunked(NULL, &v2, NULL, 1, 5, NULL) < 0.0);
    ar_free(&net2);
    ar_free(&net2b);
    vocab_free(&v2);
    vocab_free(&v2b);

    /* Treino contínuo: texto A, depois texto B com replay de A. O
     * modelo aprende B e continua gerando o padrão de A. As frases se
     * repetem (como nos arquivos data/exemplo*.txt): com corpus muito
     * pequeno o modelo mistura os ramos do mesmo prefixo. */
    AutoregressiveNet net3;
    Vocabulary v3;
    ar_init(&net3, 0, 0, 0);
    vocab_init(&v3, 0);
    const char *textoA = "o gato dorme no sofá. o gato dorme no sofá. "
                         "o gato brinca com a bola. o gato brinca com a bola.";
    const char *textoB = "a lua brilha no céu. a lua brilha no céu. "
                         "a lua é bonita de noite. a lua é bonita de noite.";
    perda = cont_train_new_text(&net3, &v3, textoA, NULL, 100, NULL);
    CHECA(perda > 0.0);
    CHECA(perda < 1.0);
    CHECA(net3.n_text_hashes == 1);
    CHECA(ar_hash_has(&net3, cont_hash(textoA, strlen(textoA))));
    /* Padrão de A aprendido: depois de "o gato" vem "dorme" ou
     * "brinca" (as duas continuações existem no texto). */
    int promptA[2];
    promptA[0] = vocab_id(&v3, "o");
    promptA[1] = vocab_id(&v3, "gato");
    int out[16];
    int g = ar_generate(&net3, &v3, promptA, 2, 4, out);
    CHECA(g > 0);
    CHECA(out[0] == vocab_id(&v3, "dorme") || out[0] == vocab_id(&v3, "brinca"));

    /* Texto duplicado: o segundo treino do mesmo texto é recusado. */
    CHECA(cont_train_new_text(&net3, &v3, textoA, NULL, 10, NULL) == CONT_DUPLICADO);
    CHECA(net3.n_text_hashes == 1);  /* nada mudou */
    CHECA(net3.epochs == 100);

    /* Continua com B (com replay de A): aprende B e mantém A. */
    perda = cont_train_new_text(&net3, &v3, textoB, textoA, 50, NULL);
    CHECA(perda > 0.0);
    CHECA(net3.n_text_hashes == 2);
    CHECA(net3.epochs == 150);
    /* Padrão novo aprendido: "a lua brilha" -> "no". */
    int promptB3[3];
    promptB3[0] = vocab_id(&v3, "a");
    promptB3[1] = vocab_id(&v3, "lua");
    promptB3[2] = vocab_id(&v3, "brilha");
    g = ar_generate(&net3, &v3, promptB3, 3, 4, out);
    CHECA(g > 0);
    CHECA(out[0] == vocab_id(&v3, "no"));
    /* Padrão antigo mantido: "o gato" -> "dorme" ou "brinca". */
    g = ar_generate(&net3, &v3, promptA, 2, 4, out);
    CHECA(g > 0);
    CHECA(out[0] == vocab_id(&v3, "dorme") || out[0] == vocab_id(&v3, "brinca"));
    /* Sem contaminação entre os temas: a geração de A não usa
     * palavras só de B, e a de B não usa palavras só de A. */
    int promptB[2];
    promptB[0] = vocab_id(&v3, "a");
    promptB[1] = vocab_id(&v3, "lua");
    g = ar_generate(&net3, &v3, promptA, 2, 6, out);
    CHECA(g > 0);
    CHECA(!tem_id(out, g, vocab_id(&v3, "lua")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "brilha")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "céu")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "bonita")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "noite")));
    g = ar_generate(&net3, &v3, promptB, 2, 6, out);
    CHECA(g > 0);
    CHECA(!tem_id(out, g, vocab_id(&v3, "gato")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "dorme")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "sofá")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "brinca")));
    CHECA(!tem_id(out, g, vocab_id(&v3, "bola")));

    /* Retomada: treinar o mesmo texto A de novo é permitido (é o
     * mesmo treino continuando) e usa a lr original, sem reduzir. */
    double perda_antes = cont_resume_text(&net3, &v3, textoA, 10, NULL);
    CHECA(perda_antes > 0.0);
    CHECA(net3.epochs == 160);
    CHECA(net3.n_text_hashes == 2);  /* hash já estava: não duplica */
    CHECA(cont_resume_text(&net3, &v3, "", 10, NULL) < 0.0);
    CHECA(cont_train_new_text(NULL, &v3, textoB, NULL, 10, NULL) < 0.0);
    CHECA(cont_train_new_text(&net3, &v3, "", NULL, 10, NULL) < 0.0);
    ar_free(&net3);
    vocab_free(&v3);

    /* Formato v1 antigo ainda carrega (sem registro de textos). */
    const char *tmp_v1 = "abr_teste_v1.bin";
    f = fopen(tmp_v1, "wb");
    CHECA(f != NULL);
    if (f) {
        uint32_t u32;
        uint64_t u64 = 0;
        float f32 = 0.1f;
        fwrite("ABRW", 1, 4, f);
        u32 = 1; fwrite(&u32, 4, 1, f);        /* versão 1 */
        u32 = 4; fwrite(&u32, 4, 1, f);        /* K */
        u32 = 16; fwrite(&u32, 4, 1, f);       /* D */
        u32 = 3; fwrite(&u32, 4, 1, f);        /* V */
        fwrite(&u64, 8, 1, f);                 /* tokens treinados */
        fwrite(&u64, 8, 1, f);                 /* épocas */
        fwrite(&f32, 4, 1, f);                 /* lr */
        const char *palavras[3] = {"<bos>", "<fim>", "a"};
        int wi;
        for (wi = 0; wi < 3; wi++) {
            u32 = (uint32_t)strlen(palavras[wi]);
            fwrite(&u32, 4, 1, f);
            fwrite(palavras[wi], 1, u32, f);
        }
        int k;
        f32 = 0.0f;
        for (k = 0; k < 3 * 16; k++)
            fwrite(&f32, 4, 1, f);             /* embeddings */
        for (k = 0; k < 3 * 16; k++)
            fwrite(&f32, 4, 1, f);             /* pesos de saída */
        for (k = 0; k < 3; k++)
            fwrite(&f32, 4, 1, f);             /* viés */
        fclose(f);
    }
    AutoregressiveNet net4;
    Vocabulary v4;
    ar_init(&net4, 0, 0, 0);
    vocab_init(&v4, 0);
    CHECA(ar_load(&net4, &v4, tmp_v1) == 0);
    CHECA(vocab_size(&v4) == 3);
    CHECA(vocab_word(&v4, 2) && strcmp(vocab_word(&v4, 2), "a") == 0);
    CHECA(net4.n_text_hashes == 0);  /* v1 não tem registro */
    float probs[8];
    int ctx1[1] = {2};
    CHECA(ar_predict(&net4, &v4, ctx1, 1, probs) == 0);
    /* Salvar um modelo v1 carregado o regrava no formato atual. */
    CHECA(ar_save(&net4, &v4, "abr_teste_v1_resave.bin") == 0);
    AutoregressiveNet net5;
    Vocabulary v5;
    ar_init(&net5, 0, 0, 0);
    vocab_init(&v5, 0);
    CHECA(ar_load(&net5, &v5, "abr_teste_v1_resave.bin") == 0);
    CHECA(vocab_size(&v5) == 3);
    ar_free(&net4);
    ar_free(&net5);
    vocab_free(&v4);
    vocab_free(&v5);
}

/* ---------------- Sistema de conhecimento ---------------- */

/* Lê um arquivo inteiro (para comparar dois arquivos byte a byte).
 * Retorna o buffer alocado ou NULL. */
static char *ler_texto_teste(const char *path, long *out_len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long len;
    size_t lido;
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (char *)malloc((size_t)len + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    lido = fread(buf, 1, (size_t)len, f);
    fclose(f);
    if ((long)lido != len) {
        free(buf);
        return NULL;
    }
    buf[len] = '\0';
    if (out_len)
        *out_len = len;
    return buf;
}

static void teste_conhecimento(void)
{
    KnowledgeBase kb, kb2;
    const Concept *c;
    const Concept *hits[16];
    size_t n;
    int rc;

    /* Parser: bloco completo do plano §6. */
    kb_init(&kb);
    rc = kb_parse(&kb,
        "[CONCEITO]\n"
        "Nome: Terra\n"
        "Categoria: Planeta\n"
        "Definição: A Terra é um planeta do Sistema Solar.\n"
        "Propriedades: Água, atmosfera e solo.\n"
        "Relações: Sol, Lua, vida e água.\n"
        "[/CONCEITO]\n");
    CHECA(rc == 1);
    CHECA(kb_count(&kb) == 1);
    c = kb_find(&kb, "Terra");
    CHECA(c != NULL);
    CHECA(strcmp(c->name, "Terra") == 0);
    CHECA(c->category && strcmp(c->category, "Planeta") == 0);
    CHECA(c->definition && strcmp(c->definition, "A Terra é um planeta do Sistema Solar.") == 0);
    CHECA(c->n_properties == 3);
    CHECA(strcmp(c->properties[0], "Água") == 0);
    CHECA(strcmp(c->properties[2], "solo") == 0);
    CHECA(c->n_relations == 4);
    CHECA(strcmp(c->relations[0], "Sol") == 0);
    CHECA(strcmp(c->relations[3], "água") == 0);

    /* Busca pelo nome sem diferenciar maiúsculas/minúsculas e acentos. */
    CHECA(kb_find(&kb, "terra") == c);
    CHECA(kb_find(&kb, "TERRA") == c);
    CHECA(kb_find(&kb, "Marte") == NULL);

    /* Campos ausentes: só o Nome é obrigatório. */
    rc = kb_parse(&kb,
        "[CONCEITO]\n"
        "Nome: Sol\n"
        "[/CONCEITO]\n");
    CHECA(rc == 1);
    CHECA(kb_count(&kb) == 2);
    c = kb_find(&kb, "Sol");
    CHECA(c != NULL);
    CHECA(c->category == NULL);
    CHECA(c->definition == NULL);
    CHECA(c->n_properties == 0);
    CHECA(c->n_relations == 0);

    /* Tolerância a espaços, linhas em branco, campo em minúsculas e
     * texto fora dos blocos. */
    rc = kb_parse(&kb,
        "isto aqui fora do bloco é ignorado\n"
        "\n"
        "[CONCEITO]\n"
        "  Nome:   Lua  \n"
        "  categoria : Satélite\n"
        "Definição:A Lua é um satélite natural da Terra.\n"
        "Propriedades: Fases , marés e noite.\n"
        "[/CONCEITO]\n");
    CHECA(rc == 1);
    CHECA(kb_count(&kb) == 3);
    c = kb_find(&kb, "Lua");
    CHECA(c != NULL);
    CHECA(c->category && strcmp(c->category, "Satélite") == 0);
    CHECA(c->definition && strcmp(c->definition, "A Lua é um satélite natural da Terra.") == 0);
    CHECA(c->n_properties == 3);
    CHECA(strcmp(c->properties[1], "marés") == 0);

    /* Bloco sem Nome é ignorado; fim de arquivo sem [/CONCEITO]
     * ainda aproveita o bloco se tem Nome. */
    rc = kb_parse(&kb,
        "[CONCEITO]\n"
        "Categoria: Planeta\n"
        "[/CONCEITO]\n"
        "[CONCEITO]\n"
        "Nome: Café\n"
        "Definição: O café é uma bebida forte e quente.\n");
    CHECA(rc == 1);
    CHECA(kb_count(&kb) == 4);
    CHECA(kb_find(&kb, "Café") != NULL);

    /* Atualização sem duplicar: reler o mesmo nome atualiza. */
    rc = kb_parse(&kb,
        "[CONCEITO]\n"
        "Nome: Terra\n"
        "Definição: A Terra é o terceiro planeta do Sol.\n"
        "[/CONCEITO]\n");
    CHECA(rc == 1);
    CHECA(kb_count(&kb) == 4);
    c = kb_find(&kb, "Terra");
    CHECA(c && c->definition && strcmp(c->definition, "A Terra é o terceiro planeta do Sol.") == 0);
    CHECA(c && c->category && strcmp(c->category, "Planeta") == 0);  /* o resto fica */
    CHECA(c && c->n_properties == 3);

    /* Relações: adicionar, duplicata, origem inexistente. */
    CHECA(kb_add_relation(&kb, "Terra", "Sol") == 1);   /* já existia */
    CHECA(kb_add_relation(&kb, "Sol", "Terra") == 0);
    CHECA(kb_add_relation(&kb, "Sol", "Terra") == 1);
    CHECA(kb_add_relation(&kb, "Marte", "Terra") == -1);
    CHECA(kb_add_relation(&kb, "Sol", "") == -1);

    /* Relações diretas (só as que existem na base) e reversas. */
    n = kb_related(&kb, "Terra", hits, 16);
    CHECA(n == 2);  /* Sol e Lua existem; vida e água não */
    CHECA(hits[0] == kb_find(&kb, "Sol"));
    CHECA(hits[1] == kb_find(&kb, "Lua"));
    n = kb_related_to(&kb, "Terra", hits, 16);
    CHECA(n == 1);  /* só o Sol relaciona a Terra */
    CHECA(hits[0] == kb_find(&kb, "Sol"));
    n = kb_related_to(&kb, "Café", hits, 16);
    CHECA(n == 0);

    /* Busca por palavra: nome, definição e propriedades. */
    n = kb_search(&kb, "terra", hits, 16);
    CHECA(n == 2);  /* Terra (nome) e Lua (definição menciona a Terra) */
    n = kb_search(&kb, "TERRA", hits, 16);
    CHECA(n == 2);
    n = kb_search(&kb, "atmosfera", hits, 16);
    CHECA(n == 1);
    CHECA(hits[0] == kb_find(&kb, "Terra"));
    n = kb_search(&kb, "xyz", hits, 16);
    CHECA(n == 0);

    /* Persistência: salvar, carregar e salvar de novo dá o mesmo
     * texto, byte a byte (ida e volta exata). */
    CHECA(kb_save(&kb, "abr_teste_conceitos.txt") == 0);
    kb_init(&kb2);
    rc = kb_load(&kb2, "abr_teste_conceitos.txt");
    CHECA(rc == 4);
    CHECA(kb_count(&kb2) == 4);
    c = kb_find(&kb2, "Terra");
    CHECA(c != NULL);
    CHECA(c && c->definition && strcmp(c->definition, "A Terra é o terceiro planeta do Sol.") == 0);
    CHECA(c && c->n_properties == 3);
    CHECA(c && c->n_relations == 4);
    CHECA(kb_save(&kb2, "abr_teste_conceitos2.txt") == 0);
    {
        long l1 = 0, l2 = 0;
        char *t1 = ler_texto_teste("abr_teste_conceitos.txt", &l1);
        char *t2 = ler_texto_teste("abr_teste_conceitos2.txt", &l2);
        CHECA(t1 != NULL && t2 != NULL);
        CHECA(l1 == l2);
        CHECA(t1 && t2 && strcmp(t1, t2) == 0);
        free(t1);
        free(t2);
    }
    kb_free(&kb2);

    /* Frases de treino: definição, categoria, propriedades e
     * relações, uma por linha. */
    {
        char *texto;
        /* Terra: definição + categoria + propriedades + relações = 4;
         * Sol: relações = 1; Lua: categoria + definição + propriedades = 3;
         * Café: definição = 1. Total: 9. */
        CHECA(kb_training_sentence_count(&kb) == 9);
        texto = kb_training_text(&kb);
        CHECA(texto != NULL);
        CHECA(strstr(texto, "A Terra é o terceiro planeta do Sol.") != NULL);
        CHECA(strstr(texto, "A categoria de Terra é Planeta.") != NULL);
        CHECA(strstr(texto, "Terra tem Água, atmosfera e solo.") != NULL);
        CHECA(strstr(texto, "Terra se relaciona com Sol, Lua, vida e água.") != NULL);
        CHECA(strstr(texto, "Sol se relaciona com Terra.") != NULL);
        CHECA(strstr(texto, "Lua tem Fases, marés e noite.") != NULL);
        CHECA(strstr(texto, "O café é uma bebida forte e quente.") != NULL);
        free(texto);
    }

    /* kb_parse com CRLF. */
    kb_init(&kb2);
    rc = kb_parse(&kb2,
        "[CONCEITO]\r\n"
        "Nome: Rio\r\n"
        "Definição: O rio corre para o mar.\r\n"
        "[/CONCEITO]\r\n");
    CHECA(rc == 1);
    c = kb_find(&kb2, "Rio");
    CHECA(c != NULL);
    CHECA(c->definition && strcmp(c->definition, "O rio corre para o mar.") == 0);
    kb_free(&kb2);

    kb_free(&kb);
}

/* ---------------- Memória ---------------- */

static void teste_memoria(void)
{
    Memory m, m2;
    KnowledgeBase kb;
    const MemItem *achados[8];
    const MemAssoc *assoc[8];
    size_t n;
    int i, rc;

    mem_init(&m);
    CHECA(m.tick == 0);
    CHECA(mem_count(&m, MEM_SENSORIAL) == 0);
    CHECA(mem_count(&m, MEM_CURTO_PRAZO) == 0);
    CHECA(mem_count(&m, MEM_LONGO_PRAZO) == 0);
    CHECA(mem_count(&m, MEM_ASSOCIATIVA) == 0);
    CHECA(mem_count(&m, MEM_EPISODICA) == 0);
    CHECA(mem_count(&m, MEM_CONTEXTUAL) == 0);
    CHECA(mem_context(&m) == NULL);
    CHECA(mem_stimulus(&m, NULL) == -1);
    CHECA(mem_stimulus(&m, "") == -1);
    CHECA(mem_stimulus(&m, "   ") == -1);
    CHECA(mem_remember(&m, NULL) == -1);
    CHECA(mem_episode(&m, "") == -1);

    /* Sensorial: registra, expira por TTL (5 ticks). */
    CHECA(mem_stimulus(&m, "o gato dorme") == 0);
    CHECA(mem_stimulus(&m, "o café é forte") == 0);
    CHECA(mem_count(&m, MEM_SENSORIAL) == 2);
    CHECA(mem_get(&m, MEM_SENSORIAL, 0) != NULL);
    CHECA(strcmp(mem_get(&m, MEM_SENSORIAL, 0)->text, "o gato dorme") == 0);
    CHECA(mem_get(&m, MEM_SENSORIAL, 2) == NULL);
    for (i = 0; i < 5; i++)
        mem_tick(&m);
    CHECA(m.tick == 5);
    CHECA(mem_count(&m, MEM_SENSORIAL) == 2); /* 5 - 0 = 5, ainda não expirou */
    mem_tick(&m);
    CHECA(mem_count(&m, MEM_SENSORIAL) == 0); /* 6 - 0 = 6 > 5, expirou */

    /* Sensorial cheio (8): o mais antigo sai. */
    mem_init(&m);
    for (i = 0; i < 10; i++) {
        char buf[32];
        snprintf(buf, sizeof(buf), "estímulo %d", i);
        CHECA(mem_stimulus(&m, buf) == 0);
    }
    CHECA(mem_count(&m, MEM_SENSORIAL) == 8);
    CHECA(strcmp(mem_get(&m, MEM_SENSORIAL, 0)->text, "estímulo 2") == 0);
    CHECA(strcmp(mem_get(&m, MEM_SENSORIAL, 7)->text, "estímulo 9") == 0);

    /* Curto prazo: texto igual conta como uso, não duplica. */
    mem_init(&m);
    CHECA(mem_remember(&m, "o gato dorme no sofá") == 0);
    CHECA(mem_remember(&m, "o gato dorme no sofá") == 0);
    CHECA(mem_count(&m, MEM_CURTO_PRAZO) == 1);
    CHECA(mem_get(&m, MEM_CURTO_PRAZO, 0)->uses == 2);
    /* Sem diferenciar maiúsculas/minúsculas: mesmo item. */
    CHECA(mem_remember(&m, "O GATO DORME NO SOFÁ") == 0);
    CHECA(mem_count(&m, MEM_CURTO_PRAZO) == 1);
    CHECA(mem_get(&m, MEM_CURTO_PRAZO, 0)->uses == 3);
    /* Curto prazo cheio (16): o mais antigo sai. */
    for (i = 0; i < 17; i++) {
        char buf[32];
        snprintf(buf, sizeof(buf), "fato %d", i);
        CHECA(mem_remember(&m, buf) == 0);
    }
    CHECA(mem_count(&m, MEM_CURTO_PRAZO) == 16);
    CHECA(strcmp(mem_get(&m, MEM_CURTO_PRAZO, 0)->text, "fato 1") == 0);

    /* Lembrar: busca sem diferenciar maiúsculas e fortalece (+1 uso). */
    mem_init(&m);
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o café é forte");
    mem_remember(&m, "o gato brinca com a bola");
    n = mem_recall(&m, "GATO", achados, 8);
    CHECA(n == 2);
    CHECA(strcmp(achados[0]->text, "o gato dorme no sofá") == 0);
    CHECA(achados[0]->uses == 2); /* 1 do registro + 1 do lembrar */
    CHECA(achados[1]->uses == 2);
    n = mem_recall(&m, "banana", achados, 8);
    CHECA(n == 0);
    n = mem_recall(&m, "", achados, 8);
    CHECA(n == 0);
    CHECA(mem_recall(&m, "gato", NULL, 8) == 0);
    CHECA(mem_recall(&m, "gato", achados, 0) == 0);

    /* Consolidação: 3 usos vão para o longo prazo; 1 uso não vai. */
    mem_init(&m);
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o café é forte");
    CHECA(mem_consolidate(&m) == 1);
    CHECA(mem_count(&m, MEM_LONGO_PRAZO) == 1);
    CHECA(strcmp(mem_get(&m, MEM_LONGO_PRAZO, 0)->text,
                 "o gato dorme no sofá") == 0);
    CHECA(mem_get(&m, MEM_LONGO_PRAZO, 0)->uses == 3);
    CHECA(mem_consolidate(&m) == 0); /* já estava lá, não conta de novo */
    CHECA(mem_count(&m, MEM_LONGO_PRAZO) == 1);
    /* Lembrar também acha no longo prazo. */
    n = mem_recall(&m, "sofá", achados, 8);
    CHECA(n == 2); /* curto prazo + longo prazo */
    CHECA(mem_get(&m, MEM_LONGO_PRAZO, 0)->uses == 4);

    /* Associações: dirigida, reforça, ordena por força. */
    mem_init(&m);
    CHECA(mem_associate(&m, "gato", "sofá") == 0);
    CHECA(mem_associate(&m, "gato", "sofá") == 1);
    CHECA(mem_associate(&m, "gato", "bola") == 0);
    CHECA(mem_associate(&m, "gato", "bola") == 1);
    CHECA(mem_associate(&m, "gato", "bola") == 1);
    CHECA(mem_count(&m, MEM_ASSOCIATIVA) == 2);
    CHECA(mem_assoc_get(&m, 0) != NULL);
    CHECA(mem_assoc_get(&m, 2) == NULL);
    n = mem_recall_assoc(&m, "gato", assoc, 8);
    CHECA(n == 2);
    CHECA(strcmp(assoc[0]->to, "bola") == 0); /* força 3, primeiro */
    CHECA(strcmp(assoc[1]->to, "sofá") == 0); /* força 2, depois */
    CHECA(assoc[0]->strength == 3.0);
    /* Dirigida: B->A não existe. */
    n = mem_recall_assoc(&m, "sofá", assoc, 8);
    CHECA(n == 0);
    /* Sem diferenciar maiúsculas na chave. */
    n = mem_recall_assoc(&m, "GATO", assoc, 8);
    CHECA(n == 2);
    CHECA(mem_associate(&m, "", "x") == -1);
    CHECA(mem_associate(&m, "x", NULL) == -1);

    /* Episódios: em ordem, com tick. */
    mem_init(&m);
    mem_episode(&m, "o usuário perguntou sobre o gato");
    mem_tick(&m);
    mem_tick(&m);
    mem_episode(&m, "o usuário disse tchau");
    CHECA(mem_count(&m, MEM_EPISODICA) == 2);
    CHECA(mem_episode_get(&m, 0)->tick == 0);
    CHECA(strcmp(mem_episode_get(&m, 0)->text,
                 "o usuário perguntou sobre o gato") == 0);
    CHECA(mem_episode_get(&m, 1)->tick == 2);
    CHECA(mem_episode_get(&m, 2) == NULL);

    /* Contexto e troca de atividade. */
    mem_init(&m);
    CHECA(mem_set_context(&m, "conversando sobre o gato") == 0);
    CHECA(mem_context(&m) != NULL);
    CHECA(strcmp(mem_context(&m), "conversando sobre o gato") == 0);
    CHECA(mem_count(&m, MEM_CONTEXTUAL) == 1);
    mem_remember(&m, "fato temporário");
    mem_remember(&m, "fato temporário");
    mem_remember(&m, "fato temporário");
    mem_consolidate(&m);
    mem_episode(&m, "episódio que fica");
    mem_associate(&m, "gato", "sofá");
    mem_new_activity(&m);
    CHECA(mem_count(&m, MEM_CURTO_PRAZO) == 0);
    CHECA(mem_count(&m, MEM_SENSORIAL) == 0);
    CHECA(mem_context(&m) == NULL);
    CHECA(mem_count(&m, MEM_CONTEXTUAL) == 0);
    CHECA(mem_count(&m, MEM_LONGO_PRAZO) == 1); /* durável fica */
    CHECA(mem_count(&m, MEM_EPISODICA) == 1);
    CHECA(mem_count(&m, MEM_ASSOCIATIVA) == 1);
    CHECA(mem_set_context(&m, NULL) == 0);
    CHECA(mem_context(&m) == NULL);

    /* Importar a base de conhecimento para o longo prazo. */
    mem_init(&m);
    kb_init(&kb);
    rc = kb_parse(&kb,
        "[CONCEITO]\n"
        "Nome: Terra\n"
        "Categoria: Planeta\n"
        "Definição: A Terra é um planeta do Sistema Solar.\n"
        "Propriedades: Água, atmosfera e solo.\n"
        "Relações: Sol, Lua.\n"
        "[/CONCEITO]\n"
        "[CONCEITO]\n"
        "Nome: Sol\n"
        "Definição: O Sol é uma estrela.\n"
        "[/CONCEITO]\n");
    CHECA(rc == 2);
    CHECA(mem_import_kb(&m, &kb) == 2);
    CHECA(mem_count(&m, MEM_LONGO_PRAZO) == 2);
    CHECA(strcmp(mem_get(&m, MEM_LONGO_PRAZO, 0)->text,
                 "Terra: A Terra é um planeta do Sistema Solar.") == 0);
    CHECA(strcmp(mem_get(&m, MEM_LONGO_PRAZO, 1)->text,
                 "Sol: O Sol é uma estrela.") == 0);
    n = mem_recall_assoc(&m, "Terra", assoc, 8);
    CHECA(n == 2);
    CHECA(strcmp(assoc[0]->to, "Sol") == 0);
    /* Importar de novo não duplica. */
    CHECA(mem_import_kb(&m, &kb) == 2);
    CHECA(mem_count(&m, MEM_LONGO_PRAZO) == 2);
    CHECA(mem_count(&m, MEM_ASSOCIATIVA) == 2);
    kb_free(&kb);

    /* Persistência: salvar, carregar e salvar de novo é byte a byte
     * igual; carregar arquivo inexistente ou sem cabeçalho falha. */
    mem_init(&m);
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o gato dorme no sofá");
    mem_consolidate(&m);
    mem_episode(&m, "primeiro episódio");
    mem_tick(&m);
    mem_episode(&m, "segundo episódio");
    mem_associate(&m, "gato", "sofá");
    mem_associate(&m, "gato", "sofá");
    CHECA(mem_save(&m, "abr_teste_memoria.txt") == 0);
    mem_init(&m2);
    CHECA(mem_load(&m2, "abr_teste_memoria.txt") == 0);
    CHECA(mem_count(&m2, MEM_LONGO_PRAZO) == 1);
    CHECA(mem_count(&m2, MEM_EPISODICA) == 2);
    CHECA(mem_count(&m2, MEM_ASSOCIATIVA) == 1);
    CHECA(mem_count(&m2, MEM_CURTO_PRAZO) == 0); /* transitório não persiste */
    CHECA(mem_count(&m2, MEM_SENSORIAL) == 0);
    CHECA(mem_get(&m2, MEM_LONGO_PRAZO, 0) &&
          strcmp(mem_get(&m2, MEM_LONGO_PRAZO, 0)->text,
                 "o gato dorme no sofá") == 0);
    CHECA(mem_get(&m2, MEM_LONGO_PRAZO, 0) &&
          mem_get(&m2, MEM_LONGO_PRAZO, 0)->uses == 3);
    CHECA(mem_episode_get(&m2, 0) && mem_episode_get(&m2, 0)->tick == 0);
    CHECA(mem_episode_get(&m2, 1) && mem_episode_get(&m2, 1)->tick == 1);
    CHECA(mem_episode_get(&m2, 1) &&
          strcmp(mem_episode_get(&m2, 1)->text, "segundo episódio") == 0);
    CHECA(mem_assoc_get(&m2, 0) && mem_assoc_get(&m2, 0)->strength == 2.0);
    CHECA(mem_save(&m2, "abr_teste_memoria2.txt") == 0);
    {
        long l1 = 0, l2 = 0;
        char *t1 = ler_texto_teste("abr_teste_memoria.txt", &l1);
        char *t2 = ler_texto_teste("abr_teste_memoria2.txt", &l2);
        CHECA(t1 != NULL && t2 != NULL);
        CHECA(l1 == l2);
        CHECA(t1 && t2 && strcmp(t1, t2) == 0);
        free(t1);
        free(t2);
    }
    mem_free(&m2);
    mem_init(&m2);
    CHECA(mem_load(&m2, "abr_teste_inexistente.txt") == -1);
    mem_free(&m2);
    {
        FILE *f = fopen("abr_teste_memoria_ruim.txt", "w");
        if (f) {
            fputs("sem cabecalho\n[LONGO]\nx | 1\n", f);
            fclose(f);
        }
    }
    mem_init(&m2);
    CHECA(mem_load(&m2, "abr_teste_memoria_ruim.txt") == -1);
    mem_free(&m2);

    mem_free(&m);
}

/* ---------------- Motor cognitivo ---------------- */

/* 1 se algum pensamento da resposta é do tipo `kind` e contém
 * `trecho` no texto. */
static int tem_pensamento(const CogAnswer *a, CogThoughtKind kind,
                          const char *trecho)
{
    size_t i;
    for (i = 0; i < a->n_thoughts; i++) {
        if (a->thoughts[i].kind == kind &&
            strstr(a->thoughts[i].text, trecho) != NULL)
            return 1;
    }
    return 0;
}

/* 1 se algum pensamento da resposta (de qualquer tipo) contém
 * `trecho` no texto. */
static int tem_pensamento_qualquer(const CogAnswer *a, const char *trecho)
{
    size_t i;
    for (i = 0; i < a->n_thoughts; i++) {
        if (strstr(a->thoughts[i].text, trecho) != NULL)
            return 1;
    }
    return 0;
}

static void teste_cognicao(void)
{
    static const char *texto_kb =
        "[CONCEITO]\n"
        "Nome: Terra\n"
        "Categoria: Planeta\n"
        "Definição: A Terra é um planeta do Sistema Solar.\n"
        "Propriedades: Água, atmosfera e solo.\n"
        "Relações: Sol, Lua, vida e água.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Sol\n"
        "Categoria: Estrela\n"
        "Definição: O Sol é uma estrela no centro do Sistema Solar.\n"
        "Propriedades: Luz, calor e energia.\n"
        "Relações: Terra, Lua.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Lua\n"
        "Categoria: Satélite\n"
        "Definição: A Lua é um satélite natural da Terra.\n"
        "Propriedades: Fases, marés e noite.\n"
        "Relações: Terra, Sol.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Gato\n"
        "Categoria: Animal\n"
        "Definição: O gato é um animal doméstico que dorme no sofá.\n"
        "Propriedades: Pelo, bigode e rabo.\n"
        "Relações: Sofá, casa, senhor.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Café\n"
        "Categoria: Bebida\n"
        "Definição: O café é uma bebida forte e quente.\n"
        "Propriedades: Cafeína, aroma e sabor.\n"
        "Relações: Senhor, manhã.\n"
        "[/CONCEITO]\n";
    KnowledgeBase kb;
    CogEngine eng;
    CogAnswer ans;
    char alvo[128];

    kb_init(&kb);
    CHECA(kb_parse(&kb, texto_kb) == 5);
    CHECA(cog_init(&eng, &kb, NULL, NULL, NULL) == 0);
    CHECA(cog_init(NULL, &kb, NULL, NULL, NULL) == -1);
    CHECA(cog_init(&eng, NULL, NULL, NULL, NULL) == -1);

    /* Interpretação da pergunta: tipo + alvo. */
    CHECA(cog_parse_question("o que é a Terra?", alvo, sizeof(alvo)) == COG_O_QUE);
    CHECA(strcmp(alvo, "Terra") == 0);
    CHECA(cog_parse_question("quem é o gato?", alvo, sizeof(alvo)) == COG_QUEM);
    CHECA(strcmp(alvo, "gato") == 0);
    CHECA(cog_parse_question("onde está a Lua?", alvo, sizeof(alvo)) == COG_ONDE);
    CHECA(strcmp(alvo, "Lua") == 0);
    CHECA(cog_parse_question("como funciona o ABR?", alvo, sizeof(alvo)) == COG_COMO);
    CHECA(cog_parse_question("por que a Terra tem água?", alvo, sizeof(alvo)) == COG_PORQUE);
    CHECA(strstr(alvo, "Terra") != NULL);
    CHECA(cog_parse_question("qual é a categoria da Terra?", alvo, sizeof(alvo)) == COG_O_QUE);
    CHECA(cog_parse_question("o que é?", alvo, sizeof(alvo)) == COG_O_QUE);
    CHECA(alvo[0] == '\0');
    CHECA(cog_parse_question("", alvo, sizeof(alvo)) == COG_OUTRO);
    CHECA(strcmp(cog_type_name(COG_O_QUE), "o que é") == 0);
    CHECA(strcmp(cog_type_name(COG_PORQUE), "por que") == 0);
    CHECA(strcmp(cog_thought_kind_name(COG_PENS_FATO), "fato") == 0);
    CHECA(strcmp(cog_thought_kind_name(COG_PENS_INFERENCIA), "inferência") == 0);

    /* Pergunta com conceito: o fluxo completo. */
    CHECA(cog_ask(&eng, "o que é a Terra?", &ans) == 0);
    CHECA(ans.type == COG_O_QUE);
    CHECA(ans.found == 1);
    CHECA(ans.concept != NULL && strcmp(ans.concept->name, "Terra") == 0);
    CHECA(ans.confidence == 1.0);
    CHECA(strstr(ans.answer, "planeta do Sistema Solar") != NULL);
    CHECA(strstr(ans.answer, "Terra tem") != NULL);
    CHECA(strstr(ans.answer, "se relaciona com") != NULL);
    CHECA(tem_pensamento(&ans, COG_PENS_FATO, "definição: A Terra é um planeta"));
    CHECA(tem_pensamento(&ans, COG_PENS_FATO, "propriedades:"));
    CHECA(tem_pensamento(&ans, COG_PENS_ASSOCIACAO, "relações:"));
    CHECA(tem_pensamento(&ans, COG_PENS_ASSOCIACAO, "Sol também se relaciona"));
    /* R1: Terra relaciona Sol, Sol tem Luz -> inferência. */
    CHECA(tem_pensamento(&ans, COG_PENS_INFERENCIA, "Luz (por meio de Sol)"));
    /* R5: a definição da Lua menciona a Terra. */
    CHECA(tem_pensamento(&ans, COG_PENS_INFERENCIA, "Lua menciona Terra"));
    /* A inferência vai marcada na resposta, não como fato. */
    CHECA(strstr(ans.answer, "Possível inferência:") != NULL);
    CHECA(strstr(ans.answer, "não um fato") != NULL);

    /* Outras perguntas sobre a mesma base. */
    CHECA(cog_ask(&eng, "o que é o Sol?", &ans) == 0);
    CHECA(ans.found == 1);
    CHECA(strstr(ans.answer, "estrela no centro do Sistema Solar") != NULL);
    CHECA(cog_ask(&eng, "onde está a Lua?", &ans) == 0);
    CHECA(ans.type == COG_ONDE);
    CHECA(strstr(ans.answer, "satélite natural da Terra") != NULL);
    CHECA(cog_ask(&eng, "quem é o gato?", &ans) == 0);
    CHECA(ans.type == COG_QUEM);
    CHECA(strstr(ans.answer, "animal doméstico") != NULL);
    CHECA(cog_ask(&eng, "por que a Terra tem água?", &ans) == 0);
    CHECA(ans.type == COG_PORQUE);
    CHECA(ans.found == 1);
    CHECA(strstr(ans.answer, "planeta do Sistema Solar") != NULL);

    /* Sem conceito: resposta honesta de "não sei", mas com quem se
     * relaciona com o alvo (Gato e Café relacionam "senhor"). */
    CHECA(cog_ask(&eng, "o que é o senhor?", &ans) == 0);
    CHECA(ans.found == 0);
    CHECA(ans.confidence == 0.3);
    CHECA(strstr(ans.answer, "Não encontrei") != NULL);
    CHECA(strstr(ans.answer, "Gato") != NULL);
    CHECA(strstr(ans.answer, "Café") != NULL);
    CHECA(cog_ask(&eng, "como vai?", &ans) == 0);
    CHECA(ans.found == 0);
    CHECA(ans.confidence == 0.0);
    CHECA(strstr(ans.answer, "Não encontrei") != NULL);
    CHECA(cog_ask(NULL, "o que é a Terra?", &ans) == -1);
    CHECA(cog_ask(&eng, NULL, &ans) == -1);

    /* Associação transitiva (profundidade 2): Alfa -> Beta -> Gama. */
    {
        static const char *texto_cadeia =
            "[CONCEITO]\n"
            "Nome: Alfa\n"
            "Categoria: Teste\n"
            "Definição: Alfa é o começo.\n"
            "Relações: Beta.\n"
            "[/CONCEITO]\n"
            "\n"
            "[CONCEITO]\n"
            "Nome: Beta\n"
            "Categoria: Teste\n"
            "Definição: Beta é o meio.\n"
            "Relações: Gama.\n"
            "[/CONCEITO]\n"
            "\n"
            "[CONCEITO]\n"
            "Nome: Gama\n"
            "Categoria: Teste\n"
            "Definição: Gama é o fim.\n"
            "[/CONCEITO]\n";
        KnowledgeBase kb2;
        CogEngine eng2;
        kb_init(&kb2);
        CHECA(kb_parse(&kb2, texto_cadeia) == 3);
        CHECA(cog_init(&eng2, &kb2, NULL, NULL, NULL) == 0);
        CHECA(cog_ask(&eng2, "o que é Alfa?", &ans) == 0);
        CHECA(ans.found == 1);
        CHECA(tem_pensamento(&ans, COG_PENS_ASSOCIACAO, "Gama"));
        CHECA(tem_pensamento_qualquer(&ans, "associação indireta"));
        kb_free(&kb2);
    }

    /* Memória: a pergunta vira estímulo e episódio, e a definição
     * lembrada fica recuperável na pergunta seguinte. */
    {
        Memory m;
        const MemItem *hits[8];
        CogEngine eng3;
        mem_init(&m);
        CHECA(cog_init(&eng3, &kb, &m, NULL, NULL) == 0);
        CHECA(cog_ask(&eng3, "o que é a Terra?", &ans) == 0);
        CHECA(mem_count(&m, MEM_EPISODICA) == 1);
        CHECA(mem_recall(&m, "terra", hits, 8) >= 1);
        CHECA(cog_ask(&eng3, "o que é a Terra?", &ans) == 0);
        CHECA(tem_pensamento(&ans, COG_PENS_MEMORIA, "memória:"));
        CHECA(mem_count(&m, MEM_EPISODICA) == 2);
        mem_free(&m);
    }

    /* Sugestão do modelo: rede treinada com a definição da Terra
     * sugere a continuação dela. */
    {
        AutoregressiveNet net;
        Vocabulary v;
        CogEngine eng4;
        CHECA(ar_init(&net, 0, 0, 0) == 0);
        CHECA(vocab_init(&v, 0) == 0);
        CHECA(ar_train_text(&net, &v,
              "a terra é um planeta do sistema solar . "
              "a terra é um planeta do sistema solar .", 100) >= 0.0);
        CHECA(cog_init(&eng4, &kb, NULL, &net, &v) == 0);
        CHECA(cog_ask(&eng4, "o que é a Terra?", &ans) == 0);
        CHECA(tem_pensamento(&ans, COG_PENS_MODELO, "o modelo sugere"));
        {
            size_t i;
            int achou = 0;
            for (i = 0; i < ans.n_thoughts; i++) {
                if (ans.thoughts[i].kind == COG_PENS_MODELO &&
                    ans.thoughts[i].confidence > 0.0 &&
                    ans.thoughts[i].confidence <= 1.0)
                    achou = 1;
            }
            CHECA(achou == 1);
        }
        ar_free(&net);
        vocab_free(&v);
    }

    kb_free(&kb);
}

static void teste_geracao(void)
{
    AutoregressiveNet net;
    Vocabulary v;
    int prompt[64], out[32];
    GenStep steps[32];
    size_t n_steps = 0, i;
    int n_prompt, n_ger;
    double perda;

    /* Treina um diálogo pequeno em memória (3 trocas de cada). */
    CHECA(ar_init(&net, 0, 0, 0) == 0);
    vocab_init(&v, 0);
    perda = ar_train_text(&net, &v,
        "Senhor: oi. ABR: oi, Senhor. Senhor: tchau. ABR: tchau, Senhor. "
        "Senhor: oi. ABR: oi, Senhor. Senhor: tchau. ABR: tchau, Senhor. "
        "Senhor: oi. ABR: oi, Senhor. Senhor: tchau. ABR: tchau, Senhor.",
        100);
    CHECA(perda > 0.0);

    /* gen_encode_prompt: só palavras do vocabulário; palavra nova
     * é ignorada e NÃO entra no vocabulário. */
    {
        size_t antes = vocab_size(&v);
        n_prompt = gen_encode_prompt(&v, "Senhor: oi abacaxi ABR:",
                                     prompt, 64);
        CHECA(n_prompt == 5);  /* senhor : oi abr : (abacaxi fora) */
        CHECA(prompt[0] == vocab_id(&v, "senhor"));
        CHECA(prompt[1] == vocab_id(&v, ":"));
        CHECA(prompt[2] == vocab_id(&v, "oi"));
        CHECA(prompt[3] == vocab_id(&v, "abr"));
        CHECA(prompt[4] == vocab_id(&v, ":"));
        CHECA(vocab_size(&v) == antes);
        CHECA(gen_encode_prompt(&v, "abacaxi banana", prompt, 64) == 0);
        CHECA(gen_encode_prompt(NULL, "oi", prompt, 64) == -1);
        CHECA(gen_encode_prompt(&v, NULL, prompt, 64) == -1);
        CHECA(gen_encode_prompt(&v, "oi", NULL, 64) == -1);
    }

    /* gen_generate_top3: gera como a geração normal, mas com as
     * candidatas de cada passo. */
    n_prompt = gen_encode_prompt(&v, "Senhor: oi ABR:", prompt, 64);
    CHECA(n_prompt == 5);
    n_ger = gen_generate_top3(&net, &v, prompt, (size_t)n_prompt, 8,
                              out, steps, 32, &n_steps);
    CHECA(n_ger > 0);
    CHECA(n_steps == (size_t)n_ger);
    CHECA(out[0] == vocab_id(&v, "oi"));  /* depois de "ABR:" vem "oi" */
    for (i = 0; i < n_steps; i++) {
        CHECA(steps[i].n_cand >= 1 && steps[i].n_cand <= 3);
        CHECA(strcmp(steps[i].chosen, steps[i].cand_word[0]) == 0);
        CHECA(steps[i].prob_chosen > 0.0f);
        CHECA(steps[i].prob_chosen <= 1.0f);
        CHECA(steps[i].prob_chosen == steps[i].cand_prob[0]);
        if (steps[i].n_cand >= 2)
            CHECA(steps[i].cand_prob[0] >= steps[i].cand_prob[1]);
        if (steps[i].n_cand >= 3)
            CHECA(steps[i].cand_prob[1] >= steps[i].cand_prob[2]);
    }
    CHECA(gen_generate_top3(NULL, &v, prompt, 5, 8, out, steps, 32,
                            &n_steps) == -1);
    CHECA(gen_generate_top3(&net, &v, NULL, 5, 8, out, steps, 32,
                            &n_steps) == -1);

    /* gen_generate_top3_temp com temp 1.0 é argmax, idêntica à
     * geração normal; com temp 1.3 continua gerando (e é
     * determinística: a mesma semente dá a mesma saída). */
    {
        int out2[8];
        GenStep steps2[32];
        size_t n_steps2 = 0, n_steps3 = 0;
        int n_ger2, n_ger3, k;
        n_ger = gen_generate_top3(&net, &v, prompt, (size_t)n_prompt,
                                  8, out, steps, 32, &n_steps);
        n_ger2 = gen_generate_top3_temp(&net, &v, prompt,
                                        (size_t)n_prompt, 8, out2,
                                        steps2, 32, &n_steps2, 1.0f, 7);
        CHECA(n_ger2 == n_ger);
        for (k = 0; k < n_ger; k++)
            CHECA(out2[k] == out[k]);
        n_ger3 = gen_generate_top3_temp(&net, &v, prompt,
                                        (size_t)n_prompt, 8, out2,
                                        steps2, 32, &n_steps3, 1.3f, 7);
        CHECA(n_ger3 > 0);
        CHECA(n_steps3 == (size_t)n_ger3);
        for (k = 0; k < (int)n_steps3; k++) {
            CHECA(steps2[k].n_cand >= 1 && steps2[k].n_cand <= 3);
            CHECA(steps2[k].prob_chosen > 0.0f);
            CHECA(steps2[k].prob_chosen <= 1.0f);
        }
        /* Mesma semente, mesma segunda tentativa. */
        n_ger2 = gen_generate_top3_temp(&net, &v, prompt,
                                        (size_t)n_prompt, 8, out,
                                        steps, 32, &n_steps2, 1.3f, 7);
        CHECA(n_ger2 == n_ger3);
        for (k = 0; k < n_ger3; k++)
            CHECA(out[k] == out2[k]);
    }

    /* gen_generate_top3_knowledge: reforço de conhecimento (v1.0.0).
     * Sem reforço (NULL/0), é idêntica à geração normal; com
     * reforço, a palavra reforçada ganha exatamente
     * GEN_KNOWLEDGE_BOOST na probabilidade do passo — e só ela.
     * Id inválido (0, fora do vocabulário) é ignorado. */
    {
        int out3[8];
        GenStep steps3[32];
        size_t n_steps3 = 0, n_boosted = 0;
        int n_ger3, k;
        n_ger = gen_generate_top3(&net, &v, prompt, (size_t)n_prompt,
                                  8, out, steps, 32, &n_steps);
        /* Sem reforço: idêntica. */
        n_ger3 = gen_generate_top3_knowledge(&net, &v, prompt,
                                            (size_t)n_prompt, 8, out3,
                                            steps3, 32, &n_steps3,
                                            NULL, 0, &n_boosted);
        CHECA(n_ger3 == n_ger);
        CHECA(n_boosted == 0);
        for (k = 0; k < n_ger; k++)
            CHECA(out3[k] == out[k]);
        /* Ids inválidos no conjunto: ignorados, sem mudar nada. */
        {
            int boost_invalido[] = { 0, 1000000 };
            n_ger3 = gen_generate_top3_knowledge(
                         &net, &v, prompt, (size_t)n_prompt, 8, out3,
                         steps3, 32, &n_steps3,
                         boost_invalido, 2, &n_boosted);
            CHECA(n_ger3 == n_ger);
            CHECA(n_boosted == 0);
            for (k = 0; k < n_ger; k++)
                CHECA(out3[k] == out[k]);
        }
        /* A 2ª candidata ganha exatamente +0.05 no passo 0. */
        if (n_steps > 0 && steps[0].n_cand >= 2) {
            int id2 = vocab_id(&v, steps[0].cand_word[1]);
            float p2 = steps[0].cand_prob[1];
            float esperado = p2 + GEN_KNOWLEDGE_BOOST;
            int achou = 0;
            if (esperado > 1.0f)
                esperado = 1.0f;
            CHECA(id2 >= 1);
            n_ger3 = gen_generate_top3_knowledge(
                         &net, &v, prompt, (size_t)n_prompt, 8, out3,
                         steps3, 32, &n_steps3, &id2, 1, &n_boosted);
            CHECA(n_ger3 > 0);
            for (k = 0; k < steps3[0].n_cand; k++) {
                if (strcmp(steps3[0].cand_word[k],
                           steps[0].cand_word[1]) == 0) {
                    achou = 1;
                    CHECA(fabsf(steps3[0].cand_prob[k] - esperado) <
                          1e-6f);
                }
            }
            CHECA(achou == 1);
        }
        /* Reforçar a palavra mais provável: ela continua escolhida,
         * com a probabilidade reforçada, e conta como reforçada. */
        {
            int id_oi = vocab_id(&v, "oi");
            float p1 = steps[0].prob_chosen;
            float esperado = p1 + GEN_KNOWLEDGE_BOOST;
            if (esperado > 1.0f)
                esperado = 1.0f;
            n_ger3 = gen_generate_top3_knowledge(
                         &net, &v, prompt, (size_t)n_prompt, 8, out3,
                         steps3, 32, &n_steps3, &id_oi, 1, &n_boosted);
            CHECA(n_ger3 > 0);
            CHECA(strcmp(steps3[0].chosen, "oi") == 0);
            CHECA(fabsf(steps3[0].prob_chosen - esperado) < 1e-6f);
            CHECA(n_boosted >= 1);
        }
        /* A variante com temperatura: temp 1.0 é a gulosa com
         * reforço; temp 1.3 é determinística com a mesma semente. */
        {
            int out4[8];
            GenStep steps4[32];
            size_t n_steps4 = 0, nb4 = 0, nb5 = 0;
            int n_ger4, n_ger5;
            n_ger4 = gen_generate_top3_temp_knowledge(
                         &net, &v, prompt, (size_t)n_prompt, 8, out4,
                         steps4, 32, &n_steps4, 1.0f, 7,
                         NULL, 0, &nb4);
            CHECA(n_ger4 == n_ger);
            CHECA(nb4 == 0);
            n_ger4 = gen_generate_top3_temp_knowledge(
                         &net, &v, prompt, (size_t)n_prompt, 8, out4,
                         steps4, 32, &n_steps4, 1.3f, 7,
                         NULL, 0, &nb4);
            n_ger5 = gen_generate_top3_temp_knowledge(
                         &net, &v, prompt, (size_t)n_prompt, 8, out3,
                         steps3, 32, &n_steps3, 1.3f, 7,
                         NULL, 0, &nb5);
            CHECA(n_ger4 == n_ger5);
            CHECA(n_ger4 > 0);
            for (k = 0; k < n_ger4; k++)
                CHECA(out4[k] == out3[k]);
        }
    }

    /* Retentativa com primeiro token de conteúdo: quando o modelo
     * saturou numa pontuação ("?" depois de "oi" — o caso real do
     * 2º "oi" depois do treino autônomo de "??", P("?") = 1.00), a
     * tentativa gulosa devolve "?" e o corte fica vazio; a
     * retentativa com temp 1.3 devolveria o mesmo "?" (temperatura
     * não escapa de prob 1.00) — a variante retry zera a pontuação
     * no primeiro passo e o primeiro token tem conteúdo. */
    {
        AutoregressiveNet net2;
        Vocabulary v2;
        int pr[64], o[8], o2[8];
        GenStep st[32];
        size_t ns = 0, nb = 0;
        int np, ng, ng2, k;
        double pd;
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        pd = ar_train_text(&net2, &v2,
            "oi ? oi ? oi ? oi ? oi ? oi ? oi ? oi ? oi ? oi ? "
            "oi ? oi ? oi ? oi ? oi ? oi ? oi ? oi ? oi ? oi ? ",
            200);
        CHECA(pd > 0.0);
        np = gen_encode_prompt(&v2, "oi", pr, 64);
        CHECA(np == 1);
        ng = gen_generate_top3(&net2, &v2, pr, (size_t)np, 8, o,
                               st, 32, &ns);
        CHECA(ng > 0);
        CHECA(o[0] == vocab_id(&v2, "?"));
        CHECA(gen_tem_conteudo(&v2, o, 1) == 0);
        ng = gen_generate_top3_temp_knowledge_retry(
                 &net2, &v2, pr, (size_t)np, 8, o, st, 32, &ns,
                 1.3f, 7, NULL, 0, &nb);
        CHECA(ng > 0);
        CHECA(gen_tem_conteudo(&v2, o, 1) == 1);
        CHECA(gen_tem_conteudo(&v2, o, (size_t)ng) == 1);
        ng2 = gen_generate_top3_temp_knowledge_retry(
                 &net2, &v2, pr, (size_t)np, 8, o2, st, 32, &ns,
                 1.3f, 7, NULL, 0, &nb);
        CHECA(ng2 == ng);
        for (k = 0; k < ng; k++)
            CHECA(o2[k] == o[k]);
        ar_free(&net2);
        vocab_free(&v2);
    }

    /* gen_cut_sentence: corta na primeira frase completa, ou antes
     * do próximo turno ("senhor :" / "abr :"). */
    {
        int ids1[] = { vocab_id(&v, "oi"), vocab_id(&v, ","),
                       vocab_id(&v, "senhor"), vocab_id(&v, "."),
                       vocab_id(&v, "senhor"), vocab_id(&v, ":"),
                       vocab_id(&v, "tchau") };
        int ids2[] = { vocab_id(&v, "oi"), vocab_id(&v, "senhor"),
                       vocab_id(&v, ":"), vocab_id(&v, "tchau") };
        int ids3[] = { vocab_id(&v, "oi"), vocab_id(&v, "tchau") };
        CHECA(gen_cut_sentence(&v, ids1, 7) == 4);
        CHECA(gen_cut_sentence(&v, ids2, 4) == 1);
        CHECA(gen_cut_sentence(&v, ids3, 2) == 2);
        CHECA(gen_cut_sentence(&v, NULL, 0) == 0);
        CHECA(gen_cut_sentence(NULL, ids3, 2) == 0);
    }

    /* gen_cut_sentence_skip: descarta marcadores de turno no
     * começo da geração ("abr :"/"senhor :") e devolve a frase
     * seguinte; sem marcador no começo, é igual ao corte normal. */
    {
        int ids4[] = { vocab_id(&v, "abr"), vocab_id(&v, ":"),
                       vocab_id(&v, "oi"), vocab_id(&v, ","),
                       vocab_id(&v, "senhor"), vocab_id(&v, "."),
                       vocab_id(&v, "senhor"), vocab_id(&v, ":"),
                       vocab_id(&v, "tchau") };
        int ids5[] = { vocab_id(&v, "senhor"), vocab_id(&v, ":"),
                       vocab_id(&v, "abr"), vocab_id(&v, ":"),
                       vocab_id(&v, "oi"), vocab_id(&v, ".") };
        int ids1[] = { vocab_id(&v, "oi"), vocab_id(&v, ","),
                       vocab_id(&v, "senhor"), vocab_id(&v, "."),
                       vocab_id(&v, "senhor"), vocab_id(&v, ":"),
                       vocab_id(&v, "tchau") };
        int ids2[] = { vocab_id(&v, "oi"), vocab_id(&v, "senhor"),
                       vocab_id(&v, ":"), vocab_id(&v, "tchau") };
        int ids3[] = { vocab_id(&v, "oi"), vocab_id(&v, "tchau") };
        size_t off = 99;
        CHECA(gen_cut_sentence_skip(&v, ids4, 9, &off) == 4);
        CHECA(off == 2);
        CHECA(gen_cut_sentence_skip(&v, ids5, 6, &off) == 2);
        CHECA(off == 4);
        CHECA(gen_cut_sentence_skip(&v, ids1, 7, &off) == 4);
        CHECA(off == 0);
        CHECA(gen_cut_sentence_skip(&v, ids2, 4, &off) == 1);
        CHECA(off == 0);
        CHECA(gen_cut_sentence_skip(&v, NULL, 0, &off) == 0);
        CHECA(gen_cut_sentence_skip(NULL, ids3, 2, &off) == 0);
        CHECA(gen_cut_sentence_skip(&v, ids3, 2, NULL) == 2);
    }

    ar_free(&net);
    vocab_free(&v);
}

/* ---------------- Gírias e abreviações (v0.9.1) ---------------- */

static void teste_giria(void)
{
    char saida[512];

    /* As gírias do Sergio, expandidas para o português completo. */
    CHECA(giria_expandir("eai como vai", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "e aí como vai") == 0);
    CHECA(giria_expandir("pq vc tá bem?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "por que você está bem?") == 0);
    CHECA(giria_expandir("blz, td bem?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "beleza, tudo bem?") == 0);
    CHECA(giria_expandir("kd o café?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "cadê o café?") == 0);
    CHECA(giria_expandir("vc", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "você") == 0);
    CHECA(giria_expandir("o que é vc?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "o que é você?") == 0);
    CHECA(giria_expandir("tbm, e vc?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "também, e você?") == 0);
    CHECA(giria_expandir("q horas são?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "que horas são?") == 0);
    CHECA(giria_expandir("hj to cansado", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "hoje estou cansado") == 0);

    /* Idempotente: expandir o já expandido não muda nada. */
    CHECA(giria_expandir("e aí como vai", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "e aí como vai") == 0);
    CHECA(giria_expandir("por que você está bem?", saida,
                         sizeof(saida)) == 0);
    CHECA(strcmp(saida, "por que você está bem?") == 0);

    /* Sem gíria: o texto passa como está. */
    CHECA(giria_expandir("oi, tudo bem?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "oi, tudo bem?") == 0);
    CHECA(giria_expandir("", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "") == 0);

    /* Só palavra inteira: "ta" dentro de "tato" não é gíria, e
     * "q" dentro de "que" também não. */
    CHECA(giria_expandir("o tato está bom", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "o tato está bom") == 0);
    CHECA(giria_expandir("o que é isso?", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "o que é isso?") == 0);

    /* Maiúsculas: a gíria é reconhecida e expandida em minúsculas;
     * o resto passa como está. */
    CHECA(giria_expandir("EAI COMO VAI", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "e aí COMO VAI") == 0);

    /* Argumentos inválidos e buffer curto. */
    CHECA(giria_expandir(NULL, saida, sizeof(saida)) == -1);
    CHECA(giria_expandir("oi", NULL, sizeof(saida)) == -1);
    CHECA(giria_expandir("oi", saida, 0) == -1);
    CHECA(giria_expandir("eai como vai", saida, 4) == -1);
}

/* ---------------- Conta simples (v0.9.1) ---------------- */

static void teste_calculo(void)
{
    char resposta[512];

    /* Os casos da tarefa: dígitos, com e sem espaços e com
     * "quanto é". */
    CHECA(cog_calcular("2+2", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "2 + 2 = 4, Senhor.") == 0);
    CHECA(cog_calcular("quanto é 3 + 5?", resposta,
                       sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "3 + 5 = 8, Senhor.") == 0);
    CHECA(cog_calcular("5 vezes 4", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "5 vezes 4 = 20, Senhor.") == 0);
    CHECA(cog_calcular("10 - 3", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "10 - 3 = 7, Senhor.") == 0);

    /* Divisão com decimal em pt-BR (vírgula, 2 casas no máximo). */
    CHECA(cog_calcular("10 / 3", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "10 / 3 = 3,33, Senhor.") == 0);
    CHECA(cog_calcular("2,5 + 1,5", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "2,5 + 1,5 = 4, Senhor.") == 0);
    CHECA(cog_calcular("7,5 - 2,5", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "7,5 - 2,5 = 5, Senhor.") == 0);

    /* Precedência: * e / antes de + e -. */
    CHECA(cog_calcular("2 + 3 * 4", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "2 + 3 * 4 = 14, Senhor.") == 0);
    CHECA(cog_calcular("12 dividido por 3", resposta,
                       sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "12 dividido por 3 = 4, Senhor.") == 0);
    CHECA(cog_calcular("8 x 2", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "8 x 2 = 16, Senhor.") == 0);
    CHECA(cog_calcular("calcule 10 - 3", resposta,
                       sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "10 - 3 = 7, Senhor.") == 0);
    CHECA(cog_calcular("2+2 é quanto?", resposta,
                       sizeof(resposta)) == 1);
    CHECA(strcmp(resposta, "2 + 2 = 4, Senhor.") == 0);

    /* Divisão por zero: resposta honesta, sem inventar número. */
    CHECA(cog_calcular("10 / 0", resposta, sizeof(resposta)) == 1);
    CHECA(strcmp(resposta,
                 "Não dá para dividir por zero, Senhor.") == 0);

    /* Não é conta: cai no comportamento normal (retorno 0). */
    CHECA(cog_calcular("2026-12-07", resposta, sizeof(resposta)) == 0);
    CHECA(cog_calcular("o gato dorme", resposta, sizeof(resposta)) == 0);
    CHECA(cog_calcular("que horas são?", resposta,
                       sizeof(resposta)) == 0);
    CHECA(cog_calcular("2 +", resposta, sizeof(resposta)) == 0);
    CHECA(cog_calcular("2 + 2 = 4?", resposta, sizeof(resposta)) == 0);
    CHECA(cog_calcular("quanto é dois mais dois?", resposta,
                       sizeof(resposta)) == 0);
    CHECA(cog_calcular("", resposta, sizeof(resposta)) == 0);
    CHECA(cog_calcular(NULL, resposta, sizeof(resposta)) == 0);
    CHECA(cog_calcular("2+2", NULL, sizeof(resposta)) == 0);
    CHECA(cog_calcular("2+2", resposta, 0) == 0);
}

static void teste_conversa(void)
{
    static const char *texto_kb =
        "[CONCEITO]\n"
        "Nome: Gato\n"
        "Categoria: Animal\n"
        "Definição: O gato é um animal doméstico que dorme no sofá.\n"
        "Propriedades: Pelo, bigode e rabo.\n"
        "Relações: Sofá, casa, senhor.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Lua\n"
        "Categoria: Satélite\n"
        "Definição: A Lua é um satélite natural da Terra.\n"
        "Propriedades: Fases, marés e noite.\n"
        "Relações: Terra, Sol.\n"
        "[/CONCEITO]\n";
    KnowledgeBase kb;
    Memory mem;
    CogEngine eng;
    AutoregressiveNet net;
    Vocabulary v;
    ChatReply r;
    double perda;

    kb_init(&kb);
    CHECA(kb_parse(&kb, texto_kb) >= 0);
    CHECA(kb_count(&kb) == 2);
    mem_init(&mem);
    CHECA(ar_init(&net, 0, 0, 0) == 0);
    vocab_init(&v, 0);
    perda = ar_train_text(&net, &v,
        "oi. oi, senhor. tchau. tchau, senhor. "
        "oi. oi, senhor. tchau. tchau, senhor. "
        "oi. oi, senhor. tchau. tchau, senhor.",
        100);
    CHECA(perda > 0.0);
    CHECA(cog_init(&eng, &kb, &mem, &net, &v) == 0);

    /* Pergunta sobre conceito: responde com o fato da base. */
    CHECA(chat_reply(&eng, "quem é o gato?", &r) == 0);
    CHECA(r.from_fact == 1);
    CHECA(strstr(r.answer, "animal doméstico") != NULL);
    CHECA(r.n_steps == 0);
    CHECA(r.cog.n_thoughts > 0);

    /* Saudação: não há conceito, gera com a rede, palavra por
     * palavra, com as candidatas visíveis. ("oi" não pode casar
     * com a Lua por causa de "noite" — regressão da v0.8.0.) */
    CHECA(chat_reply(&eng, "oi, tudo bem?", &r) == 0);
    CHECA(r.from_fact == 0);
    CHECA(r.answer[0] != '\0');
    CHECA(r.n_steps > 0);
    CHECA(r.n_steps <= CHAT_MAX_STEPS);
    CHECA(strcmp(r.steps[0].chosen, r.steps[0].cand_word[0]) == 0);
    CHECA(r.steps[0].prob_chosen > 0.0f);

    /* Pergunta sobre o desconhecido: "não sei" com o alvo, em vez
     * de gerar uma resposta qualquer. */
    CHECA(chat_reply(&eng, "o que é abacaxi?", &r) == 0);
    CHECA(r.nao_sei == 1);
    CHECA(r.from_fact == 0);
    CHECA(strstr(r.answer, "abacaxi") != NULL);
    CHECA(strstr(r.answer, "Não sei") != NULL);

    /* Palavra nova sozinha: nenhuma palavra conhecida — "não sei". */
    CHECA(chat_reply(&eng, "abacaxi", &r) == 0);
    CHECA(r.nao_sei == 1);
    CHECA(strstr(r.answer, "abacaxi") != NULL);

    /* Saudação conhecida: gera com a rede. */
    CHECA(chat_reply(&eng, "oi", &r) == 0);
    CHECA(r.from_fact == 0);
    CHECA(r.nao_sei == 0);
    CHECA(r.n_steps > 0);
    CHECA(r.answer[0] != '\0');

    /* v0.9.1 — conta simples pela regra (não geração): a resposta
     * é o cálculo exato, com a marca `conta`. */
    CHECA(chat_reply(&eng, "2+2", &r) == 0);
    CHECA(r.conta == 1);
    CHECA(r.from_fact == 1);
    CHECA(r.nao_sei == 0);
    CHECA(strcmp(r.answer, "2 + 2 = 4, Senhor.") == 0);
    CHECA(chat_reply(&eng, "quanto é 3 + 5?", &r) == 0);
    CHECA(r.conta == 1);
    CHECA(strcmp(r.answer, "3 + 5 = 8, Senhor.") == 0);
    /* Conta não reconhecida (número por extenso): cai no
     * comportamento normal — aqui, "não sei", porque a rede
     * pequena não conhece a palavra. */
    CHECA(chat_reply(&eng, "quanto é dois mais dois?", &r) == 0);
    CHECA(r.conta == 0);
    CHECA(r.nao_sei == 1);

    /* v0.9.1 — fala só com enchimento e palavra desconhecida:
     * "e" e "o" estão no vocabulário, mas não dizem do que se
     * trata — "não sei", em vez de gerar qualquer coisa. */
    CHECA(chat_reply(&eng, "e o morango?", &r) == 0);
    CHECA(r.nao_sei == 1);
    CHECA(strstr(r.answer, "Não sei") != NULL);

    /* v0.9.1 — geração com os padrões novos: rede pequena
     * treinada nas saudações com gíria, no dormir + seguimento,
     * em "o que você está fazendo?" e em "quem é você?".
     * Memória nova, para o contexto da conversa ser só destas
     * trocas (a ordem importa: cada resposta vira o contexto da
     * próxima, e as palavras do contexto ficam fora da janela
     * K=4 — o que vale é o padrão da fala). */
    {
        Memory mem2;
        CogEngine eng2;
        AutoregressiveNet net2;
        Vocabulary v2;
        ChatReply r2;
        double perda2;

        mem_init(&mem2);
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        perda2 = ar_train_text(&net2, &v2,
            "vou dormir. boa noite, senhor, durma bem. "
            "vou dormir. boa noite, senhor, durma bem. "
            "vou dormir. boa noite, senhor, durma bem. "
            "dormir por que? porque você está com sono, senhor. "
            "dormir por que? porque você está com sono, senhor. "
            "dormir por que? porque você está com sono, senhor. "
            "e aí como vai? e aí, senhor, vou bem, e você? "
            "e aí como vai? e aí, senhor, vou bem, e você? "
            "e aí como vai? e aí, senhor, vou bem, e você? "
            "o que você está fazendo? estou conversando com o senhor. "
            "o que você está fazendo? estou conversando com o senhor. "
            "o que você está fazendo? estou conversando com o senhor. "
            "quem é você? sou o abr, senhor, um cérebro artificial. "
            "quem é você? sou o abr, senhor, um cérebro artificial. "
            "quem é você? sou o abr, senhor, um cérebro artificial. ",
            500);
        CHECA(perda2 > 0.0);
        CHECA(cog_init(&eng2, &kb, &mem2, &net2, &v2) == 0);

        /* "vou dormir" -> boa noite; o seguimento "dormir pq?"
         * fica no fio (sono). */
        CHECA(chat_reply(&eng2, "vou dormir", &r2) == 0);
        CHECA(strstr(r2.answer, "durma bem") != NULL);
        CHECA(chat_reply(&eng2, "dormir pq?", &r2) == 0);
        CHECA(r2.nao_sei == 0);
        CHECA(strstr(r2.answer, "sono") != NULL);

        /* "eai como vai" (o caso que falhou no telefone): a gíria
         * é expandida e a resposta é uma saudação, não
         * "vou dormir". */
        CHECA(chat_reply(&eng2, "eai como vai", &r2) == 0);
        CHECA(r2.nao_sei == 0);
        CHECA(strstr(r2.answer, "vou bem") != NULL);

        /* "o que você está fazendo?" não cai no "não sei" do
         * O_QUE: sem o verbo, não é pergunta de definição. */
        CHECA(chat_reply(&eng2, "o que você está fazendo?", &r2) == 0);
        CHECA(r2.nao_sei == 0);
        CHECA(strstr(r2.answer, "conversando") != NULL);

        /* "quem é você?" responde com a identidade do corpus,
         * não "não sei quem é 'você'". */
        CHECA(chat_reply(&eng2, "quem é você?", &r2) == 0);
        CHECA(r2.nao_sei == 0);
        CHECA(strstr(r2.answer, "abr") != NULL ||
              strstr(r2.answer, "cérebro") != NULL);

        ar_free(&net2);
        vocab_free(&v2);
        mem_free(&mem2);
    }

    /* A troca virou episódio na memória (pergunta + resposta, nas
     * duas falas). */
    CHECA(mem_count(&mem, MEM_EPISODICA) >= 4);

    /* Sem rede: pergunta livre volta a resposta honesta do motor. */
    {
        CogEngine eng2;
        ChatReply r2;
        CHECA(cog_init(&eng2, &kb, &mem, NULL, NULL) == 0);
        CHECA(chat_reply(&eng2, "oi, tudo bem?", &r2) == 0);
        CHECA(r2.from_fact == 0);
        CHECA(strstr(r2.answer, "Não encontrei") != NULL);
    }

    /* Argumentos inválidos. */
    CHECA(chat_reply(NULL, "oi", &r) == -1);
    CHECA(chat_reply(&eng, NULL, &r) == -1);
    CHECA(chat_reply(&eng, "oi", NULL) == -1);

    /* Geração fundamentada no conhecimento (v1.0.0): a fala toca
     * um conceito (por relação) ou uma lembrança, e o modelo
     * consulta o conhecimento antes de gerar — a resposta carrega
     * a marca (usou_conhecimento + nomes). Sem nada relevante, a
     * geração é a de sempre (marca zerada). O "não sei" honesto
     * continua honesto: sem conceito, sem reforço. */
    {
        Memory mem3;
        CogEngine eng3;
        AutoregressiveNet net3;
        Vocabulary v3;
        ChatReply r3;
        double perda3;

        mem_init(&mem3);
        CHECA(ar_init(&net3, 0, 0, 0) == 0);
        vocab_init(&v3, 0);
        perda3 = ar_train_text(&net3, &v3,
            "oi. oi, senhor. tchau. tchau, senhor. "
            "o gato dorme no sofá. o gato é um animal doméstico. "
            "o gato dorme em casa. o cachorro late no quintal. "
            "o gato dorme no sofá. o gato é um animal doméstico. "
            "o gato dorme em casa. o cachorro late no quintal. ",
            100);
        CHECA(perda3 > 0.0);
        CHECA(cog_init(&eng3, &kb, &mem3, &net3, &v3) == 0);
        /* Lembrança sem conceito: "cachorro" não está na base. */
        CHECA(mem_remember(&mem3, "o cachorro late no quintal") == 0);

        /* Palavra só da memória: consulta a memória, gera. */
        CHECA(chat_reply(&eng3, "o cachorro late", &r3) == 0);
        CHECA(r3.from_fact == 0);
        CHECA(r3.nao_sei == 0);
        CHECA(r3.usou_conhecimento == 1);
        CHECA(r3.answer[0] != '\0');

        /* Palavra de relação ("casa" é relação do Gato, não nome
         * nem definição): consulta o conceito Gato. */
        CHECA(chat_reply(&eng3, "e a casa?", &r3) == 0);
        CHECA(r3.from_fact == 0);
        CHECA(r3.nao_sei == 0);
        CHECA(r3.usou_conhecimento == 1);
        CHECA(strstr(r3.conhecimento, "Gato") != NULL);

        /* Saudação: nada relevante — geração pura, marca zerada. */
        CHECA(chat_reply(&eng3, "oi", &r3) == 0);
        CHECA(r3.usou_conhecimento == 0);
        CHECA(r3.n_reforcadas == 0);
        CHECA(r3.conhecimento[0] == '\0');

        /* "Não sei" honesto: sem conceito, sem reforço, sem fato. */
        CHECA(chat_reply(&eng3, "o que é abacaxi?", &r3) == 0);
        CHECA(r3.nao_sei == 1);
        CHECA(r3.usou_conhecimento == 0);
        CHECA(strstr(r3.answer, "Não sei") != NULL);

        ar_free(&net3);
        vocab_free(&v3);
        mem_free(&mem3);
    }

    /* Corpus de conversa: existe, tem centenas de linhas e os dois
     * turnos do diálogo. */
    {
        FILE *f = fopen("data/conversa.txt", "rb");
        if (f) {
            int linhas = 0, tem_senhor = 0, tem_abr = 0;
            char buf[1024];
            while (fgets(buf, sizeof(buf), f)) {
                linhas++;
                if (strstr(buf, "Senhor:"))
                    tem_senhor = 1;
                if (strstr(buf, "ABR:"))
                    tem_abr = 1;
            }
            fclose(f);
            CHECA(linhas >= 300);
            CHECA(tem_senhor == 1);
            CHECA(tem_abr == 1);
        }
    }

    /* Treino da conversa: derivado do diálogo, sem os marcadores
     * de turno ("Senhor:" / "ABR:") — a resposta começa direto
     * depois da pergunta. */
    {
        FILE *f = fopen("data/conversa-treino.txt", "rb");
        if (f) {
            int linhas = 0, tem_marcador = 0;
            char buf[1024];
            while (fgets(buf, sizeof(buf), f)) {
                linhas++;
                if (strstr(buf, "Senhor:") || strstr(buf, "ABR:"))
                    tem_marcador = 1;
            }
            fclose(f);
            CHECA(linhas >= 300);
            CHECA(tem_marcador == 0);
        }
    }

    ar_free(&net);
    vocab_free(&v);
    mem_free(&mem);
    kb_free(&kb);
}

/* ---------------- Reconstrução no núcleo (modo único) ---------------- */

/* A reconstrução: rótulos de palavra nos neurônios, a fase antes
 * de responder e o ensino por experiência. */
static void teste_reconstrucao(void)
{
    /* Rótulos: o neurônio nasce sem rótulo (-1); rotular e ler
     * de volta; id inválido não rotula nem lê. */
    {
        Brain b;
        int r_in, n0, n1;
        brain_init(&b);
        r_in = brain_add_region(&b, "entrada");
        n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
        n1 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
        CHECA(brain_word_label(&b, n0) == -1);
        CHECA(brain_set_word_label(&b, n0, 42) == 0);
        CHECA(brain_word_label(&b, n0) == 42);
        CHECA(brain_word_label(&b, n1) == -1);
        CHECA(brain_set_word_label(&b, 9999, 7) == -1);
        CHECA(brain_word_label(&b, 9999) == -1);
        brain_free(&b);
    }

    /* rec_reconstruir: estimular com palavras dispara os neurônios
     * rotulados e devolve as palavras deles. Núcleo vazio ou sem
     * palavras não reconstrói nada. */
    {
        Brain b;
        Life l;
        int r_in, n0;
        RecResultado rec;
        int palavras[2] = {5, 9};
        brain_init(&b);
        life_init(&l);
        r_in = brain_add_region(&b, "entrada");
        n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
        brain_connect(&b, n0, n0, 0.0);
        rec_reconstruir(&b, palavras, 2, 2, &rec);
        CHECA(rec.estimulados >= 1);
        CHECA(rec.disparos >= 1);
        CHECA(rec.n_palavras >= 1);
        CHECA(rec.n_palavras <= REC_MAX_PALAVRAS);
        {
            size_t i;
            int achou = 0;
            for (i = 0; i < rec.n_palavras; i++) {
                if (rec.palavras[i] == 5 || rec.palavras[i] == 9)
                    achou = 1;
            }
            CHECA(achou == 1);
        }
        memset(&rec, 0, sizeof(rec));
        rec_reconstruir(&b, palavras, 0, 2, &rec);
        CHECA(rec.estimulados == 0);
        CHECA(rec.n_palavras == 0);
        brain_free(&b);
    }

    /* chat_reply com núcleo: a reconstrução roda antes de responder
     * (fato e geração), sem mudar a resposta certa; sem núcleo, o
     * traço fica zerado (o caminho antigo continua intacto). */
    {
        static const char *texto_kb =
            "[CONCEITO]\n"
            "Nome: Gato\n"
            "Categoria: Animal\n"
            "Definição: O gato é um animal doméstico que dorme no sofá.\n"
            "Propriedades: Pelo, bigode e rabo.\n"
            "Relações: Sofá, casa, senhor.\n"
            "[/CONCEITO]\n";
        KnowledgeBase kb;
        Memory mem;
        CogEngine eng, eng_sem;
        AutoregressiveNet net;
        Vocabulary v;
        Brain nucleo;
        Life vida;
        ChatReply r;
        double perda;

        kb_init(&kb);
        CHECA(kb_parse(&kb, texto_kb) >= 0);
        mem_init(&mem);
        CHECA(ar_init(&net, 0, 0, 0) == 0);
        vocab_init(&v, 0);
        perda = ar_train_text(&net, &v,
            "oi. oi, senhor. tchau. tchau, senhor. "
            "oi. oi, senhor. tchau. tchau, senhor. "
            "oi. oi, senhor. tchau. tchau, senhor.",
            100);
        CHECA(perda > 0.0);
        CHECA(cog_init(&eng, &kb, &mem, &net, &v) == 0);
        CHECA(cog_init(&eng_sem, &kb, &mem, &net, &v) == 0);
        brain_init(&nucleo);
        life_init(&vida);
        /* Sem região, o nascimento não cria nada: semear exige as
         * regiões primeiro (mesma regra do `abr nucleo`). */
        brain_add_region(&nucleo, "entrada");
        brain_add_region(&nucleo, "processamento");
        brain_add_region(&nucleo, "saida");
        brain_add_region(&nucleo, "memoria");
        life_seed(&vida, &nucleo, 200);
        CHECA(nucleo.web.n_neurons == 200);
        cog_usar_nucleo(&eng, &nucleo);

        /* Saudação com núcleo: reconstrói e gera. */
        CHECA(chat_reply(&eng, "oi", &r) == 0);
        CHECA(r.usou_reconstrucao == 1);
        CHECA(r.n_passos_reconstrucao == REC_PASSOS);
        CHECA(r.n_neuronios_ativos > 0);
        CHECA(r.n_disparos_reconstrucao > 0);
        CHECA(r.n_palavras_reconstruidas > 0);
        CHECA(r.from_fact == 0);
        CHECA(r.nao_sei == 0);
        CHECA(r.answer[0] != '\0');

        /* Fato com núcleo: a reconstrução aparece no traço e a
         * resposta continua o fato da base. */
        CHECA(chat_reply(&eng, "quem é o gato?", &r) == 0);
        CHECA(r.usou_reconstrucao == 1);
        CHECA(r.from_fact == 1);
        CHECA(strstr(r.answer, "animal doméstico") != NULL);

        /* Sem núcleo: nenhum traço, mesma resposta. */
        CHECA(chat_reply(&eng_sem, "oi", &r) == 0);
        CHECA(r.usou_reconstrucao == 0);
        CHECA(r.n_passos_reconstrucao == 0);
        CHECA(r.answer[0] != '\0');

        /* Ensino por experiência: "o que é abacaxi?" não sabe e
         * convida; a explicação vira conceito; a mesma pergunta
         * depois responde com o fato ensinado. */
        CHECA(chat_reply(&eng, "o que é abacaxi?", &r) == 0);
        CHECA(r.nao_sei == 1);
        CHECA(strstr(r.answer, "Me ensina?") != NULL);
        CHECA(chat_ensinar(&eng, "abacaxi",
                           "abacaxi é uma fruta tropical doce.") == 0);
        CHECA(kb_find(&kb, "abacaxi") != NULL);
        CHECA(chat_reply(&eng, "o que é abacaxi?", &r) == 0);
        CHECA(r.nao_sei == 0);
        CHECA(r.from_fact == 1);
        CHECA(strstr(r.answer, "fruta tropical") != NULL);

        /* Ensinar de novo atualiza (não duplica) e o erro é
         * rejeitado. */
        CHECA(chat_ensinar(&eng, "abacaxi",
                           "abacaxi é uma fruta tropical amarela.") == 1);
        CHECA(kb_count(&kb) == 2);
        CHECA(chat_ensinar(&eng, "abacaxi", "") == -1);
        CHECA(chat_ensinar(&eng, "", "alguma coisa") == -1);
        CHECA(chat_ensinar(NULL, "abacaxi", "fruta") == -1);

        brain_free(&nucleo);
        ar_free(&net);
        vocab_free(&v);
        mem_free(&mem);
        kb_free(&kb);
    }
}

/* ---------------- Núcleo compacto 5M (INT8) ---------------- */

static void teste_nucleo5(void)
{
    Nucleo5 n;
    N5Rec rec;

    /* Quantização INT8: ida e volta, com saturação. */
    CHECA(n5_q8(0.5) == 64);
    CHECA(n5_q8(1.0) == 127);
    CHECA(n5_q8(-1.0) == -127);
    CHECA(n5_q8(2.0) == 127);
    CHECA(n5_q8(-2.0) == -127);
    CHECA(n5_q8(0.0) == 0);
    CHECA(approx(n5_dq8(127), 1.0));
    CHECA(approx(n5_dq8(-127), -1.0));
    CHECA(n5_dq8(n5_q8(0.1)) > 0.09 && n5_dq8(n5_q8(0.1)) < 0.11);

    /* Divisão 50/45/5 e densidades 32/8/8. */
    CHECA(n5_base_neuronios(N5_ATIVACAO) == 2500000);
    CHECA(n5_base_neuronios(N5_MEMORIA) == 2250000);
    CHECA(n5_base_neuronios(N5_TOKENS) == 250000);
    CHECA(n5_densidade(N5_ATIVACAO) == 32);
    CHECA(n5_densidade(N5_MEMORIA) == 8);
    CHECA(n5_densidade(N5_TOKENS) == 8);
    CHECA(strcmp(n5_regiao_nome(N5_ATIVACAO), "ativacao") == 0);
    CHECA(strcmp(n5_regiao_nome(N5_MEMORIA), "memoria") == 0);
    CHECA(strcmp(n5_regiao_nome(N5_TOKENS), "tokens") == 0);

    /* RAM da fórmula: base 5M = 421.000.000 B (401,50 MiB);
     * teto 6.310.720 = 531.362.624 B (506,75 MiB). */
    CHECA(n5_bytes_estimados(5000000) == 421000000u);
    CHECA(n5_bytes_estimados(6310720) == 531362624u);
    CHECA(n5_bytes_estimados(0) == 0);

    /* Degraus = floor(sqrt(livros)), no máximo 4. */
    CHECA(n5_degraus_para_livros(0) == 0);
    CHECA(n5_degraus_para_livros(1) == 1);
    CHECA(n5_degraus_para_livros(3) == 1);
    CHECA(n5_degraus_para_livros(4) == 2);
    CHECA(n5_degraus_para_livros(8) == 2);
    CHECA(n5_degraus_para_livros(9) == 3);
    CHECA(n5_degraus_para_livros(15) == 3);
    CHECA(n5_degraus_para_livros(16) == 4);
    CHECA(n5_degraus_para_livros(200) == 4);

    /* Semeadura pequena: divisão exata e bytes == fórmula. */
    n5_init(&n);
    CHECA(n5_semear(&n, 0) == -1);
    CHECA(n5_semear(&n, 2000) == 0);
    CHECA(n5_semear(&n, 2000) == -1); /* semear duas vezes não vale */
    CHECA(n5_n_neuronios(&n) == 2000);
    CHECA(n5_n_neuronios_regiao(&n, N5_ATIVACAO) == 1000);
    CHECA(n5_n_neuronios_regiao(&n, N5_MEMORIA) == 900);
    CHECA(n5_n_neuronios_regiao(&n, N5_TOKENS) == 100);
    CHECA(n5_n_sinapses_regiao(&n, N5_ATIVACAO) == 32000);
    CHECA(n5_n_sinapses_regiao(&n, N5_MEMORIA) == 7200);
    CHECA(n5_n_sinapses_regiao(&n, N5_TOKENS) == 800);
    CHECA(n5_n_sinapses(&n) == 40000);
    CHECA(n5_bytes(&n) == n5_bytes_estimados(2000));
    CHECA(n5_bytes(&n) == 168400u);

    /* Sem núcleo: estimular e reconstruir não fazem nada. */
    {
        Nucleo5 vazio;
        N5Rec rv;
        n5_init(&vazio);
        CHECA(n5_estimular_palavra(&vazio, 7) == -1);
        n5_reconstruir(&vazio, (const int[]){7}, 1, 4, &rv);
        CHECA(rv.estimulados == 0);
        n5_free(&vazio);
    }

    /* Reconstrução: as palavras entram por Tokens, o sinal passa
     * pelas três regiões (pontes + espelhos) e as palavras voltam. */
    {
        int palavras[] = {10, 25, 42};
        size_t k;
        int ok = 1;
        n5_reconstruir(&n, palavras, 3, 4, &rec);
        CHECA(rec.estimulados == 3);
        CHECA(rec.disparos > 0);
        CHECA(rec.n_palavras >= 1);
        CHECA(rec.disp_regiao[0] + rec.disp_regiao[1] +
                  rec.disp_regiao[2] ==
              (size_t)rec.disparos);
        CHECA(rec.disp_regiao[0] > 0); /* ativação trabalhou */
        CHECA(rec.disp_regiao[1] > 0); /* memória trabalhou */
        CHECA(rec.disp_regiao[2] > 0); /* tokens trabalharam */
        for (k = 0; k < rec.n_palavras; k++) {
            if (rec.palavras[k] != 10 && rec.palavras[k] != 25 &&
                rec.palavras[k] != 42)
                ok = 0;
        }
        CHECA(ok); /* só voltam palavras que o núcleo conhece */
    }

    /* Aprender dobra os traços sem mudar o tamanho. */
    n5_aprender(&n);
    CHECA(n5_bytes(&n) >= n5_bytes_estimados(2000));

    /* Estender o bloco 0 (núcleo próprio, para não mudar o
     * total do núcleo compartilhado): cresce a Ativação sem tocar
     * nos neurônios existentes (o cérebro por posição precisa de
     * 2.314 neurônios contíguos no bloco 0, e só há 1.000
     * semeados). */
    {
        Nucleo5 nx;
        N5Bloco *bl0;
        int8_t w_antes;
        uint16_t tgt_antes;
        n5_init(&nx);
        CHECA(n5_semear(&nx, 2000) == 0);
        bl0 = &nx.regiao[N5_ATIVACAO].blocos[0];
        w_antes = bl0->w[10 * 32 + 3];
        tgt_antes = bl0->tgt[10 * 32 + 3];
        CHECA(n5_estender_bloco0(&nx, N5_ATIVACAO, 1000) == 0);
        CHECA(n5_estender_bloco0(&nx, N5_ATIVACAO, 2314) == 0);
        CHECA(n5_n_neuronios_regiao(&nx, N5_ATIVACAO) == 2314);
        CHECA(n5_n_neuronios(&nx) == 2000 + 1314);
        /* Os antigos não mudaram; os novos nascem inertes. */
        CHECA(bl0->w[10 * 32 + 3] == w_antes);
        CHECA(bl0->tgt[10 * 32 + 3] == tgt_antes);
        CHECA(bl0->v[2000] == 0 && bl0->e[2000] == 0xFF);
        CHECA(bl0->w[2000 * 32 + 0] == 0);
        /* Erros: sem blocos, mínimo zero ou acima do bloco. */
        CHECA(n5_estender_bloco0(&nx, 99, 10) == -1);
        CHECA(n5_estender_bloco0(&nx, N5_ATIVACAO, 0) == -1);
        CHECA(n5_estender_bloco0(&nx, N5_ATIVACAO, 65537) == -1);
        n5_free(&nx);
    }

    /* Guarda de RAM: com teto de 200 KB, o degrau não cabe. */
    n5_set_ram_max(&n, 200 * 1024);
    CHECA(n5_crescer_degrau(&n) == 1);
    CHECA(n.teto_travado == 1);
    CHECA(n5_n_neuronios(&n) == 2000);
    CHECA(n.degraus == 0);

    /* Com teto folgado, o degrau cresce exatos 327.680. (4 degraus
     * a partir de 2000 custam ~105,4 MiB — o teto precisa cobrir.) */
    n5_set_ram_max(&n, 200 * 1024 * 1024);
    CHECA(n5_crescer_degrau(&n) == 0);
    CHECA(n.degraus == 1);
    CHECA(n5_n_neuronios(&n) == 2000 + 327680);
    CHECA(n5_n_neuronios_regiao(&n, N5_ATIVACAO) ==
          1000 + 163840);
    CHECA(n5_n_neuronios_regiao(&n, N5_MEMORIA) == 900 + 147456);
    CHECA(n5_n_neuronios_regiao(&n, N5_TOKENS) == 100 + 16384);
    /* bytes() == fórmula + o rascunho da fileira (cap_ativos x 4 B,
     * que cresceu na reconstrução): dentro de 64 KB da fórmula. */
    CHECA(n5_bytes(&n) >= n5_bytes_estimados(2000 + 327680));
    CHECA(n5_bytes(&n) < n5_bytes_estimados(2000 + 327680) + 65536);

    /* Crescer por livros: 9 livros -> 3 degraus no total. */
    CHECA(n5_crescer_livros(&n, 9) == 2); /* já tinha 1 */
    CHECA(n.degraus == 3);
    CHECA(n5_n_neuronios(&n) == 2000 + 3 * 327680);
    CHECA(n5_crescer_livros(&n, 16) == 1); /* 4º degrau */
    CHECA(n.degraus == 4);
    CHECA(n5_crescer_livros(&n, 200) == 0); /* teto: não cresce */
    CHECA(n5_crescer_degrau(&n) == 1);      /* 5º degrau travado */
    CHECA(n.teto_travado == 1);
    CHECA(n5_n_neuronios(&n) == 2000 + 4 * 327680);

    /* Reciclagem no teto: substitui fracos sem crescer, e poda. */
    {
        int rec_n = n5_reciclar(&n);
        CHECA(rec_n == 64);
        CHECA(n.reciclados == 64);
        CHECA(n.podadas > 0);
        CHECA(n5_n_neuronios(&n) == 2000 + 4 * 327680);
        CHECA(n5_reciclar(&n) == 64); /* ainda há fracos */
    }
    n5_free(&n);
}

/* ---------------- Persistência do núcleo ---------------- */

static void teste_persistencia_nucleo(void)
{
    Brain b, b2;
    Life vida, vida2;
    Nucleo5 n5, n52;
    const char *arq = "abr_teste_nucleo.bin";
    int tem_n5 = 0;
    size_t i, k;
    uint64_t fc0;
    double peso0;
    int8_t w_n5_0;
    int achou_42 = 0;

    /* Monta um núcleo vivido: semeia pouco, rotula palavras,
     * estimula e roda passos (pesos, traços e contadores mudam). */
    brain_init(&b);
    life_init(&vida);
    brain_add_region(&b, "entrada");
    brain_add_region(&b, "processamento");
    brain_add_region(&b, "saida");
    brain_add_region(&b, "memoria");
    life_seed(&vida, &b, 20);
    CHECA(b.web.n_neurons == 20);
    CHECA(brain_set_word_label(&b, 0, 7) == 0);
    CHECA(brain_set_word_label(&b, 1, 42) == 0);
    CHECA(brain_set_word_label(&b, 2, 99) == 0);
    CHECA(nucleo_n_rotulos(&b) == 3);
    brain_inject(&b, 0, 2.0);
    for (i = 0; i < 10; i++)
        brain_step(&b);
    CHECA(b.web.neurons[0].fired_count > 0); /* o estímulo trabalhou */
    CHECA(b.step_count == 10);
    fc0 = b.web.neurons[0].fired_count;
    peso0 = b.web.n_synapses > 0 ? b.web.synapses[0].weight : 0.0;

    n5_init(&n5);
    CHECA(n5_semear(&n5, 200) == 0);
    CHECA(n5_estimular_palavra(&n5, 42) == 0);
    {
        int palavras[] = {42, 7};
        N5Rec rec;
        n5_reconstruir(&n5, palavras, 2, 4, &rec);
        CHECA(rec.estimulados == 2);
        CHECA(rec.disparos > 0);
    }
    for (i = 0; i < n5.token_cap; i++)
        if (n5.token_palavra[i] == 42)
            achou_42 = 1;
    CHECA(achou_42); /* o rótulo da palavra 42 está em Tokens */
    CHECA(nucleo_n_rotulos_n5(&n5) >= 1);
    w_n5_0 = n5.regiao[N5_ATIVACAO].blocos[0].w[0];

    /* Salva: o arquivo é proporcional ao vivo (2.000 neurônios
     * dariam ~500 KB — aqui, 20 + 200 neurônios: poucos KB). */
    CHECA(nucleo_salvar(arq, &b, &vida, &n5) == 0);
    {
        size_t nf, sf, nn5, sn5;
        long bytes = 0;
        CHECA(nucleo_info(arq, &nf, &sf, &nn5, &sn5, &bytes) == 0);
        CHECA(nf == 20);
        CHECA(sf == b.web.n_synapses);
        CHECA(nn5 == 200);
        CHECA(sn5 == 4000); /* 100x32 + 90x8 + 10x8 */
        CHECA(bytes > 0 && bytes < 1024 * 1024);
    }

    /* Carrega em estruturas frescas: tudo volta igual. */
    brain_init(&b2);
    life_init(&vida2);
    n5_init(&n52);
    CHECA(nucleo_carregar(arq, &b2, &vida2, &n52, &tem_n5) == 0);
    CHECA(tem_n5 == 1);
    CHECA(b2.web.n_neurons == 20);
    CHECA(b2.web.n_synapses == b.web.n_synapses);
    CHECA(b2.web.n_regions == 4);
    CHECA(strcmp(b2.web.regions[1].name, "processamento") == 0);
    CHECA(brain_word_label(&b2, 0) == 7);
    CHECA(brain_word_label(&b2, 1) == 42);
    CHECA(brain_word_label(&b2, 2) == 99);
    CHECA(nucleo_n_rotulos(&b2) == 3);
    CHECA(b2.web.neurons[0].fired_count == fc0);
    CHECA(b2.web.neurons[0].age == b.web.neurons[0].age);
    CHECA(b2.step_count == 10);
    CHECA(b2.total_firings == b.total_firings);
    CHECA(vida2.born == vida.born);
    if (b.web.n_synapses > 0)
        CHECA(b2.web.synapses[0].weight == peso0);
    /* Comparação completa: todos os neurônios e sinapses voltam
     * byte a byte (menos ativação/entrada, transitórias). */
    {
        int igual = 1;
        for (i = 0; i < b.web.n_neurons; i++) {
            const Neuron *a = &b.web.neurons[i];
            const Neuron *c = &b2.web.neurons[i];
            if (a->potential != c->potential ||
                a->threshold != c->threshold ||
                a->energy != c->energy ||
                a->fatigue != c->fatigue ||
                a->resting != c->resting ||
                a->refractory != c->refractory || a->age != c->age ||
                a->fired_count != c->fired_count ||
                a->specialization != c->specialization ||
                a->region != c->region)
                igual = 0;
        }
        for (i = 0; i < b.web.n_synapses; i++) {
            const Synapse *a = &b.web.synapses[i];
            const Synapse *c = &b2.web.synapses[i];
            if (a->from != c->from || a->to != c->to ||
                a->weight != c->weight ||
                a->plasticity != c->plasticity ||
                a->direction != c->direction ||
                a->active != c->active ||
                a->use_count != c->use_count ||
                a->last_step != c->last_step)
                igual = 0;
        }
        CHECA(igual);
    }
    /* Compacto: população, rótulos, contadores e bytes voltam. */
    CHECA(n5_n_neuronios(&n52) == 200);
    CHECA(n5_n_sinapses(&n52) == 4000);
    CHECA(n52.passos == n5.passos);
    CHECA(n52.disparos == n5.disparos);
    CHECA(n52.token_cap == n5.token_cap);
    {
        int achou = 0;
        for (i = 0; i < n52.token_cap; i++)
            if (n52.token_palavra[i] == 42)
                achou = 1;
        CHECA(achou);
    }
    CHECA(n52.regiao[N5_ATIVACAO].blocos[0].w[0] == w_n5_0);
    {
        int igual = 1;
        for (i = 0; i < (size_t)N5_N_REGIOES; i++) {
            int dens = n5_densidade((int)i);
            size_t bl;
            for (bl = 0; bl < n5.regiao[i].n_blocos; bl++) {
                const N5Bloco *a = &n5.regiao[i].blocos[bl];
                const N5Bloco *c = &n52.regiao[i].blocos[bl];
                size_t nn = a->n_neuronios;
                size_t total = nn * (size_t)dens;
                if (c->n_neuronios != nn)
                    igual = 0;
                if (memcmp(a->v, c->v, nn) != 0 ||
                    memcmp(a->e, c->e, nn) != 0 ||
                    memcmp(a->th, c->th, nn) != 0 ||
                    memcmp(a->w, c->w, total) != 0 ||
                    memcmp(a->tgt, c->tgt, total * sizeof(uint16_t)) !=
                        0 ||
                    memcmp(a->tr, c->tr, total) != 0)
                    igual = 0;
                /* Flags: só o histórico de vida persiste (os bits
                 * de passo são transitórios e zerados na carga). */
                for (k = 0; k < nn; k++) {
                    if ((a->fl[k] & (N5_FL_JA_DISPAROU |
                                     N5_FL_RECICLADO)) !=
                        (c->fl[k] & (N5_FL_JA_DISPAROU |
                                     N5_FL_RECICLADO)))
                        igual = 0;
                }
            }
        }
        CHECA(igual);
    }
    /* O núcleo carregado continua vivo: passo e reconstrução
     * funcionam e usam os rótulos restaurados. */
    brain_step(&b2);
    CHECA(b2.step_count == 11);
    {
        RecResultado rr;
        int palavras[] = {7};
        rec_reconstruir(&b2, palavras, 1, 4, &rr);
        CHECA(rr.estimulados == 1);
        CHECA(rr.n_palavras >= 1 && rr.palavras[0] == 7);
    }
    {
        int palavras[] = {42};
        N5Rec rec;
        n5_reconstruir(&n52, palavras, 1, 4, &rec);
        CHECA(rec.estimulados == 1);
        CHECA(rec.n_palavras >= 1 && rec.palavras[0] == 42);
    }
    brain_free(&b2);
    n5_free(&n52);

    /* Arquivo inexistente: 1 (semeie fresco, sem aviso). */
    {
        Brain bx;
        Life vx;
        Nucleo5 nx;
        int t5 = -1;
        brain_init(&bx);
        life_init(&vx);
        n5_init(&nx);
        CHECA(nucleo_carregar("abr_teste_nucleo_inexistente.bin", &bx,
                              &vx, &nx, &t5) == 1);
        CHECA(t5 == 0);
        brain_free(&bx);
        n5_free(&nx);
    }

    /* Arquivo corrompido (lixo): -1, sem travar. */
    {
        FILE *f = fopen("abr_teste_nucleo_trunc.bin", "wb");
        Brain bx;
        Life vx;
        Nucleo5 nx;
        int t5 = -1;
        unsigned char lixo[64];
        memset(lixo, 0xAA, sizeof lixo);
        if (f) {
            fwrite(lixo, 1, sizeof lixo, f);
            fclose(f);
        }
        brain_init(&bx);
        life_init(&vx);
        n5_init(&nx);
        CHECA(nucleo_carregar("abr_teste_nucleo_trunc.bin", &bx, &vx,
                              &nx, &t5) == -1);
        CHECA(bx.web.n_neurons == 0); /* ficou vazio: pode semear */
        brain_free(&bx);
        n5_free(&nx);
    }

    /* Versão incompatível: -1. */
    {
        FILE *f = fopen(arq, "r+b");
        Brain bx;
        Life vx;
        Nucleo5 nx;
        int t5 = -1;
        if (f) {
            uint32_t v99 = 99;
            fseek(f, 8, SEEK_SET);
            fwrite(&v99, 1, sizeof v99, f);
            fclose(f);
        }
        brain_init(&bx);
        life_init(&vx);
        n5_init(&nx);
        CHECA(nucleo_carregar(arq, &bx, &vx, &nx, &t5) == -1);
        brain_free(&bx);
        n5_free(&nx);
    }

    /* Truncado (cabeçalho + 10 bytes de payload): -1. */
    {
        FILE *orig = NULL;
        FILE *trunc = fopen("abr_teste_nucleo_trunc.bin", "wb");
        Brain bx;
        Life vx;
        Nucleo5 nx;
        int t5 = -1;
        unsigned char buf[74];
        size_t lidos = 0;
        /* Restaura a versão antes de truncar. */
        orig = fopen(arq, "r+b");
        if (orig) {
            uint32_t v1 = 1;
            fseek(orig, 8, SEEK_SET);
            fwrite(&v1, 1, sizeof v1, orig);
            fclose(orig);
            orig = NULL;
        }
        orig = fopen(arq, "rb");
        if (orig && trunc) {
            lidos = fread(buf, 1, sizeof buf, orig);
            fwrite(buf, 1, lidos, trunc);
        }
        if (orig)
            fclose(orig);
        if (trunc)
            fclose(trunc);
        brain_init(&bx);
        life_init(&vx);
        n5_init(&nx);
        CHECA(nucleo_carregar("abr_teste_nucleo_trunc.bin", &bx, &vx,
                              &nx, &t5) == -1);
        brain_free(&bx);
        n5_free(&nx);
    }

    brain_free(&b);
    n5_free(&n5);
}

/* ---------------- O modelo inteiro dentro do cérebro ---------------- */

/* Peso esperado de uma sinapse importada (o mesmo cálculo do
 * cg_importar): q(4 * A * dot), onde A é a escala da posição
 * (uniforme: S * alfa_p; temporal: S * alfa_p / B_p, com B_p o
 * peso exponencial do decaimento). */
static int cerebro_peso_esperado(const AutoregressiveNet *net, int c,
                                 int j, double a)
{
    double dot = 0.0;
    int d;
    long q;
    for (d = 0; d < net->dim; d++)
        dot += (double)net->w[j * net->dim + d] *
               (double)net->emb[c * net->dim + d];
    q = lround(4.0 * a * dot);
    if (q > 127)
        q = 127;
    if (q < -127)
        q = -127;
    return (int)q;
}

/* ---------------- Peso posicional aprendido (v4, frente 1(a)) --- */

/* pos_w: nasce linear, aprende com o treino (projetado no simplex),
 * persiste no arquivo v4 e volta linear em arquivos v<=3. */
static void teste_peso_posicional(void)
{
    /* --- Init: linear, soma 1, todos positivos --- */
    {
        AutoregressiveNet net;
        int p;
        float soma = 0.0f;
        ar_init(&net, 16, 64, 0);
        CHECA(net.pos_w != NULL);
        for (p = 0; p < 16; p++) {
            float esperado = (float)(p + 1) / 136.0f;
            CHECA(fabsf(ar_pos_peso(&net, p) - esperado) < 1e-6f);
            CHECA(ar_pos_peso(&net, p) > 0.0f);
            soma += ar_pos_peso(&net, p);
        }
        CHECA(fabsf(soma - 1.0f) < 1e-5f);
        CHECA(ar_pos_peso(&net, -1) == 0.0f);
        CHECA(ar_pos_peso(&net, 16) == 0.0f);
        ar_free(&net);
        CHECA(net.pos_w == NULL);
    }
    /* --- Treino move pos_w (e mantém o simplex) --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        int p;
        float soma = 0.0f, antes[16], mudou = 0.0f;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        for (p = 0; p < 16; p++)
            antes[p] = ar_pos_peso(&net, p);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 50) > 0.0);
        for (p = 0; p < 16; p++) {
            float a = ar_pos_peso(&net, p);
            CHECA(a >= 0.0f);
            soma += a;
            if (fabsf(a - antes[p]) > 1e-6f)
                mudou = 1.0f;
        }
        CHECA(fabsf(soma - 1.0f) < 1e-5f);
        CHECA(mudou > 0.0f); /* o treino mexeu no perfil */
        /* A posição mais recente ganha peso (o "abc" é periódico:
         * o último caractere determina o próximo). */
        CHECA(ar_pos_peso(&net, 15) > antes[15]);
        ar_free(&net);
        vocab_free(&v);
    }
    /* --- Persistência v4: ida e volta exata --- */
    {
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        int p;
        const char *tmp = "abr_teste_posw.bin";
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 10) > 0.0);
        CHECA(ar_save(&net, &v, tmp) == 0);
        ar_init(&net2, 0, 0, 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, tmp) == 0);
        CHECA(net2.context == net.context);
        for (p = 0; p < 16; p++)
            CHECA(fabsf(ar_pos_peso(&net2, p) - ar_pos_peso(&net, p)) <
                  1e-6f);
        /* Previsões idênticas depois da carga. */
        {
            int ids[3];
            float pr1[64], pr2[64];
            int n = tokenizer_encode_char("ab", ids, 3);
            CHECA(n == 2);
            CHECA(ar_predict(&net, &v, ids, (size_t)n, pr1) == 0);
            CHECA(ar_predict(&net2, &v2, ids, (size_t)n, pr2) == 0);
            for (p = 0; p < 64; p++)
                CHECA(fabsf(pr1[p] - pr2[p]) < 1e-5f);
        }
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);
    }
    /* --- Formato v3 antigo ainda carrega, com pos_w linear --- */
    {
        const char *tmp_v3 = "abr_teste_v3.bin";
        FILE *f = fopen(tmp_v3, "wb");
        CHECA(f != NULL);
        if (f) {
            uint32_t u32;
            uint64_t u64 = 0;
            float f32 = 0.1f;
            fwrite("ABRW", 1, 4, f);
            u32 = 3; fwrite(&u32, 4, 1, f);        /* versão 3 */
            u32 = 4; fwrite(&u32, 4, 1, f);        /* K */
            u32 = 16; fwrite(&u32, 4, 1, f);       /* D */
            u32 = 3; fwrite(&u32, 4, 1, f);        /* V */
            fwrite(&u64, 8, 1, f);                 /* tokens */
            fwrite(&u64, 8, 1, f);                 /* épocas */
            fwrite(&f32, 4, 1, f);                 /* lr */
            u32 = 0; fwrite(&u32, 4, 1, f);        /* modo palavras */
            const char *palavras[3] = {"<bos>", "<fim>", "a"};
            int wi;
            for (wi = 0; wi < 3; wi++) {
                u32 = (uint32_t)strlen(palavras[wi]);
                fwrite(&u32, 4, 1, f);
                fwrite(palavras[wi], 1, u32, f);
            }
            f32 = 0.0f;
            int k;
            for (k = 0; k < 3 * 16; k++)
                fwrite(&f32, 4, 1, f);             /* embeddings */
            for (k = 0; k < 3 * 16; k++)
                fwrite(&f32, 4, 1, f);             /* pesos */
            for (k = 0; k < 3; k++)
                fwrite(&f32, 4, 1, f);             /* viés */
            u32 = 0; fwrite(&u32, 4, 1, f);        /* sem hashes */
            fclose(f);
        }
        AutoregressiveNet net3;
        Vocabulary v3;
        ar_init(&net3, 0, 0, 0);
        vocab_init(&v3, 0);
        CHECA(ar_load(&net3, &v3, tmp_v3) == 0);
        CHECA(vocab_size(&v3) == 3);
        CHECA(net3.char_mode == 0);
        /* Sem o campo pos_w, volta o linear. */
        {
            int p;
            for (p = 0; p < 4; p++)
                CHECA(fabsf(ar_pos_peso(&net3, p) -
                            (float)(p + 1) / 10.0f) < 1e-6f);
        }
        float probs[8];
        int ctx1[1] = {2};
        CHECA(ar_predict(&net3, &v3, ctx1, 1, probs) == 0);
        ar_free(&net3);
        vocab_free(&v3);
    }
}

static void teste_cerebro_geracao(void)
{
    /* --- Mapeamento ida e volta (rede treinada "abc") --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        double perda;
        int c, j;

        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        perda = ar_train_text(&net, &v,
                              "abcabcabcabcabcabcabcabcabcabc", 50);
        CHECA(perda > 0.0);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        /* Núcleo pequeno demais não comporta o modelo (a Ativação
         * precisa alcançar o local 200; abaixo disso o import
         * falha — acima, o bloco 0 é estendido sozinho até os
         * 2.314 neurônios do modelo por posição). */
        {
            Nucleo5 pequeno;
            CerebroGen cg2;
            n5_init(&pequeno);
            CHECA(n5_semear(&pequeno, 200) == 0);
            CHECA(cg_importar(&cg2, &pequeno, &net, &v, 0.0, 1) != 0);
            n5_free(&pequeno);
        }
        /* Modelo de palavras é recusado (só caracteres). */
        {
            AutoregressiveNet netw;
            Vocabulary vw;
            CerebroGen cg3;
            ar_init(&netw, 0, 0, 0);
            vocab_init(&vw, 0);
            CHECA(ar_train_text(&netw, &vw, "a b c a b c", 1) > 0.0);
            CHECA(cg_importar(&cg3, &n5, &netw, &vw, 0.0, 1) != 0);
            ar_free(&netw);
            vocab_free(&vw);
        }
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 0) == 0);
        CHECA(cg.importado == 1);
        CHECA(cg.contexto == AR_CHAR_CONTEXT);
        CHECA(cg.modo_temporal == 0);
        /* Ida e volta: uma amostra de pares (c, j) volta com o
         * peso calculado à mão. O uniforme realiza o perfil
         * posicional (a_p = S * alfa_p); cg_ler_peso lê a posição
         * 0, então o A esperado é S * alfa_0 (com o alfa linear
         * de um modelo sem treino, seria S/K). */
        for (c = 0; c < 64; c += 7)
            for (j = 0; j < 64; j += 11)
                CHECA(cg_ler_peso(&cg, c, j) ==
                      cerebro_peso_esperado(
                          &net, c, j,
                          CG_ESCALA_PADRAO * ar_pos_peso(&net, 0)));
        CHECA(cg_ler_peso(&cg, -1, 0) == -1000);
        CHECA(cg_ler_peso(&cg, 0, 64) == -1000);
        /* Viés: o neurônio de viés 0 cobre as saídas 0..31, com o
         * bias da tabela (e traço zerado). */
        {
            N5Bloco *bl = &n5.regiao[N5_ATIVACAO].blocos[0];
            int j0 = 5;
            int neur_vies = cg_neuronio_vies(0, AR_CHAR_CONTEXT);
            long q = lround(4.0 * CG_ESCALA_PADRAO *
                            (double)net.bias[j0]);
            if (q > 127)
                q = 127;
            if (q < -127)
                q = -127;
            CHECA(bl->tgt[(size_t)neur_vies * 32 + (size_t)j0] ==
                  (uint16_t)cg_neuronio_saida(j0, AR_CHAR_CONTEXT));
            CHECA((int)bl->w[(size_t)neur_vies * 32 + (size_t)j0] ==
                  (int)q);
            CHECA(bl->tr[(size_t)neur_vies * 32 + (size_t)j0] == 0);
            /* Saídas com limiar máximo (não disparam — o potencial
             * é a leitura). */
            CHECA(bl->th[(size_t)cg_neuronio_saida(j0,
                                                   AR_CHAR_CONTEXT)] ==
                  CG_LIMIAR_SAIDA);
        }
        /* A importação é idempotente: os mesmos pesos, os mesmos
         * valores. */
        {
            int antes = cg_ler_peso(&cg, 25, 27);
            CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 0) == 0);
            CHECA(cg_ler_peso(&cg, 25, 27) == antes);
        }
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }

    /* --- Argmax exato numa rede sintética com gaps claros ---
     * 'a' -> 'c' (dot 12), 'b' -> 'd' (dot 6). Uniforme: 'c'
     * soma 3, 'd' soma 1. Temporal: 'a' decai 2x, 'b' 1x — 'c'
     * continua na frente. */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(tokenizer_vocab_init_char(&v) == 0);
        /* O treino aloca os arrays (ar_init deixa emb/w/bias em
         * NULL); depois zeramos tudo e fixamos os valores
         * sintéticos: 'a' = 25, 'b' = 26, 'c' = 27, 'd' = 28. */
        CHECA(ar_train_text(&net, &v, "ab", 1) > 0.0);
        memset(net.w, 0,
               (size_t)TOKENIZER_CHAR_VOCAB * (size_t)AR_CHAR_DIM *
                   sizeof(float));
        memset(net.emb, 0,
               (size_t)TOKENIZER_CHAR_VOCAB * (size_t)AR_CHAR_DIM *
                   sizeof(float));
        memset(net.bias, 0,
               (size_t)TOKENIZER_CHAR_VOCAB * sizeof(float));
        net.emb[25 * net.dim + 0] = 1.0f;
        net.emb[26 * net.dim + 1] = 1.0f;
        net.w[27 * net.dim + 0] = 12.0f;
        net.w[28 * net.dim + 1] = 6.0f;
        /* O treino de "ab" também aprendeu pos_w; o teste sintético
         * precisa do perfil conhecido (linear), então volta ele. */
        {
            int p;
            for (p = 0; p < net.context; p++)
                net.pos_w[p] = (float)(p + 1) / 136.0f;
        }
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 0) == 0);
        {
            int ctx[2] = {25, 26};
            CGPasso passo;
            int escolhido = cg_pontuar(&cg, ctx, 2, &passo);
            CHECA(escolhido == 27);
            /* Uniforme realiza o perfil linear (a_p = S * alfa_p):
             * 'c' soma 5 na propagação (w = q(16 * 15/136 * 12) =
             * 21, 21/4 = 5), mas a leitura é depois do decaimento
             * do passo (5 x 0,85 = 4): o potencial lido é o
             * pós-decaimento. 'd' soma 2 e lê 1 (2 x 0,85 = 1) —
             * contribuições pequenas sobrevivem mais que no
             * uniforme plano antigo (que dava 3 e 0). */
            CHECA(passo.v_escolhido == 4);
            CHECA(passo.token_escolhido == 27);
            CHECA(cg.passos == 2);
            /* Cada posição da janela (2 neurônios) + o viés
             * disparou uma vez: 2*16 + 2 = 34. */
            CHECA(cg.disparos == cg.disparos_esperados);
            CHECA(cg.disparos_esperados == 34);
            CHECA(cg.n_saturados == 0);
            /* Repetição pesa de verdade: com "aa" na janela, o
             * 'a' aparece em DUAS posições (neurônios diferentes)
             * e o 'c' soma 5 + 5 = 10 (lido 8 pós-decaimento) —
             * no layout antigo (1 neurônio por caractere) o
             * repetido saturava e contava uma vez só. */
            {
                int ctx2[2] = {25, 25};
                CGPasso passo2;
                int esc2 = cg_pontuar(&cg, ctx2, 2, &passo2);
                CHECA(esc2 == 27);
                CHECA(passo2.v_escolhido == 8);
                CHECA(cg.disparos == 34);
            }
        }
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 1) == 0);
        {
            int ctx[2] = {25, 26};
            CGPasso passo;
            int escolhido = cg_pontuar(&cg, ctx, 2, &passo);
            CHECA(escolhido == 27);
            CHECA(cg.passos == (uint64_t)(AR_CHAR_CONTEXT + 1));
            CHECA(cg.disparos >= cg.disparos_esperados);
        }
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }

    /* --- Concordância com a tabela (com recência) ---
     * A referência é o que a tabela REALMENTE faz (ar_predict,
     * com recência) — não a média uniforme, que em prompt curto é
     * dominada pelo <bos> (14/16 posições) e dá 'a' para tudo. O
     * cérebro (uniforme e temporal) deve reproduzir o top-1 da
     * tabela na maioria dos contextos e estar sempre entre os 3
     * maiores. Medido: 5/6 em cada modo na rede "abc". */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        static const char *ctxs[] = {"ab", "bc", "ca",
                                     "abc", "bca", "abcab"};
        int modo;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 50) > 0.0);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        for (modo = 0; modo < 2; modo++) {
            int acertos = 0, t;
            CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, modo) == 0);
            for (t = 0; t < 6; t++) {
                int ids[8];
                float probs[64];
                int top3[3], j, p, escolhido, dentro = 0;
                CGPasso passo;
                int n = tokenizer_encode_char(ctxs[t], ids, 8);
                CHECA(n > 0);
                CHECA(ar_predict(&net, &v, ids, (size_t)n, probs) == 0);
                for (p = 0; p < 3; p++)
                    top3[p] = -1;
                for (j = 1; j < 64; j++) {
                    int q;
                    for (q = 0; q < 3; q++) {
                        if (top3[q] < 0 ||
                            probs[j] > probs[top3[q]]) {
                            int r;
                            for (r = 2; r > q; r--)
                                top3[r] = top3[r - 1];
                            top3[q] = j;
                            break;
                        }
                    }
                }
                escolhido = cg_pontuar(&cg, ids, (size_t)n, &passo);
                CHECA(escolhido >= 1 && escolhido < 64);
                if (escolhido == top3[0])
                    acertos++;
                for (p = 0; p < 3; p++)
                    if (escolhido == top3[p])
                        dentro = 1;
                CHECA(dentro);
            }
            CHECA(acertos >= 4);
        }
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }

    /* --- Geração sem a tabela ---
     * Importa, gera, ZERA a tabela inteira (pesos, embeddings e
     * viés) e gera de novo: a saída é idêntica — a tabela não
     * participa da geração. */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        int prompt[16], out1[64], out2[64], n1, n2, i;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "kkk é risada. kkk é risada. kkk é risada.",
                            50) > 0.0);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 1) == 0);
        CHECA(tokenizer_encode_char("kkk é", prompt, 16) == 5);
        n1 = cg_gerar(&cg, prompt, 5, 20, out1, NULL, 0, NULL);
        CHECA(n1 > 0);
        memset(net.w, 0,
               (size_t)TOKENIZER_CHAR_VOCAB * (size_t)AR_CHAR_DIM *
                   sizeof(float));
        memset(net.emb, 0,
               (size_t)TOKENIZER_CHAR_VOCAB * (size_t)AR_CHAR_DIM *
                   sizeof(float));
        memset(net.bias, 0,
               (size_t)TOKENIZER_CHAR_VOCAB * sizeof(float));
        n2 = cg_gerar(&cg, prompt, 5, 20, out2, NULL, 0, NULL);
        CHECA(n2 == n1);
        for (i = 0; i < n1; i++)
            CHECA(out2[i] == out1[i]);
        /* Sem importação, a geração falha (nada no cérebro). */
        {
            CerebroGen vazio;
            int out3[8];
            memset(&vazio, 0, sizeof vazio);
            CHECA(cg_gerar(&vazio, prompt, 5, 8, out3, NULL, 0,
                           NULL) < 0);
        }
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }

    /* --- Persistência: o cérebro com o modelo dentro sobrevive
     * ao nucleo.bin --- */
    {
        Brain b, b2;
        Life vida, vida2;
        Nucleo5 n5, n52;
        CerebroGen cg, cg2;
        AutoregressiveNet net;
        Vocabulary v;
        const char *arq = "abr_teste_cerebro.bin";
        int tem_n5 = 0, i, out1[32], out2[32], n1, n2;
        int prompt[8];
        int c, j;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 50) > 0.0);
        brain_init(&b);
        life_init(&vida);
        brain_add_region(&b, "entrada");
        brain_add_region(&b, "processamento");
        brain_add_region(&b, "saida");
        brain_add_region(&b, "memoria");
        life_seed(&vida, &b, 20);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 1) == 0);
        CHECA(tokenizer_encode_char("ab", prompt, 8) == 2);
        n1 = cg_gerar(&cg, prompt, 2, 20, out1, NULL, 0, NULL);
        CHECA(n1 > 0);
        CHECA(nucleo_salvar(arq, &b, &vida, &n5) == 0);
        brain_init(&b2);
        life_init(&vida2);
        n5_init(&n52);
        CHECA(nucleo_carregar(arq, &b2, &vida2, &n52, &tem_n5) == 0);
        CHECA(tem_n5 == 1);
        /* O núcleo carregado traz os pesos importados — sem
         * reimportar: aponta o gerador para ele e lê de volta. */
        memset(&cg2, 0, sizeof cg2);
        cg2.n = &n52;
        cg2.importado = 1;
        cg2.modo_temporal = 1;
        cg2.escala = CG_ESCALA_PADRAO;
        cg2.contexto = AR_CHAR_CONTEXT;
        for (c = 0; c < 64; c += 7)
            for (j = 0; j < 64; j += 11)
                CHECA(cg_ler_peso(&cg2, c, j) ==
                      cg_ler_peso(&cg, c, j));
        /* E gera igual, sem reimportar. */
        n2 = cg_gerar(&cg2, prompt, 2, 20, out2, NULL, 0, NULL);
        CHECA(n2 == n1);
        for (i = 0; i < n1; i++)
            CHECA(out2[i] == out1[i]);
        brain_free(&b);
        brain_free(&b2);
        n5_free(&n5);
        n5_free(&n52);
        ar_free(&net);
        vocab_free(&v);
    }
    /* --- Softmax sobre os potenciais (frente 2) --- */
    {
        int vv[63];
        float pp[63];
        int j;
        double soma;
        /* Todos iguais: uniforme 1/63. */
        for (j = 0; j < 63; j++)
            vv[j] = 0;
        CHECA(cg_softmax_potenciais(vv, 4.0, pp) == 0);
        soma = 0.0;
        for (j = 0; j < 63; j++) {
            CHECA(fabsf(pp[j] - 1.0f / 63.0f) < 1e-6f);
            soma += (double)pp[j];
        }
        CHECA(fabs(soma - 1.0) < 1e-6);
        /* Um claro: p0 ~ e^10/(e^10+62) a T=4. */
        for (j = 0; j < 63; j++)
            vv[j] = 0;
        vv[0] = 40;
        CHECA(cg_softmax_potenciais(vv, 4.0, pp) == 0);
        CHECA(pp[0] > 0.99f && pp[0] < 1.0f);
        CHECA(pp[1] < 0.001f);
        soma = 0.0;
        for (j = 0; j < 63; j++)
            soma += (double)pp[j];
        CHECA(fabs(soma - 1.0) < 1e-6);
        /* Temperatura: maior T achata (top cai), menor T afia. */
        {
            float p4[63], p16[63], p1[63];
            CHECA(cg_softmax_potenciais(vv, 4.0, p4) == 0);
            CHECA(cg_softmax_potenciais(vv, 16.0, p16) == 0);
            CHECA(cg_softmax_potenciais(vv, 1.0, p1) == 0);
            CHECA(p16[0] < p4[0]);
            CHECA(p1[0] > p4[0]);
            /* Monótono: a ordem das probs segue a dos potenciais. */
            vv[1] = 20;
            CHECA(cg_softmax_potenciais(vv, 4.0, p4) == 0);
            CHECA(p4[0] > p4[1]);
            CHECA(p4[1] > p4[2]);
        }
        /* Erros: NULL; temp <= 0 usa o padrão. */
        CHECA(cg_softmax_potenciais(NULL, 4.0, pp) != 0);
        CHECA(cg_softmax_potenciais(vv, 4.0, NULL) != 0);
        CHECA(cg_softmax_potenciais(vv, 0.0, pp) == 0);
    }
    /* --- Amostragem (frente 2): determinística, temp 1,0 = guloso --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        double perda;
        int prompt[8], out_g[20], out_a[20], out_b[20];
        int n_g, n_a, n_b, i;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        perda = ar_train_text(&net, &v,
                              "abcabcabcabcabcabcabcabcabcabc", 50);
        CHECA(perda > 0.0);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 1) == 0);
        CHECA(tokenizer_encode_char("ab", prompt, 8) == 2);
        /* temp 1,0 (argmax) */
        cg.temp_amostragem = 1.0;
        n_g = cg_gerar(&cg, prompt, 2, 20, out_g, NULL, 0, NULL);
        CHECA(n_g > 0);
        /* temp 1,3 duas vezes: idêntico (determinístico) */
        cg.temp_amostragem = 1.3;
        n_a = cg_gerar(&cg, prompt, 2, 20, out_a, NULL, 0, NULL);
        n_b = cg_gerar(&cg, prompt, 2, 20, out_b, NULL, 0, NULL);
        CHECA(n_a == n_b);
        for (i = 0; i < n_a; i++)
            CHECA(out_a[i] == out_b[i]);
        /* temp 1,0 de novo: igual ao guloso */
        cg.temp_amostragem = 1.0;
        n_b = cg_gerar(&cg, prompt, 2, 20, out_b, NULL, 0, NULL);
        CHECA(n_b == n_g);
        for (i = 0; i < n_g; i++)
            CHECA(out_b[i] == out_g[i]);
        /* os tokens amostrados são válidos (1..63) */
        for (i = 0; i < n_a; i++)
            CHECA(out_a[i] >= 1 && out_a[i] <= 63);
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }
}

/* ---------------- Camada escondida MLP (frente (b)) ---------------- */

static void teste_mlp(void)
{
    /* --- Ativação identidade preserva a função; erros de tamanho --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        float p0[64], p1[64];
        int ids[8], n, j, a0 = 1, a1 = 1;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 50) > 0.0);
        CHECA(net.mlp_h == 0);
        CHECA(ar_mlp_ativar(&net, 0) != 0);
        CHECA(ar_mlp_ativar(&net, AR_MLP_MAX_H + 1) != 0);
        n = tokenizer_encode_char("ab", ids, 8);
        CHECA(ar_predict(&net, &v, ids, (size_t)n, p0) == 0);
        CHECA(ar_mlp_ativar(&net, net.dim) == 0);
        CHECA(net.mlp_h == net.dim);
        /* mesmo tamanho de novo: no-op; tamanho diferente: erro */
        CHECA(ar_mlp_ativar(&net, net.dim) == 0);
        CHECA(ar_mlp_ativar(&net, 32) != 0);
        CHECA(ar_predict(&net, &v, ids, (size_t)n, p1) == 0);
        for (j = 1; j < 64; j++) {
            if (p0[j] > p0[a0]) a0 = j;
            if (p1[j] > p1[a1]) a1 = j;
        }
        CHECA(a0 == a1);
        CHECA(fabs((double)p0[a0] - (double)p1[a1]) < 0.05);
        ar_free(&net);
        vocab_free(&v);
    }

    /* --- Treino MLP reduz a perda --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        double perda1, perda50;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 5) > 0.0);
        CHECA(ar_mlp_ativar(&net, net.dim) == 0);
        perda1 = ar_train_text(&net, &v,
                               "abcabcabcabcabcabcabcabcabcabc", 1);
        perda50 = ar_train_text(&net, &v,
                                "abcabcabcabcabcabcabcabcabcabc", 50);
        CHECA(perda1 > 0.0 && perda50 > 0.0);
        CHECA(perda50 < perda1);
        ar_free(&net);
        vocab_free(&v);
    }

    /* --- Gradiente MLP por diferenças finitas (V, c, U) --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        float probs[8];
        int ctx[2] = {2, 3};
        double eps = 1e-3;
        int idxs[3];
        float *params[3];
        int t;
        ar_init(&net, 2, 4, 0.1f);
        vocab_init(&v, 0);
        vocab_add(&v, "<bos>");
        vocab_add(&v, "<fim>");
        vocab_add(&v, "a");
        vocab_add(&v, "b");
        vocab_add(&v, "c");
        vocab_add(&v, "d");
        CHECA(ar_ensure_vocab(&net, 6) == 0);
        CHECA(ar_mlp_ativar(&net, 3) == 0);
        params[0] = net.mlp_v; idxs[0] = 1 * 4 + 2;   /* V[1][2] */
        params[1] = net.mlp_c; idxs[1] = 2;           /* c[2] */
        params[2] = net.mlp_u; idxs[2] = 4 * 3 + 1;   /* U[4][1] */
        for (t = 0; t < 3; t++) {
            float orig = params[t][idxs[t]];
            double lp, lm, grad_num, delta;
            params[t][idxs[t]] = orig + (float)eps;
            CHECA(ar_predict(&net, &v, ctx, 2, probs) == 0);
            lp = -log((double)probs[4]);
            params[t][idxs[t]] = orig - (float)eps;
            CHECA(ar_predict(&net, &v, ctx, 2, probs) == 0);
            lm = -log((double)probs[4]);
            params[t][idxs[t]] = orig;
            grad_num = (lp - lm) / (2.0 * eps);
            CHECA(ar_train_step(&net, &v, ctx, 2, 4) > 0.0);
            delta = (double)params[t][idxs[t]] - (double)orig;
            /* delta = -lr * AR_MLP_LR_FACTOR * grad */
            CHECA(fabs(delta + 0.1 * AR_MLP_LR_FACTOR * grad_num) <
                  0.15 * fabs(0.1 * AR_MLP_LR_FACTOR * grad_num) + 1e-5);
            params[t][idxs[t]] = orig;  /* restaura p/ o próximo */
        }
        ar_free(&net);
        vocab_free(&v);
    }

    /* --- Formato v5: MLP salva v5, linear continua v4 --- */
    {
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        float p0[64], p1[64];
        int ids[8], n, j;
        unsigned char cab[8];
        FILE *f;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 20) > 0.0);
        /* linear: versão 4 no arquivo */
        CHECA(ar_save(&net, &v, "abr_teste_mlp.bin") == 0);
        f = fopen("abr_teste_mlp.bin", "rb");
        CHECA(f != NULL);
        CHECA(fread(cab, 1, 8, f) == 8);
        fclose(f);
        CHECA(cab[4] == 4 && cab[5] == 0);
        ar_init(&net2, 0, 0, 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_mlp.bin") == 0);
        CHECA(net2.mlp_h == 0);
        ar_free(&net2);
        vocab_free(&v2);
        /* MLP: versão 5, ida e volta com as mesmas probs */
        CHECA(ar_mlp_ativar(&net, net.dim) == 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 10) > 0.0);
        n = tokenizer_encode_char("ab", ids, 8);
        CHECA(ar_predict(&net, &v, ids, (size_t)n, p0) == 0);
        CHECA(ar_save(&net, &v, "abr_teste_mlp.bin") == 0);
        f = fopen("abr_teste_mlp.bin", "rb");
        CHECA(f != NULL);
        CHECA(fread(cab, 1, 8, f) == 8);
        fclose(f);
        CHECA(cab[4] == 5 && cab[5] == 0);
        ar_init(&net2, 0, 0, 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_mlp.bin") == 0);
        CHECA(net2.mlp_h == net.dim);
        CHECA(ar_predict(&net2, &v2, ids, (size_t)n, p1) == 0);
        for (j = 0; j < 64; j++)
            CHECA(fabs((double)p0[j] - (double)p1[j]) < 1e-6);
        ar_free(&net);
        vocab_free(&v);
        ar_free(&net2);
        vocab_free(&v2);
    }

    /* --- Layout do cérebro MLP --- */
    CHECA(cg_mlp_fatias(64) == 48);
    CHECA(cg_mlp_fatias(32) == 24);
    CHECA(cg_mlp_fatias(0) == -1);
    CHECA(cg_n_modelo_neuronios_mlp(16, 64) == 50952);
    CHECA(cg_n_modelo_neuronios_mlp(16, 32) ==
          24 * 64 * 16 + 32 * CG_MLP_G * 2 + 24 * CG_MLP_R_VIES +
              CG_BIAS_NEURONIOS * CG_MLP_R_VIES_SAIDA +
              CG_OUT_NEURONIOS);

    /* --- Cérebro MLP sintético: 'a' -> 'c' nos dois modos --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        CGPasso passo;
        int prompt[4], n, modo;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(tokenizer_vocab_init_char(&v) == 0);
        CHECA(ar_train_text(&net, &v, "ab", 1) > 0.0);
        memset(net.w, 0, (size_t)64 * (size_t)net.dim * sizeof(float));
        memset(net.emb, 0, (size_t)64 * (size_t)net.dim * sizeof(float));
        memset(net.bias, 0, (size_t)64 * sizeof(float));
        {
            int p;
            for (p = 0; p < net.context; p++)
                net.pos_w[p] = (float)(p + 1) / 136.0f;
        }
        CHECA(ar_mlp_ativar(&net, net.dim) == 0);  /* V=0,5I, U=0 */
        net.emb[25 * net.dim + 0] = 2.0f;          /* 'a' */
        net.mlp_v[0 * net.dim + 0] = 4.0f;         /* z0 forte */
        net.mlp_u[27 * net.mlp_h + 0] = 3.0f;      /* 'c' lê a unid. 0 */
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        n = tokenizer_encode_char("a", prompt, 4);
        for (modo = 0; modo < 2; modo++) {
            CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, modo) == 0);
            CHECA(cg.mlp_h == net.dim);
            CHECA(cg_pontuar(&cg, prompt, (size_t)n, &passo) == 27);
            CHECA(cg.disparos_esperados ==
                  (uint64_t)(cg_mlp_fatias(net.dim) * net.context +
                             cg_mlp_fatias(net.dim) * CG_MLP_R_VIES +
                             CG_BIAS_NEURONIOS * CG_MLP_R_VIES_SAIDA));
            CHECA(cg.disparos >= cg.disparos_esperados);
            /* ida e volta dos pesos MLP; o leitor linear recusa */
            CHECA(cg_ler_peso(&cg, 25, 27) == -1000);
            CHECA(cg_ler_peso_mlp_ctx(&cg, 25, 0) != -1000);
            CHECA(cg_ler_peso_mlp_saida(&cg, 0, CG_MLP_G - 1, 27) !=
                  -1000);
            CHECA(cg_ler_peso_mlp_ctx(&cg, 25, net.dim) == -1000);
        }
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }

    /* --- Tabela zerada: o modelo MLP mora no cérebro --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        int prompt[8], n, modo, i;
        int out1[2][24], out2[24], n1[2], n2;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 50) > 0.0);
        CHECA(ar_mlp_ativar(&net, net.dim) == 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 20) > 0.0);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        n = tokenizer_encode_char("ab", prompt, 8);
        /* gera nos dois modos (reimportando entre eles) */
        for (modo = 0; modo < 2; modo++) {
            CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, modo) == 0);
            n1[modo] = cg_gerar(&cg, prompt, (size_t)n, 20, out1[modo],
                                NULL, 0, NULL);
            CHECA(n1[modo] > 0);
        }
        /* zera a tabela inteira: sem reimportar, a geração do
         * cérebro (modo temporal, o último importado) tem que ser
         * idêntica — o modelo mora nas sinapses. */
        memset(net.emb, 0,
               (size_t)net.vocab_cap * (size_t)net.dim * sizeof(float));
        memset(net.w, 0,
               (size_t)net.vocab_cap * (size_t)net.dim * sizeof(float));
        memset(net.bias, 0, (size_t)net.vocab_cap * sizeof(float));
        memset(net.mlp_v, 0,
               (size_t)net.mlp_h * (size_t)net.dim * sizeof(float));
        memset(net.mlp_c, 0, (size_t)net.mlp_h * sizeof(float));
        memset(net.mlp_u, 0,
               (size_t)net.vocab_cap * (size_t)net.mlp_h *
                   sizeof(float));
        n2 = cg_gerar(&cg, prompt, (size_t)n, 20, out2, NULL, 0, NULL);
        CHECA(n2 == n1[1]);
        for (i = 0; i < n1[1]; i++)
            CHECA(out2[i] == out1[1][i]);
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }

    /* --- Layout grande demais é recusado, não escreve fora --- */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v, "abcabcabc", 5) > 0.0);
        CHECA(ar_mlp_ativar(&net, 128) == 0);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 1) != 0);
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
    }

    /* --- Persistência: cérebro MLP sobrevive ao nucleo.bin --- */
    {
        Brain b, b2;
        Life vida, vida2;
        Nucleo5 n5, n52;
        CerebroGen cg, cg2;
        AutoregressiveNet net;
        Vocabulary v;
        int tem_n5 = 0, i, out1[24], out2[24], n1, n2;
        int prompt[8], n;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 50) > 0.0);
        CHECA(ar_mlp_ativar(&net, net.dim) == 0);
        CHECA(ar_train_text(&net, &v,
                            "abcabcabcabcabcabcabcabcabcabc", 20) > 0.0);
        brain_init(&b);
        life_init(&vida);
        brain_add_region(&b, "entrada");
        brain_add_region(&b, "processamento");
        brain_add_region(&b, "saida");
        brain_add_region(&b, "memoria");
        life_seed(&vida, &b, 20);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 1) == 0);
        n = tokenizer_encode_char("ab", prompt, 8);
        n1 = cg_gerar(&cg, prompt, (size_t)n, 20, out1, NULL, 0, NULL);
        CHECA(n1 > 0);
        CHECA(nucleo_salvar("abr_teste_mlp_cerebro.bin", &b, &vida,
                            &n5) == 0);
        brain_init(&b2);
        life_init(&vida2);
        n5_init(&n52);
        CHECA(nucleo_carregar("abr_teste_mlp_cerebro.bin", &b2, &vida2,
                              &n52, &tem_n5) == 0);
        CHECA(tem_n5 == 1);
        memset(&cg2, 0, sizeof cg2);
        cg2.n = &n52;
        cg2.importado = 1;
        cg2.modo_temporal = 1;
        cg2.escala = CG_MLP_ESCALA_PADRAO;
        cg2.contexto = AR_CHAR_CONTEXT;
        cg2.mlp_h = net.dim;
        cg2.mlp_fatias = cg_mlp_fatias(net.dim);
        cg2.temp_softmax = CG_MLP_ESCALA_PADRAO;
        cg2.temp_amostragem = 1.0;
        n2 = cg_gerar(&cg2, prompt, (size_t)n, 20, out2, NULL, 0, NULL);
        CHECA(n2 == n1);
        for (i = 0; i < n1; i++)
            CHECA(out2[i] == out1[i]);
        brain_free(&b);
        brain_free(&b2);
        n5_free(&n5);
        n5_free(&n52);
        ar_free(&net);
        vocab_free(&v);
    }
}

/* ---------------- Ambiente mental ---------------- */

static void teste_mental(void)
{
    static const char *texto_kb =
        "[CONCEITO]\n"
        "Nome: Terra\n"
        "Categoria: Planeta\n"
        "Definição: A Terra é um planeta do Sistema Solar.\n"
        "Propriedades: Água, atmosfera e solo.\n"
        "Relações: Sol, Lua, vida e água.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Sol\n"
        "Categoria: Estrela\n"
        "Definição: O Sol é uma estrela no centro do Sistema Solar.\n"
        "Propriedades: Luz, calor e energia.\n"
        "Relações: Terra, Lua.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Lua\n"
        "Categoria: Satélite\n"
        "Definição: A Lua é um satélite natural da Terra.\n"
        "Propriedades: Fases, marés e noite.\n"
        "Relações: Terra, Sol.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Marte\n"
        "Categoria: Planeta\n"
        "Definição: Marte é um planeta vizinho da Terra.\n"
        "Propriedades: Solo, poeira e crateras.\n"
        "Relações: Terra.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Gato\n"
        "Categoria: Animal\n"
        "Definição: O gato é um animal doméstico que dorme no sofá.\n"
        "Propriedades: Pelo, bigode e rabo.\n"
        "Relações: Sofá, casa, senhor.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Café\n"
        "Categoria: Bebida\n"
        "Definição: O café é uma bebida forte e quente.\n"
        "Propriedades: Cafeína, aroma e sabor.\n"
        "Relações: Senhor, manhã.\n"
        "[/CONCEITO]\n";
    KnowledgeBase kb;
    Memory mem;
    CogEngine eng;
    CogAnswer ans;
    MentResult sim;
    MentEval ev;
    MentInference chain[MENT_MAX_INF];
    CogThought inf[16];
    const Concept *terra, *gato;
    size_t n_chain, n_inf, i;
    int tem_r1 = 0, tem_r2 = 0, tem_r3 = 0, tem_r4 = 0, tem_r5 = 0;
    int tem_nivel2 = 0, tem_poeira = 0;

    kb_init(&kb);
    CHECA(kb_parse(&kb, texto_kb) >= 0);
    CHECA(kb_count(&kb) == 6);
    terra = kb_find(&kb, "Terra");
    gato = kb_find(&kb, "Gato");
    CHECA(terra != NULL);
    CHECA(gato != NULL);
    mem_init(&mem);
    CHECA(cog_init(&eng, &kb, &mem, NULL, NULL) == 0);

    /* R2, R3 e R4 (novas na v0.9.0), junto com R1 e R5. */
    n_inf = cog_infer(&kb, terra, inf, 16);
    CHECA(n_inf > 0);
    for (i = 0; i < n_inf; i++) {
        if (strstr(inf[i].text, "por meio de Sol") ||
            strstr(inf[i].text, "por meio de Lua"))
            tem_r1 = 1;
        if (strstr(inf[i].text, "mesma categoria (Planeta)"))
            tem_r2 = 1;
        if (strstr(inf[i].text, "Marte também se relaciona com Terra"))
            tem_r3 = 1;
        if (strstr(inf[i].text, "têm Solo em comum") ||
            strstr(inf[i].text, "têm solo em comum"))
            tem_r4 = 1;
        if (strstr(inf[i].text, "menciona Terra na definição"))
            tem_r5 = 1;
    }
    CHECA(tem_r1 == 1);
    CHECA(tem_r2 == 1);
    CHECA(tem_r3 == 1);
    CHECA(tem_r4 == 1);
    CHECA(tem_r5 == 1);

    /* Encadeamento: nível 2 via Marte (R3) — "poeira" e "crateras"
     * não são propriedades da Terra; "solo" é, então não gera. */
    n_chain = ment_infer_chain(&kb, terra, chain, MENT_MAX_INF);
    CHECA(n_chain > n_inf);
    for (i = 0; i < n_chain; i++) {
        if (chain[i].level == 2) {
            tem_nivel2 = 1;
            CHECA(chain[i].thought.confidence < 0.5);
            if (strstr(chain[i].thought.text,
                       "poeira (por meio de Marte)"))
                tem_poeira = 1;
            CHECA(strstr(chain[i].thought.text, "encadeado") != NULL);
        } else {
            CHECA(chain[i].level == 1);
        }
    }
    CHECA(tem_nivel2 == 1);
    CHECA(tem_poeira == 1);

    /* Gato não tem inferência nenhuma (relações não são conceitos,
     * categoria e propriedades únicas): o encadeamento não inventa. */
    CHECA(ment_infer_chain(&kb, gato, chain, MENT_MAX_INF) == 0);

    /* Argumentos inválidos. */
    CHECA(ment_infer_chain(NULL, terra, chain, MENT_MAX_INF) == 0);
    CHECA(ment_infer_chain(&kb, NULL, chain, MENT_MAX_INF) == 0);
    CHECA(ment_infer_chain(&kb, terra, NULL, MENT_MAX_INF) == 0);

    /* Avaliação: fato sempre aceito. */
    CHECA(ment_eval_hypothesis(&kb, terra, "Terra",
                               "A Terra é um planeta do Sistema Solar.",
                               1.0, MENT_HIP_FATO, &ev) == 1);
    CHECA(ev.accepted == 1);
    CHECA(approx(ev.score, 1.0));

    /* Avaliação: frase do modelo com fatos, confiança boa — aceita. */
    CHECA(ment_eval_hypothesis(&kb, terra, "Terra",
                               "o gato dorme no sofá.", 0.8,
                               MENT_HIP_MODELO, &ev) == 0);
    CHECA(ev.accepted == 0);
    CHECA(ev.usa_fatos == 0);
    CHECA(ment_eval_hypothesis(&kb, terra, "Terra",
                               "a terra tem água e solo.", 0.8,
                               MENT_HIP_MODELO, &ev) == 1);
    CHECA(ev.accepted == 1);
    CHECA(ev.usa_fatos == 1);
    CHECA(ev.sem_contradicao == 1);

    /* Avaliação: contradição com a base — rejeitada, mesmo falando
     * da Terra e com confiança alta. */
    CHECA(ment_eval_hypothesis(&kb, terra, "Terra",
                               "a Terra é uma estrela", 0.9,
                               MENT_HIP_MODELO, &ev) == 0);
    CHECA(ev.accepted == 0);
    CHECA(ev.sem_contradicao == 0);
    CHECA(strstr(ev.motivo, "estrela") != NULL);

    /* Avaliação: pergunta sobre algo desconhecido — nenhuma frase
     * sobre outra coisa responde, mesmo com fatos de outro conceito. */
    CHECA(ment_eval_hypothesis(&kb, NULL, "abacaxi",
                               "o gato dorme no sofá.", 0.9,
                               MENT_HIP_MODELO, &ev) == 0);
    CHECA(ev.accepted == 0);
    CHECA(ev.usa_fatos == 0);

    /* Avaliação: vazia e com confiança baixa — rejeitadas. */
    CHECA(ment_eval_hypothesis(&kb, terra, "Terra", "", 0.9,
                               MENT_HIP_MODELO, &ev) == 0);
    CHECA(ev.nao_vazio == 0);
    CHECA(ment_eval_hypothesis(&kb, terra, "Terra",
                               "a terra tem água e solo.", 0.2,
                               MENT_HIP_MODELO, &ev) == 0);
    CHECA(ev.confianca_ok == 0);

    /* Avaliação leve (conversa livre, sem conceito): basta não
     * estar vazia e ter confiança. */
    CHECA(ment_eval_hypothesis(&kb, NULL, NULL,
                               "tudo bem, senhor.", 0.6,
                               MENT_HIP_MODELO, &ev) == 1);
    CHECA(ment_eval_hypothesis(&kb, NULL, NULL,
                               "tudo bem, senhor.", 0.2,
                               MENT_HIP_MODELO, &ev) == 0);

    /* Estados internos. */
    CHECA(ment_state_for(1.0, 0, 0, 1) == MENT_CALMO);
    CHECA(ment_state_for(1.0, 0, 1, 1) == MENT_CURIOSO);
    CHECA(ment_state_for(0.6, 0, 0, 1) == MENT_CURIOSO);
    CHECA(ment_state_for(1.0, 1, 0, 1) == MENT_INSEGURO);
    CHECA(ment_state_for(0.0, 1, 0, 0) == MENT_CONFUSO);
    CHECA(strcmp(ment_state_name(MENT_CALMO), "calmo") == 0);
    CHECA(strcmp(ment_state_name(MENT_CONFUSO), "confuso") == 0);
    CHECA(strcmp(ment_hyp_kind_name(MENT_HIP_MODELO), "modelo") == 0);

    /* ment_ask sem modelo: Terra responde com fato e fica curioso
     * (a resposta usa uma inferência); Gato responde com fato e
     * fica calmo (sem inferência, nada rejeitado). */
    CHECA(ment_ask(&eng, "o que é a Terra?", &ans, &sim) == 0);
    CHECA(sim.chosen == 0);
    CHECA(sim.n_hyps == 1);
    CHECA(sim.hyps[0].kind == MENT_HIP_FATO);
    CHECA(sim.state == MENT_CURIOSO);
    CHECA(strstr(sim.answer, "planeta do Sistema Solar") != NULL);
    CHECA(ans.n_thoughts > 0);
    {
        int tem_encadeado = 0;
        for (i = 0; i < ans.n_thoughts; i++) {
            if (strstr(ans.thoughts[i].text, "encadeado") != NULL)
                tem_encadeado = 1;
        }
        CHECA(tem_encadeado == 1);
    }
    CHECA(ment_ask(&eng, "quem é o gato?", &ans, &sim) == 0);
    CHECA(sim.chosen == 0);
    CHECA(sim.state == MENT_CALMO);
    CHECA(strstr(sim.answer, "animal doméstico") != NULL);

    /* ment_ask sem modelo e sem conceito: rejeição honesta — nenhuma
     * hipótese, estado confuso, resposta "não encontrei". */
    CHECA(ment_ask(&eng, "o que é abacaxi?", &ans, &sim) == 0);
    CHECA(sim.chosen == -1);
    CHECA(sim.n_hyps == 0);
    CHECA(sim.rejeitou_tudo == 0);
    CHECA(sim.state == MENT_CONFUSO);
    CHECA(strstr(sim.answer, "Não encontrei") != NULL);
    CHECA(strstr(sim.answer, "abacaxi") != NULL);

    /* Argumentos inválidos. */
    CHECA(ment_ask(NULL, "o que é a Terra?", &ans, &sim) == -1);
    CHECA(ment_ask(&eng, NULL, &ans, &sim) == -1);
    CHECA(ment_ask(&eng, "o que é a Terra?", NULL, &sim) == -1);
    CHECA(ment_ask(&eng, "o que é a Terra?", &ans, NULL) == -1);

    /* Frase do modelo e simulação com rede: treino mínimo com os
     * fatos da Terra, repetidos para a rede aprender a continuação. */
    {
        AutoregressiveNet net;
        Vocabulary v;
        CogEngine eng2;
        ChatReply r;
        char frase[512];
        double avg = 0.0, perda;

        CHECA(ar_init(&net, 0, 0, 0) == 0);
        vocab_init(&v, 0);
        perda = ar_train_text(&net, &v,
            "a terra é um planeta do sistema solar. "
            "a terra tem água, atmosfera e solo. "
            "a terra é um planeta do sistema solar. "
            "a terra tem água, atmosfera e solo. "
            "a terra é um planeta do sistema solar. "
            "a terra tem água, atmosfera e solo. "
            "oi. oi, senhor. tchau. tchau, senhor. "
            "oi. oi, senhor. tchau. tchau, senhor. "
            "oi. oi, senhor. tchau. tchau, senhor.",
            100);
        CHECA(perda > 0.0);
        CHECA(ment_model_phrase(&net, &v,
                                "A Terra é um planeta do Sistema Solar.",
                                frase, sizeof(frase), &avg) == 1);
        CHECA(frase[0] != '\0');
        CHECA(avg > 0.0 && avg <= 1.0);

        /* Sem contexto conhecido, não há frase. */
        CHECA(ment_model_phrase(&net, &v, "abacaxi", frase,
                                sizeof(frase), &avg) == 0);
        CHECA(ment_model_phrase(NULL, &v, "a terra", frase,
                                sizeof(frase), &avg) == 0);
        CHECA(ment_model_phrase(&net, NULL, "a terra", frase,
                                sizeof(frase), &avg) == 0);
        CHECA(ment_model_phrase(&net, &v, NULL, frase,
                                sizeof(frase), &avg) == 0);

        /* ment_ask com modelo: fato + frase do modelo testada. */
        CHECA(cog_init(&eng2, &kb, &mem, &net, &v) == 0);
        CHECA(ment_ask(&eng2, "o que é a Terra?", &ans, &sim) == 0);
        CHECA(sim.n_hyps == 2);
        CHECA(sim.chosen == 0);
        CHECA(sim.hyps[0].kind == MENT_HIP_FATO);
        CHECA(sim.hyps[1].kind == MENT_HIP_MODELO);
        CHECA(sim.hyps[1].eval.motivo[0] != '\0');
        /* A frase do modelo entra como pensamento. */
        {
            int tem_frase = 0;
            for (i = 0; i < ans.n_thoughts; i++) {
                if (strstr(ans.thoughts[i].text,
                           "o modelo sugere a frase") != NULL)
                    tem_frase = 1;
            }
            CHECA(tem_frase == 1);
        }

        /* ment_ask com modelo e sem conceito: a frase é testada e
         * rejeitada — a resposta continua o "não sei" honesto. */
        CHECA(ment_ask(&eng2, "o que é abacaxi?", &ans, &sim) == 0);
        CHECA(sim.chosen == -1);
        CHECA(sim.rejeitou_tudo == 1);
        CHECA(sim.state == MENT_CONFUSO);
        CHECA(strstr(sim.answer, "Não encontrei") != NULL);
        CHECA(sim.n_hyps == 1);
        CHECA(sim.hyps[0].kind == MENT_HIP_MODELO);
        CHECA(sim.hyps[0].eval.accepted == 0);

        /* ment_reply: saudação gera com a rede e passa na regra
         * leve; "não sei" continua "não sei". */
        CHECA(ment_reply(&eng2, "oi", &r, &sim) == 0);
        CHECA(r.from_fact == 0);
        CHECA(r.nao_sei == 0);
        CHECA(sim.rejeitou_tudo == 0);
        CHECA(sim.answer[0] != '\0');
        CHECA(ment_reply(&eng2, "o que é abacaxi?", &r, &sim) == 0);
        CHECA(r.nao_sei == 1);
        CHECA(sim.state == MENT_CONFUSO);
        CHECA(strstr(sim.answer, "Não sei") != NULL);

        /* v0.9.1 — ment_reply com conta: a simulação aceita direto,
         * sem hipótese para testar, em estado calmo. */
        CHECA(ment_reply(&eng2, "2+2", &r, &sim) == 0);
        CHECA(r.conta == 1);
        CHECA(sim.n_hyps == 0);
        CHECA(sim.rejeitou_tudo == 0);
        CHECA(sim.state == MENT_CALMO);
        CHECA(strstr(sim.answer, "2 + 2 = 4") != NULL);
        CHECA(ment_ask(&eng2, "quanto é 3 + 5?", &ans, &sim) == 0);
        CHECA(sim.n_hyps == 0);
        CHECA(sim.state == MENT_CALMO);
        CHECA(strstr(sim.answer, "3 + 5 = 8") != NULL);

        /* ment_reply sem modelo: não há geração para testar — a
         * resposta honesta do motor é a final, sem hipótese. */
        {
            CogEngine eng3;
            CHECA(cog_init(&eng3, &kb, &mem, NULL, NULL) == 0);
            CHECA(ment_reply(&eng3, "oi", &r, &sim) == 0);
            CHECA(sim.n_hyps == 0);
            CHECA(sim.state == MENT_CONFUSO);
            CHECA(strstr(sim.answer, "Não encontrei") != NULL);
        }

        /* ment_reply com modelo que só sabe uma frase contraditória:
         * a geração é testada e rejeitada de ponta a ponta. */
        {
            AutoregressiveNet net2;
            Vocabulary v2;
            CogEngine eng4;
            ChatReply r2;
            MentResult sim2;
            double perda2;
            CHECA(ar_init(&net2, 0, 0, 0) == 0);
            vocab_init(&v2, 0);
            perda2 = ar_train_text(&net2, &v2,
                "a terra é uma estrela azul. "
                "a terra é uma estrela azul. "
                "a terra é uma estrela azul. "
                "a terra é uma estrela azul. "
                "a terra é uma estrela azul. "
                "a terra é uma estrela azul.",
                100);
            CHECA(perda2 > 0.0);
            CHECA(cog_init(&eng4, &kb, &mem, &net2, &v2) == 0);
            /* A fala "azul" não acha conceito mas é conhecida da
             * rede — e a rede só sabe gerar a frase contraditória.
             * ("a" era o gatilho até a v0.9.0, mas virou "não sei":
             * uma fala só com enchimento não tem assunto.) */
            CHECA(ment_reply(&eng4, "azul", &r2, &sim2) == 0);
            CHECA(r2.from_fact == 0);
            CHECA(r2.nao_sei == 0);
            CHECA(sim2.rejeitou_tudo == 1);
            CHECA(sim2.state == MENT_CONFUSO);
            CHECA(strcmp(sim2.answer, CHAT_FALLBACK) == 0);
            CHECA(strstr(sim2.motivo, "contradiz") != NULL);
            ar_free(&net2);
            vocab_free(&v2);
        }

        /* Argumentos inválidos. */
        CHECA(ment_reply(NULL, "oi", &r, &sim) == -1);
        CHECA(ment_reply(&eng2, NULL, &r, &sim) == -1);
        CHECA(ment_reply(&eng2, "oi", NULL, &sim) == -1);
        CHECA(ment_reply(&eng2, "oi", &r, NULL) == -1);

        ar_free(&net);
        vocab_free(&v);
    }

    mem_free(&mem);
    kb_free(&kb);
}

/* ---------------- Servidor web ---------------- */

static void teste_servidor(void)
{
    SrvRequest req;
    char saida[4096];
    char msg[256];
    const char *pagina;

    /* Parse de GET simples. */
    {
        const char *get = "GET / HTTP/1.1\r\nHost: 127.0.0.1:8080\r\n\r\n";
        CHECA(srv_parse_request(get, strlen(get), &req) == 0);
        CHECA(strcmp(req.method, "GET") == 0);
        CHECA(strcmp(req.path, "/") == 0);
        CHECA(req.content_length == 0);
        CHECA(req.body_len == 0);
    }
    /* Parse de POST com corpo e Content-Length. */
    {
        const char *post =
            "POST /api/chat HTTP/1.1\r\n"
            "Host: 127.0.0.1:8080\r\n"
            "Content-Type: application/json\r\n"
            "Content-Length: 29\r\n"
            "\r\n"
            "{\"mensagem\": \"oi, tudo bem?\"}";
        CHECA(srv_parse_request(post, strlen(post), &req) == 0);
        CHECA(strcmp(req.method, "POST") == 0);
        CHECA(strcmp(req.path, "/api/chat") == 0);
        CHECA(req.content_length == 29);
        CHECA(req.body != NULL);
        CHECA(req.body_len == 29);
        CHECA(strncmp(req.body, "{\"mensagem\"", 11) == 0);
    }
    /* Content-Length sem diferenciar maiúsculas/minúsculas, e
     * fim de linha só com LF (sem CR). */
    {
        const char *post =
            "POST /api/chat HTTP/1.1\n"
            "content-length: 4\n"
            "\n"
            "abcd";
        CHECA(srv_parse_request(post, strlen(post), &req) == 0);
        CHECA(req.content_length == 4);
        CHECA(req.body_len == 4);
    }
    /* A query (?a=b) não faz parte do caminho. */
    {
        const char *get = "GET /?x=1 HTTP/1.1\r\n\r\n";
        CHECA(srv_parse_request(get, strlen(get), &req) == 0);
        CHECA(strcmp(req.path, "/") == 0);
    }
    /* Malformados: vazio, sem linha em branco, método
     * desconhecido, Content-Length inválido. */
    CHECA(srv_parse_request("", 0, &req) == -1);
    CHECA(srv_parse_request("GET / HTTP/1.1\r\nHost: x\r\n", strlen("GET / HTTP/1.1\r\nHost: x\r\n"), &req) == -1);
    CHECA(srv_parse_request("XYZ / HTTP/1.1\r\n\r\n", strlen("XYZ / HTTP/1.1\r\n\r\n"), &req) == -1);
    CHECA(srv_parse_request("POST /api/chat HTTP/1.1\r\nContent-Length: abc\r\n\r\n", strlen("POST /api/chat HTTP/1.1\r\nContent-Length: abc\r\n\r\n"), &req) == -1);
    CHECA(srv_parse_request(NULL, 10, &req) == -1);
    CHECA(srv_parse_request("GET / HTTP/1.1\r\n\r\n", 18, NULL) == -1);

    /* Escape JSON: aspas, barra, quebra de linha, tab, controle
     * e UTF-8 (o português passa como está). */
    CHECA(srv_json_escape("oi", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "oi") == 0);
    CHECA(srv_json_escape("ele disse \"oi\"", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "ele disse \\\"oi\\\"") == 0);
    CHECA(srv_json_escape("a\\b", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "a\\\\b") == 0);
    CHECA(srv_json_escape("linha1\nlinha2\ttab", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "linha1\\nlinha2\\ttab") == 0);
    CHECA(srv_json_escape("não", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "não") == 0);
    CHECA(srv_json_escape("\x01", saida, sizeof(saida)) == 0);
    CHECA(strcmp(saida, "\\u0001") == 0);
    /* Não cabe: -1 e sem escrever fora do limite. */
    CHECA(srv_json_escape("texto longo demais", saida, 5) == -1);
    CHECA(srv_json_escape(NULL, saida, sizeof(saida)) == -1);
    CHECA(srv_json_escape("oi", NULL, sizeof(saida)) == -1);
    CHECA(srv_json_escape("oi", saida, 0) == -1);

    /* Extração da mensagem: simples, com escapes e com espaços. */
    CHECA(srv_extract_mensagem("{\"mensagem\": \"oi\"}", strlen("{\"mensagem\": \"oi\"}"), msg, sizeof(msg)) == 0);
    CHECA(strcmp(msg, "oi") == 0);
    CHECA(srv_extract_mensagem("{\"mensagem\":\"ele disse \\\"oi\\\"\"}", strlen("{\"mensagem\":\"ele disse \\\"oi\\\"\"}"), msg, sizeof(msg)) == 0);
    CHECA(strcmp(msg, "ele disse \"oi\"") == 0);
    CHECA(srv_extract_mensagem("{\"mensagem\": \"a\\nb\"}", strlen("{\"mensagem\": \"a\\nb\"}"), msg, sizeof(msg)) == 0);
    CHECA(strcmp(msg, "a\nb") == 0);
    CHECA(srv_extract_mensagem(" { \"mensagem\" : \"eai\" } ", strlen(" { \"mensagem\" : \"eai\" } "), msg, sizeof(msg)) == 0);
    CHECA(strcmp(msg, "eai") == 0);
    CHECA(srv_extract_mensagem("{\"mensagem\": \"caf\\u00e9\"}", strlen("{\"mensagem\": \"caf\\u00e9\"}"), msg, sizeof(msg)) == 0);
    CHECA(strcmp(msg, "café") == 0);
    /* Sem a chave, chave errada, JSON malformado, string sem
     * fechar, mensagem maior que o destino. */
    CHECA(srv_extract_mensagem("{\"outra\": \"oi\"}", strlen("{\"outra\": \"oi\"}"), msg, sizeof(msg)) == -1);
    CHECA(srv_extract_mensagem("nao json", strlen("nao json"), msg, sizeof(msg)) == -1);
    CHECA(srv_extract_mensagem("{\"mensagem\": \"oi}", strlen("{\"mensagem\": \"oi}"), msg, sizeof(msg)) == -1);
    CHECA(srv_extract_mensagem("{\"mensagem\": \"oi, tudo bem?\"}", strlen("{\"mensagem\": \"oi, tudo bem?\"}"), msg, 4) == -1);
    CHECA(srv_extract_mensagem(NULL, 10, msg, sizeof(msg)) == -1);

    /* Montagem do JSON da resposta: resposta, confiança,
     * estado e pensamentos — com escape. */
    {
        ChatReply chat;
        MentResult sim;
        memset(&chat, 0, sizeof(chat));
        memset(&sim, 0, sizeof(sim));
        strcpy(sim.answer, "A Terra é um planeta do Sistema Solar.");
        sim.confidence = 1.0;
        sim.state = MENT_CURIOSO;
        chat.cog.n_thoughts = 2;
        chat.cog.thoughts[0].kind = COG_PENS_FATO;
        chat.cog.thoughts[0].confidence = 1.0;
        strcpy(chat.cog.thoughts[0].text,
               "definição: A Terra é um planeta do Sistema Solar.");
        chat.cog.thoughts[1].kind = COG_PENS_INFERENCIA;
        chat.cog.thoughts[1].confidence = 0.5;
        strcpy(chat.cog.thoughts[1].text,
               "Terra se relaciona com Luz (por meio de Sol)");
        CHECA(srv_build_chat_json(&chat, &sim, saida, sizeof(saida)) == 0);
        CHECA(strstr(saida, "\"resposta\":\"A Terra é um planeta do Sistema Solar.\"") != NULL);
        CHECA(strstr(saida, "\"confianca\":1.00") != NULL);
        CHECA(strstr(saida, "\"estado\":\"curioso\"") != NULL);
        CHECA(strstr(saida, "\"pensamentos\":[") != NULL);
        CHECA(strstr(saida, "\"tipo\":\"fato\"") != NULL);
        CHECA(strstr(saida, "\"tipo\":\"inferência\"") != NULL);
        CHECA(strstr(saida, "\"confianca\":0.50") != NULL);
        CHECA(strstr(saida, "por meio de Sol") != NULL);
        /* Resposta com aspa é escapada no JSON. */
        strcpy(sim.answer, "ele disse \"oi\", senhor.");
        CHECA(srv_build_chat_json(&chat, &sim, saida, sizeof(saida)) == 0);
        CHECA(strstr(saida, "ele disse \\\"oi\\\", senhor.") != NULL);
        /* Sem pensamentos: lista vazia, JSON válido. */
        chat.cog.n_thoughts = 0;
        CHECA(srv_build_chat_json(&chat, &sim, saida, sizeof(saida)) == 0);
        CHECA(strstr(saida, "\"pensamentos\":[]") != NULL);
        /* Não cabe e argumentos inválidos. */
        CHECA(srv_build_chat_json(&chat, &sim, saida, 10) == -1);
        CHECA(srv_build_chat_json(NULL, &sim, saida, sizeof(saida)) == -1);
        CHECA(srv_build_chat_json(&chat, NULL, saida, sizeof(saida)) == -1);
        CHECA(srv_build_chat_json(&chat, &sim, NULL, sizeof(saida)) == -1);
    }

    /* A página de chat: HTML com o formulário, o fetch para
     * /api/chat e o texto em pt-BR. */
    pagina = srv_chat_page();
    CHECA(pagina != NULL);
    CHECA(strstr(pagina, "<!DOCTYPE html>") != NULL);
    CHECA(strstr(pagina, "conversar com o Senhor") != NULL);
    CHECA(strstr(pagina, "/api/chat") != NULL);
    CHECA(strstr(pagina, "fetch(") != NULL);
    CHECA(strstr(pagina, "pensamentos") != NULL);
    CHECA(strstr(pagina, "Digite aqui, Senhor") != NULL);
}

/* ---------------- Treino autônomo (v0.9.3) ---------------- */

static void teste_autonomo(void)
{
    const char *log = "abr_teste_conversas.txt";
    const char *modelo = "abr_teste_modelo.bin";

    /* Detecção de correção: frases que corrigem a resposta
     * anterior — e frases que NÃO corrigem (a detecção erra para
     * o lado seguro: "não sei" não é correção). */
    CHECA(auto_eh_correcao("não, é 5"));
    CHECA(auto_eh_correcao("Não é isso"));
    CHECA(auto_eh_correcao("NÃO ERA ASSIM"));
    CHECA(auto_eh_correcao("errado"));
    CHECA(auto_eh_correcao("você errou"));
    CHECA(auto_eh_correcao("isso tá errado"));
    CHECA(auto_eh_correcao("o certo é 4"));
    CHECA(auto_eh_correcao("na verdade é outro"));
    CHECA(auto_eh_correcao("nao foi isso"));
    CHECA(auto_eh_correcao("não, é vou bem"));
    CHECA(!auto_eh_correcao("oi"));
    CHECA(!auto_eh_correcao("eai como vai"));
    CHECA(!auto_eh_correcao("não sei"));
    CHECA(!auto_eh_correcao("obrigado, senhor"));
    CHECA(!auto_eh_correcao("2+2"));
    CHECA(!auto_eh_correcao("sim, senhor"));
    CHECA(!auto_eh_correcao(""));
    CHECA(!auto_eh_correcao(NULL));

    /* Detecção de recusa: a resposta é "não sei..." — fallback
     * pronto, "não sei" honesto ou geração degenerada. Só o
     * prefixo conta: "não sei" no meio da frase não é recusa. */
    CHECA(auto_eh_recusa("não sei responder isso, Senhor."));
    CHECA(auto_eh_recusa("Não sei o que é 'oq', Senhor."));
    CHECA(auto_eh_recusa("Não sei quem é 'dono do gato', Senhor. Me ensina?"));
    CHECA(auto_eh_recusa("não sei o que é?"));
    CHECA(auto_eh_recusa("eu não sei, senhor, e você?"));
    CHECA(auto_eh_recusa("NÃO SEI O QUE É?"));
    CHECA(auto_eh_recusa("nao sei responder isso"));
    CHECA(auto_eh_recusa("  não sei responder isso, Senhor."));
    CHECA(auto_eh_recusa(NULL));
    CHECA(auto_eh_recusa(""));
    CHECA(!auto_eh_recusa("oi, senhor."));
    CHECA(!auto_eh_recusa("eu sou feito de redes neurais."));
    CHECA(!auto_eh_recusa("vou bem, senhor."));
    CHECA(!auto_eh_recusa("eu leio arquivos de texto para aprender."));
    CHECA(!auto_eh_recusa("não ser assim é difícil."));

    /* Log de conversa: formato de data/conversa.txt, uma linha
     * por fala, com os marcadores. */
    remove(log);
    CHECA(auto_log_troca(log, "oi", "oi, senhor.") == 0);
    CHECA(auto_log_troca(log, "eai como vai", "vou bem, senhor.") == 0);
    CHECA(auto_log_troca(log, "tchau", NULL) == 0);
    {
        long l = 0;
        char *t = ler_texto_teste(log, &l);
        CHECA(t != NULL);
        if (t) {
            CHECA(strstr(t, "Senhor: oi.") != NULL);
            CHECA(strstr(t, "ABR: oi, senhor.") != NULL);
            CHECA(strstr(t, "Senhor: eai como vai") != NULL);
            CHECA(strstr(t, "ABR: vou bem, senhor.") != NULL);
            CHECA(strstr(t, "Senhor: tchau") != NULL);
            free(t);
        }
    }
    CHECA(auto_log_troca(log, "", "x") == -1);
    CHECA(auto_log_troca(NULL, "oi", "oi") == -1);
    /* Quebra de linha na fala não quebra o log (vira espaço). */
    CHECA(auto_log_troca(log, "oi\ntudo bem?", "tudo bem.") == 0);
    {
        long l = 0;
        char *t = ler_texto_teste(log, &l);
        CHECA(t != NULL);
        if (t) {
            CHECA(strstr(t, "Senhor: oi tudo bem?") != NULL);
            free(t);
        }
    }

    /* Texto de treino da troca: fala + resposta, sem marcadores,
     * no formato de data/conversa-treino.txt (ponto final). */
    {
        char texto[AUTO_TEXTO_TROCA_MAX];
        CHECA(auto_texto_troca("eai como vai", "vou bem, senhor.",
                               texto, sizeof(texto)) == 0);
        CHECA(strcmp(texto, "eai como vai.\nvou bem, senhor.") == 0);
        CHECA(auto_texto_troca("oi", NULL, texto, sizeof(texto)) == 0);
        CHECA(strcmp(texto, "oi.") == 0);
        CHECA(auto_texto_troca("oi?", "tudo bem?", texto,
                               sizeof(texto)) == 0);
        CHECA(strcmp(texto, "oi?\ntudo bem?") == 0);
        CHECA(auto_texto_troca("", "x", texto, sizeof(texto)) == -1);
        CHECA(auto_texto_troca(NULL, "x", texto, sizeof(texto)) == -1);
        CHECA(auto_texto_troca("oi", "x", NULL, sizeof(texto)) == -1);
    }

    /* Aprender com a troca: rede, log, dedup e modelo salvo. */
    {
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        double perda;
        size_t vocab_antes;
        FILE *f;

        ar_init(&net, 0, 0, 0);
        vocab_init(&v, 0);
        remove(modelo);
        perda = cont_train_new_text(&net, &v,
            "o gato dorme no sofá. o gato brinca com a bola.",
            NULL, 100, NULL);
        CHECA(perda > 0.0);
        CHECA(net.n_text_hashes == 1);
        vocab_antes = vocab_size(&v);
        CHECA(vocab_id(&v, "quokka") < 0); /* palavra nova */
        CHECA(auto_aprender_troca(&net, &v, log, modelo,
                                  "o quokka é um animal",
                                  "o quokka é um animal da austrália.") == 0);
        CHECA(vocab_id(&v, "quokka") >= 0);
        CHECA(vocab_size(&v) > vocab_antes);
        CHECA(net.n_text_hashes == 2);
        /* O modelo foi salvo: carrega com o registro de hashes. */
        f = fopen(modelo, "rb");
        CHECA(f != NULL);
        if (f)
            fclose(f);
        ar_init(&net2, 0, 0, 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, modelo) == 0);
        CHECA(net2.n_text_hashes == 2);
        CHECA(vocab_id(&v2, "quokka") >= 0);
        /* A lr do arquivo não caiu pela metade: o treino contínuo
         * salva o modelo com a lr reduzida, e o auto-treino salva
         * de novo com a lr original (sem isso, cada treino
         * autônomo cortaria a lr do arquivo ao meio). */
        CHECA(net2.lr > 0.09f && net2.lr < 0.11f);
        ar_free(&net2);
        vocab_free(&v2);
        /* Salvamento atômico: salva, carrega de volta, e não
         * sobra .tmp (se o processo morresse no meio, o modelo
         * antigo ficaria intacto — o .tmp é que ficaria sujo). */
        CHECA(cont_save_atomic(&net, &v, modelo) == 0);
        {
            FILE *ft = fopen("abr_teste_modelo.bin.tmp", "rb");
            CHECA(ft == NULL);
            if (ft)
                fclose(ft);
        }
        ar_init(&net2, 0, 0, 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, modelo) == 0);
        CHECA(net2.n_text_hashes == 2);
        ar_free(&net2);
        vocab_free(&v2);
        CHECA(cont_save_atomic(NULL, &v, modelo) == -1);
        CHECA(cont_save_atomic(&net, &v, NULL) == -1);
        CHECA(cont_save_atomic(&net, &v, "") == -1);
        /* Mesma troca de novo: duplicado, nada muda. */
        CHECA(auto_aprender_troca(&net, &v, log, modelo,
                                  "o quokka é um animal",
                                  "o quokka é um animal da austrália.") == 1);
        CHECA(net.n_text_hashes == 2);
        /* Sem modelo: só loga, não treina. */
        CHECA(auto_aprender_troca(NULL, NULL, log, NULL,
                                  "oi", "oi, senhor.") == 0);
        CHECA(auto_aprender_troca(&net, &v, log, modelo, "", "x") == -1);

        /* Fluxo com validação: a correção invalida a resposta. */
        {
            AutoAprendiz ap;
            char tx[AUTO_TEXTO_TROCA_MAX];

            auto_init(&ap);
            CHECA(ap.tem_pendente == 0);
            /* Troca 1 fica pendente: nada treinado ainda. */
            CHECA(auto_troca(&ap, &net, &v, log, modelo,
                             "eai como vai", "vou dormir.") == 0);
            CHECA(ap.tem_pendente == 1);
            CHECA(net.n_text_hashes == 2);
            /* Troca 2 corrige a resposta anterior: treina só a
             * fala anterior, nunca a resposta corrigida. */
            CHECA(auto_troca(&ap, &net, &v, log, modelo,
                             "não, é vou bem", "vou bem, senhor.") == 0);
            CHECA(net.n_text_hashes == 3);
            CHECA(auto_texto_troca("eai como vai", "vou dormir.",
                                   tx, sizeof(tx)) == 0);
            CHECA(!ar_hash_has(&net, cont_hash(tx, strlen(tx))));
            CHECA(auto_texto_troca("eai como vai", NULL,
                                   tx, sizeof(tx)) == 0);
            CHECA(ar_hash_has(&net, cont_hash(tx, strlen(tx))));
            /* Troca 3 não corrige: a troca 2 é validada e
             * treinada inteira. */
            CHECA(auto_troca(&ap, &net, &v, log, modelo,
                             "tchau", "tchau, senhor.") == 0);
            CHECA(net.n_text_hashes == 4);
            CHECA(auto_texto_troca("não, é vou bem", "vou bem, senhor.",
                                   tx, sizeof(tx)) == 0);
            CHECA(ar_hash_has(&net, cont_hash(tx, strlen(tx))));
            /* Fecha a sessão: treina só a última fala, nunca a
             * última resposta (nunca validada). */
            CHECA(auto_fechar_sessao(&ap, &net, &v, log, modelo) == 0);
            CHECA(ap.tem_pendente == 0);
            CHECA(net.n_text_hashes == 5);
            CHECA(auto_texto_troca("tchau", NULL,
                                   tx, sizeof(tx)) == 0);
            CHECA(ar_hash_has(&net, cont_hash(tx, strlen(tx))));
            CHECA(auto_texto_troca("tchau", "tchau, senhor.",
                                   tx, sizeof(tx)) == 0);
            CHECA(!ar_hash_has(&net, cont_hash(tx, strlen(tx))));
            CHECA(ap.aprendeu_alguma == 1);
            /* Fechar de novo não faz nada. */
            CHECA(auto_fechar_sessao(&ap, &net, &v, log, modelo) == 0);
            CHECA(net.n_text_hashes == 5);
            CHECA(auto_troca(NULL, &net, &v, log, modelo,
                             "oi", "oi") == -1);
            CHECA(auto_troca(&ap, &net, &v, log, modelo, "", "oi") == -1);
        }
        ar_free(&net);
        vocab_free(&v);
    }

    /* Fluxo com recusa: a resposta "não sei..." nunca entra no
     * treino — treina só a fala anterior, como na correção. Sem
     * isso, o modelo aprenderia "pergunta curta -> não sei" e
     * passaria a responder "não sei" até para "oi". */
    {
        AutoregressiveNet net;
        Vocabulary v;
        AutoAprendiz ap;
        char tx[AUTO_TEXTO_TROCA_MAX];
        size_t n_hashes;

        ar_init(&net, 0, 0, 0);
        vocab_init(&v, 0);
        remove(modelo);
        CHECA(cont_train_new_text(&net, &v,
            "o gato dorme no sofá. o gato brinca com a bola.",
            NULL, 100, NULL) > 0.0);
        n_hashes = net.n_text_hashes;
        auto_init(&ap);
        /* Troca 1 (resposta é recusa) fica pendente. */
        CHECA(auto_troca(&ap, &net, &v, log, modelo,
                         "blz valeu",
                         "não sei responder isso, Senhor.") == 0);
        CHECA(net.n_text_hashes == n_hashes);
        /* Troca 2 valida a 1: treina só a fala, nunca a recusa. */
        CHECA(auto_troca(&ap, &net, &v, log, modelo,
                         "oi", "oi, senhor.") == 0);
        CHECA(net.n_text_hashes == n_hashes + 1);
        CHECA(auto_texto_troca("blz valeu",
                               "não sei responder isso, Senhor.",
                               tx, sizeof(tx)) == 0);
        CHECA(!ar_hash_has(&net, cont_hash(tx, strlen(tx))));
        CHECA(auto_texto_troca("blz valeu", NULL,
                               tx, sizeof(tx)) == 0);
        CHECA(ar_hash_has(&net, cont_hash(tx, strlen(tx))));
        /* Troca 3 valida a 2 (resposta boa): treina inteira. */
        CHECA(auto_troca(&ap, &net, &v, log, modelo,
                         "tchau", "tchau, senhor.") == 0);
        CHECA(net.n_text_hashes == n_hashes + 2);
        CHECA(auto_texto_troca("oi", "oi, senhor.",
                               tx, sizeof(tx)) == 0);
        CHECA(ar_hash_has(&net, cont_hash(tx, strlen(tx))));
        ar_free(&net);
        vocab_free(&v);
    }

    /* Observar uma pasta: treina cada .txt novo e move o
     * processado para treinados/; o vazio fica, o .md nem conta. */
    {
        const char *pasta = "abr_teste_novos";
        AutoregressiveNet net3;
        Vocabulary v3;
        AutoObsResultado res;
        double perda;
        FILE *f1, *f2, *f3, *f4, *fv;
        int n_obs;

        mkdir(pasta, 0755);
        remove("abr_teste_novos/treinados/abr_teste_novo1.txt");
        remove("abr_teste_novos/treinados/abr_teste_novo2.txt");
        remove("abr_teste_novos/treinados/copia.txt");
        remove("abr_teste_novos/abr_teste_novo1.txt");
        remove("abr_teste_novos/abr_teste_novo2.txt");
        remove("abr_teste_novos/copia.txt");
        remove("abr_teste_novos/vazio.txt");
        remove("abr_teste_novos/notas.md");
        rmdir("abr_teste_novos/treinados");
        f1 = fopen("abr_teste_novos/abr_teste_novo1.txt", "w");
        CHECA(f1 != NULL);
        if (f1) {
            fputs("o quokka é um animal da austrália. o quokka vive na austrália.", f1);
            fclose(f1);
        }
        f2 = fopen("abr_teste_novos/abr_teste_novo2.txt", "w");
        CHECA(f2 != NULL);
        if (f2) {
            fputs("o wombat é um animal da austrália. o wombat vive na austrália.", f2);
            fclose(f2);
        }
        f3 = fopen("abr_teste_novos/vazio.txt", "w");
        CHECA(f3 != NULL);
        if (f3)
            fclose(f3);
        f4 = fopen("abr_teste_novos/notas.md", "w");
        CHECA(f4 != NULL);
        if (f4) {
            fputs("isto não é .txt de treino.", f4);
            fclose(f4);
        }

        ar_init(&net3, 0, 0, 0);
        vocab_init(&v3, 0);
        perda = cont_train_new_text(&net3, &v3, "o gato dorme no sofá.",
                                    NULL, 50, NULL);
        CHECA(perda > 0.0);
        n_obs = auto_observar_pasta(pasta, &net3, &v3, modelo, 20, &res);
        CHECA(n_obs == 3); /* novo1, novo2, vazio (o .md não conta) */
        CHECA(res.total == 3);
        CHECA(res.treinados == 2);
        CHECA(res.duplicados == 0);
        CHECA(res.erros == 0);
        CHECA(res.ignorados == 1);
        CHECA(vocab_id(&v3, "quokka") >= 0);
        CHECA(vocab_id(&v3, "wombat") >= 0);
        /* Arquivos processados foram movidos; o vazio ficou. */
        fv = fopen("abr_teste_novos/treinados/abr_teste_novo1.txt", "rb");
        CHECA(fv != NULL);
        if (fv)
            fclose(fv);
        fv = fopen("abr_teste_novos/treinados/abr_teste_novo2.txt", "rb");
        CHECA(fv != NULL);
        if (fv)
            fclose(fv);
        fv = fopen("abr_teste_novos/abr_teste_novo1.txt", "rb");
        CHECA(fv == NULL);
        if (fv)
            fclose(fv);
        fv = fopen("abr_teste_novos/vazio.txt", "rb");
        CHECA(fv != NULL);
        if (fv)
            fclose(fv);
        /* Segunda varredura: só o vazio resta — nada para treinar. */
        n_obs = auto_observar_pasta(pasta, &net3, &v3, modelo, 20, &res);
        CHECA(n_obs == 1);
        CHECA(res.total == 1);
        CHECA(res.treinados == 0);
        CHECA(res.ignorados == 1);
        /* Arquivo com o mesmo conteúdo de um já treinado:
         * duplicado, movido para treinados/. */
        f4 = fopen("abr_teste_novos/copia.txt", "w");
        CHECA(f4 != NULL);
        if (f4) {
            fputs("o quokka é um animal da austrália. o quokka vive na austrália.", f4);
            fclose(f4);
        }
        n_obs = auto_observar_pasta(pasta, &net3, &v3, modelo, 20, &res);
        CHECA(n_obs == 2); /* copia.txt + vazio.txt */
        CHECA(res.duplicados == 1);
        CHECA(res.treinados == 0);
        CHECA(res.ignorados == 1);
        fv = fopen("abr_teste_novos/treinados/copia.txt", "rb");
        CHECA(fv != NULL);
        if (fv)
            fclose(fv);
        /* Pasta inexistente e argumentos inválidos. */
        CHECA(auto_observar_pasta("abr_teste_pasta_inexistente",
                                  &net3, &v3, modelo, 20, &res) == -1);
        CHECA(auto_observar_pasta(NULL, &net3, &v3,
                                  modelo, 20, &res) == -1);
        CHECA(auto_observar_pasta(pasta, NULL, &v3,
                                  modelo, 20, &res) == -1);
        CHECA(auto_observar_pasta(pasta, &net3, &v3,
                                  modelo, 0, &res) == -1);
        ar_free(&net3);
        vocab_free(&v3);
        /* Limpeza da pasta de teste. */
        remove("abr_teste_novos/treinados/abr_teste_novo1.txt");
        remove("abr_teste_novos/treinados/abr_teste_novo2.txt");
        remove("abr_teste_novos/treinados/copia.txt");
        remove("abr_teste_novos/vazio.txt");
        remove("abr_teste_novos/notas.md");
        rmdir("abr_teste_novos/treinados");
        rmdir("abr_teste_novos");
    }
}

/* ---------------- Cérebro humano (sistemas) ---------------- */

static void teste_cerebro_humano(void)
{
    CerebroHumano ch;
    double sal_rotina, sal_correcao, sim;
    ChEpisodio ep;
    char resp[512];
    int i;

    printf("\n-- cérebro humano: neuromoduladores --\n");
    ch_init(&ch);
    /* Rotina calma: saliência baixa, treino fraco (anti-deriva). */
    sal_rotina = ch_observar_turno(&ch, 0.1, 0.1, 0, 0);
    CHECA(sal_rotina < 0.45);
    CHECA(ch_forca_treino(&ch) < 1.0);
    CHECA(ch_forca_treino(&ch) >= 0.35); /* nunca desliga */
    /* Correção: dopamina sobe, saliência alta, treino forte. */
    sal_correcao = ch_observar_turno(&ch, 0.5, 0.7, 1, 0);
    CHECA(sal_correcao >= 0.75);
    CHECA(ch.mod.dopamina > 0.6);
    CHECA(ch_forca_treino(&ch) > 1.4);
    CHECA(ch_epocas_treino(&ch, 3) >= 4);
    CHECA(ch_epocas_treino(&ch, 3) <= 6);
    /* Novidade sobe a acetilcolina; surpresa, a noradrenalina. */
    ch_init(&ch);
    ch_observar_turno(&ch, 1.0, 0.0, 0, 0);
    CHECA(ch.mod.acetilcolina > 0.7);
    ch_init(&ch);
    ch_observar_turno(&ch, 0.0, 1.0, 0, 0);
    CHECA(ch.mod.noradrenalina > 0.6);

    printf("\n-- cérebro humano: hipocampo --\n");
    ch_init(&ch);
    CHECA(ch_hip_registrar(&ch, NULL, "o gato dorme no sofá",
                           "o gato dorme muito, senhor.", 0.8) == 0);
    CHECA(ch_hip_registrar(&ch, NULL, "o cachorro corre no parque",
                           "o cachorro corre, senhor.", 0.4) == 0);
    CHECA(ch.hip.n == 2);
    /* Completação: pista parcial recupera o episódio inteiro. */
    CHECA(ch_hip_recuperar(&ch, "gato sofá", &ep, &sim) == 1);
    CHECA(strstr(ep.resposta, "gato dorme") != NULL);
    CHECA(sim > 0.45);
    /* Separação: episódios parecidos, assinaturas distintas. */
    CHECA(ch.hip.eps[0].assinatura != ch.hip.eps[1].assinatura);
    /* Pista sem relação não recupera nada. */
    CHECA(ch_hip_recuperar(&ch, "foguete lua marte", &ep, &sim) == 0);
    CHECA(ch_hip_registrar(&ch, NULL, "", "x", 0.5) == -1);

    printf("\n-- cérebro humano: gânglios da base --\n");
    ch_init(&ch);
    CHECA(ch_gan_valor(&ch, "oi", "oi, senhor.") == 0.0);
    for (i = 0; i < 4; i++)
        ch_gan_atualizar(&ch, "oi", "oi, senhor.", 1.0);
    CHECA(ch_gan_valor(&ch, "oi", "oi, senhor.") > 0.65);
    /* Hábito formado: caminho rápido. */
    CHECA(ch_gan_habito(&ch, "oi", resp, sizeof(resp)) == 1);
    CHECA(strcmp(resp, "oi, senhor.") == 0);
    /* Correção derruba o valor e desfaz o hábito. */
    ch_gan_atualizar(&ch, "oi", "oi, senhor.", -1.0);
    ch_gan_atualizar(&ch, "oi", "oi, senhor.", -1.0);
    CHECA(ch_gan_valor(&ch, "oi", "oi, senhor.") < 0.65);
    CHECA(ch_gan_habito(&ch, "oi", resp, sizeof(resp)) == 0);

    printf("\n-- cérebro humano: tálamo e homeostase --\n");
    ch_init(&ch);
    CHECA(ch_talamo_limite(&ch) >= 8 && ch_talamo_limite(&ch) <= 64);
    {
        int aberto, fechado;
        ch.mod.saliencia = 1.0;
        ch.mod.acetilcolina = 1.0;
        ch.hom.energia = 1.0;
        aberto = ch_talamo_limite(&ch);
        ch.mod.saliencia = 0.0;
        ch.mod.acetilcolina = 0.0;
        ch.hom.energia = 0.1;
        fechado = ch_talamo_limite(&ch);
        CHECA(aberto > fechado);
    }
    ch_init(&ch);
    CHECA(ch_precisa_dormir(&ch) == 0);
    for (i = 0; i < 40; i++)
        ch_homeostase_turno(&ch, 0.8);
    CHECA(ch.hom.energia < 0.25);
    CHECA(ch_precisa_dormir(&ch) == 1);

    printf("\n-- cérebro humano: sono e persistência --\n");
    ch_init(&ch);
    ch_hip_registrar(&ch, NULL, "oi", "oi, senhor.", 0.9);
    ch_hip_registrar(&ch, NULL, "tchau", "tchau, senhor.", 0.3);
    ch_gan_atualizar(&ch, "oi", "oi, senhor.", 1.0);
    ch.hom.energia = 0.2;
    ch.hom.necessidade_sono = 0.9;
    {
        ChSonoResultado sono;
        CHECA(ch_dormir(&ch, NULL, NULL, NULL, NULL, 16, &sono) == 0);
        CHECA(ch.hom.energia == 1.0);
        CHECA(ch.hom.necessidade_sono == 0.0);
        CHECA(ch_precisa_dormir(&ch) == 0);
    }
    CHECA(ch_salvar(&ch, "abr_teste_hipocampo.bin") == 0);
    {
        CerebroHumano ch2;
        ch_init(&ch2);
        CHECA(ch_carregar(&ch2, "abr_teste_hipocampo.bin") == 0);
        CHECA(ch2.hip.n == 2);
        CHECA(ch_hip_recuperar(&ch2, "oi", &ep, &sim) == 1);
        CHECA(ch_gan_valor(&ch2, "oi", "oi, senhor.") > 0.0);
        CHECA(ch_carregar(&ch2, "abr_nao_existe.bin") == 1);
    }
    remove("abr_teste_hipocampo.bin");
}

int main(void)
{
    printf("ABR — testes da v0.9.3\n\n");
    limpa_temporarios_teste();
    teste_neuron();
    teste_synapse();
    teste_web();
    teste_brain();
    teste_life();
    teste_life_desenvolvimento();
    teste_life_semeadura();
    teste_brain_esparso();
    teste_scheduler();
    teste_vocab();
    teste_tokenizer();
    teste_autoregressivo();
    teste_modo_caracteres();
    teste_continuo();
    teste_conhecimento();
    teste_memoria();
    teste_cognicao();
    teste_geracao();
    teste_giria();
    teste_calculo();
    teste_conversa();
    teste_reconstrucao();
    teste_nucleo5();
    teste_persistencia_nucleo();
    teste_peso_posicional();
    teste_cerebro_geracao();
    teste_mlp();
    teste_mental();
    teste_servidor();
    teste_autonomo();
    teste_cerebro_humano();
    limpa_temporarios_teste();
    printf("\n%d ok, %d falharam\n", checks_ok, checks_fail);
    if (checks_fail == 0) {
        printf("todos os testes passaram\n");
        return 0;
    }
    return 1;
}

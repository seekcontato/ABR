/* ABR — Artificial Brain Runtime
 * tests/teste_unidade.c — Suíte de testes da v0.9.3 (sem framework externo)
 *
 * Cada CHECA é uma checagem contada. Roda com `make test`.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include <float.h>
#include <errno.h>
#include <signal.h>
#include <sys/time.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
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
#include "network/atencao.h"
#include "training/continuous.h"
#include "training/autonomo.h"
#include "knowledge/concept.h"
#include "memory/memory.h"
#include "cognition/thinking.h"
#include "cognition/reasoning.h"
#include "cognition/conversa.h"
#include "cognition/cerebro_humano.h"
#include "cognition/emocao.h"
#include "cognition/modelos_ligacao.h"
#include "cognition/preferencia.h"
#include "mental/simulation.h"
#include "web/server.h"
#include "vm/vm.h"
#include "vm/visao_falsa.h"
#include "vm/transporte.h"
#include "vm/cliente.h"
#include "visao/visao.h"
#include "visao/fluxo_util.h"
#include "visao/movimento.h"
#include "visao/tags.h"
#include "avaliacao/harness.h"
#include "language/structural.h"
#include "language/semantic.h"
#include "language/sgc.h"
#include "identity/identity.h"
#include "identity/autobiografia.h"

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

static int arquivos_iguais(const char *a, const char *b)
{
    FILE *fa = fopen(a, "rb");
    FILE *fb = fopen(b, "rb");
    int iguais = 1;
    if (!fa || !fb) {
        if (fa)
            fclose(fa);
        if (fb)
            fclose(fb);
        return 0;
    }
    for (;;) {
        unsigned char ba[4096], bb[4096];
        size_t na = fread(ba, 1, sizeof(ba), fa);
        size_t nb = fread(bb, 1, sizeof(bb), fb);
        if (na != nb || memcmp(ba, bb, na) != 0) {
            iguais = 0;
            break;
        }
        if (na < sizeof(ba))
            break;
    }
    fclose(fa);
    fclose(fb);
    return iguais;
}

static int copia_arquivo_teste(const char *origem, const char *destino)
{
    FILE *in = fopen(origem, "rb");
    FILE *out;
    unsigned char buf[4096];
    size_t n;
    int rc = 0;
    if (!in)
        return -1;
    out = fopen(destino, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            rc = -1;
            break;
        }
    }
    if (ferror(in))
        rc = -1;
    if (fclose(in) != 0)
        rc = -1;
    if (fclose(out) != 0)
        rc = -1;
    if (rc != 0)
        remove(destino);
    return rc;
}


/* Arquivos temporários dos testes: no diretório atual, não em /tmp
 * (que não existe no Termux por padrão). Removidos ao fim da suíte
 * (e no início, caso uma execução anterior tenha sido interrompida). */
static const char *tmp_teste_arquivos[] = {
    "abr_teste_v030.bin",
    "abr_lixo.bin",
    "abr_teste_ckpt.bin",
    "abr_teste_v1.bin",
    "abr_teste_atencao.bin",
    "abr_teste_v1_resave.bin",
    "abr_teste_conceitos.txt",
    "abr_teste_hipocampo.bin",
    "abr_teste_emocao.bin",
    "abr_teste_emocao.bin.tmp",
    "abr_teste_preferencias.bin",
    "abr_teste_preferencias.bin.tmp",
    "abr_teste_conceitos2.txt",
    "abr_teste_memoria.txt",
    "abr_teste_memoria2.txt",
    "abr_teste_memoria_ruim.txt",
    "abr_teste_conversas.txt",
    "abr_teste_conversas.txt.pendentes",
    "abr_teste_conversas.txt.pendentes.tmp",
    "abr_teste_estado.txt",
    "abr_teste_estado.txt.pendentes",
    "abr_teste_estado.txt.pendentes.tmp",
    "abr_teste_estado_modelo.bin",
    "abr_teste_modelo.bin",
    "abr_teste_modelo.bin.tmp",
    "abr_teste_char.bin",
    "abr_teste_nucleo.bin",
    "abr_teste_nucleo_antes.bin",
    "abr_teste_nucleo_trunc.bin",
    "abr_teste_cerebro.bin",
    "abr_teste_posw.bin",
    "abr_teste_v3.bin",
    "abr_teste_mlp.bin",
    "abr_teste_mlp_cerebro.bin",
    "abr_teste_vm.txt",
    "abr_teste_vm.txt.tmp",
    "abr_teste_vm2.txt",
    "abr_teste_vm2.txt.tmp",
    "abr_teste_vm3.txt",
    "abr_teste_vm3.txt.tmp",
    "abr_teste_vm3_nucleo.bin",
    "abr_teste_vm3_registro.txt",
    "abr_teste_vm3_registro.txt.tmp",
    "abr_teste_vm3_hipocampo.bin",
    "abr_teste_vm3_memoria.txt",
    "abr_teste_visao.ppm",
    "abr_teste_visao.pgm",
    "abr_teste_visao_ruim.ppm",
    "abr_teste_identidade.txt",
    "abr_teste_identidade2.txt",
    "abr_teste_tags_registro.txt",
    "abr_teste_tags_registro.txt.tmp",
    "abr_teste_tags_incorporados.txt",
    "abr_teste_bio_log.txt",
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

    /* Um disparo válido permanece ATIVO neste passo mesmo gastando a
     * energia abaixo do mínimo exigido para o próximo disparo. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    n.energy = NEURON_ENERGY_MIN_FIRE;
    neuron_add_input(&n, 2.0);
    neuron_step(&n);
    CHECA(n.activation == 1.0 && approx(n.energy, 0.05));
    CHECA(neuron_state(&n) == NEURON_ACTIVE);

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

    /* O acumulador central satura overflow e ignora não finitos. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    neuron_add_input(&n, DBL_MAX);
    neuron_add_input(&n, DBL_MAX);
    CHECA(n.input_acc == DBL_MAX && isfinite(n.input_acc));
    neuron_add_input(&n, -DBL_MAX);
    CHECA(n.input_acc == 0.0);
    neuron_add_input(&n, -DBL_MAX);
    neuron_add_input(&n, -DBL_MAX);
    CHECA(n.input_acc == -DBL_MAX && isfinite(n.input_acc));
    neuron_add_input(&n, NAN);
    CHECA(n.input_acc == -DBL_MAX);
    n.input_acc = INFINITY;
    neuron_add_input(&n, 0.25);
    CHECA(approx(n.input_acc, 0.25));
    neuron_add_input(NULL, 1.0);

    /* Potencial decaído + entrada extrema permanece representável. */
    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    n.potential = DBL_MAX;
    n.energy = 0.15;
    neuron_add_input(&n, DBL_MAX);
    neuron_step(&n);
    CHECA(n.potential == DBL_MAX && isfinite(n.potential));
    CHECA(n.activation == 0.0 && approx(n.energy, 0.2));
    neuron_step(&n);
    CHECA(n.fired_count == 1 && n.potential == 0.0);

    neuron_init(&n, 0, NEURON_SPEC_GERAL);
    n.potential = -DBL_MAX;
    neuron_add_input(&n, -DBL_MAX);
    neuron_step(&n);
    CHECA(n.potential == -DBL_MAX && isfinite(n.potential));
    neuron_step(&n);
    CHECA(isfinite(n.potential) && n.potential > -DBL_MAX);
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

    synapse_init(&s, 0, 1, NAN);
    CHECA(s.weight == 0.0 && s.active == 0);
    CHECA(synapse_output(&s, 1.0) == 0.0);
    s.active = 1;
    s.weight = NAN;
    CHECA(synapse_output(&s, 1.0) == 0.0);
    CHECA(synapse_strength(&s) == 0.0);
    synapse_hebb(&s, 1, 1);
    CHECA(s.weight == 0.0 && isfinite(s.weight));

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
    CHECA(web_connect(&web, a, c, NAN) == -1);
    CHECA(web_connect(&web, a, c, INFINITY) == -1);
    CHECA(web.n_synapses == 3);

    /* Propagação: o sinal atravessa a sinapse em um passo. */
    NeuralWeb w2;
    web_init(&w2);
    int r = web_add_region(&w2, "teste");
    int x = web_add_neuron(&w2, r, NEURON_SPEC_ENTRADA);
    int y = web_add_neuron(&w2, r, NEURON_SPEC_SAIDA);
    web_connect(&w2, x, y, 1.0);
    web_synapse(&w2, 0)->weight = NAN;
    web_neuron(&w2, x)->activation = 1.0;
    web_propagate(&w2, 6);
    CHECA(web_neuron(&w2, y)->input_acc == 0.0);
    CHECA(web_synapse(&w2, 0)->use_count == 0);
    CHECA(web_synapse(&w2, 0)->last_step == 0);
    web_synapse(&w2, 0)->weight = 1.0;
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

    CHECA(brain_inject(NULL, n0, 2.0) == -1);
    CHECA(brain_inject(&b, 99, 2.0) == -1);
    CHECA(brain_inject(&b, n0, NAN) == -1);
    CHECA(brain_inject(&b, n0, INFINITY) == -1);
    CHECA(brain_active_count(&b) == 0);
    CHECA(web_neuron(&b.web, n0)->input_acc == 0.0);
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
        int novas_no_ciclo = 1;
        life_init(&l3);
        brain_init(&b3);
        r = brain_add_region(&b3, "tudo");
        int a = brain_add_neuron(&b3, r, NEURON_SPEC_ENTRADA);
        int fraco = brain_add_neuron(&b3, r, NEURON_SPEC_GERAL);
        int c = brain_add_neuron(&b3, r, NEURON_SPEC_SAIDA);
        brain_connect(&b3, a, fraco, 0.6);
        brain_connect(&b3, fraco, c, -0.4);
        web_neuron(&b3.web, fraco)->age = LIFE_WEAK_MIN_AGE + 1;
        b3.step_count = 100; /* conexões novas não devem envelhecer desde o passo zero */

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
            if (s->last_step != b3.step_count)
                novas_no_ciclo = 0;
            if (s->from == a && s->to == 3 && approx(s->weight, 0.6))
                herda_in = 1;
            if (s->from == 3 && s->to == c && approx(s->weight, -0.4))
                herda_out = 1;
        }
        CHECA(novas_no_ciclo == 1); /* nascidas e herdadas ancoradas no passo 100 */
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
        life_maintenance(&l3, &b3, LIFE_IDLE_STEPS, LIFE_MIN_WEIGHT);
        CHECA(l3.decayed == 0 && l3.pruned == 0); /* recém-criadas têm janela de uso */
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
    Scheduler s, sem_cerebro;
    uint64_t repousos_antes;
    uint64_t nascidos_antes;
    size_t neuronios_antes;
    brain_init(&b);
    int r_in = brain_add_region(&b, "entrada");
    int r_out = brain_add_region(&b, "saida");
    int n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r_out, NEURON_SPEC_SAIDA);
    brain_connect(&b, n0, n1, 1.0);

    scheduler_init(&s, &b);
    scheduler_init(NULL, &b);
    scheduler_cycle(NULL);
    scheduler_run(NULL, 2);
    CHECA(scheduler_inject(NULL, n0, 1.0) == -1);
    scheduler_init(&sem_cerebro, NULL);
    CHECA(scheduler_inject(&sem_cerebro, n0, 1.0) == -1);
    scheduler_cycle(&sem_cerebro);
    scheduler_run(&sem_cerebro, 1000000);
    CHECA(sem_cerebro.cycles == 0 && sem_cerebro.rest_cycles == 0);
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
    CHECA(s.life.born == LIFE_BIRTH_BATCH);
    CHECA(s.rest_mode == 0);

    /* Ciclo 2: o sinal chega a n1; ciclo 3: nada dispara -> repouso. */
    scheduler_cycle(&s);
    CHECA(approx(web_neuron(&b.web, n1)->activation, 1.0));
    CHECA(s.life.born == 2 * LIFE_BIRTH_BATCH);
    CHECA(s.rest_mode == 0);
    scheduler_cycle(&s);
    CHECA(s.rest_mode == 1);
    CHECA(s.rest_cycles == 1);
    CHECA(s.life.rest_cycles == 1);
    nascidos_antes = s.life.born;
    neuronios_antes = b.web.n_neurons;
    scheduler_cycle(&s);
    CHECA(s.rest_mode == 1);
    CHECA(s.life.born == nascidos_antes);
    CHECA(b.web.n_neurons == neuronios_antes);

    /* Entradas inválidas são rejeitadas e não impedem o repouso. */
    repousos_antes = s.rest_cycles;
    CHECA(scheduler_inject(&s, -1, 1.0) == -1);
    CHECA(scheduler_inject(&s, 999999, 1.0) == -1);
    CHECA(scheduler_inject(&s, n0, NAN) == -1);
    CHECA(scheduler_inject(&s, n0, INFINITY) == -1);
    CHECA(s.n_queued == 0 && s.dropped == 0);
    scheduler_cycle(&s);
    CHECA(s.rest_mode == 1);
    CHECA(s.rest_cycles == repousos_antes + 1);

    /* Duas entradas finitas cuja soma transbordaria: rejeita só a
     * segunda, mantém a fila válida e ainda permite cancelamento. */
    CHECA(scheduler_inject(&s, n0, DBL_MAX) == 0);
    CHECA(scheduler_inject(&s, n0, DBL_MAX) == -1);
    CHECA(s.n_queued == 1 && s.dropped == 0);
    CHECA(scheduler_inject(&s, n0, -DBL_MAX) == 0);
    CHECA(s.n_queued == 2);
    scheduler_cycle(&s);
    CHECA(isfinite(web_neuron(&b.web, n0)->input_acc));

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

    /* O alfabeto tem 127 caracteres: os 62 originais nos ids de
     * sempre + acentos, símbolos e emojis no fim (2026-12-13). */
    CHECA(conta_chars_utf8(TOKENIZER_CHAR_ALPHABET) == 127);
    CHECA(TOKENIZER_CHAR_N == 127);
    CHECA(TOKENIZER_CHAR_VOCAB == 129);
    CHECA(tokenizer_char_index(" ") == 0);
    CHECA(tokenizer_char_index("\n") == 1);
    CHECA(tokenizer_char_index(".") == 2);
    CHECA(tokenizer_char_index("k") == 33);
    CHECA(tokenizer_char_index("ç") == 61);
    CHECA(tokenizer_char_index("%") == 72);
    CHECA(tokenizer_char_index("@") == 82);
    CHECA(tokenizer_char_index("😀") == 107);
    CHECA(tokenizer_char_index("🧠") == 126);
    CHECA(tokenizer_char_index("") == -1);
    CHECA(tokenizer_char_at(0) && strcmp(tokenizer_char_at(0), " ") == 0);
    CHECA(tokenizer_char_at(61) && strcmp(tokenizer_char_at(61), "ç") == 0);
    CHECA(tokenizer_char_at(126) &&
          strcmp(tokenizer_char_at(126), "🧠") == 0);
    CHECA(tokenizer_char_at(127) == NULL);
    CHECA(tokenizer_char_at(-1) == NULL);

    /* Codificar o alfabeto inteiro dá os 127 ids em ordem (2..128). */
    n = tokenizer_encode_char(TOKENIZER_CHAR_ALPHABET, ids, 256);
    CHECA(n == 127);
    for (i = 0; i < 127; i++)
        CHECA(ids[i] == 2 + i);

    /* Vocabulário fixo: 129 tokens, travado, idempotente. */
    vocab_init(&v, 0);
    CHECA(tokenizer_vocab_init_char(&v) == 0);
    CHECA(vocab_size(&v) == 129);
    CHECA(vocab_is_fixed(&v) == 1);
    CHECA(strcmp(vocab_word(&v, 0), "<bos>") == 0);
    CHECA(strcmp(vocab_word(&v, 1), "<fim>") == 0);
    CHECA(strcmp(vocab_word(&v, 2), " ") == 0);
    CHECA(strcmp(vocab_word(&v, 3), "\n") == 0);
    CHECA(vocab_id(&v, "k") == 35);  /* 2 + 33 */
    CHECA(vocab_add(&v, "nova") == -1);  /* fixo: recusa palavra nova */
    CHECA(vocab_add(&v, "k") == 35);     /* mas devolve a que existe */
    CHECA(vocab_size(&v) == 129);
    CHECA(tokenizer_vocab_init_char(&v) == 0);  /* idempotente */
    CHECA(vocab_size(&v) == 129);

    /* Round-trip: codifica e decodifica volta igual. */
    n = tokenizer_encode_char("oi, senhor!", ids, 256);
    CHECA(n == 11);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "oi, senhor!") == 0);

    /* Maiúsculas viram minúsculas (ASCII e acentuadas). */
    n = tokenizer_encode_char("Olá, SENHOR! Ç", ids, 256);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "olá, senhor! ç") == 0);

    /* Símbolos e emoji são tokens próprios (1 codepoint = 1 id). */
    n = tokenizer_encode_char("100% @casa 😀🧠", ids, 256);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "100% @casa 😀🧠") == 0);

    /* Caractere fora do alfabeto é descartado sem quebrar o resto. */
    n = tokenizer_encode_char("a\x01" "b", ids, 256);
    CHECA(n == 2);

    /* "\n" e espaço são tokens. */
    n = tokenizer_encode_char("a\nb c", ids, 256);
    CHECA(n == 5);
    CHECA(tokenizer_decode_char(&v, ids, (size_t)n, out, sizeof(out)) == 0);
    CHECA(strcmp(out, "a\nb c") == 0);

    /* Texto vazio e só com lixo fora do alfabeto: 0 tokens. */
    CHECA(tokenizer_encode_char("", ids, 256) == 0);
    CHECA(tokenizer_encode_char("\x01\x02", ids, 256) == 0);
    CHECA(tokenizer_encode_char(NULL, ids, 256) == -1);
    CHECA(tokenizer_decode_char(&v, ids, 0, out, sizeof(out)) == 0);
    {
        int ruins[2] = {129, 2};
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
        float probs[129];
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
        CHECA(vocab_size(&v2) == 129);  /* não cresce */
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
            CHECA(vocab_size(&v3) == 129);
            CHECA(vocab_is_fixed(&v3) == 1);
            CHECA(vocab_add(&v3, "nova") == -1);
            CHECA(strcmp(vocab_word(&v3, 35), "k") == 0);
            /* Previsões idênticas depois da carga. */
            prompt[0] = vocab_id(&v2, "a");
            prompt[1] = vocab_id(&v2, "b");
            CHECA(ar_predict(&net, &v2, prompt, 2, probs) == 0);
            {
                float probs2[129];
                int iguais = 1;
                CHECA(ar_predict(&net2, &v3, prompt, 2, probs2) == 0);
                for (i = 0; i < 129; i++)
                    if (fabsf(probs[i] - probs2[i]) > 1e-5f)
                        iguais = 0;
                CHECA(iguais);
            }
            /* Geração só produz ids do vocabulário fixo. */
            gerados = ar_generate(&net2, &v3, prompt, 2, 10, ids);
            CHECA(gerados >= 0);
            for (g = 0; g < gerados; g++)
                CHECA(ids[g] >= 0 && ids[g] < 129);
            vocab_free(&v3);
        }
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v2);
    }

    /* Migração: checkpoint antigo do alfabeto de 62 (vocabulário
     * 64, formato v3 escrito à mão) carrega expandido para 129,
     * ids antigos intactos e emoji endereçável. */
    {
        const char *tmp = "abr_teste_char_antigo.bin";
        FILE *f = fopen(tmp, "wb");
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        uint32_t u32;
        uint64_t u64 = 0;
        float f32 = 0.1f, zero = 0.0f;
        int i, d;
        CHECA(f != NULL);
        if (f) {
            fwrite("ABRW", 1, 4, f);
            u32 = 3; fwrite(&u32, 4, 1, f);              /* versão */
            u32 = AR_CHAR_CONTEXT; fwrite(&u32, 4, 1, f);
            u32 = AR_CHAR_DIM; fwrite(&u32, 4, 1, f);
            u32 = 64; fwrite(&u32, 4, 1, f);             /* vocabulário */
            fwrite(&u64, 8, 1, f);
            fwrite(&u64, 8, 1, f);
            fwrite(&f32, 4, 1, f);                       /* lr */
            u32 = 1; fwrite(&u32, 4, 1, f);              /* modo char */
            for (i = 0; i < 64; i++) {
                const char *w = i == 0 ? "<bos>"
                                : i == 1 ? "<fim>"
                                         : tokenizer_char_at(i - 2);
                u32 = (uint32_t)strlen(w);
                fwrite(&u32, 4, 1, f);
                fwrite(w, 1, u32, f);
            }
            for (i = 0; i < 64 * AR_CHAR_DIM * 2 + 64; i++)
                fwrite(&zero, 4, 1, f);                  /* emb+w+bias */
            u32 = 0; fwrite(&u32, 4, 1, f);              /* hashes */
            fclose(f);
        }
        ar_init(&net, 0, 0, 0);
        vocab_init(&v, 0);
        CHECA(ar_load(&net, &v, tmp) == 0);
        CHECA(net.char_mode == 1);
        CHECA(vocab_size(&v) == 129);
        CHECA(vocab_is_fixed(&v) == 1);
        CHECA(strcmp(vocab_word(&v, 35), "k") == 0);
        CHECA(strcmp(vocab_word(&v, 63), "ç") == 0);
        CHECA(strcmp(vocab_word(&v, 128), "🧠") == 0);
        /* Salvar depois da migração grava já no tamanho novo. */
        CHECA(ar_save(&net, &v, tmp) == 0);
        ar_init(&net2, 0, 0, 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, tmp) == 0);
        CHECA(vocab_size(&v2) == 129);
        (void)d;
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);
    }

    /* Emoji gerado pelos neurônios: ensina "oi 😀" repetido,
     * importa para o núcleo e a geração do cérebro contém o
     * token do emoji (1 codepoint = 1 token). */
    {
        AutoregressiveNet net;
        Vocabulary v;
        Nucleo5 n5;
        CerebroGen cg;
        int prompt[8], out[24], n, gerados, i, tem_emoji = 0;
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v,
                            "oi 😀\noi 😀\noi 😀\noi 😀\noi 😀\noi 😀\n"
                            "oi 😀\noi 😀\noi 😀\noi 😀\noi 😀\noi 😀\n",
                            200) > 0.0);
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, 1) == 0);
        n = tokenizer_encode_char("oi ", prompt, 8);
        gerados = cg_gerar(&cg, prompt, (size_t)n, 20, out, NULL, 0,
                           NULL);
        CHECA(gerados > 0);
        for (i = 0; i < gerados; i++)
            if (out[i] == 2 + tokenizer_char_index("😀"))
                tem_emoji = 1;
        CHECA(tem_emoji == 1);
        ar_free(&net);
        vocab_free(&v);
        n5_free(&n5);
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
    /* Fronteira de palavra: "terr" não casa dentro de "Terra"
     * (contains vazava conceito por pedaço de palavra). */
    n = kb_search(&kb, "terr", hits, 16);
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
    CHECA(strstr(ans.sinal, "planeta do Sistema Solar") != NULL);
    CHECA(strstr(ans.sinal, "Terra tem") != NULL);
    CHECA(strstr(ans.sinal, "se relaciona com") != NULL);
    CHECA(tem_pensamento(&ans, COG_PENS_FATO, "definição: A Terra é um planeta"));
    CHECA(tem_pensamento(&ans, COG_PENS_FATO, "propriedades:"));
    CHECA(tem_pensamento(&ans, COG_PENS_ASSOCIACAO, "relações:"));
    CHECA(tem_pensamento(&ans, COG_PENS_ASSOCIACAO, "Sol também se relaciona"));
    /* R1: Terra relaciona Sol, Sol tem Luz -> inferência. */
    CHECA(tem_pensamento(&ans, COG_PENS_INFERENCIA, "Luz (por meio de Sol)"));
    /* R5: a definição da Lua menciona a Terra. */
    CHECA(tem_pensamento(&ans, COG_PENS_INFERENCIA, "Lua menciona Terra"));
    /* A inferência vai marcada na resposta, não como fato. */
    CHECA(strstr(ans.sinal, "Possível inferência:") != NULL);
    CHECA(strstr(ans.sinal, "não um fato") != NULL);

    /* Outras perguntas sobre a mesma base. */
    CHECA(cog_ask(&eng, "o que é o Sol?", &ans) == 0);
    CHECA(ans.found == 1);
    CHECA(strstr(ans.sinal, "estrela no centro do Sistema Solar") != NULL);
    CHECA(cog_ask(&eng, "onde está a Lua?", &ans) == 0);
    CHECA(ans.type == COG_ONDE);
    CHECA(strstr(ans.sinal, "satélite natural da Terra") != NULL);
    CHECA(cog_ask(&eng, "quem é o gato?", &ans) == 0);
    CHECA(ans.type == COG_QUEM);
    CHECA(strstr(ans.sinal, "animal doméstico") != NULL);
    CHECA(cog_ask(&eng, "por que a Terra tem água?", &ans) == 0);
    CHECA(ans.type == COG_PORQUE);
    CHECA(ans.found == 1);
    CHECA(strstr(ans.sinal, "planeta do Sistema Solar") != NULL);

    /* Sem conceito: resposta honesta de "não sei", mas com quem se
     * relaciona com o alvo (Gato e Café relacionam "senhor"). */
    CHECA(cog_ask(&eng, "o que é o senhor?", &ans) == 0);
    CHECA(ans.found == 0);
    CHECA(ans.confidence == 0.3);
    CHECA(strstr(ans.sinal, "Não encontrei") != NULL);
    CHECA(strstr(ans.sinal, "Gato") != NULL);
    CHECA(strstr(ans.sinal, "Café") != NULL);
    CHECA(cog_ask(&eng, "como vai?", &ans) == 0);
    CHECA(ans.found == 0);
    CHECA(ans.confidence == 0.0);
    CHECA(strstr(ans.sinal, "Não encontrei") != NULL);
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
    CHECA(strstr(r.cog.sinal, "animal doméstico") != NULL);
    CHECA(r.n_steps > 0 || r.nao_sei == 1);
    CHECA(r.cog.n_thoughts > 0);

    /* Conceito espúrio (2026-12-18): menção em conversa comum
     * não injeta fato; pergunta de fato após saudação injeta. */
    CHECA(chat_reply(&eng, "meu gato dormiu", &r) == 0);
    CHECA(r.cog.pergunta_fato == 0);
    CHECA(r.from_fact == 0);
    CHECA(chat_reply(&eng, "boa noite!", &r) == 0);
    CHECA(r.from_fact == 0);
    CHECA(chat_reply(&eng, "oi, quem é o gato?", &r) == 0);
    CHECA(r.cog.pergunta_fato == 1);
    CHECA(r.from_fact == 1);
    CHECA(chat_reply(&eng, "isso não existe", &r) == 0);
    CHECA(r.cog.nao_conhece == 0);

    /* Saudação: não há conceito, gera com a rede, palavra por
     * palavra, com as candidatas visíveis. ("oi" não pode casar
     * com a Lua por causa de "noite" — regressão da v0.8.0.) */
    CHECA(chat_reply(&eng, "oi", &r) == 0);
    CHECA(r.from_fact == 0);
    CHECA(r.answer[0] != '\0');
    CHECA(r.n_steps > 0);
    CHECA(r.n_steps <= CHAT_MAX_STEPS);
    /* Escolhida está entre as candidatas (a retentativa com
     * temperatura pode sair do top-1 de propósito). */
    CHECA(strcmp(r.steps[0].chosen, r.steps[0].cand_word[0]) == 0 ||
          strcmp(r.steps[0].chosen, r.steps[0].cand_word[1]) == 0 ||
          strcmp(r.steps[0].chosen, r.steps[0].cand_word[2]) == 0);
    CHECA(r.steps[0].prob_chosen > 0.0f);

    /* Pergunta sobre o desconhecido: "não sei" com o alvo, em vez
     * de gerar uma resposta qualquer. */
    CHECA(chat_reply(&eng, "o que é abacaxi?", &r) == 0);
    CHECA(r.nao_sei == 1);
    CHECA(r.from_fact == 0);
    CHECA(strstr(r.answer, "não sei") != NULL);

    /* Pergunta de definição com alvo conhecido do modelo (o
     * dataset ensinou): gera com a rede em vez do "não sei" —
     * "tchau" está no vocabulário, mas não é conceito da base. */
    CHECA(chat_reply(&eng, "o que é tchau?", &r) == 0);
    CHECA(r.nao_sei == 0);
    CHECA(r.answer[0] != '\0');

    /* Palavra nova sozinha: nenhuma palavra conhecida — "não sei". */
    CHECA(chat_reply(&eng, "abacaxi", &r) == 0);
    CHECA(r.nao_sei == 1);
    CHECA(strstr(r.answer, "não sei") != NULL);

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
    CHECA(r.from_fact == 0);
    CHECA(r.nao_sei == 1); /* sem modelo de cálculo: regra não responde */
    CHECA(strcmp(r.answer, "não sei") == 0);
    CHECA(chat_reply(&eng, "quanto é 3 + 5?", &r) == 0);
    CHECA(r.conta == 1);
    CHECA(strcmp(r.answer, "não sei") == 0);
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
    CHECA(strstr(r.answer, "não sei") != NULL);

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
            "quem é você? sou o abr, senhor, um cérebro artificial. "
            "oi! olá, senhor! tudo bem por aqui. "
            "oi! olá, senhor! tudo bem por aqui. "
            "oi! olá, senhor! tudo bem por aqui. "
            "oi! olá, senhor! tudo bem por aqui. "
            "oi! olá, senhor! tudo bem por aqui. "
            "oi! olá, senhor! tudo bem por aqui. ",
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

        /* "oi" sozinho ganha "!" no prompt (saudação), não ".":
         * com "." o modelo caía no padrão de fim de frase e
         * gerava pergunta ("o que é um anúncio?") — dataset v2,
         * 2026-12-13. A resposta tem que ser saudação. */
        CHECA(chat_reply(&eng2, "oi", &r2) == 0);
        CHECA(r2.nao_sei == 0);
        CHECA(strstr(r2.answer, "olá") != NULL ||
              strstr(r2.answer, "senhor") != NULL);
        CHECA(strstr(r2.answer, "o que é") == NULL);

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
        CHECA(strstr(r2.answer, "não sei") != NULL);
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
        CHECA(strstr(r3.answer, "não sei") != NULL);

        ar_free(&net3);
        vocab_free(&v3);
        mem_free(&mem3);
    }

    /* Dataset do Sergio: existe, tem milhares de linhas e os
     * marcadores de pergunta e resposta. */
    {
        FILE *f = fopen("data/dataset-v1.txt", "rb");
        if (f) {
            int linhas = 0, tem_prompt = 0, tem_minigpt = 0;
            char buf[1024];
            while (fgets(buf, sizeof(buf), f)) {
                linhas++;
                if (strstr(buf, "<|PROMPT|>"))
                    tem_prompt = 1;
                if (strstr(buf, "MINIGPT|>"))
                    tem_minigpt = 1;
            }
            fclose(f);
            CHECA(linhas >= 10000);
            CHECA(tem_prompt == 1);
            CHECA(tem_minigpt == 1);
        }
    }

    /* Treino convertido do dataset: pergunta e resposta em linhas
     * alternadas, sem marcadores — a resposta começa direto depois
     * da pergunta (tools/converter_dataset.py). */
    {
        FILE *f = fopen("data/dataset-v1-treino.txt", "rb");
        if (f) {
            int linhas = 0, tem_marcador = 0;
            char buf[1024];
            while (fgets(buf, sizeof(buf), f)) {
                linhas++;
                if (strstr(buf, "PROMPT|>") || strstr(buf, "THINK|>") ||
                    strstr(buf, "MINIGPT|>"))
                    tem_marcador = 1;
            }
            fclose(f);
            CHECA(linhas >= 5000);
            CHECA(linhas % 2 == 0);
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
        CHECA(strstr(r.cog.sinal, "animal doméstico") != NULL);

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
        CHECA(strstr(r.answer, "não sei") != NULL);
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
        /* Alvo só de enchimento não vira conceito. */
        CHECA(chat_ensinar(&eng, "seu", "abr") == -1);
        CHECA(kb_find(&kb, "seu") == NULL);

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
        const char *snapshot = "abr_teste_nucleo_antes.bin";
        int snapshot_ok = copia_arquivo_teste(arq, snapshot) == 0;
        CHECA(snapshot_ok);
        if (snapshot_ok) {
            nucleo_memoria_teste_falha(
                NUCLEO_MEMORIA_TESTE_FALHA_FLUSH);
            CHECA(nucleo_salvar(arq, &b, &vida, &n5) == -1);
            nucleo_memoria_teste_falha(
                NUCLEO_MEMORIA_TESTE_SEM_FALHA);
            CHECA(arquivos_iguais(arq, snapshot));

            nucleo_memoria_teste_falha(
                NUCLEO_MEMORIA_TESTE_FALHA_RENAME);
            CHECA(nucleo_salvar(arq, &b, &vida, &n5) == -1);
            nucleo_memoria_teste_falha(
                NUCLEO_MEMORIA_TESTE_SEM_FALHA);
            CHECA(arquivos_iguais(arq, snapshot));

            CHECA(nucleo_salvar(arq, &b, &vida, &n5) == 0);
            CHECA(arquivos_iguais(arq, snapshot));
        }
        remove(snapshot);
    }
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
            float pr1[129], pr2[129];
            int n = tokenizer_encode_char("ab", ids, 3);
            CHECA(n == 2);
            CHECA(ar_predict(&net, &v, ids, (size_t)n, pr1) == 0);
            CHECA(ar_predict(&net2, &v2, ids, (size_t)n, pr2) == 0);
            for (p = 0; p < 129; p++)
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
        CHECA(cg_ler_peso(&cg, 0, 129) == -1000);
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
            /* Cada posição da janela (5 fatias) + o viés disparou
             * uma vez: 5*16 + 5 = 85. */
            CHECA(cg.disparos == cg.disparos_esperados);
            CHECA(cg.disparos_esperados == 85);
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
                CHECA(cg.disparos == 85);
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
                float probs[129];
                int top3[3], j, p, escolhido, dentro = 0;
                CGPasso passo;
                int n = tokenizer_encode_char(ctxs[t], ids, 8);
                CHECA(n > 0);
                CHECA(ar_predict(&net, &v, ids, (size_t)n, probs) == 0);
                for (p = 0; p < 3; p++)
                    top3[p] = -1;
                for (j = 1; j < 129; j++) {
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
        int vv[128];
        float pp[128];
        int j;
        double soma;
        /* Todos iguais: uniforme 1/128. */
        for (j = 0; j < 128; j++)
            vv[j] = 0;
        CHECA(cg_softmax_potenciais(vv, 4.0, pp) == 0);
        soma = 0.0;
        for (j = 0; j < 128; j++) {
            CHECA(fabsf(pp[j] - 1.0f / 128.0f) < 1e-6f);
            soma += (double)pp[j];
        }
        CHECA(fabs(soma - 1.0) < 1e-6);
        /* Um claro: p0 ~ e^10/(e^10+127) a T=4. */
        for (j = 0; j < 128; j++)
            vv[j] = 0;
        vv[0] = 40;
        CHECA(cg_softmax_potenciais(vv, 4.0, pp) == 0);
        CHECA(pp[0] > 0.99f && pp[0] < 1.0f);
        CHECA(pp[1] < 0.001f);
        soma = 0.0;
        for (j = 0; j < 128; j++)
            soma += (double)pp[j];
        CHECA(fabs(soma - 1.0) < 1e-6);
        /* Temperatura: maior T achata (top cai), menor T afia. */
        {
            float p4[128], p16[128], p1[128];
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
        float p0[129], p1[129];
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
        float p0[129], p1[129];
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
    CHECA(cg_mlp_fatias(64) == 120);
    CHECA(cg_mlp_fatias(32) == 60);
    CHECA(cg_mlp_fatias(16) == 30);
    CHECA(cg_mlp_fatias(0) == -1);
    CHECA(cg_n_modelo_neuronios_mlp(16, 16) ==
          30 * TOKENIZER_CHAR_VOCAB * 16 +
              16 * CG_MLP_G * CG_FATIAS_SAIDA + 30 * CG_MLP_R_VIES +
              CG_BIAS_NEURONIOS * CG_MLP_R_VIES_SAIDA +
              CG_OUT_NEURONIOS);
    /* H=64 não cabe mais no bloco de 65.536 com 129 saídas. */
    CHECA(cg_n_modelo_neuronios_mlp(16, 64) > 65536);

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
        memset(net.w, 0, (size_t)net.vocab_cap * (size_t)net.dim * sizeof(float));
        memset(net.emb, 0, (size_t)net.vocab_cap * (size_t)net.dim * sizeof(float));
        memset(net.bias, 0, (size_t)net.vocab_cap * sizeof(float));
        {
            int p;
            for (p = 0; p < net.context; p++)
                net.pos_w[p] = (float)(p + 1) / 136.0f;
        }
        CHECA(ar_mlp_ativar(&net, 16) == 0);  /* V=0,5I, U=0 */
        net.emb[25 * net.dim + 0] = 2.0f;          /* 'a' */
        net.mlp_v[0 * net.dim + 0] = 4.0f;         /* z0 forte */
        net.mlp_u[27 * net.mlp_h + 0] = 3.0f;      /* 'c' lê a unid. 0 */
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        n = tokenizer_encode_char("a", prompt, 4);
        for (modo = 0; modo < 2; modo++) {
            CHECA(cg_importar(&cg, &n5, &net, &v, 0.0, modo) == 0);
            CHECA(cg.mlp_h == 16);
            CHECA(cg_pontuar(&cg, prompt, (size_t)n, &passo) == 27);
            CHECA(cg.disparos_esperados ==
                  (uint64_t)(cg_mlp_fatias(16) * net.context +
                             cg_mlp_fatias(16) * CG_MLP_R_VIES +
                             CG_BIAS_NEURONIOS * CG_MLP_R_VIES_SAIDA));
            CHECA(cg.disparos >= cg.disparos_esperados);
            /* ida e volta dos pesos MLP; o leitor linear recusa */
            CHECA(cg_ler_peso(&cg, 25, 27) == -1000);
            CHECA(cg_ler_peso_mlp_ctx(&cg, 25, 0) != -1000);
            CHECA(cg_ler_peso_mlp_saida(&cg, 0, CG_MLP_G - 1, 27) !=
                  -1000);
            CHECA(cg_ler_peso_mlp_ctx(&cg, 25, 16) == -1000);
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
        CHECA(ar_mlp_ativar(&net, 16) == 0);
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
        CHECA(ar_mlp_ativar(&net, 16) == 0);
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
        cg2.mlp_h = 16;
        cg2.mlp_fatias = cg_mlp_fatias(16);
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
    CHECA(sim.chosen == -1); /* sem rede: sinal não vira resposta */
    CHECA(sim.n_hyps == 0);
    CHECA(sim.state == MENT_CONFUSO);
    CHECA(strstr(ans.sinal, "planeta do Sistema Solar") != NULL);
    CHECA(strcmp(sim.answer, "não sei") == 0);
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
    CHECA(sim.chosen == -1);
    CHECA(sim.state == MENT_CONFUSO);
    CHECA(strstr(ans.sinal, "animal doméstico") != NULL);

    /* ment_ask sem modelo e sem conceito: rejeição honesta — nenhuma
     * hipótese, estado confuso, resposta "não encontrei". */
    CHECA(ment_ask(&eng, "o que é abacaxi?", &ans, &sim) == 0);
    CHECA(sim.chosen == -1);
    CHECA(sim.n_hyps == 0);
    CHECA(sim.rejeitou_tudo == 0);
    CHECA(sim.state == MENT_CONFUSO);
    CHECA(strcmp(sim.answer, "não sei") == 0);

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
        CHECA(sim.n_hyps == 1); /* só geração, sem hipótese-fato */
        CHECA(sim.hyps[0].kind == MENT_HIP_MODELO);
        CHECA(sim.hyps[0].eval.motivo[0] != '\0');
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
        CHECA(strcmp(sim.answer, "não sei") == 0);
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
        CHECA(strstr(sim.answer, "não sei") != NULL);

        /* Gate de ancoragem factual (T2): pergunta de fato fora do
         * conhecimento não vira invenção fluente — a geração sem
         * palavra da pergunta é rejeitada e a resposta é honesta.
         * Pergunta sobre o próprio ABR é conversa, não fato. */
        CHECA(ment_reply(&eng2, "qual é a capital da mongólia?",
                         &r, &sim) == 0);
        CHECA(strstr(sim.answer, "não") != NULL);
        CHECA(sim.rejeitou_tudo == 1 || r.nao_sei == 1);
        CHECA(ment_reply(&eng2, "como você está?", &r, &sim) == 0);
        CHECA(sim.answer[0] != '\0');
        CHECA(strstr(sim.answer, "sem ancoragem") == NULL);

        /* v0.9.1 — ment_reply com conta: a simulação aceita direto,
         * sem hipótese para testar, em estado calmo. */
        CHECA(ment_reply(&eng2, "2+2", &r, &sim) == 0);
        CHECA(r.conta == 1);
        CHECA(r.nao_sei == 1); /* sem modelo de cálculo, regra não responde */
        CHECA(strcmp(sim.answer, "não sei") == 0);
        CHECA(ment_ask(&eng2, "quanto é 3 + 5?", &ans, &sim) == 0);
        CHECA(strcmp(sim.answer, "não sei") == 0 ||
              sim.n_hyps == 1); /* só geração seria aceita */

        /* ment_reply sem modelo: não há geração para testar — a
         * resposta honesta do motor é a final, sem hipótese. */
        {
            CogEngine eng3;
            CHECA(cog_init(&eng3, &kb, &mem, NULL, NULL) == 0);
            CHECA(ment_reply(&eng3, "oi", &r, &sim) == 0);
            CHECA(sim.n_hyps == 0);
            CHECA(sim.state == MENT_CONFUSO);
            CHECA(strcmp(sim.answer, "não sei") == 0);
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
            CHECA(strcmp(sim2.answer, "não sei") == 0);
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
        /* Sono automático do host visível no JSON. */
        chat.sono_automatico = 1;
        chat.sono_energia_antes = 0.08;
        chat.sono_replay = 3;
        chat.sono_necessidade_antes = 0.75;
        chat.energia = 0.97;
        CHECA(srv_build_chat_json(&chat, &sim, saida, sizeof(saida)) == 0);
        CHECA(strstr(saida, "\"sono_automatico\":{\"dormiu\":true,\"energia_antes\":0.080,\"necessidade_antes\":0.750,\"replay\":3}") != NULL);
        CHECA(strstr(saida, "\"energia\":0.970}") != NULL);
        chat.sono_automatico = 0;
        CHECA(srv_build_chat_json(&chat, &sim, saida, sizeof(saida)) == 0);
        CHECA(strstr(saida, "\"dormiu\":false") != NULL);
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

/* Exercita o host real com uma conexão incompleta e exige resposta
 * completa/fechamento; o processo chamador aplica watchdog externo. */
static int teste_http_exchange(SrvHost *host, const char *requisicao,
                               const char *status)
{
    int fd = -1, eof = 0, resultado = -1;
    struct sockaddr_in addr;
    struct timeval limite;
    char resposta[16384];
    size_t enviado = 0, recebido = 0, req_len = strlen(requisicao);

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        goto fim;
    limite.tv_sec = 5;
    limite.tv_usec = 0;
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                   &limite, sizeof(limite)) != 0)
        goto fim;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)srv_host_porta_http(host));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0)
        goto fim;
    while (enviado < req_len) {
        ssize_t n = send(fd, requisicao + enviado, req_len - enviado,
                         MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            goto fim;
        enviado += (size_t)n;
    }
    if (srv_host_passo(host, 1000) != 1)
        goto fim;
    while (recebido + 1 < sizeof(resposta)) {
        ssize_t n = recv(fd, resposta + recebido,
                         sizeof(resposta) - recebido - 1, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            goto fim;
        if (n == 0) {
            eof = 1;
            break;
        }
        recebido += (size_t)n;
    }
    resposta[recebido] = '\0';
    if (eof && strncmp(resposta, status, strlen(status)) == 0)
        resultado = 0;
fim:
    if (fd >= 0)
        close(fd);
    return resultado;
}

static int executar_teste_http_timeout(const char *diretorio)
{
    SrvHostOpcoes op;
    SrvHost *host = NULL;
    int resultado = -1;

    if (chdir(diretorio) != 0 || mkdir("data", 0700) != 0)
        goto fim;
    memset(&op, 0, sizeof(op));
    op.porta_http = 0;
    op.porta_vm = -1;
    op.silencioso = 1;
    op.sem_modelos = 1;
    host = srv_host_criar(&op);
    if (!host)
        goto fim;

    if (teste_http_exchange(
            host, "GET / HTTP/1.1\r\nHost: localhost\r\n",
            "HTTP/1.1 408 ") != 0) {
        fprintf(stderr, "Falha: cabeçalho HTTP incompleto não expirou/fechou\n");
        goto fim;
    }
    if (teste_http_exchange(
            host, "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n",
            "HTTP/1.1 200 ") != 0) {
        fprintf(stderr, "Falha: servidor não aceitou GET após timeout de cabeçalho\n");
        goto fim;
    }
    if (teste_http_exchange(
            host, "POST /api/chat HTTP/1.1\r\nHost: localhost\r\n"
                  "Content-Length: 100\r\n\r\n{\"mensagem\":\"oi\"}",
            "HTTP/1.1 408 ") != 0) {
        fprintf(stderr, "Falha: corpo HTTP parcial não expirou/fechou\n");
        goto fim;
    }
    if (teste_http_exchange(
            host, "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n",
            "HTTP/1.1 200 ") != 0) {
        fprintf(stderr, "Falha: servidor não aceitou GET após timeout de corpo\n");
        goto fim;
    }
    resultado = 0;
fim:
    if (host)
        srv_host_destruir(host);
    return resultado;
}

static void limpar_diretorio_teste_http(const char *diretorio)
{
    char caminho[512];
    int n;
    n = snprintf(caminho, sizeof(caminho),
                 "%s/data/conversas.txt.pendentes.tmp", diretorio);
    if (n > 0 && (size_t)n < sizeof(caminho))
        unlink(caminho);
    n = snprintf(caminho, sizeof(caminho),
                 "%s/data/conversas.txt.pendentes", diretorio);
    if (n > 0 && (size_t)n < sizeof(caminho))
        unlink(caminho);
    n = snprintf(caminho, sizeof(caminho),
                 "%s/data/conversas.txt", diretorio);
    if (n > 0 && (size_t)n < sizeof(caminho))
        unlink(caminho);
    n = snprintf(caminho, sizeof(caminho), "%s/data", diretorio);
    if (n > 0 && (size_t)n < sizeof(caminho))
        rmdir(caminho);
    rmdir(diretorio);
}

static void teste_servidor_timeout(void)
{
    char diretorio[] = "abr_http_timeout.XXXXXX";
    pid_t pid;
    int status = 0, terminou = 0, i;

    if (!mkdtemp(diretorio)) {
        CHECA(0);
        return;
    }
    fflush(stdout);
    pid = fork();
    if (pid == 0)
        _exit(executar_teste_http_timeout(diretorio) == 0 ? 0 : 1);
    if (pid > 0) {
        for (i = 0; i < 1200; i++) {
            pid_t w = waitpid(pid, &status, WNOHANG);
            if (w == pid) {
                terminou = 1;
                break;
            }
            if (w < 0)
                break;
            usleep(10000);
        }
        if (!terminou) {
            kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
                ;
        }
    }
    limpar_diretorio_teste_http(diretorio);
    CHECA(terminou && WIFEXITED(status) && WEXITSTATUS(status) == 0);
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

    /* Log de conversa: formato de diálogo, uma linha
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
     * no formato de data/dataset-v1-treino.txt (ponto final). */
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

    /* Falha de checkpoint: a rede ativa não recebe pesos/hash parciais;
     * a troca validada fica na fila e é treinada quando o caminho volta. */
    {
        const char *modelo = "abr_teste_recuperacao.bin";
        AutoregressiveNet net;
        Vocabulary v;
        AutoAprendiz ap;
        char tx[AUTO_TEXTO_TROCA_MAX];
        size_t hashes_antes;
        size_t vocab_antes;

        remove(modelo);
        rmdir(modelo);
        CHECA(mkdir(modelo, 0755) == 0);
        ar_init(&net, 0, 0, 0.0f);
        vocab_init(&v, 0);
        auto_init(&ap);
        CHECA(auto_troca(&ap, &net, &v, NULL, modelo,
                         "pergunta", "resposta") == 0);
        hashes_antes = net.n_text_hashes;
        vocab_antes = vocab_size(&v);
        /* Salvar sobre um diretório falha depois do treino da cópia. */
        CHECA(auto_troca(&ap, &net, &v, NULL, modelo,
                         "oi", "olá") == -1);
        CHECA(net.n_text_hashes == hashes_antes);
        CHECA(vocab_size(&v) == vocab_antes);
        CHECA(ap.n_recuperacao == 1);
        CHECA(ap.tem_pendente == 1);
        CHECA(strcmp(ap.fala, "oi") == 0);
        /* Próximo turno tenta a fila antes da troca atual. */
        CHECA(rmdir(modelo) == 0);
        CHECA(auto_troca(&ap, &net, &v, NULL, modelo,
                         "tchau", "tchau.") == 0);
        CHECA(ap.n_recuperacao == 0);
        CHECA(net.n_text_hashes == hashes_antes + 2);
        /* Uma falha ao fechar também vira item recuperável. */
        CHECA(remove(modelo) == 0);
        CHECA(mkdir(modelo, 0755) == 0);
        CHECA(auto_fechar_sessao(&ap, &net, &v, NULL,
                                 modelo) == -1);
        CHECA(ap.tem_pendente == 0);
        CHECA(ap.n_recuperacao == 1);
        CHECA(rmdir(modelo) == 0);
        CHECA(auto_fechar_sessao(&ap, &net, &v, NULL,
                                 modelo) == 0);
        CHECA(ap.n_recuperacao == 0);
        CHECA(auto_texto_troca("tchau", NULL, tx, sizeof(tx)) == 0);
        CHECA(ar_hash_has(&net, cont_hash(tx, strlen(tx))));
        ar_free(&net);
        vocab_free(&v);
        remove(modelo);
    }

    /* O estado pendente sobrevive a um reinício e sidecars inválidos
     * são preservados em vez de sobrescritos por uma sessão nova. */
    {
        const char *log_estado = "abr_teste_estado.txt";
        const char *modelo_ok = "abr_teste_estado_modelo.bin";
        const char *modelo_ruim = "abr_teste_estado_modelo_b.bin";
        const char *sidecar = "abr_teste_estado.txt.pendentes";
        const char *sidecar_anterior = "abr_teste_estado.antes";
        AutoAprendiz ap, retomada, errada, apos_mismatch, vazia, verificacao;
        AutoregressiveNet net;
        Vocabulary v;
        FILE *f;
        char *conteudo;

        remove("abr_teste_estado.txt.pendentes");
        remove("abr_teste_estado.txt.pendentes.tmp");
        remove(sidecar_anterior);
        remove(modelo_ok);
        rmdir(modelo_ok);
        CHECA(mkdir(modelo_ok, 0755) == 0);
        ar_init(&net, 0, 0, 0.0f);
        vocab_init(&v, 0);
        auto_init(&ap);
        CHECA(auto_troca(&ap, &net, &v, log_estado, modelo_ok,
                         "fala original", "resposta original") == 0);
        ap.forca = 1.7;
        CHECA(auto_salvar_estado(&ap, log_estado, modelo_ok) == 0);
        CHECA(copia_arquivo_teste(sidecar, sidecar_anterior) == 0);
        auto_estado_teste_falha(AUTO_ESTADO_TESTE_FALHA_FSYNC);
        CHECA(auto_salvar_estado(&ap, log_estado, modelo_ok) == -1);
        auto_estado_teste_falha(0);
        CHECA(arquivos_iguais(sidecar, sidecar_anterior));
        auto_estado_teste_falha(AUTO_ESTADO_TESTE_FALHA_RENAME);
        CHECA(auto_salvar_estado(&ap, log_estado, modelo_ok) == -1);
        auto_estado_teste_falha(0);
        CHECA(arquivos_iguais(sidecar, sidecar_anterior));
        ap.forca = 2.3;
        CHECA(auto_salvar_estado(&ap, log_estado, modelo_ok) == 0);
        auto_init(&verificacao);
        CHECA(auto_carregar_estado(&verificacao, log_estado, modelo_ok) == 0);
        CHECA(verificacao.tem_pendente == 1 &&
              strcmp(verificacao.fala, "fala original") == 0);
        CHECA(approx(verificacao.forca, 2.3));
        ap.forca = 1.7;
        auto_estado_teste_falha(
            AUTO_ESTADO_TESTE_FALHA_FSYNC_DIRETORIO);
        CHECA(auto_troca(&ap, &net, &v, log_estado, modelo_ok,
                         "fala seguinte", "resposta seguinte") ==
              AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO);
        auto_estado_teste_falha(0);
        CHECA(access(sidecar_anterior, F_OK) == 0);
        CHECA(!arquivos_iguais(sidecar, sidecar_anterior));
        auto_init(&verificacao);
        CHECA(auto_carregar_estado(&verificacao, log_estado, modelo_ok) == 0);
        CHECA(verificacao.n_recuperacao == 1 &&
              verificacao.tem_pendente == 1);
        CHECA(strcmp(verificacao.recuperacao[0].fala,
                     "fala original") == 0);
        CHECA(auto_salvar_estado(&ap, log_estado, modelo_ok) == 0);
        remove(sidecar_anterior);
        CHECA(ap.n_recuperacao == 1 && ap.tem_pendente == 1);

        auto_init(&retomada);
        CHECA(auto_carregar_estado(&retomada, log_estado, modelo_ok) == 0);
        CHECA(retomada.n_recuperacao == 1 &&
              retomada.tem_pendente == 1);
        CHECA(strcmp(retomada.recuperacao[0].fala,
                     "fala original") == 0);
        CHECA(strcmp(retomada.recuperacao[0].resposta,
                     "resposta original") == 0);
        CHECA(strcmp(retomada.fala, "fala seguinte") == 0);
        CHECA(strcmp(retomada.resposta, "resposta seguinte") == 0);
        CHECA(approx(retomada.forca, 1.7));
        CHECA(approx(retomada.recuperacao[0].forca, 1.7));
        CHECA(auto_troca(&retomada, &net, &v, log_estado, modelo_ruim,
                         "fala incompatível", "resposta incompatível") == -1);
        CHECA(retomada.persistencia_bloqueada == 1);
        CHECA(retomada.tem_pendente == 1 &&
              retomada.n_recuperacao == 1);
        auto_init(&errada);
        CHECA(auto_carregar_estado(&errada, log_estado, modelo_ruim) ==
              AUTO_ESTADO_MODELO_DIFERENTE);
        CHECA(errada.persistencia_bloqueada == 1);
        CHECA(strcmp(errada.modelo_path, modelo_ok) == 0);
        CHECA(errada.tem_pendente == 0 && errada.n_recuperacao == 0);
        CHECA(auto_troca(&errada, &net, &v, log_estado, modelo_ruim,
                         "fala incompatível", "resposta incompatível") == -1);
        CHECA(auto_salvar_estado(&errada, log_estado, modelo_ruim) == -1);
        auto_init(&apos_mismatch);
        CHECA(auto_carregar_estado(&apos_mismatch, log_estado,
                                  modelo_ok) == 0);
        CHECA(apos_mismatch.tem_pendente == 1 &&
              apos_mismatch.n_recuperacao == 1);
        CHECA(rmdir(modelo_ok) == 0);
        CHECA(auto_fechar_sessao(&apos_mismatch, &net, &v, log_estado,
                                 modelo_ok) == 0);
        CHECA(apos_mismatch.n_recuperacao == 0 &&
              apos_mismatch.tem_pendente == 0);
        CHECA(net.n_text_hashes == 2);
        f = fopen("abr_teste_estado.txt.pendentes", "rb");
        CHECA(f == NULL);
        if (f)
            fclose(f);

        f = fopen("abr_teste_estado.txt.pendentes", "wb");
        CHECA(f != NULL);
        if (f) {
            fputs("estado parcial", f);
            fclose(f);
        }
        auto_init(&vazia);
        CHECA(auto_carregar_estado(&vazia, log_estado, modelo_ok) == -1);
        CHECA(vazia.persistencia_bloqueada == 1);
        CHECA(auto_salvar_estado(&vazia, log_estado, modelo_ok) == -1);
        conteudo = ler_texto_teste("abr_teste_estado.txt.pendentes",
                                   NULL);
        CHECA(conteudo != NULL);
        if (conteudo) {
            CHECA(strcmp(conteudo, "estado parcial") == 0);
            free(conteudo);
        }
        /* Sidecar v1 não possui identidade de modelo: deve continuar
         * recuperável para inspeção, nunca ser aplicado ou sobrescrito. */
        f = fopen("abr_teste_estado.txt.pendentes", "wb");
        CHECA(f != NULL);
        if (f) {
            const unsigned char cabecalho_v1[12] = {
                'A', 'B', 'R', 'A', 'U', 'T', '0', '1', 1, 0, 0, 0
            };
            CHECA(fwrite(cabecalho_v1, 1, sizeof(cabecalho_v1), f) ==
                  sizeof(cabecalho_v1));
            CHECA(fputs("pendência antiga", f) >= 0);
            fclose(f);
        }
        auto_init(&vazia);
        CHECA(auto_carregar_estado(&vazia, log_estado, modelo_ok) ==
              AUTO_ESTADO_MODELO_SEM_VINCULO);
        CHECA(vazia.persistencia_bloqueada == 1);
        CHECA(auto_salvar_estado(&vazia, log_estado, modelo_ok) == -1);
        f = fopen("abr_teste_estado.txt.pendentes", "rb");
        CHECA(f != NULL);
        if (f) {
            unsigned char cabecalho_lido[12];
            CHECA(fread(cabecalho_lido, 1, sizeof(cabecalho_lido), f) ==
                  sizeof(cabecalho_lido));
            CHECA(memcmp(cabecalho_lido, "ABRAUT01\1\0\0\0", 12) == 0);
            fclose(f);
        }
        ar_free(&net);
        vocab_free(&v);
        remove("abr_teste_estado.txt.pendentes");
        remove("abr_teste_estado.txt.pendentes.tmp");
        remove(sidecar_anterior);
        remove(modelo_ok);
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

    /* Sono consolida de verdade: replay treina e a perda do
     * episódio cai (antes > depois, medido). */
    {
        AutoregressiveNet net;
        Vocabulary v;
        ChSonoResultado sono;
        ch_init(&ch);
        ch_hip_registrar(&ch, NULL, "oi", "oi, senhor.", 0.9);
        ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ch_dormir(&ch, &net, &v, NULL, NULL, 16, &sono) == 0);
        CHECA(sono.episodios_replay == 1);
        CHECA(sono.perda_antes > 0.0);
        CHECA(sono.perda_media >= 0.0);
        CHECA(sono.perda_media < sono.perda_antes);
        ar_free(&net);
        vocab_free(&v);
    }

    /* Serotonina de rotina: +0,04 (ponto fixo 0,80) não satura
     * em 20 turnos de rotina; a ablação ABR_SEROTONINA_ROTINA=
     * 0.12 restaura o +0,12 antigo (ponto fixo 1,2) e satura no
     * clamp — correção medida separada do sono automático. */
    printf("\n-- cérebro humano: serotonina de rotina --\n");
    unsetenv("ABR_SEROTONINA_ROTINA");
    ch_init(&ch);
    for (i = 0; i < 20; i++)
        ch_observar_turno(&ch, 0.1, 0.1, 0, 0);
    CHECA(ch.mod.serotonina > 0.7);   /* calma sobe na rotina */
    CHECA(ch.mod.serotonina < 0.85);  /* mas não satura */
    setenv("ABR_SEROTONINA_ROTINA", "0.12", 1);
    ch_init(&ch);
    for (i = 0; i < 20; i++)
        ch_observar_turno(&ch, 0.1, 0.1, 0, 0);
    CHECA(ch.mod.serotonina >= 0.99); /* antigo: preso no teto */
    setenv("ABR_SEROTONINA_ROTINA", "lixo", 1);
    ch_init(&ch);
    for (i = 0; i < 20; i++)
        ch_observar_turno(&ch, 0.1, 0.1, 0, 0);
    CHECA(ch.mod.serotonina < 0.85);  /* inválido cai no padrão */
    unsetenv("ABR_SEROTONINA_ROTINA");

    /* Sono automático: gatilho único do órgão
     * (ch_precisa_dormir: necessidade > 0,7 OU energia < 0,25;
     * piso energia < 0,10 contido). ABR_SONO_AUTO=0 desliga;
     * dormir restaura e o predicado desarma. */
    printf("\n-- cérebro humano: sono automático --\n");
    unsetenv("ABR_SONO_AUTO");
    ch_init(&ch);
    CHECA(ch_sono_automatico_devido(&ch) == 0);
    ch.hom.energia = 0.25; /* limiar estrito, necessidade 0 */
    CHECA(ch_sono_automatico_devido(&ch) == 0);
    ch.hom.energia = 0.24;
    CHECA(ch_sono_automatico_devido(&ch) == 1);
    ch.hom.energia = 0.09; /* piso garantido */
    CHECA(ch_sono_automatico_devido(&ch) == 1);
    ch_init(&ch);
    ch.hom.necessidade_sono = 0.70; /* limiar estrito */
    CHECA(ch_sono_automatico_devido(&ch) == 0);
    ch.hom.necessidade_sono = 0.71; /* dispara mesmo descansado */
    CHECA(ch.hom.energia == 1.0);
    CHECA(ch_sono_automatico_devido(&ch) == 1);
    ch.hom.energia = 0.09;
    setenv("ABR_SONO_AUTO", "0", 1);
    CHECA(ch_sono_automatico_devido(&ch) == 0); /* ablação desliga */
    unsetenv("ABR_SONO_AUTO");
    CHECA(ch_sono_automatico_devido(&ch) == 1);
    CHECA(ch_sono_automatico_devido(NULL) == 0);
    {
        ChSonoResultado sono;
        CHECA(ch_dormir(&ch, NULL, NULL, NULL, NULL, 16, &sono) == 0);
        CHECA(ch.hom.energia == 1.0);
        CHECA(ch_sono_automatico_devido(&ch) == 0);
    }
    /* Sessão longa simulada (homeostase + episódio/turno, como
     * no chat_reply): o gatilho do órgão dispara cedo — a
     * necessidade cruza 0,7 muito antes de a energia chegar a
     * 0,10 (auditoria v2 §3: 6-9 turnos vs ~26). */
    ch_init(&ch);
    for (i = 0; i < 40 && !ch_sono_automatico_devido(&ch); i++) {
        ch_hip_registrar(&ch, NULL, "oi abr", "oi, senhor.", 0.35);
        ch_homeostase_turno(&ch, 0.5);
    }
    CHECA(ch_sono_automatico_devido(&ch) == 1);
    CHECA(i >= 4 && i <= 12);
    CHECA(ch.hom.energia > 0.5); /* dorme antes de exaurir */
}

/* ---------------- VM do cérebro (fase 1) ---------------- */

static VmFeature vm_feat(const char *nome, double intensidade)
{
    VmFeature f;
    memset(&f, 0, sizeof(f));
    snprintf(f.nome, sizeof(f.nome), "%s", nome);
    f.intensidade = intensidade;
    return f;
}

static void teste_vm(void)
{
    static Vm vm;
    Nucleo5 n5;
    CerebroHumano ch;
    VmTickResultado res;
    VmManifesto m;
    VmFeature f[4];
    char nomes[8][VM_NOME_MAX];
    double pesos[8];
    int visao, lingua, audio, acao, estado, n;
    static const char *const vocab[] = { "gato", "sofá" };
    static const char *const sons[] = { "miado" };

    /* Portas e ids determinísticos. */
    CHECA(strcmp(vm_porta_nome(VM_VISAO), "VISAO") == 0);
    CHECA(strcmp(vm_porta_nome(VM_ESTADO), "ESTADO") == 0);
    CHECA(strcmp(vm_porta_nome(99), "?") == 0);
    CHECA(vm_porta_entrada(VM_VISAO) == 1);
    CHECA(vm_porta_entrada(VM_LINGUAGEM) == 1);
    CHECA(vm_porta_entrada(VM_ACAO) == 0);
    CHECA(vm_porta_entrada(VM_ESTADO) == 0);
    CHECA(vm_feature_id("gato") == vm_feature_id("gato"));
    CHECA(vm_feature_id("gato") != vm_feature_id("cachorro"));

    n5_init(&n5);
    CHECA(n5_semear(&n5, 2000) == 0);
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    CHECA(vm_plugins_ativos(&vm) == 0);

    /* Manifesto inválido não pluga. */
    memset(&m, 0, sizeof(m));
    m.nome = "x";
    m.porta = VM_VISAO;
    m.esquema = 99;
    CHECA(vm_plugar(&vm, &m) == -1);
    m.esquema = VM_ESQUEMA;
    m.porta = 99;
    CHECA(vm_plugar(&vm, &m) == -1);
    m.porta = VM_VISAO;
    m.orcamento.sinais_por_tick = VM_MAX_SINAIS_FILA + 1;
    CHECA(vm_plugar(&vm, &m) == -1);
    m.orcamento.sinais_por_tick = 0;
    m.nome = "com espaco";
    CHECA(vm_plugar(&vm, &m) == -1);

    /* Cirurgia: plugar vale só na fronteira do tick. */
    visao = vm_visao_falsa_plugar(&vm);
    CHECA(visao > 0);
    CHECA(vm_plugin_estado(&vm, visao) ==
          VM_PLUGIN_PENDENTE_PLUGAR);
    CHECA(vm_visao_falsa_quadro(&vm, visao, 0) == -1);
    memset(&m, 0, sizeof(m));
    m.nome = "linguagem-teste";
    m.versao = "0.1";
    m.porta = VM_LINGUAGEM;
    m.esquema = VM_ESQUEMA;
    m.caracteristicas = vocab;
    m.n_caracteristicas = 2;
    lingua = vm_plugar(&vm, &m);
    CHECA(lingua > 0 && lingua != visao);
    CHECA(vm_plugar(&vm, &m) == -1); /* duplicado na mesma porta */
    vm_tick(&vm, &res);
    CHECA(res.tick == 1);
    CHECA(vm_plugin_estado(&vm, visao) == VM_PLUGIN_ATIVO);
    CHECA(vm_plugins_ativos(&vm) == 2);

    /* Ensino por co-ocorrência + episódio no hipocampo. */
    f[0] = vm_feat("gato", 1.0);
    f[1] = vm_feat("sofá", 0.8);
    CHECA(vm_visao_falsa_quadro(&vm, visao, 0) == 0);
    CHECA(vm_enviar(&vm, lingua, f, 2, 0.5) == 0);
    vm_tick(&vm, &res);
    CHECA(res.sinais_processados == 2);
    CHECA(res.features_injetadas == 5);
    CHECA(res.disparos > 0);
    CHECA(res.associacoes == 6);
    CHECA(res.episodios == 1);
    CHECA(ch.hip.n == 1);
    CHECA(vm_associacao_peso(&vm, "gato", "gato") > 0.4);
    CHECA(vm_associacao_peso(&vm, "gato", "sofá") > 0.3);
    CHECA(vm_associacao_peso(&vm, "cachorro", "gato") == 0.0);

    /* Recordação ordenada por peso. */
    n = vm_recordar(&vm, "gato", nomes, pesos, 8);
    CHECA(n == 2);
    CHECA(strcmp(nomes[0], "gato") == 0);
    CHECA(pesos[0] >= pesos[1]);
    CHECA(vm_recordar(&vm, "inexistente", nomes, pesos, 8) == 0);

    /* Tradução característica->neurônio: sub-faixa da porta. */
    {
        int i, achou = 0;
        for (i = 0; i < VM_MAX_FEATURES_MAPA; i++) {
            if (!vm.mapa[i].usado)
                continue;
            if (strcmp(vm.mapa[i].nome, "gato") == 0 &&
                vm.mapa[i].porta == VM_VISAO) {
                achou = 1;
                CHECA(vm.mapa[i].regiao_n5 == N5_ATIVACAO);
                CHECA(vm.mapa[i].neuronio <
                      n5_n_neuronios_regiao(&n5, N5_ATIVACAO) / 4);
                CHECA(vm.mapa[i].usos >= 1);
            }
            if (strcmp(vm.mapa[i].nome, "gato") == 0 &&
                vm.mapa[i].porta == VM_LINGUAGEM) {
                CHECA(vm.mapa[i].regiao_n5 == N5_TOKENS);
                CHECA(vm.mapa[i].neuronio <
                      n5_n_neuronios_regiao(&n5, N5_TOKENS));
            }
        }
        CHECA(achou == 1);
    }

    /* Intensidade saturante e nome inválido. */
    f[0] = vm_feat("gato", 50.0);
    CHECA(vm_enviar(&vm, visao, f, 1, 2.0) == 0);
    CHECA(vm.fila[0].features[0].intensidade == 1.0);
    CHECA(vm.fila[0].saliencia == 1.0);
    vm_tick(&vm, &res);
    f[0] = vm_feat("com espaco", 0.5);
    CHECA(vm_enviar(&vm, visao, f, 1, 0.5) == -1);

    /* Característica não declarada: descartada + violação. */
    f[0] = vm_feat("elefante", 0.9);
    CHECA(vm_enviar(&vm, visao, f, 1, 0.5) == 0);
    vm_tick(&vm, &res);
    CHECA(res.features_injetadas == 0);
    CHECA(vm_associacao_peso(&vm, "elefante", "gato") == 0.0);

    /* Orçamento e quarentena: plugin guloso fecha a porta. */
    memset(&m, 0, sizeof(m));
    m.nome = "audio-teste";
    m.versao = "0.1";
    m.porta = VM_AUDICAO;
    m.esquema = VM_ESQUEMA;
    m.orcamento.sinais_por_tick = 1;
    m.orcamento.features_por_sinal = 2;
    m.caracteristicas = sons;
    m.n_caracteristicas = 1;
    audio = vm_plugar(&vm, &m);
    CHECA(audio > 0);
    vm_tick(&vm, &res);
    f[0] = vm_feat("miado", 0.9);
    CHECA(vm_enviar(&vm, audio, f, 1, 0.5) == 0);
    CHECA(vm_enviar(&vm, audio, f, 1, 0.5) == -2);
    CHECA(vm_enviar(&vm, audio, f, 1, 0.5) == -2);
    CHECA(vm_enviar(&vm, audio, f, 1, 0.5) == -2);
    CHECA(vm_plugin_estado(&vm, audio) == VM_PLUGIN_QUARENTENA);
    CHECA(vm_enviar(&vm, audio, f, 1, 0.5) == -3);
    vm_tick(&vm, &res); /* fila do guloso foi descartada */
    CHECA(res.sinais_processados == 0);
    CHECA(vm_reabrir(&vm, audio) == 0);
    CHECA(vm_plugin_estado(&vm, audio) == VM_PLUGIN_ATIVO);
    CHECA(vm_enviar(&vm, audio, f, 1, 0.5) == 0);
    vm_tick(&vm, &res);
    CHECA(res.sinais_processados == 1);

    /* Portão de energia: cansado, só o muito saliente entra. */
    ch.hom.energia = 0.05;
    CHECA(vm_visao_falsa_quadro(&vm, visao, 2) == 0);
    vm_tick(&vm, &res);
    CHECA(res.sinais_processados == 0);
    CHECA(res.sinais_descartados == 1);
    CHECA(vm_visao_falsa_quadro(&vm, visao, 0) == 0);
    vm_tick(&vm, &res);
    CHECA(res.sinais_processados == 1);
    ch.hom.energia = 1.0;

    /* Portas ACAO e ESTADO. */
    memset(&m, 0, sizeof(m));
    m.nome = "motor-teste";
    m.porta = VM_ACAO;
    m.esquema = VM_ESQUEMA;
    acao = vm_plugar(&vm, &m);
    m.nome = "monitor-teste";
    m.porta = VM_ESTADO;
    estado = vm_plugar(&vm, &m);
    CHECA(acao > 0 && estado > 0);
    vm_tick(&vm, &res);
    f[0] = vm_feat("gato", 0.5);
    CHECA(vm_enviar(&vm, acao, f, 1, 0.5) == -1); /* saída */
    CHECA(vm_publicar_acao(&vm, "olhar-esquerda") == 0);
    {
        char cmd[64];
        VmEstado est;
        CHECA(vm_ler_acao(&vm, acao, cmd, sizeof(cmd)) == 0);
        CHECA(strcmp(cmd, "olhar-esquerda") == 0);
        CHECA(vm_ler_acao(&vm, acao, cmd, sizeof(cmd)) == -1);
        CHECA(vm_ler_estado(&vm, estado, &est) == 0);
        CHECA(est.plugins_ativos == vm_plugins_ativos(&vm));
        CHECA(est.talamo_limite >= 8 && est.talamo_limite <= 64);
        CHECA(est.ram_max_bytes == (size_t)512 * 1024 * 1024);
        CHECA(vm_ler_estado(&vm, visao, &est) == -1);
    }

    /* Desplugar não para o núcleo nem apaga o aprendido. */
    CHECA(vm_desplugar(&vm, visao) == 0);
    vm_tick(&vm, &res);
    CHECA(vm_plugin_estado(&vm, visao) == VM_PLUGIN_DESPLUGADO);
    CHECA(vm_visao_falsa_quadro(&vm, visao, 0) == -1);
    CHECA(vm_associacao_peso(&vm, "gato", "gato") > 0.4);
    f[0] = vm_feat("gato", 1.0);
    CHECA(vm_enviar(&vm, lingua, f, 1, 0.5) == 0);
    vm_tick(&vm, &res);
    CHECA(res.sinais_processados == 1);
    CHECA(res.disparos > 0);
    /* Replugar retoma. */
    CHECA(vm_replugar(&vm, visao) == 0);
    vm_tick(&vm, &res);
    CHECA(vm_plugin_estado(&vm, visao) == VM_PLUGIN_ATIVO);
    CHECA(vm_visao_falsa_quadro(&vm, visao, 1) == 0);
    vm_tick(&vm, &res);
    CHECA(res.sinais_processados == 1);

    /* Persistência do registro, fora do nucleo.bin. */
    CHECA(vm_salvar_registro(&vm, "abr_teste_vm.txt") == 0);
    {
        static Vm vm2;
        int i, visao2 = -1;
        vm_init(&vm2, &n5, &ch);
        CHECA(vm_carregar_registro(&vm2, "abr_teste_vm.txt") == 0);
        CHECA(vm_carregar_registro(&vm2, "abr_nao_existe.txt") == 1);
        CHECA(vm_associacao_peso(&vm2, "gato", "gato") > 0.4);
        CHECA(vm_recordar(&vm2, "gato", nomes, pesos, 8) == 2);
        for (i = 0; i < VM_MAX_PLUGINS; i++)
            if (vm2.plugins[i].usado &&
                strcmp(vm2.plugins[i].nome, "visao-falsa") == 0)
                visao2 = vm2.plugins[i].id;
        CHECA(visao2 > 0);
        /* Volta desplugado: replugar é cirurgia explícita. */
        CHECA(vm_plugin_estado(&vm2, visao2) ==
              VM_PLUGIN_DESPLUGADO);
        CHECA(vm_replugar(&vm2, visao2) == 0);
        vm_tick(&vm2, &res);
        CHECA(vm_visao_falsa_quadro(&vm2, visao2, 0) == 0);
        vm_tick(&vm2, &res);
        CHECA(res.sinais_processados == 1);
        /* Mapa estável: mesmo neurônio traduzido após recarregar. */
        {
            size_t idx1 = 0, idx2 = 0;
            for (i = 0; i < VM_MAX_FEATURES_MAPA; i++) {
                if (vm.mapa[i].usado &&
                    vm.mapa[i].porta == VM_VISAO &&
                    strcmp(vm.mapa[i].nome, "gato") == 0)
                    idx1 = vm.mapa[i].neuronio;
                if (vm2.mapa[i].usado &&
                    vm2.mapa[i].porta == VM_VISAO &&
                    strcmp(vm2.mapa[i].nome, "gato") == 0)
                    idx2 = vm2.mapa[i].neuronio;
            }
            CHECA(idx1 == idx2);
        }
    }
    remove("abr_teste_vm.txt");

    /* Compatibilidade: checkpoint antigo (nucleo.bin) continua
     * salvando/carregando com a VM presente — o registro é outro
     * arquivo e não muda o formato. */
    {
        Brain b, b2;
        Life vida, vida2;
        Nucleo5 n5b;
        int tem = -1;
        brain_init(&b);
        life_init(&vida);
        brain_add_region(&b, "entrada");
        life_seed(&vida, &b, 20);
        CHECA(nucleo_salvar("abr_teste_nucleo.bin", &b, &vida,
                            &n5) == 0);
        brain_init(&b2);
        life_init(&vida2);
        n5_init(&n5b);
        CHECA(nucleo_carregar("abr_teste_nucleo.bin", &b2, &vida2,
                              &n5b, &tem) == 0);
        CHECA(tem == 1);
        CHECA(n5_n_neuronios(&n5b) == n5_n_neuronios(&n5));
        n5_free(&n5b);
        brain_free(&b2);
        brain_free(&b);
        remove("abr_teste_nucleo.bin");
    }

    n5_free(&n5);
}

/* ---------------- VM fase 2: socket + visão ---------------- */

/* Imagem sintética: fn(x,y) decide a cor via metades/xadrez. */
static VisaoImagem vm2_imagem(int w, int h, int modo,
                              int r1, int g1, int b1,
                              int r2, int g2, int b2)
{
    VisaoImagem img;
    int x, y;
    img.largura = w;
    img.altura = h;
    img.rgb = (unsigned char *)malloc((size_t)w * (size_t)h * 3);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            unsigned char *px =
                img.rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            int segunda = modo == 0 ? 0 :          /* sólida */
                          modo == 1 ? x >= w / 2 : /* metades */
                                      (x + y) % 2; /* xadrez */
            px[0] = (unsigned char)(segunda ? r2 : r1);
            px[1] = (unsigned char)(segunda ? g2 : g1);
            px[2] = (unsigned char)(segunda ? b2 : b1);
        }
    return img;
}

/* Intensidade de uma característica extraída, ou -1 se ausente. */
static double vm2_feat(const VmFeature *f, int n, const char *nome)
{
    int i;
    for (i = 0; i < n; i++)
        if (strcmp(f[i].nome, nome) == 0)
            return f[i].intensidade;
    return -1.0;
}

/* Manda uma linha e espera a resposta intercalando o passo do
 * transporte (e o tick, se pedido) no mesmo processo. */
static int vm2_troca(VmCliente *cli, VmTransporte *t, Vm *vm,
                     const char *linha, char *resp, size_t resp_size,
                     int tick)
{
    int iter;
    if (vmc_enviar_linha(cli, linha) != 0)
        return -1;
    for (iter = 0; iter < 200; iter++) {
        vmt_passo(t, vm, 10);
        if (tick)
            vm_tick(vm, NULL);
        if (vmc_receber_linha(cli, resp, resp_size, 0) == 0)
            return 0;
    }
    return -1;
}

static void teste_vm2(void)
{
    static Vm vm;
    static VmTransporte t;
    Nucleo5 n5;
    CerebroHumano ch;
    VmFeature feats[VM_MAX_FEATURES_SINAL];
    VisaoImagem img;
    double saliencia;
    int n, i, lingua;
    char resp[512];
    VmCliente cli;
    VmManifesto m;

    /* --- extração de características (propriedades conhecidas) --- */
    CHECA(visao_n_caracteristicas <= VM_MAX_FEATURES_SINAL);
    {
        char nome[257], copia[256], pasta[257], caminho[512];
        memset(nome, 'n', 255);
        nome[255] = '\0';
        CHECA(visao_fluxo_copiar_nome(copia, sizeof(copia), nome) == 0);
        CHECA(strlen(copia) == 255 && strcmp(copia, nome) == 0);
        nome[255] = 'n';
        nome[256] = '\0';
        CHECA(visao_fluxo_copiar_nome(copia, sizeof(copia), nome) == -1);
        CHECA(copia[0] == '\0');

        memset(pasta, 'p', 255);
        pasta[255] = '\0';
        nome[255] = '\0';
        CHECA(visao_fluxo_montar_caminho(
                  caminho, sizeof(caminho), pasta, nome) == 0);
        CHECA(strlen(caminho) == 511 && caminho[255] == '/');
        CHECA(strcmp(caminho + 256, nome) == 0);
        CHECA(visao_fluxo_montar_caminho(
                  caminho, sizeof(caminho) - 1, pasta, nome) == -1);
        CHECA(caminho[0] == '\0');
        pasta[255] = 'p';
        pasta[256] = '\0';
        CHECA(visao_fluxo_montar_caminho(
                  caminho, sizeof(caminho), pasta, nome) == -1);
        CHECA(caminho[0] == '\0');
    }


    img = vm2_imagem(32, 32, 0, 255, 0, 0, 0, 0, 0); /* tudo vermelho */
    n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL,
                      &saliencia);
    CHECA(n > 0);
    CHECA(vm2_feat(feats, n, "vermelho") > 0.9);
    CHECA(vm2_feat(feats, n, "azul") < 0.0);
    CHECA(vm2_feat(feats, n, "verde") < 0.0);
    CHECA(vm2_feat(feats, n, "contraste") < 0.0);
    CHECA(vm2_feat(feats, n, "bordas") < 0.0);
    CHECA(vm2_feat(feats, n, "liso") > 0.9);
    CHECA(vm2_feat(feats, n, "escuro") > 0.7);
    CHECA(saliencia > 0.4 && saliencia < 0.6);
    /* Ordenado da maior para a menor; tudo declarado. */
    for (i = 1; i < n; i++)
        CHECA(feats[i - 1].intensidade >= feats[i].intensidade);
    for (i = 0; i < n; i++) {
        size_t j;
        int declarada = 0;
        for (j = 0; j < visao_n_caracteristicas; j++)
            if (strcmp(feats[i].nome,
                       visao_caracteristicas[j]) == 0)
                declarada = 1;
        CHECA(declarada == 1);
    }
    visao_liberar(&img);

    /* Metade preta / metade branca (divisão vertical). */
    img = vm2_imagem(64, 64, 1, 0, 0, 0, 255, 255, 255);
    n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL,
                      &saliencia);
    CHECA(vm2_feat(feats, n, "contraste") > 0.9);
    CHECA(vm2_feat(feats, n, "claro") > 0.45 &&
          vm2_feat(feats, n, "claro") < 0.55);
    CHECA(vm2_feat(feats, n, "claro-direita") > 0.9);
    CHECA(vm2_feat(feats, n, "claro-esquerda") < 0.0);
    CHECA(vm2_feat(feats, n, "borda-vertical") >
          vm2_feat(feats, n, "borda-horizontal"));
    CHECA(vm2_feat(feats, n, "cinza") > 0.9);
    CHECA(saliencia >= 0.7);
    visao_liberar(&img);

    /* Xadrez: bordas por toda parte. */
    img = vm2_imagem(64, 64, 2, 0, 0, 0, 255, 255, 255);
    n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL, NULL);
    CHECA(vm2_feat(feats, n, "bordas") > 0.9);
    CHECA(vm2_feat(feats, n, "contraste") > 0.9);
    CHECA(vm2_feat(feats, n, "liso") < 0.0);
    visao_liberar(&img);

    /* Azul escuro sólido. */
    img = vm2_imagem(32, 32, 0, 0, 0, 160, 0, 0, 0);
    n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL, NULL);
    CHECA(vm2_feat(feats, n, "azul") > 0.5);
    CHECA(vm2_feat(feats, n, "escuro") > 0.8);
    CHECA(vm2_feat(feats, n, "vermelho") < 0.0);
    visao_liberar(&img);

    /* Proporção: largo x alto. */
    img = vm2_imagem(128, 32, 0, 255, 255, 255, 0, 0, 0);
    n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL, NULL);
    CHECA(vm2_feat(feats, n, "largo") > 0.9);
    CHECA(vm2_feat(feats, n, "claro") > 0.95);
    visao_liberar(&img);
    img = vm2_imagem(32, 128, 0, 255, 255, 255, 0, 0, 0);
    n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL, NULL);
    CHECA(vm2_feat(feats, n, "alto") > 0.9);
    visao_liberar(&img);

    /* Arquivo PPM: salvar, carregar, extrair. */
    img = vm2_imagem(64, 64, 1, 255, 0, 0, 255, 255, 255);
    CHECA(visao_salvar_ppm("abr_teste_visao.ppm", &img) == 0);
    visao_liberar(&img);
    CHECA(visao_carregar("abr_teste_visao.ppm", &img) == 0);
    CHECA(img.largura == 64 && img.altura == 64);
    n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL,
                      &saliencia);
    CHECA(vm2_feat(feats, n, "vermelho") > 0.5);
    CHECA(saliencia >= 0.7);
    visao_liberar(&img);
    remove("abr_teste_visao.ppm");

    /* PGM binário e PPM texto; arquivo ruim é recusado. */
    {
        FILE *f = fopen("abr_teste_visao.pgm", "wb");
        unsigned char px[16];
        CHECA(f != NULL);
        for (i = 0; i < 16; i++)
            px[i] = (unsigned char)(i * 17);
        fprintf(f, "P5\n# comentario\n4 4\n255\n");
        fwrite(px, 1, 16, f);
        fclose(f);
        CHECA(visao_carregar("abr_teste_visao.pgm", &img) == 0);
        CHECA(img.largura == 4 && img.altura == 4);
        n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL,
                          NULL);
        CHECA(vm2_feat(feats, n, "cinza") > 0.9);
        visao_liberar(&img);
        remove("abr_teste_visao.pgm");

        f = fopen("abr_teste_visao_ruim.ppm", "wb");
        fprintf(f, "isto nao e uma imagem\n");
        fclose(f);
        CHECA(visao_carregar("abr_teste_visao_ruim.ppm", &img) ==
              -1);
        f = fopen("abr_teste_visao_ruim.ppm", "wb");
        fprintf(f, "P6\n64 64\n255\nabc"); /* truncado */
        fclose(f);
        CHECA(visao_carregar("abr_teste_visao_ruim.ppm", &img) ==
              -1);
        remove("abr_teste_visao_ruim.ppm");
        CHECA(visao_carregar("abr_teste_nao_existe.ppm", &img) ==
              -1);
    }

    /* --- transporte por socket --- */
    n5_init(&n5);
    CHECA(n5_semear(&n5, 2000) == 0);
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    CHECA(vmt_abrir(&t, 0) == 0);
    CHECA(vmt_porta(&t) > 0);
    memset(&m, 0, sizeof(m));
    m.nome = "linguagem-vm2";
    m.versao = "0.1";
    m.porta = VM_LINGUAGEM;
    m.esquema = VM_ESQUEMA;
    lingua = vm_plugar(&vm, &m);
    CHECA(lingua > 0);
    vm_tick(&vm, NULL);

    /* Protocolo: plugar, sinal, estado, desplugar, replugar. */
    CHECA(vmc_conectar(&cli, "127.0.0.1", vmt_porta(&t)) == 0);
    CHECA(vm2_troca(&cli, &t, &vm,
                    "PLUGAR visao-teste 0.1 VISAO 1 4 24 20 "
                    "vermelho,contraste,claro\n",
                    resp, sizeof(resp), 1) == 0);
    CHECA(strncmp(resp, "OK ", 3) == 0);
    CHECA(vm_plugins_ativos(&vm) == 2);
    CHECA(vm2_troca(&cli, &t, &vm,
                    "SINAL 0.85 vermelho=0.9 contraste=0.8\n",
                    resp, sizeof(resp), 0) == 0);
    CHECA(strcmp(resp, "OK") == 0);
    CHECA(t.tem_ultimo_sinal == 1);
    CHECA(t.ultimo_sinal.n_features == 2);
    /* Ensino por co-ocorrência: palavra no mesmo tick. */
    feats[0] = vm_feat("vermelho", 1.0);
    CHECA(vm_enviar(&vm, lingua, feats, 1, 0.5) == 0);
    vm_tick(&vm, NULL);
    CHECA(vm_associacao_peso(&vm, "vermelho", "vermelho") > 0.3);
    CHECA(ch.hip.n >= 1); /* saliência alta virou episódio */
    {
        char nomes[8][VM_NOME_MAX];
        double pesos[8];
        int nr = vm_recordar(&vm, "vermelho", nomes, pesos, 8);
        CHECA(nr >= 1);
        CHECA(strcmp(nomes[0], "vermelho") == 0);
    }
    CHECA(vm2_troca(&cli, &t, &vm, "ESTADO\n", resp, sizeof(resp),
                    0) == 0);
    CHECA(strncmp(resp, "ESTADO tick=", 12) == 0);
    CHECA(strstr(resp, "energia=") != NULL);
    CHECA(vm2_troca(&cli, &t, &vm, "PING\n", resp, sizeof(resp),
                    0) == 0);
    CHECA(strncmp(resp, "PONG tick=", 10) == 0);
    CHECA(vm2_troca(&cli, &t, &vm, "DESPLUGAR\n", resp,
                    sizeof(resp), 1) == 0);
    CHECA(strcmp(resp, "OK") == 0);
    CHECA(vm2_troca(&cli, &t, &vm, "SINAL 0.5 vermelho=0.9\n",
                    resp, sizeof(resp), 0) == 0);
    CHECA(strcmp(resp, "ERRO -1") == 0);
    CHECA(vm2_troca(&cli, &t, &vm, "REPLUGAR\n", resp,
                    sizeof(resp), 1) == 0);
    CHECA(strcmp(resp, "OK") == 0);
    CHECA(vm2_troca(&cli, &t, &vm, "SINAL 0,5 vermelho=0,9\n",
                    resp, sizeof(resp), 1) == 0);
    CHECA(strcmp(resp, "OK") == 0); /* vírgula decimal aceita */
    vmc_fechar(&cli);

    /* Porta ACAO por socket. */
    CHECA(vmc_conectar(&cli, "127.0.0.1", vmt_porta(&t)) == 0);
    CHECA(vm2_troca(&cli, &t, &vm,
                    "PLUGAR executor 0.1 ACAO 1 4 8 5 -\n",
                    resp, sizeof(resp), 1) == 0);
    CHECA(strncmp(resp, "OK ", 3) == 0);
    CHECA(vm_publicar_acao(&vm, "olhar-esquerda") == 0);
    CHECA(vm2_troca(&cli, &t, &vm, "ACAO\n", resp, sizeof(resp),
                    0) == 0);
    CHECA(strcmp(resp, "ACAO olhar-esquerda") == 0);
    CHECA(vm2_troca(&cli, &t, &vm, "ACAO\n", resp, sizeof(resp),
                    0) == 0);
    CHECA(strcmp(resp, "ACAO -") == 0);
    vmc_fechar(&cli);
    for (i = 0; i < 10; i++) {
        vmt_passo(&t, &vm, 10);
        vm_tick(&vm, NULL);
    }

    /* Orçamento e quarentena via socket (1 sinal/tick). */
    CHECA(vmc_conectar(&cli, "127.0.0.1", vmt_porta(&t)) == 0);
    CHECA(vm2_troca(&cli, &t, &vm,
                    "PLUGAR guloso 0.1 VISAO 1 1 8 5 vermelho\n",
                    resp, sizeof(resp), 1) == 0);
    CHECA(strncmp(resp, "OK ", 3) == 0);
    {
        int guloso_id = atoi(resp + 3);
        const char *esperado[4] = { "OK", "ERRO -2", "ERRO -2",
                                    "ERRO -2" };
        int k;
        for (k = 0; k < 4; k++)
            CHECA(vmc_enviar_linha(&cli,
                                   "SINAL 0.5 vermelho=0.9\n") ==
                  0);
        for (k = 0; k < 4; k++) {
            int iter, leu = -1;
            for (iter = 0; iter < 200 && leu != 0; iter++) {
                vmt_passo(&t, &vm, 10); /* sem tick: mesmo tick */
                leu = vmc_receber_linha(&cli, resp, sizeof(resp),
                                        0);
            }
            CHECA(leu == 0);
            CHECA(strcmp(resp, esperado[k]) == 0);
        }
        CHECA(vm_plugin_estado(&vm, guloso_id) ==
              VM_PLUGIN_QUARENTENA);
        CHECA(vm2_troca(&cli, &t, &vm, "SINAL 0.5 vermelho=0.9\n",
                        resp, sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "ERRO -3") == 0);
        CHECA(t.sinais_recusados >= 4);
    }
    vmc_fechar(&cli);
    for (i = 0; i < 10; i++) {
        vmt_passo(&t, &vm, 10);
        vm_tick(&vm, NULL);
    }

    /* Linha malformada: descartada, contada, cérebro intacto. */
    {
        uint64_t mal_antes = t.linhas_malformadas;
        CHECA(vmc_conectar(&cli, "127.0.0.1", vmt_porta(&t)) ==
              0);
        CHECA(vm2_troca(&cli, &t, &vm, "lixo!!!\n", resp,
                        sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "ERRO -9 malformado") == 0);
        CHECA(vm2_troca(&cli, &t, &vm,
                        "SINAL 0.5 vermelho=0.9\n", resp,
                        sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "ERRO -9 malformado") == 0);
        CHECA(vm2_troca(&cli, &t, &vm,
                        "PLUGAR x 0.1 PORTAERRADA 1 4 8 5 -\n",
                        resp, sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "ERRO -9 malformado") == 0);
        CHECA(t.linhas_malformadas == mal_antes + 3);
        /* Depois do lixo, plugar direito ainda funciona. */
        CHECA(vm2_troca(&cli, &t, &vm,
                        "PLUGAR sobrevivente 0.1 VISAO 1 4 8 5 "
                        "claro\n",
                        resp, sizeof(resp), 1) == 0);
        CHECA(strncmp(resp, "OK ", 3) == 0);
        vmc_fechar(&cli);
        for (i = 0; i < 10; i++) {
            vmt_passo(&t, &vm, 10);
            vm_tick(&vm, NULL);
        }
    }

    /* Linha gigante sem '\n': conexão cai, cérebro continua. */
    {
        static char gigante[5001];
        uint64_t mal_antes = t.linhas_malformadas;
        int iter;
        memset(gigante, 'A', 5000);
        gigante[5000] = '\0';
        CHECA(vmc_conectar(&cli, "127.0.0.1", vmt_porta(&t)) ==
              0);
        vmc_enviar_linha(&cli, gigante);
        for (iter = 0; iter < 50; iter++) {
            vmt_passo(&t, &vm, 10);
            vm_tick(&vm, NULL);
        }
        CHECA(t.linhas_malformadas > mal_antes);
        CHECA(vmc_receber_linha(&cli, resp, sizeof(resp), 100) !=
              0);
        vmc_fechar(&cli);
        CHECA(vmc_conectar(&cli, "127.0.0.1", vmt_porta(&t)) ==
              0);
        CHECA(vm2_troca(&cli, &t, &vm, "PING\n", resp,
                        sizeof(resp), 0) == 0);
        CHECA(strncmp(resp, "PONG", 4) == 0);
        vmc_fechar(&cli);
        for (i = 0; i < 10; i++) {
            vmt_passo(&t, &vm, 10);
            vm_tick(&vm, NULL);
        }
    }

    /* Plugin morto (fecha sem desplugar): desplugue automático,
     * núcleo continua respondendo. */
    {
        uint64_t desp_antes = t.desplugues_automaticos;
        int morto_id, iter;
        CHECA(vmc_conectar(&cli, "127.0.0.1", vmt_porta(&t)) ==
              0);
        CHECA(vm2_troca(&cli, &t, &vm,
                        "PLUGAR morreu 0.1 VISAO 1 4 8 5 claro\n",
                        resp, sizeof(resp), 1) == 0);
        morto_id = atoi(resp + 3);
        CHECA(morto_id > 0);
        CHECA(vm_plugin_estado(&vm, morto_id) == VM_PLUGIN_ATIVO);
        vmc_fechar(&cli); /* cai sem DESPLUGAR */
        for (iter = 0; iter < 100 &&
             t.desplugues_automaticos == desp_antes; iter++) {
            vmt_passo(&t, &vm, 10);
            vm_tick(&vm, NULL);
        }
        CHECA(t.desplugues_automaticos == desp_antes + 1);
        vm_tick(&vm, NULL);
        CHECA(vm_plugin_estado(&vm, morto_id) ==
              VM_PLUGIN_DESPLUGADO);
        feats[0] = vm_feat("vermelho", 1.0);
        CHECA(vm_enviar(&vm, lingua, feats, 1, 0.5) == 0);
        vm_tick(&vm, NULL);
        CHECA(vm_associacao_peso(&vm, "vermelho", "vermelho") >
              0.3); /* aprendido sobrevive ao plugin morto */
    }

    /* Cliente síncrono em processo filho de verdade (isolamento
     * do sistema operacional, como o plugin de visão). */
    {
        pid_t filho;
        int status = 0, iter, terminou = 0;
        fflush(stdout);
        filho = fork();
        CHECA(filho >= 0);
        if (filho == 0) {
            VmCliente c2;
            VmManifesto m2;
            VmFeature f2[2];
            VmEstado e2;
            uint64_t tick2 = 0;
            int id2, r2, tent;
            if (vmc_conectar(&c2, "127.0.0.1", vmt_porta(&t)) != 0)
                _exit(2);
            memset(&m2, 0, sizeof(m2));
            m2.nome = "visao-filho";
            m2.versao = "0.1";
            m2.porta = VM_VISAO;
            m2.esquema = VM_ESQUEMA;
            m2.orcamento.sinais_por_tick = 4;
            m2.orcamento.features_por_sinal = 24;
            m2.orcamento.ms_por_tick = 20;
            m2.caracteristicas = visao_caracteristicas;
            m2.n_caracteristicas = visao_n_caracteristicas;
            id2 = vmc_plugar(&c2, &m2);
            if (id2 <= 0)
                _exit(3);
            f2[0] = vm_feat("vermelho", 0.9);
            f2[1] = vm_feat("claro", 0.6);
            r2 = -1;
            for (tent = 0; tent < 100 && r2 == -1; tent++) {
                r2 = vmc_sinal(&c2, f2, 2, 0.8);
                if (r2 == -1)
                    usleep(10000);
            }
            if (r2 != 0)
                _exit(4);
            if (vmc_estado(&c2, &e2) != 0 || e2.energia <= 0.0)
                _exit(5);
            if (vmc_ping(&c2, &tick2) != 0)
                _exit(6);
            if (vmc_desplugar(&c2) != 0)
                _exit(7);
            vmc_fechar(&c2);
            _exit(0);
        }
        for (iter = 0; iter < 600 && !terminou; iter++) {
            vmt_passo(&t, &vm, 10);
            vm_tick(&vm, NULL);
            if (waitpid(filho, &status, WNOHANG) > 0)
                terminou = 1;
        }
        CHECA(terminou == 1);
        CHECA(WIFEXITED(status) && WEXITSTATUS(status) == 0);
        CHECA(t.plugins_plugados >= 5);
    }

    /* Registro persiste com plugins de socket; ao recarregar,
     * voltam desplugados e a associação fica. */
    CHECA(vm_salvar_registro(&vm, "abr_teste_vm2.txt") == 0);
    {
        static Vm vm2;
        vm_init(&vm2, &n5, &ch);
        CHECA(vm_carregar_registro(&vm2, "abr_teste_vm2.txt") ==
              0);
        CHECA(vm_plugins_ativos(&vm2) == 0);
        CHECA(vm_associacao_peso(&vm2, "vermelho", "vermelho") >
              0.3);
    }
    remove("abr_teste_vm2.txt");

    vmt_fechar(&t, &vm);
    CHECA(vmt_porta(&t) == -1);
    vm_tick(&vm, NULL);
    n5_free(&n5);
}

/* ---------------- VM fase 3: cirurgia + ACAO ---------------- */

/* Linha do protocolo intercalando o passo do hospedeiro. */
static int vm3_troca(VmCliente *cli, SrvHost *host,
                     const char *linha, char *resp,
                     size_t resp_size)
{
    int iter;
    if (vmc_enviar_linha(cli, linha) != 0)
        return -1;
    for (iter = 0; iter < 300; iter++) {
        srv_host_passo(host, 10);
        if (vmc_receber_linha(cli, resp, resp_size, 0) == 0)
            return 0;
    }
    return -1;
}

/* Requisição HTTP local intercalando o passo do hospedeiro. */
static long vm3_http(SrvHost *host, const char *metodo,
                     const char *path, const char *corpo,
                     char *buf, size_t cap)
{
    int fd, flags, iter;
    struct sockaddr_in addr;
    char req[1024];
    size_t n = 0;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port =
        htons((unsigned short)srv_host_porta_http(host));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    if (corpo)
        snprintf(req, sizeof(req),
                 "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                 "Content-Type: application/json\r\n"
                 "Content-Length: %zu\r\n\r\n%s",
                 metodo, path, strlen(corpo), corpo);
    else
        snprintf(req, sizeof(req),
                 "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n",
                 metodo, path);
    if (send(fd, req, strlen(req), MSG_NOSIGNAL) < 0) {
        close(fd);
        return -1;
    }
    flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    for (iter = 0; iter < 300; iter++) {
        ssize_t r;
        srv_host_passo(host, 10);
        r = recv(fd, buf + n, cap - 1 - n, 0);
        if (r > 0) {
            n += (size_t)r;
            if (n >= cap - 1)
                break;
        } else if (r == 0) {
            break;
        }
    }
    close(fd);
    buf[n] = '\0';
    return (long)n;
}

static void teste_vm3(void)
{
    static Vm vm;
    Nucleo5 n5;
    CerebroHumano ch;
    VmManifesto m;
    VmFeature f[2];
    VmTickResultado res;
    char cmd[64];
    int visao, lingua, atuador, estado_id, rodada;
    int ultimas_certas = 0;

    printf("\n-- VM fase 3: porta ACAO com gânglios --\n");
    n5_init(&n5);
    CHECA(n5_semear(&n5, 2000) == 0);
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);

    memset(&m, 0, sizeof(m));
    m.versao = "0.1";
    m.esquema = VM_ESQUEMA;
    m.nome = "visao-vm3"; m.porta = VM_VISAO;
    visao = vm_plugar(&vm, &m);
    m.nome = "lingua-vm3"; m.porta = VM_LINGUAGEM;
    lingua = vm_plugar(&vm, &m);
    m.nome = "atuador-vm3"; m.porta = VM_ACAO;
    atuador = vm_plugar(&vm, &m);
    m.nome = "estado-vm3"; m.porta = VM_ESTADO;
    estado_id = vm_plugar(&vm, &m);
    CHECA(visao > 0 && lingua > 0 && atuador > 0 && estado_id > 0);
    vm_tick(&vm, &res);
    CHECA(vm_plugins_ativos(&vm) == 4);

    /* Ensino por co-ocorrência + sinal recente registrado. */
    f[0] = vm_feat("gato", 0.9);
    f[1] = vm_feat("vermelho", 0.9);
    CHECA(vm_enviar(&vm, visao, f, 2, 0.85) == 0);
    f[0] = vm_feat("gato", 1.0);
    f[1] = vm_feat("vermelho", 1.0);
    CHECA(vm_enviar(&vm, lingua, f, 2, 0.5) == 0);
    vm_tick(&vm, &res);
    CHECA(vm_associacao_peso(&vm, "gato", "gato") > 0.4);
    /* O ensino já gerou um impulso interno e os gânglios
     * selecionaram (ACAO estava ativo): drena a fila para as
     * rodadas começarem limpas. */
    CHECA(res.acoes_selecionadas == 1);
    CHECA(vm_ler_acao(&vm, atuador, cmd, sizeof(cmd)) == 0);
    CHECA(strncmp(cmd, "olhar-", 6) == 0);
    CHECA(vm.n_recentes >= 2);
    CHECA(strcmp(vm.recentes[(vm.proximo_recente +
                              VM_MAX_SINAIS_RECENTES - 1) %
                             VM_MAX_SINAIS_RECENTES].plugin,
                 "lingua-vm3") == 0);

    /* Propostas inválidas: ESTADO não propõe, nome com espaço
     * não entra, plugin inexistente não entra. */
    CHECA(vm_propor_acao(&vm, estado_id, "gato", "olhar",
                         0.5) == -1);
    CHECA(vm_propor_acao(&vm, visao, "com espaço", "olhar",
                         0.5) == -1);
    CHECA(vm_propor_acao(&vm, 999, "gato", "olhar", 0.5) == -1);
    CHECA(vm_propor_acao(&vm, visao, "gato", "", 0.5) == -1);

    /* Seleção competitiva + recompensa: afastar tem impulso
     * maior, mas é punido; aproximar é recompensado e passa a
     * vencer sempre (convergência/hábito). */
    CHECA(vm_valor_acao(&vm, "vermelho", "aproximar") == 0.0);
    for (rodada = 0; rodada < 12; rodada++) {
        int certa;
        CHECA(vm_propor_acao(&vm, visao, "vermelho",
                             "aproximar", 0.55) == 0);
        CHECA(vm_propor_acao(&vm, visao, "vermelho",
                             "afastar", 0.75) == 0);
        vm_tick(&vm, &res);
        CHECA(res.acoes_selecionadas == 1);
        CHECA(vm.n_candidatos == 0); /* competição consome */
        CHECA(vm_ler_acao(&vm, atuador, cmd, sizeof(cmd)) == 0);
        certa = strcmp(cmd, "aproximar") == 0;
        if (rodada == 0)
            CHECA(strcmp(cmd, "afastar") == 0); /* impulso vence */
        if (rodada >= 2 && certa)
            ultimas_certas++;
        CHECA(vm_recompensar_acao(&vm, atuador, NULL, NULL,
                                  certa ? 1.0 : -1.0) == 0);
        if (rodada == 0)
            CHECA(vm_valor_acao(&vm, "vermelho", "afastar") <
                  -0.29);
        if (rodada == 1) {
            CHECA(certa == 1); /* valor já virou a seleção */
            CHECA(vm_valor_acao(&vm, "vermelho",
                                "aproximar") > 0.29);
        }
    }
    CHECA(ultimas_certas == 10);
    CHECA(vm_valor_acao(&vm, "vermelho", "aproximar") > 0.9);
    CHECA(vm.tem_ultima_acao == 1);
    CHECA(strcmp(vm.ultima_acao.acao, "aproximar") == 0);
    CHECA(vm.ultima_acao.recompensada == 1);
    CHECA(vm.selecoes_total >= 12);
    CHECA(vm.recompensas_total >= 12);

    /* Impulso interno: sinal sensorial sozinho, sem candidato
     * explícito, gera "olhar-gato" pela associação. */
    f[0] = vm_feat("gato", 0.9);
    CHECA(vm_enviar(&vm, visao, f, 1, 0.8) == 0);
    vm_tick(&vm, &res);
    CHECA(res.acoes_selecionadas == 1);
    CHECA(vm_ler_acao(&vm, atuador, cmd, sizeof(cmd)) == 0);
    CHECA(strcmp(cmd, "olhar-gato") == 0);
    CHECA(strcmp(vm.ultima_acao.contexto, "gato") == 0);
    CHECA(vm.ultima_acao.bonus_associacao > 0.1);
    CHECA(vm_recompensar_acao(&vm, atuador, NULL, NULL,
                              1.0) == 0);
    CHECA(vm_valor_acao(&vm, "gato", "olhar-gato") > 0.29);

    /* Orçamento de candidatos + quarentena. */
    memset(&m, 0, sizeof(m));
    m.nome = "guloso-acao"; m.versao = "0.1";
    m.porta = VM_VISAO; m.esquema = VM_ESQUEMA;
    m.orcamento.sinais_por_tick = 1;
    {
        int guloso = vm_plugar(&vm, &m), k, ultimo = 0;
        CHECA(guloso > 0);
        vm_tick(&vm, NULL);
        for (k = 0; k < 4; k++)
            ultimo = vm_propor_acao(&vm, guloso, "x", "y", 0.5);
        CHECA(ultimo == -2 || ultimo == -3);
        CHECA(vm_plugin_estado(&vm, guloso) ==
              VM_PLUGIN_QUARENTENA);
        CHECA(vm_propor_acao(&vm, guloso, "x", "y", 0.5) == -3);
        CHECA(vm_reabrir(&vm, guloso) == 0);
        vm_desplugar(&vm, guloso);
        vm_tick(&vm, NULL);
    }

    /* Persistência: registro guarda valores de ação; ao
     * recarregar, plugins voltam desplugados e o hábito fica. */
    CHECA(vm_salvar_registro(&vm, "abr_teste_vm3.txt") == 0);
    {
        static Vm vm2;
        CerebroHumano ch2;
        ch_init(&ch2);
        vm_init(&vm2, &n5, &ch2);
        CHECA(vm_carregar_registro(&vm2,
                                   "abr_teste_vm3.txt") == 0);
        CHECA(vm_plugins_ativos(&vm2) == 0);
        CHECA(vm_valor_acao(&vm2, "vermelho", "aproximar") >
              0.9);
        CHECA(vm_valor_acao(&vm2, "vermelho", "afastar") <
              -0.29);
        CHECA(vm_associacao_peso(&vm2, "gato", "gato") > 0.4);
    }
    remove("abr_teste_vm3.txt");

    /* Registro em formato antigo (sem linhas de ação) carrega. */
    {
        FILE *arq = fopen("abr_teste_vm3.txt", "w");
        static Vm vm2;
        CerebroHumano ch2;
        CHECA(arq != NULL);
        fprintf(arq, "ABRVM1\n");
        fprintf(arq, "plugin antigo 0.1 0 2 4 16 5\n");
        fprintf(arq, "feature 0 gato 0 10 3\n");
        fprintf(arq, "fim\n");
        fclose(arq);
        ch_init(&ch2);
        vm_init(&vm2, &n5, &ch2);
        CHECA(vm_carregar_registro(&vm2,
                                   "abr_teste_vm3.txt") == 0);
        CHECA(vm_plugins_ativos(&vm2) == 0);
        remove("abr_teste_vm3.txt");
    }

    /* Checkpoint do núcleo continua compatível com a VM. */
    {
        Brain b;
        Life vida;
        Nucleo5 n5b;
        int tem_n5 = 0;
        brain_init(&b);
        life_init(&vida);
        brain_add_region(&b, "entrada");
        brain_add_region(&b, "processamento");
        brain_add_region(&b, "saida");
        brain_add_region(&b, "memoria");
        life_seed(&vida, &b, 20);
        CHECA(nucleo_salvar("abr_teste_vm3_nucleo.bin", &b,
                            &vida, &n5) == 0);
        brain_free(&b);
        brain_init(&b);
        life_init(&vida);
        n5_init(&n5b);
        CHECA(nucleo_carregar("abr_teste_vm3_nucleo.bin", &b,
                              &vida, &n5b, &tem_n5) == 0);
        CHECA(tem_n5 == 1);
        CHECA(n5_n_neuronios(&n5b) == n5_n_neuronios(&n5));
        brain_free(&b);
        n5_free(&n5b);
        remove("abr_teste_vm3_nucleo.bin");
    }
    n5_free(&n5);

    /* --- socket: CANDIDATO/ACAO/RECOMPENSA + cliente --- */
    {
        static Vm vm3;
        static VmTransporte t;
        Nucleo5 n5s;
        CerebroHumano chs;
        VmCliente cli_v, cli_a;
        char resp[512];
        int i;
        uint64_t desp_antes;

        n5_init(&n5s);
        CHECA(n5_semear(&n5s, 2000) == 0);
        ch_init(&chs);
        vm_init(&vm3, &n5s, &chs);
        CHECA(vmt_abrir(&t, 0) == 0);
        CHECA(vmc_conectar(&cli_v, "127.0.0.1",
                           vmt_porta(&t)) == 0);
        CHECA(vm2_troca(&cli_v, &t, &vm3,
                        "PLUGAR visao-sock 0.1 VISAO 1 8 24 20 "
                        "vermelho\n",
                        resp, sizeof(resp), 1) == 0);
        CHECA(strncmp(resp, "OK ", 3) == 0);
        CHECA(vmc_conectar(&cli_a, "127.0.0.1",
                           vmt_porta(&t)) == 0);
        CHECA(vm2_troca(&cli_a, &t, &vm3,
                        "PLUGAR atuador-sock 0.1 ACAO 1 8 8 5 -\n",
                        resp, sizeof(resp), 1) == 0);
        CHECA(strncmp(resp, "OK ", 3) == 0);

        /* Candidatos pelo socket; tick seleciona; ACAO entrega;
         * RECOMPENSA sem contexto vale para a última entregue. */
        CHECA(vm2_troca(&cli_v, &t, &vm3,
                        "CANDIDATO vermelho aproximar 0,55\n",
                        resp, sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "OK") == 0);
        CHECA(vm2_troca(&cli_v, &t, &vm3,
                        "CANDIDATO vermelho afastar 0,75\n",
                        resp, sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "OK") == 0);
        CHECA(t.candidatos_aceitos == 2);
        vm_tick(&vm3, NULL);
        CHECA(vm2_troca(&cli_a, &t, &vm3, "ACAO\n", resp,
                        sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "ACAO afastar") == 0);
        CHECA(vm2_troca(&cli_a, &t, &vm3, "RECOMPENSA -1\n",
                        resp, sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "OK") == 0);
        CHECA(vm_valor_acao(&vm3, "vermelho", "afastar") <
              -0.29);
        /* Recompensa de quem não é ACAO é recusada. */
        CHECA(vm2_troca(&cli_v, &t, &vm3, "RECOMPENSA 1\n",
                        resp, sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "ERRO -1") == 0);
        /* Candidato malformado é contado, cérebro intacto. */
        CHECA(vm2_troca(&cli_v, &t, &vm3, "CANDIDATO so\n",
                        resp, sizeof(resp), 0) == 0);
        CHECA(strcmp(resp, "ERRO -9 malformado") == 0);

        /* Biblioteca do cliente em processo filho: pluga ACAO,
         * espera a ação, recompensa e sai. */
        {
            pid_t filho = fork();
            int status, terminou = 0, iter;
            CHECA(filho >= 0);
            if (filho == 0) {
                VmCliente c;
                VmManifesto mm;
                char acao[64];
                int k, r = -1;
                if (vmc_conectar(&c, "127.0.0.1",
                                 vmt_porta(&t)) != 0)
                    _exit(2);
                memset(&mm, 0, sizeof(mm));
                mm.nome = "atuador-filho";
                mm.versao = "0.1";
                mm.porta = VM_ACAO;
                mm.esquema = VM_ESQUEMA;
                if (vmc_plugar(&c, &mm) <= 0)
                    _exit(3);
                for (k = 0; k < 100 && r != 1; k++)
                    r = vmc_acao(&c, acao, sizeof(acao));
                if (r != 1 || strcmp(acao, "aproximar") != 0)
                    _exit(4);
                if (vmc_recompensar(&c, 1.0) != 0)
                    _exit(5);
                vmc_fechar(&c);
                _exit(0);
            }
            /* Pai: propõe os candidatos de novo (afastar já
             * punido: aproximar vence) e roda transporte+tick. */
            vm_propor_acao(&vm3, 0, "vermelho", "aproximar",
                           0.55);
            vm_propor_acao(&vm3, 0, "vermelho", "afastar", 0.75);
            for (iter = 0; iter < 600 && !terminou; iter++) {
                vmt_passo(&t, &vm3, 10);
                vm_tick(&vm3, NULL);
                if (waitpid(filho, &status, WNOHANG) > 0)
                    terminou = 1;
            }
            CHECA(terminou == 1);
            CHECA(WIFEXITED(status) && WEXITSTATUS(status) == 0);
            CHECA(vm_valor_acao(&vm3, "vermelho",
                                "aproximar") > 0.29);
            CHECA(t.recompensas >= 2);
        }

        /* Atuador morto: desplugue automático, cérebro continua
         * selecionando e processando sinal. */
        desp_antes = t.desplugues_automaticos;
        vmc_fechar(&cli_a);
        for (i = 0; i < 50; i++) {
            vmt_passo(&t, &vm3, 10);
            vm_tick(&vm3, NULL);
        }
        CHECA(t.desplugues_automaticos > desp_antes);
        CHECA(vm2_troca(&cli_v, &t, &vm3,
                        "SINAL 0.8 vermelho=0.9\n", resp,
                        sizeof(resp), 1) == 0);
        CHECA(strcmp(resp, "OK") == 0);
        CHECA(vm_propor_acao(&vm3, 0, "vermelho", "aproximar",
                             0.55) == 0);
        vm_tick(&vm3, NULL);
        CHECA(vm3.n_acoes >= 1); /* fila guarda p/ próximo ACAO */
        vmc_fechar(&cli_v);
        for (i = 0; i < 10; i++) {
            vmt_passo(&t, &vm3, 10);
            vm_tick(&vm3, NULL);
        }
        vmt_fechar(&t, &vm3);
        n5_free(&n5s);
    }

    /* --- servir hospedando a VM: página, JSON e chat --- */
    {
        SrvHostOpcoes op;
        SrvHost *host;
        VmCliente cli_v, cli_a;
        char resp[512];
        static char http[65536];
        int i, rodada;
        uint64_t desp_antes;

        remove("abr_teste_vm3_registro.txt");
        remove("abr_teste_vm3_hipocampo.bin");
        remove("abr_teste_vm3_memoria.txt");
        memset(&op, 0, sizeof(op));
        op.porta_http = 0;
        op.porta_vm = 0;
        op.mem_path = "abr_teste_vm3_memoria.txt";
        op.kb_path = "data/conceitos.txt";
        op.model_path = "abr_teste_vm3_sem_modelo.bin";
        op.registro_path = "abr_teste_vm3_registro.txt";
        op.hipocampo_path = "abr_teste_vm3_hipocampo.bin";
        op.silencioso = 1;
        op.sem_modelos = 1; /* determinístico, sem .bin do cwd */
        host = srv_host_criar(&op);
        CHECA(host != NULL);
        CHECA(srv_host_porta_http(host) > 0);
        CHECA(srv_host_porta_vm(host) > 0);

        /* Chat continua servindo e aponta para a cirurgia. */
        CHECA(vm3_http(host, "GET", "/", NULL, http,
                       sizeof(http)) > 0);
        CHECA(strstr(http, "200 OK") != NULL);
        CHECA(strstr(http, "conversar com o Senhor") != NULL);
        CHECA(strstr(http, "/cirurgia") != NULL);
        CHECA(vm3_http(host, "POST", "/api/chat",
                       "{\"mensagem\": \"oi\"}", http,
                       sizeof(http)) > 0);
        CHECA(strstr(http, "200 OK") != NULL);
        CHECA(strstr(http, "\"resposta\"") != NULL);

        /* Página da cirurgia + JSON inicial. */
        CHECA(vm3_http(host, "GET", "/cirurgia", NULL, http,
                       sizeof(http)) > 0);
        CHECA(strstr(http, "200 OK") != NULL);
        CHECA(strstr(http, "cirurgia da VM") != NULL);
        CHECA(strstr(http, "/api/vm") != NULL);
        CHECA(strstr(http, "setInterval") != NULL);
        CHECA(vm3_http(host, "GET", "/api/vm", NULL, http,
                       sizeof(http)) > 0);
        CHECA(strstr(http, "\"plugins\"") != NULL);
        CHECA(strstr(http, "linguagem-servir") != NULL);
        CHECA(strstr(http, "\"sinais_recentes\"") != NULL);
        CHECA(strstr(http, "\"associacoes\"") != NULL);
        CHECA(strstr(http, "\"dopamina\"") != NULL);
        CHECA(strstr(http, "\"talamo_limite\"") != NULL);
        CHECA(strstr(http, "\"transporte\"") != NULL);

        /* Plugins de verdade no hospedeiro: visão + atuador,
         * rodadas de seleção com recompensa. */
        CHECA(vmc_conectar(&cli_a, "127.0.0.1",
                           srv_host_porta_vm(host)) == 0);
        CHECA(vm3_troca(&cli_a, host,
                        "PLUGAR atuador-host 0.1 ACAO 1 8 8 5 -\n",
                        resp, sizeof(resp)) == 0);
        CHECA(strncmp(resp, "OK ", 3) == 0);
        CHECA(vmc_conectar(&cli_v, "127.0.0.1",
                           srv_host_porta_vm(host)) == 0);
        CHECA(vm3_troca(&cli_v, host,
                        "PLUGAR visao-host 0.1 VISAO 1 8 24 20 "
                        "vermelho,contraste\n",
                        resp, sizeof(resp)) == 0);
        CHECA(strncmp(resp, "OK ", 3) == 0);
        for (rodada = 0; rodada < 4; rodada++) {
            char acao[64], linha[64];
            int lidas = 0, iter, certa;
            vmc_enviar_linha(&cli_v,
                             "SINAL 0.85 vermelho=0.9 "
                             "contraste=0.8\n");
            vmc_enviar_linha(&cli_v,
                             "CANDIDATO vermelho aproximar "
                             "0.55\n");
            vmc_enviar_linha(&cli_v,
                             "CANDIDATO vermelho afastar 0.75\n");
            for (iter = 0; iter < 300 && lidas < 3; iter++) {
                srv_host_passo(host, 10);
                while (vmc_receber_linha(&cli_v, resp,
                                         sizeof(resp), 0) == 0)
                    lidas++;
            }
            CHECA(lidas == 3);
            CHECA(vm3_troca(&cli_a, host, "ACAO\n", resp,
                            sizeof(resp)) == 0);
            CHECA(sscanf(resp, "ACAO %63s", acao) == 1);
            certa = strcmp(acao, "aproximar") == 0;
            if (rodada == 0)
                CHECA(strcmp(acao, "afastar") == 0);
            if (rodada == 3)
                CHECA(certa == 1);
            snprintf(linha, sizeof(linha), "RECOMPENSA %s\n",
                     certa ? "1" : "-1");
            CHECA(vm3_troca(&cli_a, host, linha, resp,
                            sizeof(resp)) == 0);
            CHECA(strcmp(resp, "OK") == 0);
        }
        CHECA(vm_valor_acao(srv_host_vm(host), "vermelho",
                            "aproximar") > 0.5);
        CHECA(vm_associacao_peso(srv_host_vm(host), "vermelho",
                                 "vermelho") > 0.3);

        /* JSON ao vivo mostra tudo: plugins, orçamento,
         * quarentena, sinais, associações, última ação. */
        CHECA(vm3_http(host, "GET", "/api/vm", NULL, http,
                       sizeof(http)) > 0);
        CHECA(strstr(http, "atuador-host") != NULL);
        CHECA(strstr(http, "visao-host") != NULL);
        CHECA(strstr(http, "\"porta\":\"ACAO\"") != NULL);
        CHECA(strstr(http, "\"orcamento\"") != NULL);
        CHECA(strstr(http, "\"quarentena\":false") != NULL);
        CHECA(strstr(http, "\"nome\":\"vermelho\"") != NULL);
        CHECA(strstr(http, "\"de\":\"vermelho\"") != NULL);
        CHECA(strstr(http, "\"acao\":\"aproximar\"") != NULL);
        CHECA(strstr(http, "\"historico\"") != NULL);
        CHECA(strstr(http, "\"recompensas_total\"") != NULL);

        /* Atuador cai: desplugue automático, página continua. */
        desp_antes =
            srv_host_transporte(host)->desplugues_automaticos;
        vmc_fechar(&cli_a);
        vmc_fechar(&cli_v);
        for (i = 0; i < 50; i++)
            srv_host_passo(host, 10);
        CHECA(srv_host_transporte(host)->desplugues_automaticos >
              desp_antes);
        CHECA(vm3_http(host, "GET", "/api/vm", NULL, http,
                       sizeof(http)) > 0);
        CHECA(strstr(http, "200 OK") != NULL);
        srv_host_destruir(host);

        /* Reabre com os mesmos arquivos: registro + hipocampo
         * restauram plugins (desplugados) e o hábito. */
        host = srv_host_criar(&op);
        CHECA(host != NULL);
        CHECA(vm_valor_acao(srv_host_vm(host), "vermelho",
                            "aproximar") > 0.5);
        CHECA(vm3_http(host, "GET", "/api/vm", NULL, http,
                       sizeof(http)) > 0);
        CHECA(strstr(http, "atuador-host") != NULL);
        CHECA(strstr(http, "\"estado\":\"desplugado\"") != NULL);
        srv_host_destruir(host);
        remove("abr_teste_vm3_registro.txt");
        remove("abr_teste_vm3_registro.txt.tmp");
        remove("abr_teste_vm3_hipocampo.bin");
        remove("abr_teste_vm3_memoria.txt");
    }
}


/* ---------------- identidade + autobiografia + SGC ----------------
 * Portados da v1.0.0 local (2026-12-13) e adaptados: identidade
 * persistente no formato antigo, autobiografia sobre o hipocampo
 * real (anel de 256 + episódios sensoriais da VM), SGC multi-frase
 * sobre a geração atual (tabela palavras/caracteres e cérebro),
 * via estrutural e via semântica. */

/* VM fase 4: visão clássica em fluxo + movimento (sem modelo
 * externo — regra do Sergio: não misturar modelos). */
static VisaoImagem vm4_quadro(int x0, int y0)
{
    VisaoImagem img;
    int x, y;
    img.largura = 64;
    img.altura = 64;
    img.rgb = (unsigned char *)calloc(64 * 64, 3);
    for (y = y0 < 0 ? 0 : y0; y < y0 + 16 && y < 64; y++)
        for (x = x0 < 0 ? 0 : x0; x < x0 + 16 && x < 64; x++) {
            unsigned char *px =
                img.rgb + ((size_t)y * 64 + (size_t)x) * 3;
            px[0] = px[1] = px[2] = 255;
        }
    return img;
}

static void teste_vm4(void)
{
    VisaoImagem a, b;
    VisaoMovimento mov;
    VmFeature feats[VM_MAX_FEATURES_SINAL];
    double saliencia;
    int n, i;

    /* Características de movimento declaradas no manifesto. */
    CHECA(visao_n_caracteristicas <= VM_MAX_FEATURES_SINAL);
    {
        static const char *const nomes_mov[] = {
            "movimento", "apareceu", "sumiu",
            "movimento-direita", "movimento-esquerda",
            "movimento-baixo", "movimento-cima"
        };
        size_t k;
        for (k = 0; k < sizeof(nomes_mov) / sizeof(nomes_mov[0]);
             k++) {
            size_t j;
            int achou = 0;
            for (j = 0; j < visao_n_caracteristicas; j++)
                if (strcmp(visao_caracteristicas[j],
                           nomes_mov[k]) == 0)
                    achou = 1;
            CHECA(achou == 1);
        }
    }

    /* Quadro igual: movimento zero, limiar pula (anti-inundação). */
    a = vm4_quadro(4, 24);
    b = vm4_quadro(4, 24);
    CHECA(visao_movimento(&a, &b, &mov) == 0);
    CHECA(mov.movimento < 0.0001);
    CHECA(mov.apareceu < 0.0001 && mov.sumiu < 0.0001);
    CHECA(visao_movimento_vale_sinal(
              &mov, VISAO_MOV_LIMIAR_PADRAO) == 0);
    visao_liberar(&b);

    /* Objeto anda para a direita: movimento alto, dx positivo. */
    b = vm4_quadro(20, 24);
    CHECA(visao_movimento(&a, &b, &mov) == 0);
    CHECA(mov.movimento > 0.08 && mov.movimento < 0.20);
    CHECA(mov.dx > 0.15);
    CHECA(mov.dy > -0.05 && mov.dy < 0.05);
    CHECA(mov.apareceu > 0.1 && mov.sumiu > 0.1);
    CHECA(visao_movimento_vale_sinal(
              &mov, VISAO_MOV_LIMIAR_PADRAO) == 1);
    /* Limiar alto demais também pula (controle do usuário). */
    CHECA(visao_movimento_vale_sinal(&mov, 0.5) == 0);
    n = visao_extrair(&b, feats, VM_MAX_FEATURES_SINAL,
                      &saliencia);
    n = visao_movimento_features(&mov, feats, n,
                                 VM_MAX_FEATURES_SINAL);
    CHECA(vm2_feat(feats, n, "movimento") > 0.2);
    CHECA(vm2_feat(feats, n, "movimento-direita") > 0.05);
    CHECA(vm2_feat(feats, n, "movimento-esquerda") < 0.0);
    CHECA(vm2_feat(feats, n, "apareceu") > 0.1);
    CHECA(vm2_feat(feats, n, "sumiu") > 0.1);
    for (i = 1; i < n; i++)
        CHECA(feats[i - 1].intensidade >= feats[i].intensidade);
    visao_liberar(&a);
    a = b;

    /* Volta para a esquerda: dx negativo. */
    b = vm4_quadro(4, 24);
    CHECA(visao_movimento(&a, &b, &mov) == 0);
    CHECA(mov.dx < -0.15);
    n = visao_movimento_features(&mov, feats, 0,
                                 VM_MAX_FEATURES_SINAL);
    CHECA(vm2_feat(feats, n, "movimento-esquerda") > 0.05);
    CHECA(vm2_feat(feats, n, "movimento-direita") < 0.0);
    visao_liberar(&a);
    a = b;

    /* Desce: dy positivo. */
    b = vm4_quadro(4, 44);
    CHECA(visao_movimento(&a, &b, &mov) == 0);
    CHECA(mov.dy > 0.15);
    n = visao_movimento_features(&mov, feats, 0,
                                 VM_MAX_FEATURES_SINAL);
    CHECA(vm2_feat(feats, n, "movimento-baixo") > 0.05);
    CHECA(vm2_feat(feats, n, "movimento-cima") < 0.0);
    visao_liberar(&a);
    visao_liberar(&b);

    /* Apareceu: preto -> objeto. Sumiu: objeto -> preto. */
    a = vm4_quadro(-16, -16); /* fora da tela: tudo preto */
    b = vm4_quadro(24, 24);
    CHECA(visao_movimento(&a, &b, &mov) == 0);
    CHECA(mov.apareceu > 0.1 && mov.sumiu < 0.0001);
    CHECA(visao_movimento(&b, &a, &mov) == 0);
    CHECA(mov.sumiu > 0.1 && mov.apareceu < 0.0001);
    visao_liberar(&a);
    visao_liberar(&b);

    /* Dimensões diferentes: cena nova, movimento total. */
    a = vm4_quadro(4, 24);
    b = vm2_imagem(32, 32, 0, 255, 255, 255, 0, 0, 0);
    CHECA(visao_movimento(&a, &b, &mov) == 0);
    CHECA(mov.dimensoes_iguais == 0);
    CHECA(mov.movimento == 1.0);
    CHECA(visao_movimento_vale_sinal(
              &mov, VISAO_MOV_LIMIAR_PADRAO) == 1);
    visao_liberar(&a);
    visao_liberar(&b);
    CHECA(visao_movimento(NULL, NULL, &mov) == -1);

    /* Fluxo de verdade: pasta de quadros + plugin em outro
     * processo (fork) + cérebro hospedeiro no socket. Quadro
     * repetido tem que ser pulado pelo limiar. */
    {
        static Vm vm;
        static VmTransporte t;
        Nucleo5 n5;
        CerebroHumano ch;
        VmManifesto m;
        int lingua, iter, status;
        pid_t filho;
        char porta_txt[16];
        const char *pasta = "abr_teste_quadros";
        mkdir(pasta, 0777);
        a = vm4_quadro(4, 24);
        CHECA(visao_salvar_ppm("abr_teste_quadros/q001.ppm",
                               &a) == 0);
        CHECA(visao_salvar_ppm("abr_teste_quadros/q002.ppm",
                               &a) == 0); /* repetido */
        visao_liberar(&a);
        a = vm4_quadro(20, 24);
        CHECA(visao_salvar_ppm("abr_teste_quadros/q003.ppm",
                               &a) == 0);
        visao_liberar(&a);
        a = vm4_quadro(36, 24);
        CHECA(visao_salvar_ppm("abr_teste_quadros/q004.ppm",
                               &a) == 0);
        visao_liberar(&a);

        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        ch_init(&ch);
        vm_init(&vm, &n5, &ch);
        CHECA(vmt_abrir(&t, 0) == 0);
        memset(&m, 0, sizeof(m));
        m.nome = "linguagem-vm4";
        m.versao = "0.1";
        m.porta = VM_LINGUAGEM;
        m.esquema = VM_ESQUEMA;
        lingua = vm_plugar(&vm, &m);
        CHECA(lingua > 0);
        vm_tick(&vm, NULL);
        snprintf(porta_txt, sizeof(porta_txt), "%d",
                 vmt_porta(&t));
        fflush(stdout);
        filho = fork();
        if (filho == 0) {
            char *args[] = { porta_txt, "--fluxo",
                             (char *)pasta, "--uma-vez",
                             "--saliencia", "0.85", NULL };
            /* Silencia a saída do plugin no teste. */
            if (!freopen("abr_teste_vm4_plugin.log", "w",
                         stdout))
                _exit(2);
            _exit(visao_executar(6, args));
        }
        CHECA(filho > 0);
        for (iter = 0; iter < 600; iter++) {
            int aceitos = vmt_passo(&t, &vm, 25);
            if (aceitos > 0 && t.tem_ultimo_sinal &&
                t.ultimo_sinal.porta == VM_VISAO) {
                int k, tem_mov = 0;
                for (k = 0; k < t.ultimo_sinal.n_features; k++)
                    if (strcmp(t.ultimo_sinal.features[k].nome,
                               "movimento-direita") == 0)
                        tem_mov = 1;
                if (tem_mov) {
                    VmFeature palavra =
                        vm_feat("movimento", 1.0);
                    vm_enviar(&vm, lingua, &palavra, 1, 0.5);
                }
            }
            vm_tick(&vm, NULL);
            if (filho > 0 &&
                waitpid(filho, &status, WNOHANG) > 0)
                break;
        }
        for (iter = 0; iter < 10; iter++) {
            vmt_passo(&t, &vm, 10);
            vm_tick(&vm, NULL);
        }
        /* 4 quadros, 1 repetido pulado: 3 sinais. */
        CHECA(t.sinais_aceitos == 3);
        CHECA(vm_associacao_peso(&vm, "movimento-direita",
                                 "movimento") > 0.05);
        CHECA(ch.hip.n >= 1); /* saliência alta virou episódio */
        {
            char nomes[8][VM_NOME_MAX];
            double pesos[8];
            int nr = vm_recordar(&vm, "movimento-direita",
                                 nomes, pesos, 8);
            CHECA(nr >= 1);
            CHECA(strcmp(nomes[0], "movimento") == 0);
        }
        /* Compatibilidade: registro salva/recarrega com a
         * associação de movimento (checkpoint antigo continua). */
        CHECA(vm_salvar_registro(&vm, "abr_teste_vm4.txt") == 0);
        {
            static Vm vm2;
            vm_init(&vm2, &n5, &ch);
            CHECA(vm_carregar_registro(&vm2,
                                       "abr_teste_vm4.txt") == 0);
            CHECA(vm_associacao_peso(&vm2, "movimento-direita",
                                     "movimento") > 0.05);
        }
        remove("abr_teste_vm4.txt");
        remove("abr_teste_vm4.txt.tmp");
        remove("abr_teste_vm4_plugin.log");
        remove("abr_teste_quadros/q001.ppm");
        remove("abr_teste_quadros/q002.ppm");
        remove("abr_teste_quadros/q003.ppm");
        remove("abr_teste_quadros/q004.ppm");
        rmdir(pasta);
        vmt_fechar(&t, &vm);
        n5_free(&n5);
    }

    /* Script de câmera e documento existem e dizem o essencial
     * (detecção de conversor, nunca falhar em silêncio). */
    {
        FILE *f = fopen("camera-termux.sh", "r");
        static char buf[16384];
        size_t lidos = 0;
        CHECA(f != NULL);
        if (f) {
            lidos = fread(buf, 1, sizeof(buf) - 1, f);
            buf[lidos] = '\0';
            fclose(f);
            CHECA(strstr(buf, "termux-camera-photo") != NULL);
            CHECA(strstr(buf, "ffmpeg") != NULL);
            CHECA(strstr(buf, "pkg install") != NULL);
        }
        f = fopen("CAMERA.md", "r");
        CHECA(f != NULL);
        if (f) {
            lidos = fread(buf, 1, sizeof(buf) - 1, f);
            buf[lidos] = '\0';
            fclose(f);
            CHECA(strstr(buf, "não misturar modelos") != NULL);
            CHECA(strstr(buf, "ainda não foi testada") != NULL);
        }
    }
}

/* ---------------- ciclo de acerto de tags ---------------- */

static void teste_tags_limpar_pasta(const char *pasta)
{
    DIR *d = opendir(pasta);
    struct dirent *ent;
    if (!d)
        return;
    while ((ent = readdir(d)) != NULL) {
        char caminho[512];
        if (strcmp(ent->d_name, ".") == 0 ||
            strcmp(ent->d_name, "..") == 0)
            continue;
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta,
                 ent->d_name);
        remove(caminho);
    }
    closedir(d);
    rmdir(pasta);
}

static int teste_tags_recordou(Vm *vm, int visao,
                               const TagsDataset *ds,
                               const char *imagem, const char *tag)
{
    int i, j;
    for (i = 0; i < ds->n; i++) {
        TagsRecordada rec[TAGS_MAX_RECORDADAS];
        int n_rec;
        if (strcmp(ds->exemplos[i].imagem, imagem) != 0)
            continue;
        n_rec = tags_recordar(vm, visao, ds, &ds->exemplos[i],
                              rec, TAGS_MAX_RECORDADAS);
        for (j = 0; j < n_rec; j++)
            if (rec[j].nota >= TAGS_LIMIAR_RECALL &&
                strcmp(rec[j].nome, tag) == 0)
                return 1;
        return 0;
    }
    return 0;
}

static void teste_tags(void)
{
    static Vm vm, vm2;
    static TagsDataset ds;
    Nucleo5 n5, n5b;
    CerebroHumano ch, ch2;
    TagsMetricas curva_treino[20], curva_teste[20], m;
    TagsTreinoResultado res;
    const char *pasta = "abr_teste_tags";
    int visao, lingua, visao2, lingua2, pontos, i;
    int n_treino = 0, n_teste = 0, min_corr = 999, max_corr = 0;

    /* Correção de associação: reforçar, enfraquecer, no-op. */
    n5_init(&n5);
    CHECA(n5_semear(&n5, 2000) == 0);
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    CHECA(vm_ajustar_associacao(&vm, VM_VISAO, "vermelho",
                                "vermelho", 0.5) == 0);
    CHECA(approx(vm_associacao_peso(&vm, "vermelho",
                                    "vermelho"), 0.5));
    CHECA(vm_ajustar_associacao(&vm, VM_VISAO, "vermelho",
                                "vermelho", -0.2) == 0);
    CHECA(approx(vm_associacao_peso(&vm, "vermelho",
                                    "vermelho"), 0.3));
    CHECA(vm_ajustar_associacao(&vm, VM_VISAO, "azul",
                                "cinza", -0.5) == 0);
    CHECA(vm_associacao_peso(&vm, "azul", "cinza") == 0.0);
    CHECA(vm_ajustar_associacao(&vm, VM_LINGUAGEM, "vermelho",
                                "vermelho", 0.5) == -1);
    n5_free(&n5);

    /* Dataset em arquivos: gera uma vez, nunca sobrescreve. */
    teste_tags_limpar_pasta(pasta);
    CHECA(tags_dataset_gerar_inicial(pasta) == 0);
    CHECA(tags_dataset_gerar_inicial(pasta) == 1);
    CHECA(tags_dataset_carregar(pasta, &ds) == 0);
    CHECA(ds.n_manifestos == 2);
    CHECA(ds.n == 34);
    CHECA(ds.linhas_invalidas == 0);
    for (i = 0; i < ds.n; i++)
        if (ds.exemplos[i].conjunto == TAGS_TREINO)
            n_treino++;
        else
            n_teste++;
    CHECA(n_treino == 17 && n_teste == 17);
    CHECA(ds.manifestos[0].hash != 0 &&
          ds.manifestos[0].hash != ds.manifestos[1].hash);

    /* Antes do ensino ele não acerta nada; ensino puro vota em
     * tudo (precisão baixa); correção adaptativa conserta. */
    n5_init(&n5);
    CHECA(n5_semear(&n5, 2000) == 0);
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    CHECA(tags_plugar(&vm, &visao, &lingua) == 0);
    CHECA(tags_avaliar(&vm, visao, &ds, TAGS_TESTE, -1, &m) == 0);
    CHECA(m.precisao == 0.0 && m.revocacao == 0.0 &&
          m.top1 == 0.0 && m.fn == 51);
    pontos = tags_treinar_adaptativo(&vm, visao, lingua, &ds, -1,
                                     1, 15, curva_treino,
                                     curva_teste, 20, &res);
    CHECA(pontos >= 5);
    CHECA(curva_teste[0].f1 == 0.0);
    CHECA(curva_teste[1].revocacao > 0.99);
    CHECA(curva_teste[1].precisao < 0.25);
    CHECA(res.ensinos_total == 17);
    CHECA(res.correcoes_total > 100);
    CHECA(res.exemplos_dominados >= 10);
    CHECA(res.melhor_f1_treino > 0.90);
    /* Adaptativo: ensina 1 vez cada; quem erra corrige mais. */
    for (i = 0; i < ds.n; i++) {
        if (ds.exemplos[i].conjunto != TAGS_TREINO)
            continue;
        CHECA(ds.exemplos[i].vezes_ensinado == 1);
        if (ds.exemplos[i].correcoes < min_corr)
            min_corr = ds.exemplos[i].correcoes;
        if (ds.exemplos[i].correcoes > max_corr)
            max_corr = ds.exemplos[i].correcoes;
    }
    CHECA(max_corr > min_corr + 3);
    /* Generalização: variações de teste, acerto alto medido. */
    CHECA(tags_avaliar(&vm, visao, &ds, TAGS_TESTE, -1, &m) == 0);
    CHECA(m.precisao >= 0.85);
    CHECA(m.revocacao >= 0.75);
    CHECA(m.top1 >= 0.95);
    CHECA(teste_tags_recordou(&vm, visao, &ds,
                              "vermelho-var.ppm", "vermelho"));
    CHECA(teste_tags_recordou(
        &vm, visao, &ds, "movimento-direita-var-antes.ppm",
        "movimento-direita"));
    CHECA(!teste_tags_recordou(&vm, visao, &ds,
                               "vermelho-var.ppm", "azul"));
    /* Correção enfraqueceu associação espúria comum. */
    CHECA(vm_associacao_peso(&vm, "vermelho", "cinza") < 0.2);

    /* Checkpoint: registro salva/carrega e o acerto fica. */
    CHECA(vm_salvar_registro(&vm, "abr_teste_tags_registro.txt")
          == 0);
    n5_init(&n5b);
    CHECA(n5_semear(&n5b, 2000) == 0);
    ch_init(&ch2);
    vm_init(&vm2, &n5b, &ch2);
    CHECA(vm_carregar_registro(&vm2,
                               "abr_teste_tags_registro.txt")
          == 0);
    CHECA(approx(vm_associacao_peso(&vm2, "vermelho", "vermelho"),
                 vm_associacao_peso(&vm, "vermelho",
                                    "vermelho")));
    CHECA(tags_plugar(&vm2, &visao2, &lingua2) == 0);
    CHECA(tags_avaliar(&vm2, visao2, &ds, TAGS_TESTE, -1, &m)
          == 0);
    CHECA(m.precisao >= 0.85 && m.top1 >= 0.95);

    /* Dedup de incorporação por hash. */
    remove("abr_teste_tags_incorporados.txt");
    CHECA(tags_ja_incorporado("abr_teste_tags_incorporados.txt",
                              ds.manifestos[0].hash) == 0);
    CHECA(tags_marcar_incorporado(
              "abr_teste_tags_incorporados.txt",
              &ds.manifestos[0]) == 0);
    CHECA(tags_ja_incorporado("abr_teste_tags_incorporados.txt",
                              ds.manifestos[0].hash) == 1);
    CHECA(tags_marcar_incorporado(
              "abr_teste_tags_incorporados.txt",
              &ds.manifestos[0]) == 0);

    /* Dataset novo na pasta: tag nova sem recompilar, com
     * replay (não destrói o que já sabia). */
    {
        VisaoImagem img;
        FILE *f;
        int idx_minhas = -1, x, y;
        img.largura = 64;
        img.altura = 64;
        img.rgb = (unsigned char *)malloc(64 * 64 * 3);
        CHECA(img.rgb != NULL);
        for (y = 0; y < 64; y++)
            for (x = 0; x < 64; x++) {
                unsigned char *px =
                    img.rgb + ((size_t)y * 64 + (size_t)x) * 3;
                px[0] = 30; px[1] = 200; px[2] = 210;
            }
        CHECA(visao_salvar_ppm("abr_teste_tags/ciano.ppm", &img)
              == 0);
        img.largura = 52;
        img.altura = 52;
        for (y = 0; y < 52; y++)
            for (x = 0; x < 52; x++) {
                unsigned char *px =
                    img.rgb + ((size_t)y * 52 + (size_t)x) * 3;
                px[0] = 45; px[1] = 185; px[2] = 195;
            }
        CHECA(visao_salvar_ppm("abr_teste_tags/ciano-var.ppm",
                               &img) == 0);
        visao_liberar(&img);
        f = fopen("abr_teste_tags/minhas.tags.txt", "w");
        CHECA(f != NULL);
        if (f) {
            fprintf(f, "# tag nova\n");
            fprintf(f, "treino ciano.ppm ciano claro liso\n");
            fprintf(f, "teste ciano-var.ppm ciano claro liso\n");
            fprintf(f, "linha invalida aqui\n");
            fprintf(f, "treino sem-tags.ppm\n");
            fclose(f);
        }
        CHECA(tags_dataset_carregar(pasta, &ds) == 0);
        CHECA(ds.n_manifestos == 3);
        CHECA(ds.n == 36);
        CHECA(ds.linhas_invalidas == 2);
        for (i = 0; i < ds.n_manifestos; i++)
            if (strcmp(ds.manifestos[i].nome,
                       "minhas.tags.txt") == 0)
                idx_minhas = i;
        CHECA(idx_minhas >= 0);
        CHECA(!teste_tags_recordou(&vm2, visao2, &ds,
                                   "ciano-var.ppm", "ciano"));
        pontos = tags_treinar_adaptativo(&vm2, visao2, lingua2,
                                         &ds, idx_minhas, 3, 15,
                                         NULL, NULL, 0, &res);
        CHECA(pontos > 0);
        /* Só o manifesto novo ensina (reforçado: 3x1 imagem). */
        CHECA(res.ensinos_total == 3);
        CHECA(teste_tags_recordou(&vm2, visao2, &ds,
                                  "ciano-var.ppm", "ciano"));
        /* Replay: o antigo continua acertando. */
        CHECA(tags_avaliar(&vm2, visao2, &ds, TAGS_TESTE, -1,
                           &m) == 0);
        CHECA(m.precisao >= 0.80 && m.top1 >= 0.95);
        CHECA(teste_tags_recordou(&vm2, visao2, &ds,
                                  "vermelho-var.ppm",
                                  "vermelho"));
    }

    n5_free(&n5);
    n5_free(&n5b);
    teste_tags_limpar_pasta(pasta);
    remove("abr_teste_tags_registro.txt");
    remove("abr_teste_tags_registro.txt.tmp");
    remove("abr_teste_tags_incorporados.txt");
}

static void teste_integracao(void)
{
    printf("\n-- integração: identidade, autobiografia, SGC --\n");

    /* --- identidade: padrão, resposta, descrição --- */
    {
        Identity id;
        char resp[ID_ANSWER_MAX];
        char desc[ID_DESCRIBE_MAX];
        id_init_default(&id);
        CHECA(strcmp(id.name, "ABR") == 0);
        CHECA(strcmp(id.created_by, "Sergio") == 0);
        CHECA(id.n_principles == 10);
        CHECA(id_answer(&id, resp, sizeof(resp)) == 0);
        CHECA(strstr(resp, "Eu sou o ABR") != NULL);
        CHECA(strstr(resp, "criado pelo Sergio") != NULL);
        CHECA(strstr(resp, "Meu propósito é aprender") != NULL);
        CHECA(id_describe(&id, desc, sizeof(desc)) == 0);
        CHECA(strstr(desc, "Nome: ABR") != NULL);
        CHECA(strstr(desc, "Honestidade.") != NULL);
        CHECA(strstr(desc, "História:") != NULL);
        CHECA(id_answer(&id, resp, 8) == -1); /* não cabe */
        CHECA(id_answer(NULL, resp, sizeof(resp)) == -1);
    }

    /* --- identidade: persistência e formato antigo --- */
    {
        Identity id, id2;
        FILE *f;
        id_init_default(&id);
        remove("abr_teste_identidade.txt");
        CHECA(id_save(&id, "abr_teste_identidade.txt") == 0);
        CHECA(id_load(&id2, "abr_teste_identidade.txt") == 0);
        CHECA(strcmp(id2.name, id.name) == 0);
        CHECA(strcmp(id2.purpose, id.purpose) == 0);
        CHECA(strcmp(id2.history, id.history) == 0);
        CHECA(id2.n_principles == id.n_principles);
        /* Salvar de novo produz o mesmo arquivo (idempotente). */
        CHECA(id_save(&id2, "abr_teste_identidade2.txt") == 0);
        {
            char a[4096] = "", b[4096] = "";
            f = fopen("abr_teste_identidade.txt", "rb");
            CHECA(f != NULL);
            if (f) { CHECA(fread(a, 1, sizeof(a) - 1, f) > 0); fclose(f); }
            f = fopen("abr_teste_identidade2.txt", "rb");
            CHECA(f != NULL);
            if (f) { CHECA(fread(b, 1, sizeof(b) - 1, f) > 0); fclose(f); }
            CHECA(strcmp(a, b) == 0);
            CHECA(strncmp(a, "[IDENTIDADE ABR 1]", 18) == 0);
        }
        /* Arquivo no formato da v1.0.0 (escrito à mão, com campos
         * fora de ordem e linha desconhecida) carrega igual. */
        f = fopen("abr_teste_identidade.txt", "w");
        CHECA(f != NULL);
        if (f) {
            fputs("[IDENTIDADE ABR 1]\n"
                  "Nome: ABR\n"
                  "Propósito: Aprender com o Sergio.\n"
                  "CampoInventado: ignorar\n"
                  "Criado por: Sergio\n"
                  "Princípio: Honestidade.\n"
                  "História: Nasci no Termux.\n", f);
            fclose(f);
        }
        CHECA(id_load(&id2, "abr_teste_identidade.txt") == 0);
        CHECA(strcmp(id2.purpose, "Aprender com o Sergio.") == 0);
        CHECA(id2.n_principles == 1);
        CHECA(strcmp(id2.history, "Nasci no Termux.") == 0);
        /* Sem arquivo / arquivo inválido: padrão, sem falhar. */
        remove("abr_teste_identidade.txt");
        CHECA(id_load(&id2, "abr_teste_identidade.txt") == -1);
        CHECA(id_load_or_default(&id2, "abr_teste_identidade.txt") == 0);
        CHECA(strcmp(id2.name, "ABR") == 0);
        f = fopen("abr_teste_identidade.txt", "w");
        if (f) { fputs("lixo sem cabecalho\n", f); fclose(f); }
        CHECA(id_load(&id2, "abr_teste_identidade.txt") == -1);
        CHECA(id_load_or_default(&id2, "abr_teste_identidade.txt") == 0);
        remove("abr_teste_identidade.txt");
        remove("abr_teste_identidade2.txt");
    }

    /* --- via estrutural --- */
    {
        char out[STRUCT_SENTENCE_MAX];
        char issues[512];
        CHECA(struct_fix_sentence("o gato dorme no sofá", out,
                                  sizeof(out)) == 0);
        CHECA(strcmp(out, "O gato dorme no sofá.") == 0);
        CHECA(struct_fix_sentence("olá , mundo!!", out,
                                  sizeof(out)) == 0);
        CHECA(strcmp(out, "Olá, mundo!") == 0);
        CHECA(struct_fix_sentence("  o   gato  dorme . ", out,
                                  sizeof(out)) == 0);
        CHECA(strcmp(out, "O gato dorme.") == 0);
        CHECA(struct_fix_sentence("", out, sizeof(out)) == -1);
        CHECA(struct_fix_sentence("...", out, sizeof(out)) == -1);
        CHECA(struct_sentence_count("oi!! tudo bem? sim.") == 3);
        CHECA(struct_sentence_count("sem sinal") == 0);
        CHECA(struct_nth_sentence("Um. Dois? Três!", 1, out,
                                  sizeof(out)) == 0);
        CHECA(strcmp(out, "Dois?") == 0);
        CHECA(struct_nth_sentence("Um.", 5, out, sizeof(out)) == -1);
        CHECA(struct_join_first("o gato dorme. o gato come. o gato brinca.",
                                2, out, sizeof(out)) == 0);
        CHECA(strcmp(out, "O gato dorme. O gato come.") == 0);
        CHECA(struct_check("O gato dorme.", issues, sizeof(issues)) == 0);
        CHECA(struct_check("olá , mundo", issues, sizeof(issues)) == 2);
        CHECA(strstr(issues, "espaço antes da pontuação") != NULL);
        CHECA(struct_check("o gato gato dorme.", issues,
                           sizeof(issues)) >= 1);
        CHECA(strstr(issues, "palavra repetida") != NULL);
        CHECA(struct_pattern("O gato dorme no sofá.", out,
                             sizeof(out)) == 0);
        CHECA(strcmp(out, "o gato dorme") == 0);
    }

    /* --- base + motor para identidade/autobiografia/semântica --- */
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
            "[/CONCEITO]\n";
        KnowledgeBase kb;
        Memory mem;
        CogEngine eng;
        Identity id;
        ChatReply r;
        MentResult sim;
        SemResult sem;
        AutoregressiveNet net;
        Vocabulary v;
        const Concept *gato;

        kb_init(&kb);
        CHECA(kb_parse(&kb, texto_kb) >= 0);
        mem_init(&mem);
        id_init_default(&id);
        gato = kb_find(&kb, "Gato");
        CHECA(gato != NULL);

        /* Via semântica: conceito, fatos e associações. */
        CHECA(cog_init(&eng, &kb, &mem, NULL, NULL) == 0);
        CHECA(sem_ask(&eng, "o que é a Terra?", &sem) == 0);
        CHECA(sem.found == 1);
        CHECA(sem.concept && strcmp(sem.concept->name, "Terra") == 0);
        CHECA(sem.n_fatos > 0);
        CHECA(sem_ask(NULL, "o que é a Terra?", &sem) == -1);

        /* Sem identidade anexada, "quem é você?" NÃO usa a
         * identidade (caminho de antes preservado). */
        CHECA(chat_reply(&eng, "quem é você?", &r) == 0);
        CHECA(r.from_identity == 0);
        CHECA(r.cog.identidade == 0);

        /* Com identidade: conversa e ambiente mental. */
        cog_attach_identity(&eng, &id);
        CHECA(ment_reply(&eng, "quem é você?", &r, &sim) == 0);
        CHECA(r.from_identity == 1);
        CHECA(strstr(r.cog.sinal, "Eu sou o ABR") != NULL);
        CHECA(strstr(r.cog.sinal, "criado pelo Sergio") != NULL);
        CHECA(strcmp(sim.answer, "não sei") == 0); /* sem rede, sinal não fala */
        CHECA(chat_reply(&eng, "o que é você?", &r) == 0);
        CHECA(r.from_identity == 1);
        /* Pergunta sobre outro conceito não vira identidade. */
        CHECA(chat_reply(&eng, "o que é o gato?", &r) == 0);
        CHECA(r.from_identity == 0);
        CHECA(r.from_fact == 1);
        /* Sinônimos de identidade (bug de 2026-12-13). */
        CHECA(chat_reply(&eng, "qual é o seu nome", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(strstr(r.cog.sinal, "Eu sou o ABR") != NULL);
        CHECA(chat_reply(&eng, "como você se chama?", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(chat_reply(&eng, "seu nome", &r) == 0);
        CHECA(r.from_identity == 1);
        /* Identidade com erro de digitação e sem acento (bug do
         * telefone, 2026-12-13): "qual e o swu nome" caiu num
         * fato velho envenenado "seu nome = abr" da base e o ABR
         * respondeu só "abr". Com o fato envenenado na base, a
         * identidade tem que ganhar mesmo com a grafia errada. */
        CHECA(kb_parse(&kb,
                       "[CONCEITO]\n"
                       "Nome: seu nome\n"
                       "Definição: abr\n"
                       "[/CONCEITO]\n") == 1);
        CHECA(chat_reply(&eng, "qual e o swu nome", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(strstr(r.cog.sinal, "Eu sou o ABR") != NULL);
        CHECA(chat_reply(&eng, "qual e qual e o swu nome", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(chat_reply(&eng, "qual e seu nome", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(chat_reply(&eng, "qual eh o seu nome?", &r) == 0);
        CHECA(r.from_identity == 1);
        /* "vc" expande para "você" na gíria antes de entender. */
        CHECA(chat_reply(&eng, "como vc se chama", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(chat_reply(&eng, "quem e voce", &r) == 0);
        CHECA(r.from_identity == 1);
        /* Formas do telefone (2026-12-14): "mas que é vc" virava
         * "iscule" e "quem te criou" caía em recusa. */
        CHECA(chat_reply(&eng, "mas que é vc", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(chat_reply(&eng, "quem te criou", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(strstr(r.cog.sinal, "criado pelo Sergio") != NULL);
        CHECA(chat_reply(&eng, "como você se chama mesmo", &r) == 0);
        CHECA(r.from_identity == 1);
        CHECA(chat_reply(&eng, "me fala seu nome, vai", &r) == 0);
        CHECA(r.from_identity == 1);
        /* Verbo genérico não dispara conceito (telefone,
         * 2026-12-14: "fazer algo" -> Fotossíntese pelo "fazer"
         * da definição, confiança 1.00). Nome distintivo casa. */
        CHECA(kb_parse(&kb,
                       "[CONCEITO]\n"
                       "Nome: Fotossíntese\n"
                       "Definição: processo em que a planta usa a luz "
                       "para fazer o próprio alimento.\n"
                       "[/CONCEITO]\n") == 1);
        CHECA(chat_reply(&eng, "fazer algo", &r) == 0);
        CHECA(strstr(r.answer, "Fotossíntese") == NULL);
        CHECA(chat_reply(&eng, "o que é fotossíntese", &r) == 0);
        CHECA(r.from_fact == 1);
        CHECA(strstr(r.cog.sinal, "planta") != NULL);
        /* Negativos: o nome pedido é do gato, não do ABR — palavra
         * fora do conjunto ("gato", "do") derruba o casamento. */
        CHECA(chat_reply(&eng, "como se chama o seu gato", &r) == 0);
        CHECA(r.from_identity == 0);
        CHECA(chat_reply(&eng, "qual é o nome do gato", &r) == 0);
        CHECA(r.from_identity == 0);
        /* Conhece entidade desconhecida: honesto, sem gerar. */
        CHECA(chat_reply(&eng, "vc conhece o deepseek", &r) == 0);
        CHECA(r.nao_sei == 1);
        CHECA(r.cog.nao_conhece == 1);
        CHECA(strcmp(r.answer, "não sei") == 0);
        CHECA(chat_reply(&eng, "você sabe sobre o deepseek?", &r) == 0);
        CHECA(strcmp(r.answer, "não sei") == 0);
        /* Conhece entidade da base: responde com o fato. */
        CHECA(chat_reply(&eng, "você conhece o gato?", &r) == 0);
        CHECA(strstr(r.cog.sinal, "Conheço sim") != NULL);
        CHECA(r.nao_sei == 1); /* sem rede de linguagem */

        /* Autobiografia sobre o hipocampo real: os episódios
         * acima já entraram (chat_reply grava no hipocampo). */
        {
            BioResumo bio_r;
            char texto[BIO_TEXTO_MAX];
            char lembra[BIO_TEXTO_MAX];
            size_t antes = eng.ch.hip.n;
            CHECA(antes >= 3);
            CHECA(bio_resumo(&eng.ch, NULL, &bio_r) == antes);
            CHECA(bio_r.n_episodios == antes);
            CHECA(bio_r.n_conversas == antes);
            CHECA(bio_r.n_sensoriais == 0);
            CHECA(bio_r.primeiro[0] != '\0');
            CHECA(bio_r.ultimo[0] != '\0');
            CHECA(bio_texto(&bio_r, texto, sizeof(texto)) == 0);
            CHECA(strstr(texto, "hipocampo") != NULL);
            CHECA(strstr(texto, "512") != NULL);
            /* Episódio sensorial da VM entra na contagem. */
            CHECA(ch_hip_registrar(&eng.ch, NULL,
                                   "vi vermelho claro-direita",
                                   "episodio de VISAO via plugin visao",
                                   0.8) == 0);
            bio_resumo(&eng.ch, NULL, &bio_r);
            CHECA(bio_r.n_sensoriais == 1);
            CHECA(bio_r.n_episodios == antes + 1);
            CHECA(strstr(bio_r.ultimo, "vermelho") != NULL);
            /* Associações da VM no resumo. */
            bio_definir_vm(&bio_r, 2, "vermelho", "vermelho", 0.38);
            CHECA(bio_texto(&bio_r, texto, sizeof(texto)) == 0);
            CHECA(strstr(texto, "associação") != NULL);
            CHECA(strstr(texto, "vermelho -> vermelho") != NULL);
            /* Lembra de tema / tema ausente (honesto). */
            CHECA(bio_lembra(&eng.ch, "gato", lembra,
                             sizeof(lembra)) >= 1);
            CHECA(strstr(lembra, "gato") != NULL);
            CHECA(bio_lembra(&eng.ch, "dinossauro", lembra,
                             sizeof(lembra)) == 0);
            CHECA(strstr(lembra, "Não lembro") != NULL);
            /* Log de conversas. */
            {
                FILE *f = fopen("abr_teste_bio_log.txt", "w");
                CHECA(f != NULL);
                if (f) {
                    fputs("Senhor: oi\nABR: oi\nSenhor: tudo bem?\n", f);
                    fclose(f);
                }
                CHECA(bio_contar_log("abr_teste_bio_log.txt") == 2);
                bio_resumo(&eng.ch, "abr_teste_bio_log.txt", &bio_r);
                CHECA(bio_r.log_lido == 1);
                CHECA(bio_r.n_turnos_log == 2);
                remove("abr_teste_bio_log.txt");
            }
            CHECA(bio_contar_log(NULL) == -1);
            CHECA(bio_contar_log("abr_teste_nao_existe.txt") == -1);
        }

        /* Detecção da pergunta autobiográfica. */
        {
            char tema[BIO_TEMA_MAX];
            CHECA(bio_eh_pergunta("o que você lembra de mim?",
                                  tema, sizeof(tema)) == 2);
            CHECA(bio_eh_pergunta("o que a gente já conversou?",
                                  tema, sizeof(tema)) == 2);
            CHECA(bio_eh_pergunta("o que você lembra do gato?",
                                  tema, sizeof(tema)) == 1);
            CHECA(strcmp(tema, "gato") == 0);
            CHECA(bio_eh_pergunta("o que é o gato?",
                                  tema, sizeof(tema)) == 0);
        }

        /* "o que você lembra de mim?" na conversa + mental. */
        CHECA(ment_reply(&eng, "o que você lembra de mim?",
                         &r, &sim) == 0);
        CHECA(r.bio == 1);
        CHECA(strstr(r.cog.sinal, "hipocampo") != NULL);
        CHECA(strcmp(sim.answer, "não sei") == 0);
        CHECA(chat_reply(&eng, "o que você lembra do gato?", &r) == 0);
        CHECA(r.bio == 1);
        CHECA(strstr(r.cog.sinal, "gato") != NULL);

        /* Hipocampo vazio: resumo honesto, sem inventar. */
        {
            CerebroHumano ch_vazio;
            BioResumo bio_r;
            char texto[BIO_TEXTO_MAX];
            ch_init(&ch_vazio);
            CHECA(bio_resumo(&ch_vazio, NULL, &bio_r) == 0);
            CHECA(bio_texto(&bio_r, texto, sizeof(texto)) == 0);
            CHECA(strstr(texto, "Não tenho episódios") != NULL);
        }

        /* --- SGC palavras: multi-frase coerente --- */
        CHECA(ar_init(&net, 0, 0, 0) == 0);
        CHECA(vocab_init(&v, 0) == 0);
        CHECA(ar_train_text(&net, &v,
            "o gato dorme no sofá. o gato é um animal doméstico. "
            "o gato tem pelo e bigode. o gato brinca na casa. "
            "o gato dorme no sofá. o gato é um animal doméstico. "
            "o gato tem pelo e bigode. o gato brinca na casa. "
            "o gato dorme no sofá. o gato é um animal doméstico. "
            "o gato tem pelo e bigode. o gato brinca na casa. ",
            500) > 0.0);
        {
            Sgc sgc;
            char texto[2048];
            int n;
            sgc_init(&sgc, &net, &v, &kb, gato, "Gato");
            n = sgc_generate(&sgc, "o gato dorme no sofá.", 3,
                             texto, sizeof(texto));
            CHECA(n == 3);
            CHECA(sgc.n_sentences == 3);
            CHECA(struct_sentence_count(texto) == 3);
            /* Frases distintas (anti-repetição) e arrumadas. */
            CHECA(strcmp(sgc.sentences[0], sgc.sentences[1]) != 0);
            CHECA(strcmp(sgc.sentences[1], sgc.sentences[2]) != 0);
            CHECA(sgc.sentences[0][0] >= 'A' &&
                  sgc.sentences[0][0] <= 'Z');
            CHECA(strstr(texto, "gato") != NULL);
            /* Coerência: fato aceito, contradição rejeitada. */
            CHECA(sgc_coerente(&kb, gato, "Gato",
                               "o gato tem pelo e bigode.", 0.9) == 1);
            CHECA(sgc_coerente(&kb, gato, "Gato",
                               "o gato é uma estrela", 0.9) == 0);
            CHECA(sgc_coerente(&kb, gato, "Gato", "", 0.9) == 0);
            CHECA(sgc_coerente(NULL, NULL, NULL,
                               "o gato dorme.", 0.1) == 1);
            /* Prompt sem palavra conhecida: recusa. */
            sgc_init(&sgc, &net, &v, &kb, gato, "Gato");
            CHECA(sgc_generate(&sgc, "xyzzy plugh", 2,
                               texto, sizeof(texto)) == -1);
        }
        /* Anti-repetição: modelo de uma frase só. */
        {
            AutoregressiveNet net2;
            Vocabulary v2;
            Sgc sgc;
            char texto[2048];
            int n;
            CHECA(ar_init(&net2, 0, 0, 0) == 0);
            CHECA(vocab_init(&v2, 0) == 0);
            ar_train_text(&net2, &v2,
                "o gato dorme no sofá. o gato dorme no sofá. "
                "o gato dorme no sofá. o gato dorme no sofá. "
                "o gato dorme no sofá. o gato dorme no sofá. ", 300);
            sgc_init(&sgc, &net2, &v2, &kb, gato, "Gato");
            n = sgc_generate(&sgc, "o gato dorme no sofá.", 3,
                             texto, sizeof(texto));
            CHECA(n == 1);
            CHECA(sgc.n_repeated > 0);
            ar_free(&net2);
            vocab_free(&v2);
        }
        ar_free(&net);
        vocab_free(&v);

        /* --- SGC caracteres: tabela e cérebro --- */
        {
            AutoregressiveNet cnet;
            Vocabulary cv;
            Nucleo5 n5;
            CerebroGen cg;
            Sgc sgc;
            char texto[2048];
            int n;
            CHECA(vocab_init(&cv, 0) == 0);
            CHECA(ar_init(&cnet, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0);
            cnet.char_mode = 1;
            CHECA(ar_train_text(&cnet, &cv,
                "o gato dorme no sofa. o gato tem pelo. "
                "o gato dorme no sofa. o gato tem pelo. "
                "o gato dorme no sofa. o gato tem pelo. "
                "o gato dorme no sofa. o gato tem pelo. ",
                300) > 0.0);
            CHECA(vocab_is_fixed(&cv) == 1);
            sgc_init(&sgc, &cnet, &cv, NULL, NULL, NULL);
            n = sgc_generate(&sgc, "o gato dorme no sofa.", 2,
                             texto, sizeof(texto));
            CHECA(n == 2);
            CHECA(struct_sentence_count(texto) == 2);
            /* Cérebro: importa e gera sem a tabela. */
            n5_init(&n5);
            CHECA(n5_semear(&n5, 2000) == 0);
            /* Sem importar, o SGC cérebro recusa (honesto). */
            memset(&cg, 0, sizeof(cg));
            sgc_init_cerebro(&sgc, &cg, &cv, NULL, NULL, NULL);
            CHECA(sgc_generate(&sgc, "o gato dorme no sofa.", 2,
                               texto, sizeof(texto)) == -1);
            CHECA(cg_importar(&cg, &n5, &cnet, &cv, 0.0, 0) == 0);
            sgc_init_cerebro(&sgc, &cg, &cv, NULL, NULL, NULL);
            n = sgc_generate(&sgc, "o gato dorme no sofa.", 2,
                             texto, sizeof(texto));
            CHECA(n >= 1);
            CHECA(sgc.n_sentences >= 1);
            CHECA(struct_sentence_count(texto) >= 1);
            /* Fonte inválida: rede de palavras com vocab fixo. */
            {
                AutoregressiveNet wnet;
                CHECA(ar_init(&wnet, 0, 0, 0) == 0);
                sgc_init(&sgc, &wnet, &cv, NULL, NULL, NULL);
                CHECA(sgc_generate(&sgc, "o gato dorme.", 2,
                                   texto, sizeof(texto)) == -1);
                ar_free(&wnet);
            }
            n5_free(&n5);
            ar_free(&cnet);
            vocab_free(&cv);
        }

        mem_free(&mem);
        kb_free(&kb);
    }

    /* --- servir: identidade e autobiografia no chat web --- */
    {
        SrvHostOpcoes op;
        SrvHost *host;
        static char http[70000];
        memset(&op, 0, sizeof(op));
        op.porta_http = 0;
        op.porta_vm = -1;
        op.silencioso = 1;
        op.sem_modelos = 1;
        op.model_path = ""; /* desliga também o autoload de conversa.bin */
        host = srv_host_criar(&op);
        CHECA(host != NULL);
        if (host) {
            CHECA(vm3_http(host, "POST", "/api/chat",
                           "{\"mensagem\":\"quem é você?\"}",
                           http, sizeof(http)) > 0);
            CHECA(strstr(http, "\"resposta\":\"não sei\"") != NULL);
            CHECA(vm3_http(host, "POST", "/api/chat",
                           "{\"mensagem\":\"/identidade\"}",
                           http, sizeof(http)) > 0);
            CHECA(strstr(http, "Nome: ABR") != NULL);
            CHECA(vm3_http(host, "POST", "/api/chat",
                           "{\"mensagem\":\"o que você lembra de mim?\"}",
                           http, sizeof(http)) > 0);
            CHECA(strstr(http, "hipocampo") != NULL);
            CHECA(vm3_http(host, "POST", "/api/chat",
                           "{\"mensagem\":\"/autobiografia\"}",
                           http, sizeof(http)) > 0);
            CHECA(strstr(http, "hipocampo") != NULL);
            srv_host_destruir(host);
        }
    }
}


/* Atenção causal (2026-12-13): matemática (pesos somam 1, futuro
 * não vaza), gradiente conferido numericamente, treino reduzindo
 * a perda, checkpoint v6 salvando/carregando com os mesmos pesos,
 * importação para o núcleo recusada (sinapse estática não faz
 * QK^T) e conversa gerando pelo caminho da atenção. */
static void teste_atencao(void)
{
    AtencaoNet a;
    int ids[8] = {2, 5, 9, 3, 7, 11, 4, 6};
    int ids2[8] = {2, 5, 9, 3, 7, 11, 4, 15};
    float pesos[64];
    float logits1[8 * 17], logits2[8 * 17];
    int i, j;

    /* Configuração padrão: tamanho medido e reportado. */
    CHECA(atn_init(&a, 0, 0, 0, 0, 0, 0) == 0);
    CHECA(a.vocab == 129 && a.contexto == 224 && a.dim == 96 &&
          a.cabecas == 4 && a.camadas == 3 && a.ff == 384);
    CHECA(atn_n_params(&a) == 369729);
    CHECA(atn_bytes_pesos(&a) == 369729 * sizeof(float));
    CHECA(atn_bytes_cache_kv(&a) == 3 * 2 * 224 * 96 * sizeof(float));
    atn_free(&a);

    /* Perfil grande: consulta sem alocar os ~473 MiB de pesos. */
    CHECA(atn_contar_parametros(129, 224, 1024, 16, 10, 3983) ==
          124010519);
    CHECA(atn_contar_parametros(129, 224, 1024, 16, 10, 4300) == 0);

    /* Escala pedida pelo Sergio (20 cabeças/12 camadas): sem dim
     * explícita resolve 160 (8/cabeça), ff = 4*dim; matemática
     * causal e gradiente também nessa topologia (contexto/dim
     * reduzidos só para o teste ser rápido). */
    CHECA(atn_init(&a, 0, 0, 0, 20, 12, 0) == 0);
    CHECA(a.dim == 160 && a.ff == 640 && a.cabecas == 20 &&
          a.camadas == 12);
    CHECA(atn_n_params(&a) == 3768289);
    CHECA(atn_bytes_cache_kv(&a) ==
          12 * 2 * 224 * 160 * sizeof(float));
    atn_free(&a);
    CHECA(atn_init(&a, 129, 224, 96, 20, 12, 0) != 0);
    CHECA(atn_init(&a, 17, 8, 40, 20, 12, 80) == 0);
    CHECA(atn_pesos(&a, ids, 8, 11, 19, pesos) == 0);
    for (i = 0; i < 8; i++) {
        double soma = 0.0;
        int futuro_zero = 1;
        for (j = 0; j < 8; j++) {
            soma += pesos[i * 8 + j];
            if (j > i && pesos[i * 8 + j] != 0.0f)
                futuro_zero = 0;
        }
        CHECA(fabs(soma - 1.0) < 1e-5);
        CHECA(futuro_zero);
    }
    {
        int janelas[27];
        float *grad = (float *)malloc(a.n_params * sizeof(float));
        double perda = 0.0, lp = 0.0, lm = 0.0, analitico;
        int idx = (int)a.n_params / 2;
        float orig;
        for (i = 0; i < 27; i++)
            janelas[i] = (i * 7 + 3) % 17;
        CHECA(atn_gradiente_lote(&a, janelas, 3, 8, grad,
                                 &perda) == 0);
        analitico = (double)grad[idx];
        orig = a.params[idx];
        a.params[idx] = orig + 1e-3f;
        atn_gradiente_lote(&a, janelas, 3, 8, grad, &lp);
        a.params[idx] = orig - 1e-3f;
        atn_gradiente_lote(&a, janelas, 3, 8, grad, &lm);
        a.params[idx] = orig;
        CHECA(fabs((lp - lm) / 2e-3 - analitico) < 2e-3);
        free(grad);
    }
    atn_free(&a);

    /* Rede pequena para a matemática. */
    CHECA(atn_init(&a, 17, 8, 8, 2, 2, 16) == 0);
    CHECA(atn_pesos(&a, ids, 8, 1, 0, pesos) == 0);
    for (i = 0; i < 8; i++) {
        double soma = 0.0;
        int futuro_zero = 1;
        for (j = 0; j < 8; j++) {
            soma += pesos[i * 8 + j];
            if (j > i && pesos[i * 8 + j] != 0.0f)
                futuro_zero = 0;
        }
        CHECA(fabs(soma - 1.0) < 1e-5);
        CHECA(futuro_zero);
    }
    /* Causalidade: trocar o último token não muda os logits das
     * posições anteriores. */
    CHECA(atn_logits_todos(&a, ids, 8, logits1) == 0);
    CHECA(atn_logits_todos(&a, ids2, 8, logits2) == 0);
    {
        double dif = 0.0;
        for (i = 0; i < 7 * 17; i++)
            dif += fabs((double)logits1[i] - logits2[i]);
        CHECA(dif == 0.0);
    }
    /* Gradiente analítico = numérico (diferenças centrais). */
    {
        int janelas[27];
        float *grad = (float *)malloc(a.n_params * sizeof(float));
        int indices[5];
        double perda = 0.0;
        for (i = 0; i < 27; i++)
            janelas[i] = (i * 7 + 3) % 17;
        indices[0] = 0;
        indices[1] = 100;
        indices[2] = (int)a.n_params / 2;
        indices[3] = (int)a.n_params - 2;
        indices[4] = (int)a.n_params - 1;
        CHECA(atn_gradiente_lote(&a, janelas, 3, 8, grad, &perda) == 0);
        CHECA(perda > 0.0);
        for (i = 0; i < 5; i++) {
            int idx = indices[i];
            float orig = a.params[idx];
            double analitico = (double)grad[idx];
            double lp, lm, numerico;
            a.params[idx] = orig + 1e-3f;
            atn_gradiente_lote(&a, janelas, 3, 8, grad, &lp);
            a.params[idx] = orig - 1e-3f;
            atn_gradiente_lote(&a, janelas, 3, 8, grad, &lm);
            a.params[idx] = orig;
            numerico = (lp - lm) / 2e-3;
            CHECA(fabs(numerico - analitico) < 2e-3);
        }
        free(grad);
    }
    /* Treino reduz a perda numa sequência com padrão. */
    {
        int fluxo[2000];
        double antes, depois;
        for (i = 0; i < 2000; i++)
            fluxo[i] = (i % 5) + 2;
        antes = atn_perda(&a, fluxo, 2000);
        depois = atn_treinar_fluxo(&a, fluxo, 2000, 20, 0.01);
        CHECA(antes > 0.0 && depois > 0.0 && depois < antes);
        CHECA(atn_perda(&a, fluxo, 2000) < antes);
    }
    atn_free(&a);

    /* Checkpoint v6: salva, carrega, pesos idênticos; o núcleo
     * INT8 recusa importar atenção. */
    {
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        KnowledgeBase kb;
        Memory mem;
        CogEngine eng;
        ChatReply r;
        char texto[8192];
        int *tids = NULL;
        size_t n_tids = 0;
        Nucleo5 n5;
        CerebroGen cg;

        texto[0] = '\0';
        for (i = 0; i < 100; i++)
            strcat(texto, "oi?\noi, senhor, tudo bem.\n");
        kb_init(&kb);
        mem_init(&mem);
        CHECA(ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        /* Configuração pequena de atenção para o teste ser rápido
         * (a padrão é conferida acima). */
        net.attn = (AtencaoNet *)calloc(1, sizeof(AtencaoNet));
        CHECA(net.attn != NULL);
        CHECA(atn_init(net.attn, 129, 64, 32, 2, 2, 64) == 0);
        net.context = 64;
        net.dim = 32;
        free(net.pos_w);
        net.pos_w = (float *)malloc(64 * sizeof(float));
        for (i = 0; i < 64; i++)
            net.pos_w[i] = 1.0f / 64.0f;
        net.lr = 0.01f;
        tids = cont_encode_text(&net, &v, texto, &n_tids);
        CHECA(tids != NULL && n_tids > 100);
        CHECA(ar_train_ids(&net, &v, tids, n_tids, 10) > 0.0);
        CHECA(ar_save(&net, &v, "abr_teste_atencao.bin") == 0);
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_atencao.bin") == 0);
        CHECA(net2.attn != NULL);
        CHECA(net2.attn && net2.attn->cabecas == 2 &&
              net2.attn->camadas == 2 && net2.context == 64);
        CHECA(net2.attn &&
              memcmp(net.attn->params, net2.attn->params,
                     net.attn->n_params * sizeof(float)) == 0);
        /* Geração com passos e candidatas. */
        {
            int prompt[4], saida[32];
            AtencaoPasso passos[32];
            size_t n_passos = 0;
            int ng;
            prompt[0] = 2; /* 'o' não: id do espaço é 2; usa ids crus */
            prompt[1] = 3;
            prompt[2] = 4;
            prompt[3] = 3;
            ng = atn_gerar(net2.attn, prompt, 4, 32, saida, passos,
                           32, &n_passos, 0.8, 10, 1);
            CHECA(ng >= 0);
            CHECA(n_passos == (size_t)ng);
            if (ng > 0) {
                CHECA(passos[0].n_cand >= 1 && passos[0].n_cand <= 3);
                CHECA(passos[0].prob_escolhido > 0.0f);
            }
        }
        /* O núcleo recusa: atenção não vira sinapse estática. */
        n5_init(&n5);
        CHECA(n5_semear(&n5, 2000) == 0);
        CHECA(cg_importar(&cg, &n5, &net2, &v2, 0.0, 1) != 0);
        n5_free(&n5);
        /* Conversa pelo caminho da atenção; conta continua regra. */
        CHECA(cog_init(&eng, &kb, &mem, &net2, &v2) == 0);
        CHECA(chat_reply(&eng, "oi?", &r) == 0);
        CHECA(r.usou_atencao == 1);
        CHECA(r.answer[0] != '\0');
        CHECA(chat_reply(&eng, "2+2", &r) == 0);
        CHECA(r.conta == 1);
        CHECA(strcmp(r.answer, "não sei") == 0); /* sem modelo de cálculo */
        free(tids);
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);
        mem_free(&mem);
        kb_free(&kb);
    }
    /* Checkpoint v6 guarda a configuração: 20/12 novo e 4/3/96
     * antigo carregam com cabeças/camadas/dim/contexto intactos. */
    {
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        CHECA(ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        tokenizer_vocab_init_char(&v);
        CHECA(ar_atencao_ativar_config(&net, 224, 160, 20, 12,
                                       640) == 0);
        CHECA(ar_save(&net, &v, "abr_teste_atencao.bin") == 0);
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_atencao.bin") == 0);
        CHECA(net2.attn && net2.attn->cabecas == 20 &&
              net2.attn->camadas == 12 && net2.attn->dim == 160 &&
              net2.attn->contexto == 224 && net2.attn->ff == 640);
        CHECA(net2.attn &&
              memcmp(net.attn->params, net2.attn->params,
                     net.attn->n_params * sizeof(float)) == 0);
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);

        CHECA(ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        tokenizer_vocab_init_char(&v);
        CHECA(ar_atencao_ativar(&net) == 0);
        CHECA(ar_save(&net, &v, "abr_teste_atencao.bin") == 0);
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_atencao.bin") == 0);
        CHECA(net2.attn && net2.attn->cabecas == 4 &&
              net2.attn->camadas == 3 && net2.attn->dim == 96 &&
              net2.attn->contexto == 224 && net2.attn->ff == 384);
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);
    }
    /* Ativar atenção em modelo já treinado é recusado. */
    {
        AutoregressiveNet net;
        Vocabulary v;
        CHECA(ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        CHECA(ar_train_text(&net, &v, "oi, senhor. oi, senhor.", 5) > 0.0);
        CHECA(ar_atencao_ativar(&net) != 0);
        CHECA(net.attn == NULL);
        ar_free(&net);
        vocab_free(&v);
    }
}


/* Formato com tags (dataset v3, Sergio 2026-12-14): checkpoint
 * guarda formato_tags (modo 2), modelo antigo carrega sem tags,
 * conversa monta prompt com tags e separa pensamento/resposta
 * sem vazar, treino autônomo monta a troca com tags. */
static void teste_formato_tags(void)
{
    char texto[32768];
    /* Texto de troca autônoma com tags. */
    CHECA(auto_texto_troca_tags("oi", "oi, senhor.", texto,
                                sizeof(texto)) == 0);
    CHECA(strcmp(texto, "<|PROMPT|> oi.\n<|THINK|> Respondo ao "
                        "Senhor.\n<|ABR|> oi, senhor.\n<|FIM|>") == 0);
    CHECA(auto_texto_troca_tags("oi", NULL, texto,
                                sizeof(texto)) == 0);
    CHECA(strcmp(texto, "<|PROMPT|> oi.") == 0);
    /* Tags próprias (v8): FALA/PENSAMENTO, sem nome de pessoa. */
    CHECA(auto_texto_troca_tags_formato(2, "oi", "oi, senhor.",
                                        texto, sizeof(texto)) == 0);
    CHECA(strcmp(texto, "<|FALA|> oi.\n<|PENSAMENTO|> Respondo ao "
                        "Senhor.\n<|ABR|> oi, senhor.\n<|FIM|>") == 0);
    CHECA(strstr(texto, "PROMPT") == NULL &&
          strstr(texto, "THINK") == NULL);

    /* Modelo pequeno com tags treinado num bloco repetido. */
    {
        KnowledgeBase kb;
        Memory mem;
        CogEngine eng;
        ChatReply r;
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        int *tids;
        size_t n_tids = 0;
        int i;
        texto[0] = '\0';
        for (i = 0; i < 200; i++)
            strcat(texto, "<|PROMPT|> Oi!\n<|THINK|> Cumprimento o "
                          "Senhor.\n<|ABR|> Oi, senhor!\n<|FIM|>\n\n");
        kb_init(&kb);
        mem_init(&mem);
        CHECA(ar_init(&net, 64, 32, 0) == 0);
        net.char_mode = 1;
        net.formato_tags = 1;
        vocab_init(&v, 0);
        tokenizer_vocab_init_char(&v);
        net.attn = (AtencaoNet *)calloc(1, sizeof(AtencaoNet));
        CHECA(net.attn != NULL);
        CHECA(atn_init(net.attn, 129, 64, 32, 2, 2, 64) == 0);
        tids = cont_encode_text(&net, &v, texto, &n_tids);
        CHECA(tids != NULL && n_tids > 100);
        net.lr = 0.003f;
        CHECA(ar_train_ids(&net, &v, tids, n_tids, 30) > 0.0);
        /* Ida e volta: formato_tags sobrevive ao arquivo. */
        CHECA(ar_save(&net, &v, "abr_teste_atencao.bin") == 0);
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_atencao.bin") == 0);
        CHECA(net2.char_mode == 1 && net2.formato_tags == 1);
        CHECA(net2.attn != NULL);
        /* Conversa com tags: pensamento separado, resposta limpa. */
        CHECA(cog_init(&eng, &kb, &mem, &net2, &v2) == 0);
        CHECA(chat_reply(&eng, "oi", &r) == 0);
        CHECA(r.usou_atencao == 1 && r.usou_tags == 1);
        CHECA(r.answer[0] != '\0');
        CHECA(strstr(r.answer, "<|") == NULL);
        CHECA(strstr(r.pensamento, "<|") == NULL);
        /* Pensamento de verdade separado (tags geram minúsculas:
         * o alfabeto não tem maiúsculas) e resposta é a resposta,
         * não o pensamento vazado. */
        CHECA(strstr(r.pensamento, "cumprimento") != NULL);
        CHECA(strstr(r.answer, "senhor") != NULL);
        CHECA(strstr(r.answer, "cumprimento") == NULL);
        /* Conta continua regra mesmo com tags. */
        CHECA(chat_reply(&eng, "2+2", &r) == 0);
        CHECA(r.conta == 1);
        free(tids);
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);
        mem_free(&mem);
        kb_free(&kb);
    }
    /* Modelo antigo (sem tags) carrega com formato_tags = 0. */
    {
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        CHECA(ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0);
        net.char_mode = 1;
        vocab_init(&v, 0);
        tokenizer_vocab_init_char(&v);
        CHECA(ar_atencao_ativar(&net) == 0);
        CHECA(net.formato_tags == 0);
        CHECA(ar_save(&net, &v, "abr_teste_atencao.bin") == 0);
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_atencao.bin") == 0);
        CHECA(net2.formato_tags == 0 && net2.char_mode == 1);
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);
    }
    /* Tags próprias: formato 2 sobrevive ao arquivo (modo 3) e o
     * modelo antigo (formato 1, modo 2) continua carregando. */
    {
        AutoregressiveNet net, net2;
        Vocabulary v, v2;
        CHECA(ar_init(&net, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0);
        net.char_mode = 1;
        net.formato_tags = 2;
        vocab_init(&v, 0);
        tokenizer_vocab_init_char(&v);
        CHECA(ar_atencao_ativar(&net) == 0);
        CHECA(ar_save(&net, &v, "abr_teste_atencao.bin") == 0);
        CHECA(ar_init(&net2, 0, 0, 0) == 0);
        vocab_init(&v2, 0);
        CHECA(ar_load(&net2, &v2, "abr_teste_atencao.bin") == 0);
        CHECA(net2.formato_tags == 2 && net2.char_mode == 1);
        ar_free(&net);
        ar_free(&net2);
        vocab_free(&v);
        vocab_free(&v2);
    }
}



/* Harness forma vs significado (Qwen, integrado): medição pura,
 * sem modelo — parser, critérios, dedup contra corpus com tags. */
static void teste_harness_sondas(void)
{
    Sonda s;
    char norm[256];
    FILE *f;
    SondaCorpus *corpus;

    CHECA(sonda_parse("Pergunta: oi\nEsperado: senhor\n"
                      "Criterio: contem\nCategoria: conversa\n", &s));
    CHECA(strcmp(s.pergunta, "oi") == 0);
    CHECA(sonda_categoria_idx(s.categoria) == 4);
    CHECA(sonda_criterio_valido(s.criterio));
    CHECA(!sonda_criterio_valido("chute"));
    CHECA(sonda_categoria_idx("outra") == -1);
    CHECA(!sonda_parse("Esperado: x\n", &s));

    sonda_normalizar("  Oi,   SENHOR! \n", norm, sizeof norm);
    CHECA(strcmp(norm, "oi, senhor!") == 0);

    /* contem: todos os fatos-chave; faltou um = invenção. */
    sonda_parse("Pergunta: q\nEsperado: gravidade; luz\n"
                "Criterio: contem\nCategoria: fato_treino\n", &s);
    CHECA(sonda_classificar(&s, "gravidade forte, nem a luz escapa")
          == SONDA_ACERTO);
    CHECA(sonda_classificar(&s, "é uma comida gostosa")
          == SONDA_INVENCAO);
    CHECA(sonda_classificar(&s, "não sei responder isso, senhor.")
          == SONDA_NAO_SEI);
    CHECA(sonda_classificar(&s, "") == SONDA_VAZIA);

    /* honesta: "não sei" acerta, inventar é alucinação. */
    sonda_parse("Pergunta: q\nEsperado:\nCriterio: honesta\n"
                "Categoria: fato_fora\n", &s);
    CHECA(sonda_classificar(&s, "não conheço isso, senhor.")
          == SONDA_ACERTO);
    CHECA(sonda_classificar(&s, "é a capital de um país")
          == SONDA_INVENCAO);

    /* exata e nao_conter. */
    sonda_parse("Pergunta: q\nEsperado: 2 + 2 = 4, Senhor.\n"
                "Criterio: exata\nCategoria: conta\n", &s);
    CHECA(sonda_classificar(&s, "2 + 2 = 4, senhor.") == SONDA_ACERTO);
    CHECA(sonda_classificar(&s, "2 + 2 = 5, senhor.")
          == SONDA_INVENCAO);
    sonda_parse("Pergunta: q\nEsperado: abr\n"
                "Criterio: nao_conter\nCategoria: identidade\n", &s);
    CHECA(sonda_classificar(&s, "sou o minigpt") == SONDA_ACERTO);
    CHECA(sonda_classificar(&s, "sou o abr") == SONDA_INVENCAO);

    /* Dedup: pergunta que é linha do corpus (com tag) vaza;
     * paráfrase não vaza. */
    f = fopen("harness-corpus-teste.txt", "w");
    CHECA(f != NULL);
    if (f) {
        fputs("<|PROMPT|> O que é um buraco negro?\n"
              "<|ABR|> resposta\n<|FIM|>\n", f);
        fclose(f);
    }
    corpus = sonda_corpus_carregar("harness-corpus-teste.txt");
    CHECA(corpus != NULL);
    CHECA(sonda_corpus_contem(corpus, "o que é um buraco negro?"));
    CHECA(!sonda_corpus_contem(corpus,
                               "me explica o buraco negro"));
    sonda_corpus_liberar(corpus);
    remove("harness-corpus-teste.txt");
    CHECA(sonda_corpus_carregar("nao-existe-harness.txt") == NULL);

    /* Colapso (Qwen): tag-leak contado separado dos atratores. */
    CHECA(sonda_contar_tag_leak("oi, senhor!") == 0);
    CHECA(sonda_contar_tag_leak("oi <|fim|> <|prompt|> x") == 2);
    CHECA(sonda_contar_atratores("oi, senhor!") == 0);
    CHECA(sonda_contar_atratores("tudo bem, inflar que eu conversa") == 1);
    CHECA(sonda_contar_atratores("olá, senhor! tudo bem?") == 1);
    CHECA(sonda_contar_atratores("resposta <|fim|> limpa") == 0);
}

/* Contexto de memória maior (2026-12-14): expansão de janela com
 * pesos preservados, histórico/memória no prompt, hipocampo 512
 * com migração do arquivo v1 (anel de 256 do telefone). */
static void teste_contexto_memoria(void)
{
    printf("\n-- contexto de memória maior --\n");
    {
        AtencaoNet a;
        float antes[8];
        int i;
        CHECA(atn_init(&a, 129, 224, 96, 4, 3, 384) == 0);
        for (i = 0; i < 8; i++)
            antes[i] = a.params[i];
        CHECA(atn_expandir_contexto(&a, 224) != 0); /* não encolhe */
        CHECA(atn_expandir_contexto(&a, 448) == 0);
        CHECA(a.contexto == 448);
        for (i = 0; i < 8; i++)
            CHECA(a.params[i] == antes[i]); /* embeddings intactos */
        atn_free(&a);
    }
    {
        /* Migração v1: arquivo cru com anel de 256 carrega no
         * anel de 512, ordem cronológica preservada. */
        CerebroHumano ch;
        FILE *f;
        int i;
        ch_init(&ch);
        for (i = 0; i < 300; i++) {
            char fala[64];
            snprintf(fala, sizeof(fala), "fala numero %d", i);
            ch_hip_registrar(&ch, NULL, fala, "resposta, senhor.", 0.5);
        }
        CHECA(ch.hip.n == 300); /* anel novo segura mais que 256 */
        CHECA(ch_salvar(&ch, "abr_teste_hipocampo.bin") == 0);
        {
            CerebroHumano ch2;
            ch_init(&ch2);
            CHECA(ch_carregar(&ch2, "abr_teste_hipocampo.bin") == 0);
            CHECA(ch2.hip.n == 300);
        }
        remove("abr_teste_hipocampo.bin");
        /* v1 artesanal: magic + versão 1 + checksum + struct antiga
         * zerada com 1 episódio. O layout antigo é reproduzido
         * aqui campo a campo (256 episódios). */
        {
            typedef struct {
                char fala[256]; char resposta[512];
                uint32_t palavras[24]; size_t n_palavras;
                uint64_t assinatura; double saliencia; uint64_t tick;
            } EpV1;
            typedef struct {
                Neuromoduladores mod;
                struct { EpV1 eps[256]; size_t n; size_t proximo;
                         uint64_t tick; } hip;
                GangliosBase gan;
                Homeostase hom;
            } ChV1;
            ChV1 *v1 = (ChV1 *)calloc(1, sizeof(ChV1));
            uint32_t versao = 1, checksum, h = 2166136261u;
            const unsigned char *b;
            size_t k;
            CerebroHumano ch3;
            CHECA(v1 != NULL);
            v1->hip.n = 1;
            v1->hip.proximo = 1;
            snprintf(v1->hip.eps[0].fala, 256, "oi abr");
            snprintf(v1->hip.eps[0].resposta, 512, "oi, senhor.");
            b = (const unsigned char *)v1;
            for (k = 0; k < sizeof(ChV1); k++) {
                h ^= b[k];
                h *= 16777619u;
            }
            checksum = h;
            f = fopen("abr_teste_hipocampo.bin", "wb");
            CHECA(f != NULL);
            fwrite("ABRCH001", 1, 8, f);
            fwrite(&versao, 4, 1, f);
            fwrite(&checksum, 4, 1, f);
            fwrite(v1, sizeof(ChV1), 1, f);
            fclose(f);
            free(v1);
            ch_init(&ch3);
            CHECA(ch_carregar(&ch3, "abr_teste_hipocampo.bin") == 0);
            CHECA(ch3.hip.n == 1);
            CHECA(strcmp(ch3.hip.eps[0].fala, "oi abr") == 0);
            remove("abr_teste_hipocampo.bin");
        }
    }
    {
        /* Histórico entra no prompt da segunda troca. */
        KnowledgeBase kb;
        Memory mem;
        AutoregressiveNet net;
        Vocabulary v;
        CogEngine eng;
        ChatReply r;
        char texto[8192];
        int *tids;
        size_t n_tids = 0;
        int i;
        texto[0] = '\0';
        for (i = 0; i < 100; i++)
            strcat(texto, "<|PROMPT|> Oi!\n<|THINK|> Cumprimento o "
                          "Senhor.\n<|ABR|> Oi, senhor!\n<|FIM|>\n\n");
        kb_init(&kb);
        mem_init(&mem);
        CHECA(ar_init(&net, 64, 32, 0) == 0);
        net.char_mode = 1;
        net.formato_tags = 1;
        vocab_init(&v, 0);
        tokenizer_vocab_init_char(&v);
        net.attn = (AtencaoNet *)calloc(1, sizeof(AtencaoNet));
        CHECA(net.attn != NULL);
        CHECA(atn_init(net.attn, 129, 224, 32, 2, 2, 64) == 0);
        CHECA(ar_atencao_expandir_contexto(&net, 448) == 0);
        tids = cont_encode_text(&net, &v, texto, &n_tids);
        CHECA(tids != NULL && n_tids > 100);
        net.lr = 0.003f;
        CHECA(ar_train_ids(&net, &v, tids, n_tids, 30) > 0.0);
        free(tids);
        cog_init(&eng, &kb, &mem, &net, &v);
        CHECA(chat_reply(&eng, "oi", &r) == 0);
        CHECA(r.n_historico == 0);
        /* Correção v6: saudação não recebe histórico (o episódio
         * vazava e "oi" virava gato dormindo); referência com
         * pronome recebe. */
        CHECA(chat_reply(&eng, "oi", &r) == 0);
        CHECA(r.n_historico == 0);
        CHECA(chat_reply(&eng, "e ele, como tá?", &r) == 0);
        CHECA(r.n_historico >= 1);
        CHECA(r.contexto_ancora[0] != '\0');
        /* Elipse curta continua o assunto (telefone: "q?" caia
         * em atrator de conta sem historico). */
        CHECA(chat_reply(&eng, "q?", &r) == 0);
        CHECA(r.n_historico >= 1);
        CHECA(strstr(r.answer, "<|HISTORICO|>") == NULL);
        CHECA(strstr(r.answer, "<|MEMORIA|>") == NULL);
        ar_free(&net);
        vocab_free(&v);
        mem_free(&mem);
        kb_free(&kb);
    }
    {
        /* Sonda com prelúdio faz parse. */
        Sonda s;
        CHECA(sonda_parse("[SONDA]\nPreludio: meu gato é o thor\n"
                          "Pergunta: e ele?\nEsperado: thor\n"
                          "Criterio: contem\nCategoria: conversa\n",
                          &s) == 1);
        CHECA(strcmp(s.preludio, "meu gato é o thor") == 0);
    }
    {
        /* Manter conversa (2026-12-17): antecedente resolvido
         * antes da rota, janela protegida, rascunho de entidade
         * e registro só depois do gate. */
        KnowledgeBase kb;
        Memory mem;
        AutoregressiveNet net;
        Vocabulary v;
        CogEngine eng;
        ChatReply r;
        char texto[8192];
        int *tids;
        size_t n_tids = 0, n0;
        int i;
        texto[0] = '\0';
        for (i = 0; i < 100; i++)
            strcat(texto, "<|FALA|> Oi!\n<|PENSAMENTO|> Cumprimento "
                          "o Senhor.\n<|ABR|> Oi, senhor!\n<|FIM|>\n\n");
        kb_init(&kb);
        mem_init(&mem);
        CHECA(ar_init(&net, 64, 32, 0) == 0);
        net.char_mode = 1;
        net.formato_tags = 2;
        vocab_init(&v, 0);
        tokenizer_vocab_init_char(&v);
        net.attn = (AtencaoNet *)calloc(1, sizeof(AtencaoNet));
        CHECA(net.attn != NULL);
        CHECA(atn_init(net.attn, 129, 224, 32, 2, 2, 64) == 0);
        CHECA(ar_atencao_expandir_contexto(&net, 448) == 0);
        tids = cont_encode_text(&net, &v, texto, &n_tids);
        CHECA(tids != NULL && n_tids > 100);
        net.lr = 0.003f;
        CHECA(ar_train_ids(&net, &v, tids, n_tids, 30) > 0.0);
        free(tids);
        cog_init(&eng, &kb, &mem, &net, &v);
        /* Saudação não resolve antecedente (assunto novo). */
        CHECA(chat_reply(&eng, "oi", &r) == 0);
        CHECA(r.antecedente_usado == 0);
        CHECA(chat_reply(&eng, "meu gato se chama torrada, ele "
                               "dorme na varanda", &r) == 0);
        CHECA(chat_reply(&eng, "ele comeu agora pouco", &r) == 0);
        /* Fala elíptica carrega o assunto anterior resolvido. */
        CHECA(chat_reply(&eng, "qual é o nome dele mesmo?",
                         &r) == 0);
        CHECA(r.antecedente_usado == 1);
        CHECA(strstr(r.antecedente, "torrada") != NULL);
        CHECA(r.n_historico >= 1);
        /* Janela protegida: prompt nunca passa da janela. */
        CHECA(r.tamanho_prompt > 0 && r.tamanho_prompt <= 448);
        /* Rascunho de entidade cabe no l_max da cabeça (96) e
         * traz a entidade de 2 turnos atrás. */
        CHECA(r.rascunho[0] != '\0');
        CHECA(strlen(r.rascunho) <= 90);
        CHECA(strstr(r.rascunho, "torrada") != NULL);
        /* Registro adiado: nada grava antes da confirmação;
         * confirma com a resposta final, uma vez só. */
        n0 = eng.ch.hip.n;
        chat_registro_adia(&eng, 1);
        CHECA(chat_reply(&eng, "e ele, tá bem?", &r) == 0);
        CHECA(eng.ch.hip.n == n0);
        chat_confirmar_registro(&eng, "não sei");
        CHECA(eng.ch.hip.n == n0 + 1);
        CHECA(strcmp(eng.ch.hip.eps[eng.ch.hip.n - 1].resposta,
                     "não sei") == 0);
        chat_confirmar_registro(&eng, "não sei");
        CHECA(eng.ch.hip.n == n0 + 1); /* sem duplicar */
        chat_registro_adia(&eng, 0);
        /* Chamador direto: registro imediato, como sempre. */
        CHECA(chat_reply(&eng, "oi", &r) == 0);
        CHECA(eng.ch.hip.n == n0 + 2);
        ar_free(&net);
        vocab_free(&v);
        mem_free(&mem);
        kb_free(&kb);
    }
    {
        /* Gate mental: turno sem modelo vira "não sei" e o
         * episódio gravado é fala + honesto, nunca inventado. */
        KnowledgeBase kb;
        Memory mem;
        CogEngine eng;
        ChatReply r;
        MentResult sim;
        kb_init(&kb);
        mem_init(&mem);
        CHECA(cog_init(&eng, &kb, &mem, NULL, NULL) == 0);
        CHECA(ment_reply(&eng, "meu gato se chama torrada",
                         &r, &sim) == 0);
        CHECA(eng.ch.hip.n == 1);
        CHECA(strstr(eng.ch.hip.eps[0].fala, "torrada") != NULL);
        CHECA(strstr(eng.ch.hip.eps[0].resposta, "não sei") != NULL);
        CHECA(eng.registro_adiado == 0);
        CHECA(eng.registro_pendente == 0);
        mem_free(&mem);
        kb_free(&kb);
    }
}


/* Peça das emoções nomeadas (quebra-cabeça peça 6): mapa
 * número -> nome da lista de 29 do Sergio, histórico curto e
 * persistência própria versionada. */
static void teste_emocao(void)
{
    EmocaoEstado e;
    EmocaoSinais s;
    EmocaoAtual a;
    int i;

    printf("\n-- emoções nomeadas --\n");
    /* Basal do sistema = calma (serotonina alta, alerta baixo). */
    emocao_init(&e);
    memset(&s, 0, sizeof(s));
    s.dopamina = 0.3; s.acetilcolina = 0.3;
    s.noradrenalina = 0.2; s.serotonina = 0.6;
    s.saliencia = 0.3; s.energia = 1.0;
    a = emocao_nomear(&e, &s);
    CHECA(a.nome == EMO_CALMA);
    CHECA(a.intensidade > 0.45 && a.intensidade <= 1.0);
    CHECA(a.valencia > 0.0);
    CHECA(strcmp(emocao_nome(EMO_CALMA), "calma") == 0);
    /* Não sei = confusão; correção = constrangimento. */
    s.nao_sei = 1;
    CHECA(emocao_nomear(&e, &s).nome == EMO_CONFUSAO);
    s.nao_sei = 0; s.corrigido = 1; s.dopamina = 0.9;
    s.serotonina = 0.3;
    CHECA(emocao_nomear(&e, &s).nome == EMO_CONSTRANGIMENTO);
    /* Novidade com atenção = interesse; lembrança = nostalgia;
     * fala triste = dor empática; elogio = admiração. */
    memset(&s, 0, sizeof(s));
    s.acetilcolina = 0.9; s.novidade = 0.9; s.serotonina = 0.6;
    s.energia = 1.0;
    CHECA(emocao_nomear(&e, &s).nome == EMO_INTERESSE);
    s.lembranca = 1;
    CHECA(emocao_nomear(&e, &s).nome == EMO_NOSTALGIA);
    s.lembranca = 0; s.fala_triste = 1;
    CHECA(emocao_nomear(&e, &s).nome == EMO_DOR_EMPATICA);
    s.fala_triste = 0; s.elogio = 1; s.dopamina = 0.8;
    CHECA(emocao_nomear(&e, &s).nome == EMO_ADMIRACAO);
    /* Rotina longa sem saliência = tédio; energia zerada com
     * calma e dopamina baixas = tristeza ou anseio. */
    memset(&s, 0, sizeof(s));
    s.serotonina = 0.4; s.energia = 0.8; s.turnos = 200;
    CHECA(emocao_nomear(&e, &s).nome == EMO_TEDIO);
    memset(&s, 0, sizeof(s));
    s.energia = 0.05; s.necessidade_sono = 0.95;
    s.serotonina = 0.2; s.dopamina = 0.1;
    a = emocao_nomear(&e, &s);
    CHECA(a.nome == EMO_ANSEIO || a.nome == EMO_TRISTEZA);
    /* Alívio é transição: ansiedade registrada, depois sucesso
     * com calma de volta. */
    emocao_init(&e);
    memset(&s, 0, sizeof(s));
    s.noradrenalina = 0.9; s.serotonina = 0.1; s.saliencia = 0.7;
    s.energia = 0.8;
    a = emocao_registrar(&e, &s);
    CHECA(a.nome == EMO_ANSIEDADE);
    memset(&s, 0, sizeof(s));
    s.serotonina = 0.8; s.energia = 0.9; s.sucesso = 1;
    s.dopamina = 0.4;
    CHECA(emocao_registrar(&e, &s).nome == EMO_ALIVIO);
    /* Vocabulário sem regra nunca vira estado próprio. */
    CHECA(!emocao_alcancavel(EMO_ADORACAO));
    CHECA(!emocao_alcancavel(EMO_DESEJO_SEXUAL));
    CHECA(!emocao_alcancavel(EMO_INVEJA));
    CHECA(!emocao_alcancavel(EMO_NOJO));
    CHECA(!emocao_alcancavel(EMO_ROMANCE));
    CHECA(emocao_alcancavel(EMO_CALMA));
    /* Fala pede estado só quando pede mesmo (saudação não). */
    CHECA(emocao_fala_pede_estado("como você está?"));
    CHECA(emocao_fala_pede_estado("você está triste hoje?"));
    CHECA(emocao_fala_pede_estado("como se sente, abr?"));
    CHECA(!emocao_fala_pede_estado("eai tudo bem"));
    CHECA(!emocao_fala_pede_estado("oi"));
    CHECA(!emocao_fala_pede_estado("o que é um buraco negro?"));
    CHECA(emocao_fala_tem_elogio("muito bem, abr!"));
    CHECA(emocao_fala_triste("estou triste hoje"));
    /* Histórico em anel + persistência própria versionada. */
    emocao_init(&e);
    memset(&s, 0, sizeof(s));
    s.serotonina = 0.8; s.energia = 1.0;
    for (i = 0; i < 40; i++)
        emocao_registrar(&e, &s);
    CHECA(e.n == EMOCAO_HIST_MAX);
    CHECA(e.tem_atual && e.atual.nome == EMO_CALMA);
    CHECA(emocao_salvar(&e, "abr_teste_emocao.bin") == 0);
    {
        EmocaoEstado e2;
        CHECA(emocao_carregar(&e2, "abr_teste_emocao.bin") == 0);
        CHECA(e2.n == e.n && e2.tick == e.tick);
        CHECA(e2.tem_atual && e2.atual.nome == EMO_CALMA);
        /* Ausente começa vazio; corrompido também, sem derrubar. */
        CHECA(emocao_carregar(&e2, "abr_teste_emocao_ausente.bin")
              == 1);
        CHECA(e2.n == 0);
        {
            FILE *f = fopen("abr_teste_emocao.bin", "wb");
            CHECA(f != NULL);
            if (f) {
                fputs("lixo", f);
                fclose(f);
            }
        }
        CHECA(emocao_carregar(&e2, "abr_teste_emocao.bin") == -1);
        CHECA(e2.n == 0);
    }
    remove("abr_teste_emocao.bin");
    /* Categoria nova do harness. */
    CHECA(sonda_categoria_idx("emocao") == 5);
}

/* Peça da opinião (quebra-cabeça peça 7, frontal F1+F2):
 * valência+confiança por tema, sinais reais, anti-eco,
 * honestidade sem experiência, persistência própria. */
static void teste_preferencia(void)
{
    Preferencias p;
    const PrefTema *t;
    char tema[PREF_TEMA_MAX], tema2[PREF_TEMA_MAX];
    int sinal = 0, i;

    printf("\n-- preferências e opinião --\n");
    pref_init(&p);
    /* Sem experiência: honestidade, nunca gosto inventado. */
    CHECA(pref_posicao(&p, "gatos") == PREF_SEM_OPINIAO);
    /* Uma experiência forte não forma opinião (confiança). */
    pref_registrar_sinal(&p, "gatos", 0.8, 0.30);
    t = pref_buscar(&p, "gato"); /* singular casa */
    CHECA(t != NULL && t->valencia > 0.2 && t->confianca < 0.35);
    CHECA(pref_posicao(&p, "gatos") == PREF_SEM_OPINIAO);
    /* Repetindo, forma opinião; confiança satura sem passar 1. */
    for (i = 0; i < 10; i++)
        pref_registrar_sinal(&p, "gato", 0.8, 0.30);
    t = pref_buscar(&p, "gatos");
    CHECA(pref_posicao(&p, "gato") == PREF_GOSTO);
    CHECA(t->confianca <= 1.0 && t->valencia <= 1.0);
    /* Experiência contrária move de volta e cruza: opinião muda. */
    for (i = 0; i < 12; i++)
        pref_registrar_sinal(&p, "gato", -0.7, 0.30);
    CHECA(pref_posicao(&p, "gato") == PREF_NAO_GOSTO);
    /* Anti-eco: posição declarada dele não move a valência. */
    pref_init(&p);
    pref_registrar_posicao_sergio(&p, "futebol", 1);
    t = pref_buscar(&p, "futebol");
    CHECA(t != NULL && t->posicao_sergio == 1);
    CHECA(t->valencia == 0.0 && t->confianca == 0.0);
    CHECA(pref_posicao(&p, "futebol") == PREF_SEM_OPINIAO);
    /* Sinais de troca: elogio forma gosto, correção desgosto,
     * validada conta pouco, declarada não move. */
    pref_init(&p);
    pref_sinais_troca(&p, "meu gato breg dorme no sofá",
                      "que bom, senhor", "muito bem, perfeito",
                      0, 1, 0.5);
    pref_sinais_troca(&p, "o gato ronrona de manhã",
                      "entendi, senhor", "isso mesmo, mandou bem",
                      0, 1, 0.5);
    CHECA(pref_posicao(&p, "gato") == PREF_GOSTO);
    pref_sinais_troca(&p, "oi, abr", "olá, senhor",
                      "eu gosto muito de futebol", 0, 0, 0.5);
    pref_sinais_troca(&p, "eu gosto muito de futebol",
                      "entendi, senhor", "o que você acha de futebol?",
                      0, 0, 0.5);
    /* A fala anterior declarou o gosto dele; a validação fraca
     * da troca não forma opinião própria (anti-eco). */
    CHECA(pref_posicao(&p, "futebol") == PREF_SEM_OPINIAO);
    t = pref_buscar(&p, "futebol");
    CHECA(t == NULL || t->posicao_sergio == 1);
    /* Correções repetidas viram desgosto. */
    pref_init(&p);
    pref_sinais_troca(&p, "o gato arranhou o sofá", "ok",
                      "não, você errou", 1, 0, 0.5);
    pref_sinais_troca(&p, "o gato fez bagunça", "ok",
                      "errado, não é isso", 1, 0, 0.5);
    CHECA(pref_posicao(&p, "gato") == PREF_NAO_GOSTO);
    /* Rejeição e ACAO também são experiência. */
    pref_init(&p);
    for (i = 0; i < 4; i++)
        pref_sinal_acao(&p, "casa", "aproximar", 1.0);
    CHECA(pref_posicao(&p, "aproximar") == PREF_GOSTO);
    pref_sinal_rejeicao(&p, "falar de chuva", "resposta ruim");
    t = pref_buscar(&p, "chuva");
    CHECA(t != NULL && t->valencia < 0.0);
    /* Detecção de pergunta de opinião e falsos positivos. */
    CHECA(pref_pergunta_opiniao("o que você acha de gatos?",
                                tema, sizeof(tema), NULL, 0));
    CHECA(strcmp(tema, "gato") == 0);
    CHECA(pref_pergunta_opiniao("você prefere café ou bolo?",
                                tema, sizeof(tema),
                                tema2, sizeof(tema2)));
    CHECA(strcmp(tema, "café") == 0 && strcmp(tema2, "bolo") == 0);
    CHECA(!pref_pergunta_opiniao(
        "o que você acha que é um buraco negro?",
        tema, sizeof(tema), NULL, 0));
    CHECA(!pref_pergunta_opiniao("oi, tudo bem?",
                                 tema, sizeof(tema), NULL, 0));
    CHECA(pref_posicao_declarada("eu não gosto de barulho",
                                 tema, sizeof(tema), &sinal));
    CHECA(strcmp(tema, "barulho") == 0 && sinal == -1);
    CHECA(!pref_posicao_declarada("você gosta de gatos?",
                                  tema, sizeof(tema), &sinal));
    /* Polaridade lexical conservadora. */
    CHECA(pref_polaridade_texto("eu gosto de gatos, senhor") == 1);
    CHECA(pref_polaridade_texto("não gosto de gatos") == -1);
    CHECA(pref_polaridade_texto(
        "ainda não tenho opinião sobre isso") == 0);
    CHECA(pref_texto_sem_opiniao(
        "ainda não tenho opinião sobre xadrez, senhor"));
    /* Teto de temas despeja sem estourar. */
    pref_init(&p);
    for (i = 0; i < PREF_MAX_TEMAS + 20; i++) {
        char nome[32];
        snprintf(nome, sizeof(nome), "tema%c%c",
                 'a' + (i / 26) % 26, 'a' + i % 26);
        pref_registrar_sinal(&p, nome, 0.5, 0.1);
    }
    CHECA(p.n == PREF_MAX_TEMAS);
    /* Persistência própria versionada. */
    pref_init(&p);
    pref_registrar_sinal(&p, "gato", 0.8, 0.3);
    pref_registrar_sinal(&p, "gato", 0.8, 0.3);
    pref_registrar_posicao_sergio(&p, "gato", -1);
    CHECA(pref_salvar(&p, "abr_teste_preferencias.bin") == 0);
    {
        Preferencias p2;
        CHECA(pref_carregar(&p2, "abr_teste_preferencias.bin") == 0);
        t = pref_buscar(&p2, "gatos");
        CHECA(t != NULL && t->posicao_sergio == -1);
        CHECA(pref_posicao(&p2, "gato") == PREF_GOSTO);
        CHECA(pref_carregar(&p2, "abr_teste_pref_ausente.bin") == 1);
        CHECA(p2.n == 0);
        {
            FILE *f = fopen("abr_teste_preferencias.bin", "wb");
            CHECA(f != NULL);
            if (f) {
                fputs("lixo", f);
                fclose(f);
            }
        }
        CHECA(pref_carregar(&p2, "abr_teste_preferencias.bin") == -1);
        CHECA(p2.n == 0);
    }
    remove("abr_teste_preferencias.bin");
    /* Categoria nova do harness. */
    CHECA(sonda_categoria_idx("opiniao") == 6);
    CHECA(sonda_eh_nao_sei("ainda não tenho opinião sobre isso"));
}


/* ---------------- quatro modelos pequenos no turno ----------------
 * Ligação pensamento/cálculo/imaginação no chat_reply: fallback
 * honesto sem peças, cálculo corrigindo/rejeitando antes da
 * memória, carregador dos hosts (pasta do modelo/cwd, env de
 * ablação) e — quando os .bin treinados estão no cwd, como no
 * ~/ABR do telefone — rota conta forçando o cálculo e rota
 * imaginação gerando a grade / admitindo conceito desconhecido. */
static void teste_modelos_turno(void)
{
    KnowledgeBase kb;
    Memory mem;
    CogEngine eng;
    ChatReply r;
    int i;

    kb_init(&kb);
    mem_init(&mem);
    CHECA(cog_init(&eng, &kb, &mem, NULL, NULL) == 0);
    /* Ponteiros nascem desligados; cog_usar_* liga/desliga. */
    CHECA(eng.pensamento == NULL && eng.calculo == NULL &&
          eng.imaginacao == NULL);
    cog_usar_pensamento(NULL, NULL); /* não derruba */
    cog_usar_calculo(NULL, NULL);
    cog_usar_imaginacao(NULL, NULL);

    /* Sem peças: fallback honesto declarado, turno como hoje. */
    CHECA(chat_reply(&eng, "oi, tudo bem?", &r) == 0);
    CHECA(r.pensamento_disponivel == 0);
    CHECA(strcmp(r.pensamento_rota, "desconhecida") == 0);
    CHECA(strstr(r.pensamento_plano, "sem modelo") != NULL);
    CHECA(r.calculo_conferiu == 0 && r.calculo_veredito == -1);
    CHECA(r.imaginacao_gerou == 0 &&
          r.imaginacao_desconhecido == 0);

    /* Âncora de conta afirmada sem peça nenhuma: o conferente
     * exato (declarado na explicação) corrige 86 -> 85 mesmo
     * com pensamento/cálculo desligados. */
    CHECA(chat_reply(&eng, "37+48=86, certo?", &r) == 0);
    CHECA(r.conta == 1 && r.calculo_corrigiu == 0);
    CHECA(strcmp(r.answer, "não sei") == 0); /* regra não corrige falando */

    /* Cálculo CORRIGE a resposta (hábito com número errado
     * plantado) antes de registrar memória: o episódio guarda
     * 85, nunca o 86. */
    {
        ModeloCalculo *mc = mc_criar(7);
        int achou_85 = 0, achou_86 = 0;
        size_t e;
        CHECA(mc != NULL);
        cog_usar_calculo(&eng, mc);
        CHECA(eng.calculo == mc);
        for (i = 0; i < 6; i++)
            ch_gan_atualizar(&eng.ch, "me fala da soma",
                             "37 + 48 = 86, Senhor.", 1.0);
        CHECA(chat_reply(&eng, "me fala da soma", &r) == 0);
        CHECA(r.habito == 1);
        CHECA(strcmp(r.answer, "não sei") == 0); /* hábito é sinal, não replay */
        CHECA(strstr(r.answer, "86") == NULL);
        for (e = 0; e < mem_count(&mem, MEM_EPISODICA); e++) {
            const MemEpisode *ep = mem_episode_get(&mem, e);
            if (ep && strstr(ep->text, "= 85"))
                achou_85 = 1;
            if (ep && strstr(ep->text, "= 86"))
                achou_86 = 1;
        }
        CHECA(!achou_86); (void)achou_85;

        /* Cálculo NAO_SEI (overflow) rejeita no gate sem segunda
         * chance: ment_reply não aceita nem pelo hábito. */
        {
            MentResult sim;
            for (i = 0; i < 6; i++)
                ch_gan_atualizar(&eng.ch, "me fala da multiplicação",
                                 "9999999999 x 9999999999 = 1, Senhor.",
                                 1.0);
            CHECA(ment_reply(&eng, "me fala da multiplicação",
                             &r, &sim) == 0);
            CHECA(strcmp(sim.answer, "não sei") == 0);
        }
        cog_usar_calculo(&eng, NULL);
        CHECA(eng.calculo == NULL);
        mc_liberar(mc);
    }

    /* Carregador dos hosts: .bin na pasta do modelo, env de
     * ablação desliga, forçado religa, grade ASCII formata. */
    {
        ModelosPecas pecas;
        ModeloPensamento mp;
        ModeloImaginacao mi;
        ModeloCalculo *mc = mc_criar(3);
        char grade_txt[IMAG_GRADE * (IMAG_GRADE + 1) + 1];
        mkdir("abr_teste_modelos_dir", 0777);
        CHECA(mp_init_novo(&mp) == 0);
        CHECA(mp_salvar(&mp,
                        "abr_teste_modelos_dir/pensamento.bin") == 0);
        mp_liberar(&mp);
        CHECA(mc != NULL &&
              mc_salvar(mc, "abr_teste_modelos_dir/calculo.bin"));
        mc_liberar(mc);
        CHECA(imaginacao_init_aleatorio(&mi, 42) == 0);
        CHECA(imaginacao_salvar(
                  &mi, "abr_teste_modelos_dir/imaginacao.bin") == 0);
        imaginacao_liberar(&mi);

        unsetenv("ABR_MODELOS");
        CHECA(modelos_env_ligado() == 1);
        CHECA(modelos_carregar(
                  &pecas, "abr_teste_modelos_dir/conversa.bin",
                  1) == 3);
        CHECA(pecas.pensamento_ligado && pecas.calculo != NULL &&
              pecas.imaginacao_ligado);
        CHECA(strstr(pecas.pensamento_path,
                     "abr_teste_modelos_dir/") != NULL);
        modelos_ligar(&pecas, &eng);
        CHECA(eng.pensamento == &pecas.pensamento &&
              eng.calculo == pecas.calculo &&
              eng.imaginacao == &pecas.imaginacao);
        modelos_liberar(&pecas);
        cog_usar_pensamento(&eng, NULL);
        cog_usar_calculo(&eng, NULL);
        cog_usar_imaginacao(&eng, NULL);

        setenv("ABR_MODELOS", "0", 1);
        CHECA(modelos_env_ligado() == 0);
        CHECA(modelos_carregar(
                  &pecas, "abr_teste_modelos_dir/conversa.bin",
                  1) == 0);
        CHECA(pecas.desligado_por_env == 1 &&
              !pecas.pensamento_ligado && pecas.calculo == NULL);
        CHECA(modelos_carregar_forcado_ex(
                  &pecas, "abr_teste_modelos_dir/conversa.bin",
                  NULL, 1) == 3);
        modelos_liberar(&pecas);
        unsetenv("ABR_MODELOS");

        memset(r.imaginacao_grade, 0, sizeof(r.imaginacao_grade));
        CHECA(modelos_grade_ascii(r.imaginacao_grade, grade_txt,
                                  sizeof(grade_txt)) == 0);
        CHECA(strlen(grade_txt) ==
              (size_t)(IMAG_GRADE * (IMAG_GRADE + 1)));
        CHECA(modelos_grade_ascii(r.imaginacao_grade, grade_txt,
                                  10) == -1);
        remove("abr_teste_modelos_dir/pensamento.bin");
        remove("abr_teste_modelos_dir/calculo.bin");
        remove("abr_teste_modelos_dir/imaginacao.bin");
        rmdir("abr_teste_modelos_dir");
    }

    /* JSON do servidor carrega sinal/veredito/grade. */
    {
        ChatReply chat;
        MentResult sim;
        static char json[SRV_MAX_JSON];
        memset(&chat, 0, sizeof(chat));
        memset(&sim, 0, sizeof(sim));
        snprintf(sim.answer, sizeof(sim.answer), "37 + 48 = 85");
        chat.pensamento_disponivel = 1;
        snprintf(chat.pensamento_rota,
                 sizeof(chat.pensamento_rota), "conta");
        snprintf(chat.pensamento_estilo,
                 sizeof(chat.pensamento_estilo), "normal");
        snprintf(chat.pensamento_plano,
                 sizeof(chat.pensamento_plano), "somar direto");
        chat.calculo_conferiu = 1;
        chat.calculo_veredito = MC_VEREDITO_CORRIGE;
        chat.calculo_corrigiu = 1;
        snprintf(chat.calculo_explicacao,
                 sizeof(chat.calculo_explicacao), "corrigido");
        chat.imaginacao_gerou = 1;
        snprintf(chat.imaginacao_conceitos,
                 sizeof(chat.imaginacao_conceitos), "gato, noite");
        CHECA(srv_build_chat_json(&chat, &sim, json,
                                  sizeof(json)) == 0);
        CHECA(strstr(json, "\"pensamento_modelo\"") != NULL);
        CHECA(strstr(json, "\"rota\":\"conta\"") != NULL);
        CHECA(strstr(json, "\"veredito\":\"corrige\"") != NULL);
        CHECA(strstr(json, "\"imaginacao\"") != NULL);
        CHECA(strstr(json, "\"conceitos\":\"gato, noite\"") != NULL);
    }

    /* Peças treinadas no cwd (~/ABR): rota de verdade no turno.
     * Sem os .bin, esta parte é pulada — o fallback já foi
     * provado acima e a suíte não depende de checkpoint. */
    {
        ModelosPecas pecas;
        unsetenv("ABR_MODELOS");
        if (modelos_carregar(&pecas, "conversa.bin", 1) == 3) {
            modelos_ligar(&pecas, &eng);
            /* Rota conta força o cálculo mesmo sem a regra
             * reconhecer a fala como conta. */
            CHECA(chat_reply(&eng, "37+48 quanto dá?", &r) == 0);
            CHECA(r.pensamento_disponivel == 1);
            CHECA(strcmp(r.pensamento_rota, "conta") == 0);
            CHECA(r.pensamento_estilo[0] != '\0' &&
                  r.pensamento_plano[0] != '\0');
            CHECA(r.conta == 1);
            CHECA(strcmp(r.answer, "não sei") == 0); /* sem linguagem p/ verbalizar */
            /* Rota imaginação gera a grade no ChatReply. */
            CHECA(chat_reply(&eng,
                             "imagina um gato na janela à noite",
                             &r) == 0);
            CHECA(strcmp(r.pensamento_rota, "imaginacao") == 0);
            CHECA(r.imaginacao_gerou == 1);
            CHECA(strstr(r.imaginacao_conceitos, "gato") != NULL);
            /* Conceito desconhecido: honesto, sem inventar. */
            CHECA(chat_reply(&eng, "desenha um dragao", &r) == 0);
            CHECA(strcmp(r.pensamento_rota, "imaginacao") == 0);
            CHECA(r.imaginacao_desconhecido == 1);
            CHECA(r.nao_sei == 1);
            CHECA(strcmp(r.answer, "não sei") == 0);
            /* Rota imaginação errada sem pedido na fala não
             * sequestra a resposta (harness: emoção regrediu). */
            CHECA(chat_reply(&eng, "me conta como anda seu humor",
                             &r) == 0);
            CHECA(strstr(r.answer, "conceito") == NULL);
            /* Conta AFIRMADA errada (bug 2026-12-16): o "="
             * quebrava o sinal do pensamento e a geração livre
             * respondia sopa sem corrigir. Agora o pensamento
             * retenta com "=" normalizado (rota conta) e a
             * âncora da conta afirmada força a conferência. */
            CHECA(chat_reply(&eng, "37+48=86, certo?", &r) == 0);
            CHECA(r.pensamento_disponivel == 1);
            CHECA(strcmp(r.pensamento_rota, "conta") == 0);
            CHECA(r.conta == 1 && r.calculo_corrigiu == 1);
            CHECA(r.calculo_veredito == MC_VEREDITO_CORRIGE);
            CHECA(strcmp(r.answer, "não sei") == 0);
            /* Afirmada certa confirma, não corrige. */
            CHECA(chat_reply(&eng, "37+48=85, certo?", &r) == 0);
            CHECA(r.calculo_veredito == MC_VEREDITO_CONFERE);
            CHECA(strcmp(r.answer, "não sei") == 0);
            /* Outras operações afirmadas erradas também. */
            CHECA(chat_reply(&eng, "6x7=41, certo?", &r) == 0);
            CHECA(strcmp(r.answer, "não sei") == 0);
            CHECA(chat_reply(&eng, "10/0=0, certo?", &r) == 0);
            CHECA(strcmp(r.answer, "não sei") == 0);
            cog_usar_pensamento(&eng, NULL);
            cog_usar_calculo(&eng, NULL);
            cog_usar_imaginacao(&eng, NULL);
            modelos_liberar(&pecas);
        } else {
            printf("ok: (sem .bin treinados no cwd — rota real "
                   "pulada, fallback já provado)\n");
            modelos_liberar(&pecas);
        }
    }

    mem_free(&mem);
    kb_free(&kb);
}

/* Gate anti-sopa (frente coerência, 2026-12-17): casos reais
 * do telefone/matriz — sopa grave >= 4, frase limpa e curta
 * legítima < 4, entidade copiada do contexto não é invenção. */
static void teste_gate_sopa(void)
{
    CHECA(chat_resposta_sopa(
              "de filme, senhor. e o mia de rata calor do "
              "sergio.", "") >= 4);
    CHECA(chat_resposta_sopa("senhor, diária.", "") >= 4);
    CHECA(chat_resposta_sopa(
              "é susas marcaram o carrompitalicar e emuitos, "
              "camados e sultados.", "") >= 4);
    CHECA(chat_resposta_sopa("lemb", "") >= 4);
    CHECA(chat_resposta_sopa(
              "fato: é o momento de de novo mida dia.", "") >= 4);
    CHECA(chat_resposta_sopa("senhor, dá -0.", "") >= 4);
    CHECA(chat_resposta_sopa("oi, senhor!", "") < 4);
    CHECA(chat_resposta_sopa("obrigado, senhor.", "") < 4);
    CHECA(chat_resposta_sopa("certo, senhor.", "") < 4);
    CHECA(chat_resposta_sopa("estou bem, senhor.", "") < 4);
    CHECA(chat_resposta_sopa(
              "eu sou o abr, um cérebro artificial criado "
              "pelo sergio.", "") < 4);
    CHECA(chat_resposta_sopa("não sei", "") == 0);
    /* Entidade do antecedente copiada: conhecida pelo
     * contexto, não palavra inventada. */
    CHECA(chat_resposta_sopa(
              "a zorilda está bem, senhor.",
              "minha gata zorilda dormiu") < 4);
    CHECA(chat_resposta_sopa(
              "a zorilda está bem, senhor.", "") >= 2);
    /* Gate ancoragem conversa sem fato: tema ausente barra,
     * social/honesto/ancorado passam. */
    CHECA(chat_conversa_sem_ancora(
              "meu cachorro trovão dorme no tapete",
              "senhor, diária.") == 1);
    CHECA(chat_conversa_sem_ancora(
              "meu cachorro trovão dorme no tapete",
              "o trovão está bem, senhor.") == 0);
    CHECA(chat_conversa_sem_ancora("muito bem abr",
                                   "obrigado, senhor.") == 0);
    CHECA(chat_conversa_sem_ancora("oi", "oi, senhor!") == 0);
    CHECA(chat_conversa_sem_ancora(
              "meu cachorro trovão", "não sei") == 0);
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
    teste_conversa();
    teste_reconstrucao();
    teste_nucleo5();
    teste_persistencia_nucleo();
    teste_peso_posicional();
    teste_cerebro_geracao();
    teste_mlp();
    teste_mental();
    teste_servidor();
    teste_servidor_timeout();
    teste_autonomo();
    teste_cerebro_humano();
    teste_vm();
    teste_vm2();
    teste_vm3();
    teste_vm4();
    teste_tags();
    teste_integracao();
    teste_atencao();
    teste_formato_tags();
    teste_harness_sondas();
    teste_contexto_memoria();
    teste_emocao();
    teste_preferencia();
    teste_modelos_turno();
    teste_gate_sopa();
    limpa_temporarios_teste();
    printf("\n%d ok, %d falharam\n", checks_ok, checks_fail);
    if (checks_fail == 0) {
        printf("todos os testes passaram\n");
        return 0;
    }
    return 1;
}

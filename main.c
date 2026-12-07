/* ABR — Artificial Brain Runtime
 * main.c — CLI da v0.2.0
 *
 *   abr --version   mostra a versão
 *   abr demo        demonstra o Núcleo Neural
 *   abr demo-vivo   demonstra o Sistema Neural Vivo (ciclos de
 *                   atividade/repouso, recuperação e poda por desuso)
 *   abr tokens "texto"  codifica o texto em ids e decodifica de volta
 *   abr test        roda a suíte de testes (mesmo que `make test`)
 */
#include <stdio.h>
#include <string.h>
#include "core/brain.h"
#include "core/life.h"
#include "runtime/scheduler.h"
#include "language/tokenizer.h"

#define ABR_VERSION "0.2.0"

static void usage(const char *prog)
{
    printf("ABR %s — Artificial Brain Runtime\n", ABR_VERSION);
    printf("Uso:\n");
    printf("  %s --version        mostra a versão\n", prog);
    printf("  %s demo             demonstra o Núcleo Neural\n", prog);
    printf("  %s demo-vivo        demonstra o Sistema Neural Vivo\n", prog);
    printf("  %s tokens \"texto\"   codifica e decodifica um texto\n", prog);
    printf("  %s test             roda a suíte de testes\n", prog);
}

static int demo(void)
{
    Brain b;
    brain_init(&b);

    /* Regiões: entrada (2 neurônios), processamento (2), saída (1). */
    int r_in = brain_add_region(&b, "entrada");
    int r_proc = brain_add_region(&b, "processamento");
    int r_out = brain_add_region(&b, "saida");
    int n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n2 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n3 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n4 = brain_add_neuron(&b, r_out, NEURON_SPEC_SAIDA);

    /* Cadeia: entrada -> processamento -> saída. */
    int s02 = brain_connect(&b, n0, n2, 0.7);
    int s12 = brain_connect(&b, n1, n2, 0.6);
    int s23 = brain_connect(&b, n2, n3, 0.7);
    int s34 = brain_connect(&b, n3, n4, 0.7);

    printf("ABR %s — demo do Núcleo Neural\n", ABR_VERSION);
    printf("rede: %d regioes, %d neuronios, %d sinapses\n",
           3, 5, 4);
    printf("  entrada: n0 n1 | processamento: n2 n3 | saida: n4\n");
    printf("  sinapses: n0->n2 (0.70) n1->n2 (0.60) n2->n3 (0.70) n3->n4 (0.70)\n");
    printf("estimulo: 2.0 em n0 e n1 a cada passo, 12 passos\n\n");

    Synapse *s = web_synapse(&b.web, (size_t)s02);
    printf("peso n0->n2 antes: %.4f\n\n", s ? s->weight : -1.0);

    int step;
    for (step = 1; step <= 12; step++) {
        brain_inject(&b, n0, 2.0);
        brain_inject(&b, n1, 2.0);
        brain_step(&b);
        printf("passo %d: n0=%d n1=%d n2=%d n3=%d n4=%d | disparos: %llu | atividade: %.0f%%\n",
               step,
               (int)web_neuron(&b.web, n0)->activation,
               (int)web_neuron(&b.web, n1)->activation,
               (int)web_neuron(&b.web, n2)->activation,
               (int)web_neuron(&b.web, n3)->activation,
               (int)web_neuron(&b.web, n4)->activation,
               (unsigned long long)b.total_firings,
               brain_activity(&b) * 100.0);
    }

    s = web_synapse(&b.web, (size_t)s02);
    printf("\npeso n0->n2 depois: %.4f (Hebb fortaleceu a conexão usada)\n",
           s ? s->weight : -1.0);
    s = web_synapse(&b.web, (size_t)s12);
    printf("peso n1->n2 depois: %.4f\n", s ? s->weight : -1.0);
    s = web_synapse(&b.web, (size_t)s23);
    printf("peso n2->n3 depois: %.4f\n", s ? s->weight : -1.0);
    s = web_synapse(&b.web, (size_t)s34);
    printf("peso n3->n4 depois: %.4f\n", s ? s->weight : -1.0);
    printf("\nenergia n0: %.2f | fadiga n0: %.2f | disparos de n0: %llu\n",
           web_neuron(&b.web, n0)->energy,
           web_neuron(&b.web, n0)->fatigue,
           (unsigned long long)web_neuron(&b.web, n0)->fired_count);

    brain_free(&b);
    return 0;
}

/* Demo do Sistema Neural Vivo: mesma rede da demo, mais um neurônio
 * de memória (n5) com uma sinapse que nunca é usada (n5->n2, 0.40).
 * Estímulo nos ciclos 1-6; depois a rede descansa. Mostra a
 * recuperação de energia/fadiga no repouso e a sinapse sem uso
 * enfraquecendo até ser desativada. */
static int demo_vivo(void)
{
    Brain b;
    Scheduler s;
    brain_init(&b);

    int r_in = brain_add_region(&b, "entrada");
    int r_proc = brain_add_region(&b, "processamento");
    int r_out = brain_add_region(&b, "saida");
    int r_mem = brain_add_region(&b, "memoria");
    int n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n2 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n3 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n4 = brain_add_neuron(&b, r_out, NEURON_SPEC_SAIDA);
    int n5 = brain_add_neuron(&b, r_mem, NEURON_SPEC_MEMORIA);

    brain_connect(&b, n0, n2, 0.7);
    brain_connect(&b, n1, n2, 0.6);
    brain_connect(&b, n2, n3, 0.7);
    brain_connect(&b, n3, n4, 0.7);
    int s_unused = brain_connect(&b, n5, n2, 0.4);

    scheduler_init(&s, &b);

    printf("ABR %s — demo do Sistema Neural Vivo\n", ABR_VERSION);
    printf("rede: 4 regioes, 6 neuronios, 5 sinapses (n5->n2 nunca e usada)\n");
    printf("estimulo: 2.0 em n0 e n1 nos ciclos 1-6; depois a rede descansa\n");
    printf("sinapse sem uso enfraquece 10%% por ciclo apos 5 passos e cai abaixo de 0.10\n\n");

    int cycle;
    for (cycle = 1; cycle <= 20; cycle++) {
        if (cycle <= 6) {
            scheduler_inject(&s, n0, 2.0);
            scheduler_inject(&s, n1, 2.0);
        }
        scheduler_cycle(&s);
        Synapse *u = web_synapse(&b.web, (size_t)s_unused);
        printf("ciclo %2d: %s | atividade: %.0f%% | energia n0: %.2f | fadiga n0: %.2f | n5->n2: %.4f (%s)\n",
               cycle,
               s.rest_mode ? "repouso" : "ativo  ",
               brain_activity(&b) * 100.0,
               web_neuron(&b.web, n0)->energy,
               web_neuron(&b.web, n0)->fatigue,
               u ? u->weight : -1.0,
               u && u->active ? "ativa" : "podada");
    }

    printf("\nciclos: %llu | ciclos de repouso: %llu | sinapses enfraquecidas: %llu | podadas: %llu\n",
           (unsigned long long)s.cycles,
           (unsigned long long)s.rest_cycles,
           (unsigned long long)s.life.decayed,
           (unsigned long long)s.life.pruned);
    printf("energia n0: %.2f | fadiga n0: %.2f | disparos de n0: %llu\n",
           web_neuron(&b.web, n0)->energy,
           web_neuron(&b.web, n0)->fatigue,
           (unsigned long long)web_neuron(&b.web, n0)->fired_count);

    brain_free(&b);
    return 0;
}

/* Codifica um texto em ids de tokens e decodifica de volta. */
static int cmd_tokens(const char *text)
{
    Vocabulary v;
    int ids[256];
    char decoded[1024];
    int n, i;

    if (vocab_init(&v, 0) != 0) {
        printf("erro: nao consegui criar o vocabulario\n");
        return 1;
    }
    n = tokenizer_encode(&v, text, ids, 256);
    if (n < 0) {
        printf("erro: nao consegui codificar o texto\n");
        vocab_free(&v);
        return 1;
    }
    printf("ABR %s — tokenizador\n", ABR_VERSION);
    printf("texto: \"%s\"\n", text);
    printf("tokens: %d | vocabulario: %d palavra(s)\n", n, (int)vocab_size(&v));
    for (i = 0; i < n; i++)
        printf("  [%d] %s\n", ids[i], vocab_word(&v, ids[i]));
    if (tokenizer_decode(&v, ids, (size_t)n, decoded, sizeof(decoded)) != 0) {
        printf("erro: nao consegui decodificar os ids\n");
        vocab_free(&v);
        return 1;
    }
    printf("decodificado: \"%s\"\n", decoded);
    vocab_free(&v);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0) {
        printf("ABR %s\n", ABR_VERSION);
        return 0;
    }
    if (strcmp(argv[1], "demo") == 0)
        return demo();
    if (strcmp(argv[1], "demo-vivo") == 0)
        return demo_vivo();
    if (strcmp(argv[1], "tokens") == 0) {
        if (argc < 3) {
            printf("Uso: %s tokens \"texto\"\n", argv[0]);
            return 1;
        }
        return cmd_tokens(argv[2]);
    }
    if (strcmp(argv[1], "test") == 0) {
        printf("Use: make test\n");
        return 0;
    }
    usage(argv[0]);
    return 1;
}

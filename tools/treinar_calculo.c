/* ABR — Artificial Brain Runtime
 * tools/treinar_calculo.c — Treina o modelo de cálculo, mede
 * acurácia held-out por operação/dígitos, testa número errado
 * plantado e salva calculo.bin. Também gera o dataset sintético
 * de expressões (--gerar-dataset). Ver data/dataset-calculo-README.md.
 *
 * Uso:
 *   treinar_calculo [saida.bin] [epocas] [semente]
 *   treinar_calculo --avaliar calculo.bin
 *   treinar_calculo --gerar-dataset arquivo.txt N semente
 *
 * Compilar standalone (sem tocar no Makefile):
 *   cc -std=c11 -Wall -Wextra -O2 -I. -o /tmp/treinar_calculo \
 *      tools/treinar_calculo.c cognition/modelo_calculo.c -lm
 *
 * Held-out de verdade: as expressões de avaliação são sorteadas
 * com semente própria, nunca vistas como expressão no treino
 * (o treino é sobre passos de dígito; expressão nova é
 * composição nova — inclusive comprimentos maiores que os de
 * qualquer exemplo). O gabarito é o conferente exato.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cognition/modelo_calculo.h"

static uint32_t rng_estado;
static uint32_t rng(void)
{
    uint32_t x = rng_estado;
    if (x == 0) x = 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    rng_estado = x;
    return x;
}

/* número com exatamente `digitos` dígitos (1 dígito pode ser 0) */
static long long numero_com_digitos(int digitos)
{
    long long lo = 1, hi = 9, i;
    if (digitos == 1) return (long long)(rng() % 10u);
    for (i = 1; i < digitos; i++) { lo *= 10; hi = hi * 10 + 9; }
    return lo + (long long)(rng() % (uint32_t)(hi - lo + 1));
}

typedef struct {
    const char *nome;
    McOperacao op;
    int digitos_a, digitos_b;
    int divisao_exata; /* só divisão: força resto 0 */
} Categoria;

static int avaliar_categoria(const ModeloCalculo *mc, const Categoria *cat,
                             int n, int *certos)
{
    int i, ok = 0;
    for (i = 0; i < n; i++) {
        long long a = numero_com_digitos(cat->digitos_a);
        long long b = numero_com_digitos(cat->digitos_b);
        long long exato, resto_exato;
        McResultado rede;
        if (cat->op == MC_OP_DIV) {
            if (b == 0) b = 1 + (long long)(rng() % 9u);
            if (cat->divisao_exata) {
                long long q = numero_com_digitos(cat->digitos_a);
                a = q * b;
            }
        }
        if (!mc_conferir_exato(a, cat->op, b, &exato, &resto_exato))
            continue;
        if (mc_calcular_op(mc, a, cat->op, b, &rede) &&
            rede.resultado == exato && rede.resto == resto_exato)
            ok++;
    }
    *certos = ok;
    return n;
}

static void avaliar_tudo(const ModeloCalculo *mc, unsigned semente_heldout)
{
    static const Categoria cats[] = {
        { "soma 1 dígito",        MC_OP_SOMA, 1, 1, 0 },
        { "soma 2 dígitos",       MC_OP_SOMA, 2, 2, 0 },
        { "soma 3 dígitos",       MC_OP_SOMA, 3, 3, 0 },
        { "soma 4 dígitos",       MC_OP_SOMA, 4, 4, 0 },
        { "soma 6 dígitos",       MC_OP_SOMA, 6, 6, 0 },
        { "subtração 1 dígito",   MC_OP_SUB,  1, 1, 0 },
        { "subtração 2 dígitos",  MC_OP_SUB,  2, 2, 0 },
        { "subtração 3 dígitos",  MC_OP_SUB,  3, 3, 0 },
        { "subtração 4 dígitos",  MC_OP_SUB,  4, 4, 0 },
        { "multiplicação 1x1",    MC_OP_MUL,  1, 1, 0 },
        { "multiplicação 2x1",    MC_OP_MUL,  2, 1, 0 },
        { "multiplicação 2x2",    MC_OP_MUL,  2, 2, 0 },
        { "multiplicação 3x2",    MC_OP_MUL,  3, 2, 0 },
        { "multiplicação 3x3",    MC_OP_MUL,  3, 3, 0 },
        { "multiplicação 4x3",    MC_OP_MUL,  4, 3, 0 },
        { "divisão exata ÷1 díg", MC_OP_DIV,  3, 1, 1 },
        { "divisão c/ resto ÷1",  MC_OP_DIV,  3, 1, 0 },
        { "divisão c/ resto 4÷1", MC_OP_DIV,  4, 1, 0 },
    };
    const int n = 2000;
    size_t i;
    long total = 0, total_certos = 0;
    rng_estado = semente_heldout * 2654435761u + 97u;
    printf("\nHeld-out (expressões nunca vistas, gabarito = exato):\n");
    for (i = 0; i < sizeof cats / sizeof cats[0]; i++) {
        int certos, feitos = avaliar_categoria(mc, &cats[i], n, &certos);
        printf("  %-24s %5d/%d  %.2f%%\n", cats[i].nome, certos, feitos,
               100.0 * certos / feitos);
        total += feitos;
        total_certos += certos;
    }
    printf("  %-24s %5ld/%ld  %.2f%%\n", "TOTAL", total_certos, total,
           100.0 * (double)total_certos / (double)total);
}

/* Número errado plantado: resposta candidata com resultado
 * errado tem que sair CORRIGE com o número certo no texto;
 * resposta certa tem que sair CONFERE; sem conta, SEM_CONTA. */
static void testar_plantados(const ModeloCalculo *mc)
{
    int i, corrigidos = 0, confirmados = 0, sem_conta = 0;
    const int n = 500;
    rng_estado = 424242u;
    for (i = 0; i < n; i++) {
        long long a = numero_com_digitos(2);
        long long b = numero_com_digitos(2);
        long long exato, resto;
        char resposta[128], certo[32];
        McVerificacao v;
        McOperacao op = (McOperacao)(rng() % 3u); /* +, -, x */
        const char *simbolo = op == MC_OP_SOMA ? "+" :
                              op == MC_OP_SUB ? "-" : "x";
        mc_conferir_exato(a, op, b, &exato, &resto);
        snprintf(certo, sizeof certo, "%lld", exato);
        /* errado plantado: exato + 1 (ou -1) dentro da frase */
        snprintf(resposta, sizeof resposta,
                 "Claro, Senhor: %lld %s %lld = %lld, pode confiar.",
                 a, simbolo, b, exato + (i % 2 ? 1 : -1));
        if (mc_verificar_resposta(mc, resposta, &v) == MC_VEREDITO_CORRIGE &&
            strstr(v.texto_corrigido, certo) != NULL)
            corrigidos++;
        /* certo: tem que confirmar */
        snprintf(resposta, sizeof resposta,
                 "Claro, Senhor: %lld %s %lld = %lld, pode confiar.",
                 a, simbolo, b, exato);
        if (mc_verificar_resposta(mc, resposta, &v) == MC_VEREDITO_CONFERE)
            confirmados++;
    }
    {
        McVerificacao v;
        if (mc_verificar_resposta(mc, "Oi, Senhor! Tudo bem por aqui?",
                                  &v) == MC_VEREDITO_SEM_CONTA)
            sem_conta = 1;
    }
    printf("\nNúmero errado plantado: %d/%d corrigidos, "
           "%d/%d certos confirmados, sem-conta %s\n",
           corrigidos, n, confirmados, n, sem_conta ? "ok" : "FALHOU");
}

static int gerar_dataset(const char *caminho, long n, unsigned semente)
{
    FILE *f = fopen(caminho, "w");
    long i;
    if (!f) { fprintf(stderr, "não abriu %s\n", caminho); return 1; }
    rng_estado = semente * 2654435761u + 13u;
    fprintf(f, "# dataset-calculo sintético — gerado por "
               "tools/treinar_calculo.c --gerar-dataset\n");
    fprintf(f, "# formato: <|CALCULO|> a<op>b <|RESULTADO|> r"
               "  (divisão não exata: r resto k)\n");
    for (i = 0; i < n; i++) {
        McOperacao op = (McOperacao)(rng() % 4u);
        int da = 1 + (int)(rng() % 4u); /* escada 1..4 dígitos */
        int db = op == MC_OP_DIV ? 1 : 1 + (int)(rng() % 3u);
        long long a = numero_com_digitos(da);
        long long b = numero_com_digitos(db);
        long long exato, resto;
        const char *simbolo = op == MC_OP_SOMA ? "+" :
                              op == MC_OP_SUB ? "-" :
                              op == MC_OP_MUL ? "x" : "/";
        if (op == MC_OP_DIV && b == 0) b = 3;
        mc_conferir_exato(a, op, b, &exato, &resto);
        if (resto != 0)
            fprintf(f, "<|CALCULO|> %lld%s%lld <|RESULTADO|> %lld resto %lld\n",
                    a, simbolo, b, exato, resto);
        else
            fprintf(f, "<|CALCULO|> %lld%s%lld <|RESULTADO|> %lld\n",
                    a, simbolo, b, exato);
    }
    fclose(f);
    printf("dataset: %ld expressões em %s\n", n, caminho);
    return 0;
}

int main(int argc, char **argv)
{
    const char *saida = "calculo.bin";
    int epocas = 0;
    unsigned semente = 7;
    ModeloCalculo *mc;
    McTreinoStats stats;
    clock_t t0;
    double segundos;

    if (argc >= 2 && strcmp(argv[1], "--gerar-dataset") == 0) {
        if (argc < 5) {
            fprintf(stderr, "uso: --gerar-dataset arquivo N semente\n");
            return 2;
        }
        return gerar_dataset(argv[2], atol(argv[3]),
                             (unsigned)atoi(argv[4]));
    }
    if (argc >= 2 && strcmp(argv[1], "--avaliar") == 0) {
        McErro erro;
        if (argc < 3) { fprintf(stderr, "uso: --avaliar calculo.bin\n"); return 2; }
        mc = mc_carregar(argv[2], &erro);
        if (!mc) {
            fprintf(stderr, "não carregou %s (erro %d: %s)\n", argv[2],
                    (int)erro, erro == MC_ERRO_AUSENTE ? "ausente" :
                    erro == MC_ERRO_CORROMPIDO ? "corrompido" : "memória");
            return 1;
        }
        printf("checkpoint %s carregado (%ld parâmetros)\n",
               argv[2], mc_parametros(mc));
        avaliar_tudo(mc, 99991u);
        testar_plantados(mc);
        mc_liberar(mc);
        return 0;
    }

    if (argc >= 2) saida = argv[1];
    if (argc >= 3) epocas = atoi(argv[2]);
    if (argc >= 4) semente = (unsigned)atoi(argv[3]);

    mc = mc_criar(semente);
    if (!mc) { fprintf(stderr, "sem memória\n"); return 1; }
    printf("rede de cálculo: %ld parâmetros, treinando do zero "
           "(semente %u)...\n", mc_parametros(mc), semente);
    t0 = clock();
    if (!mc_treinar(mc, epocas, 0.01, semente, &stats)) {
        fprintf(stderr, "treino falhou\n");
        mc_liberar(mc);
        return 1;
    }
    segundos = (double)(clock() - t0) / (double)CLOCKS_PER_SEC;
    printf("treino: %d épocas, %ld passos apresentados, perda %.5f, "
           "acurácia de passo %.2f%%, %.1fs de CPU\n",
           stats.epocas, stats.exemplos, stats.perda_final,
           100.0 * stats.acuracia_passo, segundos);

    avaliar_tudo(mc, 99991u);
    testar_plantados(mc);

    {
        McResultado r;
        if (mc_calcular(mc, 37, '+', 48, &r))
            printf("\nexemplo passo a passo: %s\n", r.passo_a_passo);
        if (mc_calcular(mc, 47, '*', 6, &r))
            printf("exemplo passo a passo: %s\n", r.passo_a_passo);
        if (mc_calcular(mc, 100, '/', 7, &r))
            printf("exemplo passo a passo: %s\n", r.passo_a_passo);
    }

    if (!mc_salvar(mc, saida)) {
        fprintf(stderr, "não salvou %s\n", saida);
        mc_liberar(mc);
        return 1;
    }
    printf("\ncheckpoint salvo em %s\n", saida);
    mc_liberar(mc);
    return 0;
}

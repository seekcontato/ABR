/* ABR — Artificial Brain Runtime
 * tests/teste_modelo_calculo.c — Teste standalone do modelo de
 * cálculo (frente cálculo dos quatro modelos pequenos).
 * Não entra no Makefile nem na suíte existente: compila e roda
 * sozinho, sem tocar em conversa.bin.
 *
 *   cc -std=c11 -Wall -Wextra -O2 -I. -o /tmp/teste_modelo_calculo \
 *      tests/teste_modelo_calculo.c cognition/modelo_calculo.c -lm
 *   /tmp/teste_modelo_calculo
 *
 * Treina uma rede do zero (300 épocas), prova cálculo dígito a
 * dígito, extração, veredito com número errado plantado,
 * checkpoint versionado com checksum (ida e volta, ausente,
 * corrompido) e honestidade fora do alcance.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cognition/modelo_calculo.h"

static int total = 0, falhas = 0;

#define CHECA(cond, nome) do { \
    total++; \
    if (!(cond)) { falhas++; printf("FALHOU: %s (linha %d)\n", nome, __LINE__); } \
} while (0)

static int calcula_e_confere(const ModeloCalculo *mc, long long a, char op,
                             long long b, long long esperado,
                             long long resto_esperado)
{
    McResultado r;
    return mc_calcular(mc, a, op, b, &r) &&
           r.dentro_do_alcance &&
           r.resultado == esperado && r.resto == resto_esperado;
}

int main(void)
{
    ModeloCalculo *mc = mc_criar(7);
    McTreinoStats stats;
    McVerificacao v;
    McResultado r;
    McContaExtraida conta;
    McErro erro;
    ModeloCalculo *carregado;

    CHECA(mc != NULL, "cria rede");
    CHECA(mc_parametros(mc) > 10000, "rede tem parâmetros de verdade");

    /* peça desligada é honesta, não inventa */
    CHECA(!mc_calcular(NULL, 2, '+', 2, &r) && !r.dentro_do_alcance,
          "sem rede, admite em vez de inventar");

    /* treino de verdade, do zero */
    CHECA(mc_treinar(mc, 300, 0.01, 7, &stats), "treina");
    printf("treino: %d épocas, perda %.5f, acurácia de passo %.2f%%\n",
           stats.epocas, stats.perda_final, 100.0 * stats.acuracia_passo);
    CHECA(stats.acuracia_passo > 0.999, "passo de dígito aprendido");

    /* soma com vai-um, comprimentos crescentes */
    CHECA(calcula_e_confere(mc, 37, '+', 48, 85, 0), "37+48=85");
    CHECA(calcula_e_confere(mc, 999, '+', 1, 1000, 0), "999+1=1000");
    CHECA(calcula_e_confere(mc, 123456, '+', 654321, 777777, 0),
          "soma 6 dígitos");
    CHECA(calcula_e_confere(mc, -15, '+', 5, -10, 0), "-15+5=-10");
    /* subtração com empréstimo e resultado negativo */
    CHECA(calcula_e_confere(mc, 52, '-', 38, 14, 0), "52-38=14");
    CHECA(calcula_e_confere(mc, 5, '-', 8, -3, 0), "5-8=-3");
    CHECA(calcula_e_confere(mc, 1000, '-', 1, 999, 0), "1000-1=999");
    /* multiplicação: parcial dígito a dígito + somas */
    CHECA(calcula_e_confere(mc, 47, '*', 6, 282, 0), "47x6=282");
    CHECA(calcula_e_confere(mc, 123, '*', 456, 56088, 0), "123x456");
    CHECA(calcula_e_confere(mc, 999, '*', 999, 998001, 0), "999x999");
    CHECA(calcula_e_confere(mc, -12, '*', 3, -36, 0), "-12x3=-36");
    /* divisão longa com e sem resto */
    CHECA(calcula_e_confere(mc, 84, '/', 4, 21, 0), "84/4=21");
    CHECA(calcula_e_confere(mc, 100, '/', 7, 14, 2), "100/7=14 resto 2");
    CHECA(calcula_e_confere(mc, 7, '/', 9, 0, 7), "7/9=0 resto 7");

    /* passo a passo mostra o vai-um */
    CHECA(mc_calcular(mc, 37, '+', 48, &r) &&
          strstr(r.passo_a_passo, "vai 1") != NULL &&
          strstr(r.passo_a_passo, "resultado 85") != NULL,
          "passo a passo com vai-um explícito");

    /* fora do alcance: admite (divisor de 2 dígitos, ÷ por zero) */
    CHECA(!mc_calcular(mc, 100, '/', 12, &r) && !r.dentro_do_alcance,
          "divisor 2 dígitos fora do alcance da rede");
    CHECA(!mc_calcular(mc, 10, '/', 0, &r), "divisão por zero recusada");

    /* conferente exato */
    {
        long long exato, resto;
        CHECA(mc_conferir_exato(37, MC_OP_SOMA, 48, &exato, &resto) &&
              exato == 85, "exato 37+48");
        CHECA(!mc_conferir_exato(10, MC_OP_DIV, 0, &exato, &resto),
              "exato recusa ÷0");
    }

    /* extração de conta em texto livre */
    CHECA(mc_extrair_conta("Senhor, 37 + 48 = 86, confia.", &conta) &&
          conta.a == 37 && conta.b == 48 && conta.op == MC_OP_SOMA &&
          conta.tem_alegado && conta.alegado == 86,
          "extrai conta com alegado");
    CHECA(mc_extrair_conta("5 vezes 4 = 20", &conta) &&
          conta.op == MC_OP_MUL && conta.alegado == 20,
          "extrai 'vezes'");
    CHECA(mc_extrair_conta("quanto é 3+5?", &conta) &&
          conta.achou && !conta.tem_alegado,
          "extrai conta sem alegado");
    CHECA(!mc_extrair_conta("Oi, Senhor! Tudo bem?", &conta),
          "sem conta, não inventa extração");
    CHECA(!mc_extrair_conta("tenho 3 gatos em casa", &conta),
          "número sozinho não é conta");
    CHECA(!mc_extrair_conta("2,5 + 1,5 = 4, Senhor.", &conta),
          "operando decimal não é lido como inteiro");

    /* veredito: número errado plantado é corrigido */
    CHECA(mc_verificar_resposta(mc, "Claro, Senhor: 37 + 48 = 86.",
                                &v) == MC_VEREDITO_CORRIGE &&
          strstr(v.texto_corrigido, "= 85") != NULL &&
          v.rede_calculou && v.rede_concordou,
          "plantado 86 corrigido pra 85");
    CHECA(mc_verificar_resposta(mc, "Claro, Senhor: 37 + 48 = 85.",
                                &v) == MC_VEREDITO_CONFERE,
          "certo 85 confirmado");
    CHECA(mc_verificar_resposta(mc, "6 x 7 = 41, Senhor.",
                                &v) == MC_VEREDITO_CORRIGE &&
          strstr(v.texto_corrigido, "= 42") != NULL,
          "plantado 41 corrigido pra 42");
    CHECA(mc_verificar_resposta(mc, "100 / 7 = 14, Senhor.",
                                &v) == MC_VEREDITO_CORRIGE &&
          strstr(v.texto_corrigido, "resto 2") != NULL,
          "divisão sem resto declarado é corrigida");
    CHECA(mc_verificar_resposta(mc, "10 / 0 = 0, Senhor.",
                                &v) == MC_VEREDITO_CORRIGE &&
          strstr(v.texto_corrigido, "não se divide por zero") != NULL,
          "÷0 plantado vira admissão honesta");
    CHECA(mc_verificar_resposta(mc, "Oi, Senhor! Tudo bem?",
                                &v) == MC_VEREDITO_SEM_CONTA,
          "resposta sem conta passa");
    CHECA(mc_verificar_resposta(mc, "10 / 4 = 2,5, Senhor.",
                                &v) == MC_VEREDITO_CONFERE,
          "alegado decimal certo confere");
    CHECA(mc_verificar_resposta(mc, "2,5 + 1,5 = 4, Senhor.",
                                &v) == MC_VEREDITO_SEM_CONTA,
          "conta decimal não é corrigida errado");
    /* rede desligada: veredito só pelo exato, declarado */
    CHECA(mc_verificar_resposta(NULL, "2 + 2 = 5.",
                                &v) == MC_VEREDITO_CORRIGE &&
          !v.rede_calculou,
          "sem rede, exato ainda corrige");

    /* checkpoint: ida e volta, ausente, corrompido */
    CHECA(mc_salvar(mc, "/tmp/calculo-teste-checkpoint.bin"),
          "salva checkpoint");
    carregado = mc_carregar("/tmp/calculo-teste-checkpoint.bin", &erro);
    CHECA(carregado != NULL && erro == MC_ERRO_NENHUM,
          "carrega checkpoint");
    if (carregado) {
        CHECA(calcula_e_confere(carregado, 123, '*', 456, 56088, 0),
              "checkpoint carregado calcula igual");
        mc_liberar(carregado);
    }
    carregado = mc_carregar("/tmp/calculo-nao-existe.bin", &erro);
    CHECA(carregado == NULL && erro == MC_ERRO_AUSENTE,
          "ausente = desligado honesto");
    {
        /* corrompe um byte do payload numa CÓPIA */
        FILE *f = fopen("/tmp/calculo-teste-checkpoint.bin", "r+b");
        CHECA(f != NULL, "abre cópia pra corromper");
        if (f) {
            fseek(f, 100, SEEK_SET);
            fputc(0xFF, f);
            fclose(f);
        }
        carregado = mc_carregar("/tmp/calculo-teste-checkpoint.bin", &erro);
        CHECA(carregado == NULL && erro == MC_ERRO_CORROMPIDO,
              "checksum pega corrupção");
    }

    mc_liberar(mc);
    printf("%d/%d testes passaram\n", total - falhas, total);
    return falhas ? 1 : 0;
}

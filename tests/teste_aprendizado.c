/* ABR — tests/teste_aprendizado.c: prova standalone do funil
 * de compreensão (hipocampo que retreina) + dashboard das 29
 * emoções. NÃO entra no Makefile nesta frente (paralelo):
 * compila e roda sozinho, sem tocar conversa.bin/hipocampo.bin
 * (a rede de atenção do adaptador é minúscula e nasce aqui).
 *
 *   cc -std=c11 -Wall -Wextra -O2 -I. -o /tmp/teste_aprendizado \
 *     tests/teste_aprendizado.c cognition/aprendizado.c \
 *     cognition/emocao_dashboard.c cognition/emocao.c \
 *     network/atencao.c language/tokenizer.c \
 *     language/vocabulary.c -lm && /tmp/teste_aprendizado
 *
 * Provas pedidas: conteúdo conhecido absorvido; desconhecido
 * vira pendência com lacuna nomeada; após aprender o conceito
 * a pendência conclui no sono; privacidade entre pessoas;
 * retreino em cópia descarta lote que regride a matriz;
 * dashboard 29 em 0-100% com dominante do motor e vocabulário
 * sempre 0. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cognition/aprendizado.h"
#include "cognition/emocao_dashboard.h"

static int total = 0, falhas = 0;
#define CHECA(cond, nome)                                          \
    do {                                                           \
        total++;                                                   \
        if (!(cond)) {                                             \
            falhas++;                                              \
            printf("FALHOU: %s (linha %d)\n", nome, __LINE__);     \
        }                                                          \
    } while (0)

/* Modelo falso pra provar os callbacks: loss alto reprova. */
static double loss_alto(void *ctx, const char *texto)
{
    (void)ctx; (void)texto;
    return 4.2;
}

/* Retreino falso: matriz é um número; treinar pode melhorar
 * ou estragar, cópia/restauração são de verdade. */
typedef struct { double qualidade; int estraga; } FalsoModelo;
static double falso_matriz(void *ctx)
{
    return ((FalsoModelo *)ctx)->qualidade;
}
static int falso_treinar(void *ctx, const char *texto)
{
    FalsoModelo *m = (FalsoModelo *)ctx;
    (void)texto;
    m->qualidade += m->estraga ? -0.5 : 0.1;
    return 0;
}
static void *falso_copiar(void *ctx)
{
    double *c = (double *)malloc(sizeof(double));
    *c = ((FalsoModelo *)ctx)->qualidade;
    return c;
}
static void falso_restaurar(void *ctx, void *copia)
{
    ((FalsoModelo *)ctx)->qualidade = *(double *)copia;
}
static void falso_liberar(void *ctx, void *copia)
{
    (void)ctx;
    free(copia);
}

int main(void)
{
    Aprendizado *a = aprendizado_criar();
    CHECA(a != NULL, "criar aprendizado");

    /* Semente: o que ele já sabe (vocabulário + bigramas). */
    aprendizado_semear_frase(a, "o gato dorme na janela da casa");
    aprendizado_semear_frase(a, "a planta precisa de luz e agua");
    aprendizado_semear_frase(a, "a planta guarda energia verde dentro da casa");
    aprendizado_registrar_conceito(a, "planta",
                                   "ser vivo verde que cresce");
    CHECA(aprendizado_conhece_conceito(a, "PLANTA"),
          "conceito conhecido sem diferenciar caixa");

    /* 1) Conteúdo conhecido é absorvido (com prova de
     * conclusão: esconde "casa", bigramas completam). */
    AprendizadoAvaliacao av;
    AprendizadoResultado r = aprendizado_receber(
        a, "sergio", "o gato dorme na janela da casa", NULL, &av);
    printf("conhecido: compreensao=%.2f conclusao=%.2f (%zu/%zu) "
           "desconhecidas=%zu/%zu loss=%.2f%s -> %s\n",
           av.compreensao, av.conclusao, av.conclusao_acertos,
           av.conclusao_provas, av.n_desconhecidas, av.n_palavras,
           av.loss, av.loss_e_proxy ? " proxy" : "", av.motivo);
    CHECA(r == APREND_ABSORVIDO, "conteudo conhecido absorvido");
    CHECA(av.entendeu && av.n_lacunas == 0, "sem lacuna no conhecido");
    CHECA(av.conclusao_provas >= 1 && av.conclusao_acertos >= 1,
          "prova de conclusao acerta o fim escondido");
    CHECA(aprendizado_n_absorvidos(a) == 1, "lote contado");

    /* 2) Desconhecido vira pendência com lacuna NOMEADA, e a
     * resposta é honesta (não inventa). */
    r = aprendizado_receber(
        a, "sergio",
        "a planta guarda energia dentro da mitocôndria verde",
        NULL, &av);
    printf("desconhecido: lacunas=%zu primeira=%s -> %s\n",
           av.n_lacunas, av.n_lacunas ? av.lacunas[0] : "-",
           av.motivo);
    CHECA(r == APREND_PENDENCIA, "desconhecido vira pendencia");
    CHECA(av.n_lacunas >= 1 &&
          strstr(av.lacunas[0], "mitoc") != NULL,
          "lacuna nomeada e a mitocondria");
    CHECA(aprendizado_n_pendencias(a, "sergio") == 1,
          "pendencia guardada");
    char resposta[256];
    CHECA(aprendizado_resposta_honesta(a, "sergio", resposta,
                                       sizeof(resposta)) == 0 &&
          strstr(resposta, "ainda não entendi") != NULL &&
          strstr(resposta, "mitoc") != NULL,
          "resposta honesta nomeia a lacuna");
    /* Pendência de uma pessoa não aparece pra outra. */
    CHECA(aprendizado_resposta_honesta(a, "joao", resposta,
                                       sizeof(resposta)) != 0,
          "pendencia alheia nao se revela");

    /* Sono antes de aprender o conceito: revisita, não conclui. */
    CHECA(aprendizado_revisitar_pendencias(a, NULL) == 0 &&
          aprendizado_n_pendencias(a, NULL) == 1,
          "sono revisita e mantem pendencia sem conceito");

    /* 3) Aprende o conceito faltante -> sono conclui. */
    aprendizado_registrar_conceito(
        a, "mitocôndria",
        "parte da celula que guarda energia da planta");
    size_t concluidas = aprendizado_revisitar_pendencias(a, NULL);
    printf("apos conceito: concluidas=%zu pendencias=%zu "
           "absorvidos=%zu\n", concluidas,
           aprendizado_n_pendencias(a, NULL),
           aprendizado_n_absorvidos(a));
    CHECA(concluidas == 1, "pendencia conclui apos o conceito");
    CHECA(aprendizado_n_pendencias(a, NULL) == 0,
          "nenhuma pendencia restante");
    CHECA(aprendizado_n_absorvidos(a) == 2,
          "conteudo antes pendente agora absorvido");

    /* Loss real alto reprova mesmo com vocabulário conhecido
     * (as três medidas juntas; limiar pende pra pendência). */
    AprendizadoModelo modelo_ruim = { NULL, loss_alto, NULL, 0.0 };
    r = aprendizado_receber(a, "sergio",
                            "o gato dorme na janela da casa",
                            &modelo_ruim, &av);
    CHECA(r == APREND_PENDENCIA && !av.loss_e_proxy &&
          av.loss > 2.5, "loss alto do modelo vira pendencia");
    aprendizado_revisitar_pendencias(a, NULL); /* limpa no sono */

    /* 4) Retreino em cópia: lote que regride a matriz é
     * descartado e o modelo volta ao que era; lote bom fica. */
    FalsoModelo falso = { 0.80, 1 };
    AprendizadoRetreino ret = { &falso, falso_matriz,
        falso_treinar, falso_copiar, falso_restaurar,
        falso_liberar, 0.0 };
    double antes = 0, depois = 0;
    size_t absorvidos_antes = aprendizado_n_absorvidos(a);
    r = aprendizado_receber_retreinando(
        a, "sergio", "o gato dorme na janela da casa", NULL,
        &ret, &av, &antes, &depois);
    printf("retreino ruim: matriz %.2f -> %.2f, restaurada=%.2f\n",
           antes, depois, falso.qualidade);
    CHECA(r == APREND_DESCARTADO_REGRESSAO,
          "lote que regride e descartado");
    CHECA(fabs(falso.qualidade - 0.80) < 1e-9,
          "copia restaurada apos regressao");
    CHECA(aprendizado_n_absorvidos(a) == absorvidos_antes &&
          aprendizado_n_descartados(a) == 1,
          "descartado nao conta como absorvido");
    falso.estraga = 0;
    r = aprendizado_receber_retreinando(
        a, "sergio", "a planta precisa de luz e agua", NULL,
        &ret, &av, &antes, &depois);
    CHECA(r == APREND_ABSORVIDO && depois > antes &&
          fabs(falso.qualidade - 0.90) < 1e-9,
          "lote bom fica e matriz sobe");

    /* Pendência nunca treina: retreino nem é chamado. */
    falso.estraga = 1;
    double qualidade_antes = falso.qualidade;
    r = aprendizado_receber_retreinando(
        a, "sergio", "o quasimodoxyz brilha muito forte hoje",
        NULL, &ret, &av, NULL, NULL);
    CHECA(r == APREND_PENDENCIA &&
          fabs(falso.qualidade - qualidade_antes) < 1e-9,
          "nao entendeu nao treina");
    aprendizado_revisitar_pendencias(a, NULL);

    /* 5) Privacidade entre pessoas + gate certo/errado. */
    aprendizado_registrar_fato(a, "sergio", "gato", "Breg");
    aprendizado_registrar_fato(a, "joao", "gato", "Pipoca");
    aprendizado_registrar_episodio(a, "sergio",
                                   "o Breg dormiu na janela");
    char valor[128];
    CHECA(aprendizado_consultar_fato(a, "sergio", "gato", valor,
                                     sizeof(valor)) == 0 &&
          strcmp(valor, "Breg") == 0, "sergio ve o fato dele");
    CHECA(aprendizado_consultar_fato(a, "joao", "gato", valor,
                                     sizeof(valor)) == 0 &&
          strcmp(valor, "Pipoca") == 0,
          "joao ve o dele, sem misturar");
    aprendizado_registrar_fato(a, "sergio", "segredo",
                               "senha do cofre");
    CHECA(aprendizado_consultar_fato(a, "joao", "segredo", valor,
                                     sizeof(valor)) != 0,
          "fato so do sergio nao vaza pro joao");
    CHECA(aprendizado_buscar_memoria(a, "sergio", "Breg") >= 1 &&
          aprendizado_buscar_memoria(a, "joao", "Breg") == 0,
          "busca de memoria so na propria gaveta");
    CHECA(aprendizado_gate(a, "sergio", "gato", "breg") ==
          APREND_GATE_CERTO, "gate certo na propria gaveta");
    CHECA(aprendizado_gate(a, "sergio", "gato", "Pipoca") ==
          APREND_GATE_ERRADO,
          "gate errado contradiz a propria gaveta");
    CHECA(aprendizado_gate(a, "joao", "segredo",
                           "senha do cofre") ==
          APREND_GATE_NAO_SEI,
          "gate nao confirma fato alheio nem acertando");

    /* 6) Adaptador real na rede de atenção (minúscula, nasce
     * aqui — conversa.bin preservado nem é aberto): lote
     * absorvido ou descartado, mas NUNCA matriz pior que
     * antes sem restauração exata dos parâmetros. */
    AtencaoNet net;
    CHECA(atn_init(&net, 129, 64, 32, 4, 1, 64) == 0,
          "rede pequena do adaptador");
    float *params_antes = (float *)malloc(
        atn_n_params(&net) * sizeof(float));
    memcpy(params_antes, atn_params(&net),
           atn_n_params(&net) * sizeof(float));
    AprendizadoAtencao cfg = { &net,
        "o gato dorme na janela da casa", 3, 0.001 };
    AprendizadoRetreino ret_atn;
    CHECA(aprendizado_retreino_atencao(&cfg, &ret_atn) == 0,
          "adaptador montado");
    r = aprendizado_receber_retreinando(
        a, "sergio", "a planta precisa de luz e agua", NULL,
        &ret_atn, &av, &antes, &depois);
    printf("adaptador atencao: resultado=%d matriz(loss prova) "
           "%.3f -> %.3f\n", (int)r, -antes, -depois);
    if (r == APREND_DESCARTADO_REGRESSAO) {
        CHECA(memcmp(params_antes, atn_params(&net),
                     atn_n_params(&net) * sizeof(float)) == 0,
              "regressao restaura parametros exatos");
    } else {
        CHECA(r == APREND_ABSORVIDO && depois >= antes,
              "absorvido so com matriz nao pior");
    }
    free(params_antes);
    atn_free(&net);
    aprendizado_liberar(a);

    /* 7) Dashboard das 29 emoções a partir do motor. */
    EmocaoEstado estado;
    EmocaoDashboard dash;
    emocao_init(&estado);
    emocao_dashboard_init(&dash);
    CHECA(dash.dominante == EMO_CALMA &&
          dash.dominante_pct >= 50.0, "basal e calma dominante");
    int vocab_zero = 1, faixa_ok = 1;
    for (int i = 0; i < EMO_N; i++) {
        if (!emocao_alcancavel((EmocaoNome)i) && dash.pct[i] != 0.0)
            vocab_zero = 0;
        if (dash.pct[i] < 0.0 || dash.pct[i] > 100.0)
            faixa_ok = 0;
    }
    CHECA(EMO_N == 29 && vocab_zero && faixa_ok,
          "29 emocoes, vocabulario 0, faixa 0-100");

    EmocaoAtual atual = emocao_dashboard_evento(
        &dash, &estado, EMO_DASH_ELOGIO);
    printf("elogio: motor=%s %.0f%% dashboard dominante=%s "
           "%.1f%% valencia geral=%.2f\n",
           emocao_nome(atual.nome), atual.intensidade * 100.0,
           emocao_nome(dash.dominante), dash.dominante_pct,
           dash.valencia_geral);
    CHECA(dash.dominante == atual.nome,
          "dominante do dashboard e a do motor");
    int nenhuma_passa = 1;
    for (int i = 0; i < EMO_N; i++)
        if (i != (int)dash.dominante &&
            dash.pct[i] > dash.dominante_pct)
            nenhuma_passa = 0;
    CHECA(nenhuma_passa, "nenhuma barra passa a dominante");
    CHECA(fabs(emocao_dashboard_valencia(atual.nome) -
               atual.valencia) < 1e-9,
          "valencia da dominante bate com o motor");
    CHECA(dash.valencia_geral > 0.0, "elogio deixa valencia positiva");

    atual = emocao_dashboard_evento(&dash, &estado,
                                    EMO_DASH_PESADELO);
    printf("pesadelo: motor=%s dashboard dominante=%s %.1f%% "
           "valencia geral=%.2f historico=%zu\n",
           emocao_nome(atual.nome), emocao_nome(dash.dominante),
           dash.dominante_pct, dash.valencia_geral, dash.hist_n);
    CHECA(dash.dominante == atual.nome && dash.hist_n >= 2,
          "pesadelo muda dominante e historico cresce");

    /* Decaimento sem conversa volta pra calma basal. */
    for (int i = 0; i < 200; i++)
        emocao_dashboard_decair(&dash, 0.06);
    CHECA(dash.dominante == EMO_CALMA &&
          fabs(dash.pct[EMO_CALMA] - 55.0) < 1.0,
          "decaimento volta pra calma basal");

    /* JSON completo pras 29 + histórico. */
    char json[16384];
    int escritos = emocao_dashboard_json(&dash, json, sizeof(json));
    CHECA(escritos > 0 && strstr(json, "\"emocoes\"") != NULL &&
          strstr(json, "\"historico\"") != NULL &&
          strstr(json, "adoração") != NULL &&
          strstr(json, "\"alcancavel\":false") != NULL,
          "json com 29 emocoes e historico");
    int nomes = 0;
    for (const char *p = json; (p = strstr(p, "\"nome\"")) != NULL;
         p++)
        nomes++;
    CHECA(nomes == 29, "json traz exatamente 29 nomes");

    printf("teste_aprendizado: %d/%d\n", total - falhas, total);
    return falhas ? 1 : 0;
}

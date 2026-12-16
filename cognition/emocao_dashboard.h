/* ABR — Assistente Bioinspirado Reativo
 * cognition/emocao_dashboard.h — Dashboard das 29 emoções
 * (2026-12-16): a lista do Sergio, cada uma de 0% a 100%,
 * a partir do estado REAL do motor (cognition/emocao.c v9),
 * não de simulação solta.
 *
 * O dashboard.html (abr-dashboard/) nasceu protótipo com estado
 * simulado; esta peça é a fonte no motor: lê EmocaoEstado
 * (atual + histórico curto), distribui as 29 porcentagens,
 * nomeia a dominante, calcula a valência geral e guarda o
 * histórico do gráfico. Exporta JSON pronto pro HTML/servidor
 * consumirem (integração: endpoint futuro no web/server.c —
 * este módulo não toca no servidor).
 *
 * Honestidade do mapa (mesma regra da peça de emoções):
 * - as 5 de vocabulário (adoração, desejo sexual, inveja, nojo,
 *   romance) ficam SEMPRE em 0%: ele conhece a palavra, nunca é
 *   o estado dele;
 * - porcentagem é intensidade funcional do estado nomeado, não
 *   sentimento humano medido;
 * - a dominante do dashboard é a dominante do motor
 *   (emocao_nomear/registrar): o teto visual respeita o motor,
 *   nenhuma outra barra passa a dominante;
 * - sem conversa, decai pra calma basal (mesmo decaimento que
 *   o protótipo mostrava).
 *
 * Como a distribuição é montada (transparente, sem sorteio):
 * basal (calma 55, interesse 18, satisfação 14, tédio 8,
 * nostalgia 6, demais alcançáveis 2) + histórico curto do motor
 * (cada registro recente empurra o nome dele, pesando menos
 * quanto mais antigo) + estado atual (intensidade do motor
 * vira piso da dominante). Eventos (elogio, correção, conversa
 * triste, novidade, sono, pesadelo) entram como sinais reais
 * pelo emocao_registrar — o mesmo caminho de um turno.
 */
#ifndef ABR_COG_EMOCAO_DASHBOARD_H
#define ABR_COG_EMOCAO_DASHBOARD_H

#include <stddef.h>
#include "cognition/emocao.h"

#define EMO_DASH_HIST_MAX 48

typedef enum {
    EMO_DASH_ELOGIO = 0,
    EMO_DASH_CORRECAO,
    EMO_DASH_CONVERSA_TRISTE,
    EMO_DASH_NOVIDADE,
    EMO_DASH_SONO,
    EMO_DASH_PESADELO
} EmocaoDashEvento;

typedef struct {
    double pct[EMO_N];       /* 0..100 por emoção (vocab = 0) */
    EmocaoNome dominante;    /* dominante do motor */
    double dominante_pct;    /* porcentagem dela */
    double valencia_geral;   /* [-1,1] ponderada pelas barras */
    char motivo[160];        /* motivo do motor, se houver */
    /* Histórico do gráfico (anel): intensidade da dominante e
     * valência a cada atualização. */
    struct {
        double intensidade;
        double valencia;
        uint8_t dominante;
    } hist[EMO_DASH_HIST_MAX];
    size_t hist_n;
    size_t hist_proximo;
} EmocaoDashboard;

void emocao_dashboard_init(EmocaoDashboard *d);

/* Recalcula as 29 a partir do estado do motor e registra um
 * ponto no histórico. `e` pode ser NULL (só basal). */
void emocao_dashboard_atualizar(EmocaoDashboard *d,
                                const EmocaoEstado *e);

/* Evento do mundo: monta os sinais, registra no motor
 * (emocao_registrar) e atualiza o dashboard. Devolve o estado
 * nomeado pelo motor. */
EmocaoAtual emocao_dashboard_evento(EmocaoDashboard *d,
                                    EmocaoEstado *e,
                                    EmocaoDashEvento evento);

/* Sem conversa: decai em direção ao basal. `fracao` [0,1] é
 * quanto do caminho anda nesta chamada (o chamador decide o
 * relógio; 0.06 a cada 2,5 s era o ritmo do protótipo).
 * Registra ponto no histórico só se algo mudou de verdade. */
void emocao_dashboard_decair(EmocaoDashboard *d, double fracao);

/* Valência declarada de cada nome [-1,1] (mesma tabela do
 * motor em emocao.c). */
double emocao_dashboard_valencia(EmocaoNome nome);

/* JSON pro dashboard.html/servidor:
 * {"dominante":"calma","dominante_pct":55.0,"valencia":0.31,
 *  "motivo":"...","emocoes":[{"nome":"admiração","pct":2.0,
 *  "valencia":0.7,"alcancavel":true},...29],
 *  "historico":[{"dominante":"calma","intensidade":55.0,
 *  "valencia":0.31},...]}
 * Retorna bytes escritos (sem o '\0') ou -1 se não couber. */
int emocao_dashboard_json(const EmocaoDashboard *d,
                          char *out, size_t out_cap);

#endif /* ABR_COG_EMOCAO_DASHBOARD_H */

/* ABR — Artificial Brain Runtime
 * mental/environment.h — Ambiente mental (PLANO.md §9, etapa 11)
 *
 * O ambiente mental é o lugar onde o ABR testa pensamentos ANTES
 * de responder. Ele não inventa conhecimento: trabalha com o que
 * o motor cognitivo (etapa 10) já produziu — fatos da base,
 * inferências e a sugestão da rede — e decide o que vale a pena
 * dizer.
 *
 *   1. cada resposta candidata vira uma hipótese (fato, inferência
 *      ou frase do modelo), com a confiança da fonte;
 *   2. cada hipótese é avaliada por regras simples e documentadas
 *      (ver MODELO.md §18): usa fatos da base? contradiz algum
 *      fato conhecido? tem confiança suficiente? está vazia?
 *   3. a melhor hipótese aceita vira a resposta; se nenhuma passa,
 *      a resposta é o "não sei" honesto — nunca uma invenção;
 *   4. o estado interno é derivado do resultado (não é fingimento:
 *      é uma leitura direta da confiança e das rejeições).
 *
 * O ambiente não é dono da base, da memória nem da rede: só lê.
 */
#ifndef ABR_MENTAL_ENVIRONMENT_H
#define ABR_MENTAL_ENVIRONMENT_H

#include <stddef.h>
#include "knowledge/concept.h"

/* Confianças mínimas e nota de corte (ver MODELO.md §18.3). */
#define MENT_MIN_CONF 0.5           /* confiança mínima (regra estrita) */
#define MENT_MIN_CONF_LIGHT 0.4     /* confiança mínima (conversa livre) */
#define MENT_ACCEPT_SCORE 0.7       /* nota mínima para aceitar */
#define MENT_SEGUNDA_CHANCE_MIN 0.35 /* piso da segunda chance sem
                                      * ancoragem na fala */

/* Estado interno do ABR depois de pensar (derivado, não guardado):
 * calmo (respondeu com fatos, nada rejeitado), curioso (respondeu
 * com inferência ou confiança média), inseguro (alguma hipótese
 * foi rejeitada, mas respondeu) e confuso (nada passou — "não
 * sei"). Ver MODELO.md §18.4. */
typedef enum {
    MENT_CALMO = 0,
    MENT_CURIOSO,
    MENT_INSEGURO,
    MENT_CONFUSO
} MentState;

/* De onde veio a hipótese. */
typedef enum {
    MENT_HIP_FATO = 0,      /* resposta com fatos da base */
    MENT_HIP_INFERENCIA,    /* resposta com uma inferência */
    MENT_HIP_MODELO         /* frase gerada pela rede */
} MentHypKind;

#define MENT_TEXT_MAX 2048          /* maior texto de hipótese, em bytes */
#define MENT_MOTIVO_MAX 512         /* maior motivo da avaliação, em bytes */

/* O resultado da avaliação de uma hipótese. */
typedef struct {
    double score;           /* nota 0.0–1.0 (ver MODELO.md §18.3) */
    int accepted;           /* 1 = passou, 0 = rejeitada */
    int usa_fatos;          /* o texto usa fatos da base */
    int sem_contradicao;    /* o texto não contradiz um fato conhecido */
    int confianca_ok;       /* a confiança passou do mínimo */
    int nao_vazio;          /* o texto tem ao menos uma palavra */
    char motivo[MENT_MOTIVO_MAX]; /* por que aceitou/rejeitou, em pt */
} MentEval;

/* Uma hipótese: uma resposta candidata, testada antes de responder. */
typedef struct {
    MentHypKind kind;
    int level;              /* 0 = fato, 1 = inferência direta,
                             * 2 = inferência encadeada */
    char text[MENT_TEXT_MAX];
    double confidence;      /* confiança da fonte */
    MentEval eval;
    char origem[128];       /* de onde veio ("fato da base", "R1", ...) */
} MentHypothesis;

/* Nome do estado ("calmo", "curioso", "inseguro", "confuso") e da
 * origem da hipótese ("fato", "inferência", "modelo"). */
const char *ment_state_name(MentState state);
const char *ment_hyp_kind_name(MentHypKind kind);

/* Avalia uma hipótese. `target` é o conceito perguntado (NULL
 * quando não há conceito) e `target_name` é o nome perguntado
 * (NULL quando a fala não pergunta por nada específico — conversa
 * livre). As regras estão em MODELO.md §18.3. Fato da base é
 * sempre aceito (nota 1.0). Preenche `eval`; retorna 1 se aceitou,
 * 0 se rejeitou. */
int ment_eval_hypothesis(const KnowledgeBase *kb,
                         const Concept *target,
                         const char *target_name,
                         const char *text, double confidence,
                         MentHypKind kind, MentEval *eval);

/* Deriva o estado interno do resultado da simulação: `confidence`
 * é a confiança da resposta escolhida, `n_rejected` quantas
 * hipóteses foram rejeitadas, `used_inference` é 1 se a resposta
 * usa uma inferência, `accepted_any` é 1 se alguma hipótese foi
 * aceita. Ver MODELO.md §18.4. */
MentState ment_state_for(double confidence, int n_rejected,
                         int used_inference, int accepted_any);

#endif /* ABR_MENTAL_ENVIRONMENT_H */

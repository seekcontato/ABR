/* ABR — Artificial Brain Runtime
 * mental/simulation.h — Simulação do ambiente mental (PLANO.md §9,
 * etapa 11)
 *
 * A simulação é o "pensar antes de responder": recebe a pergunta,
 * roda o motor cognitivo (etapa 10) e, antes de responder, testa
 * as respostas candidatas no ambiente mental (environment.h).
 *
 *   1. `ment_ask`: pensa com o motor cognitivo (`cog_ask`),
 *      encadeia as inferências (`ment_infer_chain`, nível 2),
 *      pede uma frase ao modelo (`ment_model_phrase`) e avalia
 *      as hipóteses: a resposta com fatos (sempre aceita — veio
 *      da base) e a frase do modelo (avaliada por regras). A
 *      melhor aceita vira a resposta; se nenhuma passa, a
 *      resposta é o "não sei" honesto do motor, com o motivo.
 *   2. `ment_reply`: o mesmo para a conversa gerativa — envolve
 *      o `chat_reply` (etapa 11 da v0.8.0) e avalia a resposta
 *      gerada: conversa livre sem afirmação sobre conceito usa
 *      a regra leve; afirmação sobre um conceito conhecido usa
 *      a regra estrita. Se a geração for rejeitada, a resposta
 *      vira "não sei responder isso, Senhor.".
 *
 * A simulação não escreve na base de conhecimento nem no modelo:
 * só lê — e registra a pergunta/resposta na memória, como o motor
 * cognitivo já fazia (o `cog_ask`/`chat_reply` cuidam disso).
 */
#ifndef ABR_MENTAL_SIMULATION_H
#define ABR_MENTAL_SIMULATION_H

#include <stddef.h>
#include "cognition/thinking.h"
#include "cognition/conversa.h"
#include "mental/environment.h"

#define MENT_MAX_HIP 8              /* hipóteses por simulação */
#define MENT_MAX_INF 32             /* inferências encadeadas */
#define MENT_PHRASE_TOKENS 8        /* tokens da frase do modelo */
#define MENT_ANSWER_MAX 2048        /* maior resposta final, em bytes */

/* Uma inferência com o nível do encadeamento: 1 = direta dos
 * fatos (R1–R5), 2 = encadeada (R1 sobre uma ligação derivada
 * de R2/R3/R4). */
typedef struct {
    CogThought thought;
    int level;
} MentInference;

/* O resultado de uma simulação. */
typedef struct {
    MentHypothesis hyps[MENT_MAX_HIP];
    size_t n_hyps;
    int chosen;             /* índice da hipótese escolhida, -1 = nenhuma */
    int n_rejected;         /* quantas hipóteses foram rejeitadas */
    MentState state;        /* estado interno depois de pensar */
    char answer[MENT_ANSWER_MAX];
    double confidence;      /* confiança da resposta escolhida */
    int rejeitou_tudo;      /* 1 = testou hipóteses e nenhuma passou */
    char motivo[512];       /* por que rejeitou (ou "nenhuma hipótese") */
} MentResult;

/* Encadeia as inferências do conceito `c`: nível 1 com `cog_infer`
 * (R1–R5) e nível 2 aplicando R1 sobre as ligações derivadas de
 * R2/R3/R4 (categoria compartilhada, relação reversa, propriedade
 * comum) — ex.: Terra–Marte (R3) + Marte tem poeira -> "Terra se
 * relaciona com poeira (por meio de Marte)", nível 2. Ligações
 * que já são relações diretas do conceito não geram nível 2 (R1
 * já as cobre no nível 1). Preenche `out` (até max_out) e retorna
 * quantas gerou. Retorna 0 se a base ou o conceito é NULL. */
size_t ment_infer_chain(const KnowledgeBase *kb, const Concept *c,
                        MentInference *out, size_t max_out);

/* Pede ao modelo uma frase curta (até MENT_PHRASE_TOKENS tokens)
 * continuando `contexto` (ex.: a definição do conceito). Escreve
 * a frase em `out` (até out_size-1 bytes) e a probabilidade média
 * dos tokens escolhidos em `avg_prob`. Retorna 1 ou 0 (sem modelo,
 * sem contexto conhecido, ou a geração não rendeu uma frase). */
int ment_model_phrase(const AutoregressiveNet *net, Vocabulary *vocab,
                      const char *contexto, char *out, size_t out_size,
                      double *avg_prob);

/* Simula a resposta a uma pergunta: roda `cog_ask` em `cog`
 * (acrescenta os pensamentos do nível 2 e da frase do modelo) e
 * testa as hipóteses em `res`. Retorna 0 ou -1 (motor sem base,
 * pergunta NULL). */
int ment_ask(CogEngine *eng, const char *question, CogAnswer *cog,
             MentResult *res);

/* Simula uma fala da conversa: roda `chat_reply` em `chat` e testa
 * a resposta em `res` (fato, geração ou "não sei"). Retorna 0 ou
 * -1 (motor sem base, fala NULL). */
int ment_reply(CogEngine *eng, const char *fala, ChatReply *chat,
               MentResult *res);

#endif /* ABR_MENTAL_SIMULATION_H */

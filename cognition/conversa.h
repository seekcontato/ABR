/* ABR — Artificial Brain Runtime
 * cognition/conversa.h — Conversa gerativa (PLANO.md §8 e §5,
 * etapa 11 da v0.8.0)
 *
 * Junta o motor cognitivo da v0.7.0 com a rede autorregressiva
 * treinada no corpus de conversa da v0.8.0:
 *
 *   1. o motor cognitivo interpreta a fala (`cog_ask`) e mostra os
 *      pensamentos — o que entendeu, qual conceito, o que lembrou
 *      da memória, que inferência fez. É a "noção do que está
 *      processando": pensamentos explícitos, não consciência;
 *   2. se achou um conceito na base, a resposta é o fato da base
 *      (como o `perguntar` já fazia);
 *   3. se a pergunta é "o que é / quem é" e não achou conceito, a
 *      resposta é "não sei" com o alvo — a rede, com K=4, não vê
 *      a palavra perguntada (ela fica fora do contexto e, se é
 *      nova, nem está no vocabulário), então gerar seria
 *      inventar. O mesmo vale quando a fala não tem nenhuma
 *      palavra conhecida;
 *   4. senão, a resposta é gerada palavra por palavra pela rede,
 *      a partir da fala (o formato do treino sem marcadores em
 *      `data/conversa-treino.txt`). Cada passo guarda as 3
 *      palavras mais prováveis, para mostrar a escolha;
 *   5. sem rede, a resposta é a do motor cognitivo (o "não
 *      encontrei" honesto do `perguntar`).
 *
 * A resposta gerada é cortada na primeira frase completa
 * (`gen_cut_sentence`). Se não sobrar nada aproveitável, a
 * resposta é "não sei responder isso, Senhor." — nunca silêncio.
 *
 * O motor não é dono da base, da memória nem da rede: `chat_reply`
 * só lê (a pergunta já vira estímulo/episódio dentro do
 * `cog_ask`; a resposta gerada vira episódio aqui, para a
 * memória guardar a troca).
 */
#ifndef ABR_CONVERSA_H
#define ABR_CONVERSA_H

#include <stddef.h>
#include "cognition/thinking.h"
#include "language/generation.h"

#define CHAT_MAX_TOKENS 40      /* maior resposta gerada, em tokens */
#define CHAT_MAX_STEPS 64       /* maior geração verbosa, em passos */
#define CHAT_ANSWER_MAX 2048    /* maior resposta final, em bytes */
#define CHAT_FALLBACK "não sei responder isso, Senhor."

/* O resultado de uma fala na conversa. */
typedef struct {
    CogAnswer cog;              /* pensamentos do motor cognitivo */
    int from_fact;              /* 1 = fato da base, 0 = gerado pela rede */
    int nao_sei;                /* 1 = "não sei" (pergunta sem conceito
                                 * ou fala sem palavra conhecida) */
    char answer[CHAT_ANSWER_MAX];
    GenStep steps[CHAT_MAX_STEPS];
    size_t n_steps;             /* passos verbosos (0 quando é fato
                                 * ou "não sei") */
} ChatReply;

/* Responde a uma fala: pensa com o motor cognitivo e, se não achar
 * conceito, gera com a rede (quando o motor tem uma). A resposta
 * gerada vira episódio na memória (quando o motor tem uma).
 * Retorna 0 ou -1 (motor sem base, fala NULL). */
int chat_reply(CogEngine *eng, const char *fala, ChatReply *out);

#endif /* ABR_CONVERSA_H */

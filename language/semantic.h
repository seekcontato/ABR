/* ABR — Artificial Brain Runtime
 * language/semantic.h — Via semântica da linguagem (PLANO.md §18.4,
 * portado da v1.0.0 local em 2026-12-13; CEREBRO-COMPLETO.md §9)
 *
 * A via semântica é o lado do SIGNIFICADO da linguagem: o que a
 * fala quer dizer, qual conceito ela pergunta, que fatos e
 * associações sustentam a resposta. Ela já existia na prática —
 * base de conhecimento (etapa 8), motor cognitivo (etapa 10) e
 * associações — mas sem nome nem módulo próprio: este módulo
 * formaliza esse caminho, sem reescrever o motor. Ele só organiza
 * o que o motor já produz: interpreta a fala, identifica o
 * conceito, conta os fatos e as associações ativadas e devolve o
 * resumo semântico da resposta.
 *
 * A outra via é a estrutural (language/structural.h): a forma da
 * frase — sintaxe, ordem, pontuação. A geração autorregressiva
 * continua sendo o motor que produz as palavras; as duas vias são
 * as lentes por cima dela: a semântica diz O QUE dizer, a
 * estrutural diz COMO dizer. Ver MODELO.md §24.1.
 */
#ifndef ABR_SEMANTIC_H
#define ABR_SEMANTIC_H

#include <stddef.h>
#include "cognition/thinking.h"
#include "cognition/association.h"

/* O resumo semântico de uma fala: o que ela significa e no que a
 * resposta se apoia. */
typedef struct {
    CogQType type;                  /* tipo da pergunta (§16.1) */
    char target[COG_TARGET_MAX];    /* conceito perguntado (texto) */
    const Concept *concept;         /* conceito identificado (NULL se nenhum) */
    size_t n_fatos;                 /* pensamentos de fato/memória */
    size_t n_links;                 /* associações ativadas */
    char sinal[COG_ANSWER_MAX];     /* sinal interno do motor, não resposta */
    double confidence;              /* confiança da resposta */
    int found;                      /* 1 se achou o conceito */
    int identidade;                 /* 1 = resposta da identidade */
    int bio;                        /* 1 = resposta autobiográfica */
} SemResult;

/* Interpreta a fala: detecta o tipo e extrai o alvo (o mesmo
 * `cog_parse_question` do motor — a via semântica não reinterpreta,
 * só nomeia). Retorna o tipo. */
CogQType sem_interpret(const char *fala, char *target, size_t target_size);

/* Ativa as associações do alvo (o mesmo `cog_activate` do motor):
 * reversas, transitivas e da memória. Retorna quantas ativou. */
size_t sem_links(const KnowledgeBase *kb, Memory *mem,
                 const char *target, CogLink *out, size_t max_out);

/* Roda o caminho semântico completo: pensa com o motor cognitivo
 * (`cog_ask`) e resume o que ele produziu — conceito, fatos,
 * associações e resposta. Retorna 0 ou -1 (motor sem base, fala
 * NULL). A resposta é a do motor (fato, conta, identidade,
 * autobiografia ou "não sei"): a via semântica não gera texto,
 * só organiza o sentido. */
int sem_ask(CogEngine *eng, const char *fala, SemResult *out);

#endif /* ABR_SEMANTIC_H */

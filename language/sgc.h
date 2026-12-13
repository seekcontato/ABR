/* ABR — Artificial Brain Runtime
 * language/sgc.h — Sistema de Geração Contínua (portado da
 * v1.0.0 local em 2026-12-13, adaptado; CEREBRO-COMPLETO.md §9)
 *
 * O SGC é o salto de "completar" para "escrever": em vez de gerar
 * uma frase e parar (o `gen_cut_sentence`), ele gera várias
 * frases em sequência, mantendo o estado entre elas. Por cima da
 * via estrutural (que arruma cada frase) e do ambiente mental
 * (que avalia a coerência de cada frase):
 *
 *   1. o gerador mantém o estado: a janela de contexto é o prompt
 *      + as frases já geradas, e cada frase nova continua de onde
 *      a anterior parou;
 *   2. cada frase é arrumada pela via estrutural
 *      (`struct_fix_sentence`);
 *   3. cada frase é avaliada pelo ambiente mental
 *      (`ment_eval_hypothesis`): frase que contradiz a base ou
 *      não usa os fatos do conceito é descartada;
 *   4. anti-repetição: a mesma frase — ou o mesmo padrão de frase
 *      (as 3 primeiras palavras, `struct_pattern`) — não aparece
 *      duas vezes na mesma geração.
 *
 * A frase rejeitada AVANÇA o estado (os tokens dela entram na
 * janela): o gerador não fica preso gerando sempre o mesmo
 * trecho — mas ela não entra no texto.
 *
 * ADAPTAÇÃO À BASE SINCRONIZADA: a v1.0.0 só gerava com a tabela
 * em modo palavras. Aqui a fonte é a geração que a base tem
 * hoje, conforme o modelo carregado:
 *   - tabela em modo palavras (`sgc_init`, como na v1.0.0);
 *   - tabela em modo caracteres (mesmo `sgc_init`: o vocabulário
 *     fixo de 129 decide a codificação/decodificação);
 *   - geração no cérebro (`sgc_init_cerebro`: o modelo de
 *     caracteres importado no núcleo, `cg_gerar` — a tabela não
 *     é consultada).
 * Combinação inválida (cérebro sem modelo importado, vocabulário
 * que não casa com o modo da rede) é recusada com -1, em vez de
 * fingir geração.
 *
 * Limite honesto: não há planejamento de conteúdo — a coerência
 * é uma checagem frase a frase, não um plano do que dizer.
 */
#ifndef ABR_SGC_H
#define ABR_SGC_H

#include <stddef.h>
#include "core/cerebro_geracao.h"
#include "network/autoregressive.h"
#include "language/vocabulary.h"
#include "knowledge/concept.h"

#define SGC_MAX_SENTENCES 8         /* maior texto, em frases */
#define SGC_MAX_ATTEMPTS 16         /* tentativas de frase por texto */
#define SGC_SENTENCE_MAX 512        /* maior frase, em bytes */
#define SGC_TOKENS_PER_SENTENCE 40  /* tokens por tentativa (palavras) */
#define SGC_CHARS_PER_SENTENCE 160  /* tokens por tentativa (caracteres) */
#define SGC_WINDOW_MAX 1024         /* maior janela de estado, em tokens */
#define SGC_PATTERN_MAX 128         /* maior padrão de frase, em bytes */

/* De onde vêm os tokens gerados. */
typedef enum {
    SGC_FONTE_TABELA = 0,   /* rede autorregressiva (palavra ou char) */
    SGC_FONTE_CEREBRO       /* modelo dentro do núcleo (só char) */
} SgcFonte;

/* O estado da geração contínua: o que já foi escrito, o que foi
 * descartado e a janela de contexto (o estado que se mantém entre
 * as frases). */
typedef struct {
    SgcFonte fonte;
    const AutoregressiveNet *net;   /* NULL na fonte cérebro */
    CerebroGen *cerebro;            /* NULL na fonte tabela */
    Vocabulary *vocab;
    const KnowledgeBase *kb;        /* NULL = sem avaliação de coerência */
    const Concept *target;          /* conceito da coerência (NULL = leve) */
    const char *target_name;        /* nome perguntado (pode ser NULL) */
    char sentences[SGC_MAX_SENTENCES][SGC_SENTENCE_MAX];
    char patterns[SGC_MAX_SENTENCES][SGC_PATTERN_MAX];
    size_t n_sentences;             /* frases aceitas */
    size_t n_rejected;              /* descartadas por coerência */
    size_t n_repeated;              /* descartadas por repetição */
    size_t n_attempts;              /* tentativas de frase feitas */
    int window[SGC_WINDOW_MAX];     /* prompt + frases geradas (estado) */
    size_t n_window;
} Sgc;

/* Inicializa o SGC sobre a rede (tabela) e o vocabulário — modo
 * palavras ou caracteres, conforme `net->char_mode` casar com o
 * vocabulário. `kb`/`target`/`target_name` definem a coerência
 * (ver `sgc_coerente`); com `kb` NULL, não há avaliação de
 * coerência — só anti-repetição. */
void sgc_init(Sgc *s, const AutoregressiveNet *net, Vocabulary *vocab,
              const KnowledgeBase *kb, const Concept *target,
              const char *target_name);

/* Inicializa o SGC sobre a geração no cérebro: `cg` já importado
 * (cg_importar) e `vocab` o fixo de 129 caracteres. Sem importação
 * ou com vocabulário de palavras, `sgc_generate` recusa (-1). */
void sgc_init_cerebro(Sgc *s, CerebroGen *cg, Vocabulary *vocab,
                      const KnowledgeBase *kb, const Concept *target,
                      const char *target_name);

/* 1 se a frase é coerente: com conceito, a avaliação estrita do
 * ambiente mental (`ment_eval_hypothesis` — usa os fatos do
 * conceito e rejeita contradição); sem conceito, a regra leve
 * (não vazia, confiança >= 0.4). Sem base, basta não estar vazia. */
int sgc_coerente(const KnowledgeBase *kb, const Concept *target,
                 const char *target_name, const char *sentence,
                 double confidence);

/* Gera até `max_sentences` frases a partir do `prompt`, com
 * coerência e anti-repetição, e junta as aceitas em `out`
 * (separadas por um espaço). Retorna quantas frases foram aceitas
 * (0 = o prompt não gerou nada aproveitável) ou -1 em erro
 * (fonte inválida, prompt sem token conhecido, sem espaço). O
 * estado (`sentences`, `patterns`, `n_rejected`, `n_repeated`,
 * `n_attempts`, `window`) fica no `Sgc` para inspeção. */
int sgc_generate(Sgc *s, const char *prompt, size_t max_sentences,
                 char *out, size_t out_size);

#endif /* ABR_SGC_H */

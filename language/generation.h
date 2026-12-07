/* ABR — Artificial Brain Runtime
 * language/generation.h — Geração com as candidatas visíveis
 * (PLANO.md §5, etapa 11 da v0.8.0)
 *
 * A geração gulosa da v0.3.0 (`ar_generate`) só devolve os tokens
 * escolhidos: por fora, parece que o texto já estava pronto. Aqui
 * cada passo mostra as 3 palavras mais prováveis, com a
 * probabilidade de cada uma, e a escolhida (sempre a de maior
 * probabilidade — argmax, igual à geração normal). É a forma de
 * VER a rede escolhendo palavra por palavra.
 *
 * `gen_encode_prompt` codifica o prompt sem inventar palavras: só
 * usa palavras que já estão no vocabulário do modelo (busca com
 * `vocab_id`); palavra nova é ignorada, não entra no vocabulário
 * e não mexe nos pesos. Se nenhuma palavra do prompt é conhecida,
 * o prompt fica só com o marcador de turno ("abr" ":").
 *
 * `gen_cut_sentence` corta os ids gerados na primeira frase
 * completa: para no primeiro ".", "?" ou "!" (inclui o sinal),
 * ou antes de "senhor" ":" / "abr" ":" (o próximo turno, que
 * não faz parte da resposta).
 */
#ifndef ABR_GENERATION_H
#define ABR_GENERATION_H

#include <stddef.h>
#include "network/autoregressive.h"

#define GEN_MAX_STEPS 500       /* maior geração verbosa, em tokens */
#define GEN_WORD_MAX 64         /* maior palavra de candidata, em bytes */
#define GEN_TOP_N 3             /* quantas candidatas por passo */

/* Um passo da geração: a palavra escolhida e as 3 mais prováveis. */
typedef struct {
    char chosen[GEN_WORD_MAX];              /* palavra escolhida */
    float prob_chosen;                      /* probabilidade dela */
    char cand_word[GEN_TOP_N][GEN_WORD_MAX];
    float cand_prob[GEN_TOP_N];
    int n_cand;                             /* 1 a 3 */
} GenStep;

/* Codifica o prompt só com palavras do vocabulário (palavra nova é
 * ignorada). Retorna quantos ids escreveu (0 = nenhuma conhecida)
 * ou -1 em erro. */
int gen_encode_prompt(const Vocabulary *v, const char *text,
                      int *out_ids, size_t max_ids);

/* Geração gulosa com as candidatas de cada passo: igual a
 * `ar_generate` (para em <fim>, sem <bos> como alvo), mas preenche
 * `steps` (até max_steps) e `out_n_steps`. Retorna o número de
 * tokens gerados ou -1 em erro. */
int gen_generate_top3(const AutoregressiveNet *net, const Vocabulary *v,
                      const int *prompt_ids, size_t n_prompt,
                      int max_tokens, int *out_ids,
                      GenStep *steps, size_t max_steps,
                      size_t *out_n_steps);

/* Corta os ids gerados na primeira frase completa (ver o cabeçalho).
 * Retorna quantos ids ficam (0 = nada aproveitável). */
size_t gen_cut_sentence(const Vocabulary *v, const int *ids, size_t n_ids);

#endif /* ABR_GENERATION_H */

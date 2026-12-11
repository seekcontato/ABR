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

/* Reforço de conhecimento na geração (v1.0.0 — "buscar os seus
 * conhecimentos para produzir palavras"): palavras ligadas ao
 * conhecimento ativo do modelo — conceitos relevantes à fala,
 * palavras lembradas da memória e associações — ganham
 * GEN_KNOWLEDGE_BOOST na probabilidade de cada passo. O reforço
 * é pequeno de propósito: quando o modelo está certo da palavra
 * (probabilidade alta), ele não muda nada; quando a distribuição
 * está achatada (o modelo não sabe bem o que dizer), o
 * conhecimento empurra a palavra certa para o top-3. As
 * probabilidades mostradas na tela INCLUEM o reforço: são as
 * probabilidades da decisão, não as da tabela pura. O reforço
 * nunca cria fato: só reordena palavras que o modelo já conhece;
 * fatos continuam vindo só da base de conceitos (chat_reply). */
#define GEN_KNOWLEDGE_BOOST 0.05f  /* reforço aditivo na probabilidade */
#define GEN_KNOWLEDGE_MAX_WORDS 128 /* maior conjunto de reforço */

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

/* Igual a `gen_encode_prompt`, para o modo caracteres: codifica o
 * prompt letra por letra com o alfabeto fixo (tokenizer_encode_char).
 * Caractere fora do alfabeto é descartado. Retorna quantos ids
 * escreveu ou -1 em erro. */
int gen_encode_prompt_char(const Vocabulary *v, const char *text,
                           int *out_ids, size_t max_ids);

/* 1 se há ao menos um token de conteúdo entre os ids: um token cuja
 * palavra tem letra ou dígito (não só pontuação, espaço ou quebra
 * de linha). Vale nos dois modos — em palavra, "?" sozinho é vazio;
 * em caracteres, só sinais e espaços também é vazio. É o teste que
 * decide se a hipótese gerada vale alguma coisa (ver o conserto da
 * geração vazia em cognition/conversa.c). */
int gen_tem_conteudo(const Vocabulary *v, const int *ids, size_t n_ids);

/* Geração gulosa com as candidatas de cada passo: igual a
 * `ar_generate` (para em <fim>, sem <bos> como alvo), mas preenche
 * `steps` (até max_steps) e `out_n_steps`. Retorna o número de
 * tokens gerados ou -1 em erro. */
int gen_generate_top3(const AutoregressiveNet *net, const Vocabulary *v,
                      const int *prompt_ids, size_t n_prompt,
                      int max_tokens, int *out_ids,
                      GenStep *steps, size_t max_steps,
                      size_t *out_n_steps);

/* Igual a `gen_generate_top3`, mas com temperatura: `temp` <= 1.0
 * é argmax (idêntica à geração normal); `temp` > 1.0 sorteia
 * entre as 3 candidatas com peso p^(1/temp) — a segunda tentativa
 * do chat usa temp 1.3 para sair de um beco sem saída (ex.: a
 * geração começar com marcador de turno e o corte devolver 0).
 * `seed` torna o sorteio determinístico: o mesmo prompt com a
 * mesma semente sempre gera a mesma segunda tentativa. */
int gen_generate_top3_temp(const AutoregressiveNet *net,
                           const Vocabulary *v,
                           const int *prompt_ids, size_t n_prompt,
                           int max_tokens, int *out_ids,
                           GenStep *steps, size_t max_steps,
                           size_t *out_n_steps, float temp,
                           unsigned int seed);

/* Igual a `gen_generate_top3`, mas com reforço de conhecimento:
 * cada id em `boost_ids` (vocabulário, sem duplicatas) ganha
 * GEN_KNOWLEDGE_BOOST na probabilidade de cada passo (limitado a
 * 1.0). `boost_ids` NULL ou `n_boost` 0 é idêntico a
 * `gen_generate_top3`. Em `out_n_boosted` (NULL = ignora) sai
 * quantas palavras escolhidas estavam no conjunto de reforço. */
int gen_generate_top3_knowledge(const AutoregressiveNet *net,
                                const Vocabulary *v,
                                const int *prompt_ids, size_t n_prompt,
                                int max_tokens, int *out_ids,
                                GenStep *steps, size_t max_steps,
                                size_t *out_n_steps,
                                const int *boost_ids, size_t n_boost,
                                size_t *out_n_boosted);

/* Igual a `gen_generate_top3_knowledge`, mas com temperatura (ver
 * `gen_generate_top3_temp`): a segunda tentativa do chat com
 * reforço de conhecimento. */
int gen_generate_top3_temp_knowledge(const AutoregressiveNet *net,
                                     const Vocabulary *v,
                                     const int *prompt_ids, size_t n_prompt,
                                     int max_tokens, int *out_ids,
                                     GenStep *steps, size_t max_steps,
                                     size_t *out_n_steps, float temp,
                                     unsigned int seed,
                                     const int *boost_ids, size_t n_boost,
                                     size_t *out_n_boosted);

/* Retentativa do chat: igual a `gen_generate_top3_temp_knowledge`,
 * mas o primeiro token tem que ter conteúdo (letra ou dígito):
 * pontuação pura e <fim> são zerados no primeiro passo. Sem isto,
 * quando o modelo saturou numa pontuação ("?" com prob 1.00 depois
 * do treino autônomo de "??"), nenhuma temperatura escapa pelo
 * sorteio entre os top-3 — a retentativa devolveria o mesmo "?"
 * vazio. */
int gen_generate_top3_temp_knowledge_retry(const AutoregressiveNet *net,
                                     const Vocabulary *v,
                                     const int *prompt_ids, size_t n_prompt,
                                     int max_tokens, int *out_ids,
                                     GenStep *steps, size_t max_steps,
                                     size_t *out_n_steps, float temp,
                                     unsigned int seed,
                                     const int *boost_ids, size_t n_boost,
                                     size_t *out_n_boosted);

/* Corta os ids gerados na primeira frase completa (ver o cabeçalho).
 * Retorna quantos ids ficam (0 = nada aproveitável). */
size_t gen_cut_sentence(const Vocabulary *v, const int *ids, size_t n_ids);

/* Igual a `gen_cut_sentence`, mas ignorando marcadores de turno
 * ("senhor :" / "abr :") no começo da geração: quando o modelo
 * "pega o turno" antes de responder (treino com marcadores), o
 * marcador é descartado e a frase seguinte é a resposta. Devolve
 * em `*out_offset` o índice do primeiro token aproveitado e
 * retorna quantos tokens ficam (0 = nada aproveitável). Sem
 * marcador no começo, é igual a `gen_cut_sentence` com offset 0. */
size_t gen_cut_sentence_skip(const Vocabulary *v, const int *ids,
                             size_t n_ids, size_t *out_offset);

#endif /* ABR_GENERATION_H */

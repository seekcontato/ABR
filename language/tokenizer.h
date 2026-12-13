/* ABR — Artificial Brain Runtime
 * language/tokenizer.h — Tokenizador por palavras (PLANO.md §5)
 *
 * Regras de tokenização (ver MODELO.md §11):
 * - o texto é dividido em palavras e sinais de pontuação;
 * - cada sinal de pontuação é um token próprio (",", ".", "!", ...);
 * - as palavras são normalizadas para minúsculas (ASCII e as maiúsculas
 *   acentuadas latinas em UTF-8: À->à, É->é, ...);
 * - palavras novas entram no vocabulário (até o limite dele);
 * - a decodificação junta as palavras com espaço e cola a pontuação
 *   na palavra anterior ("olá, mundo!").
 *
 * Limite desta versão: palavras inteiras, sem BPE e sem subpalavras.
 * Uma palavra desconhecida numa versão futura (com vocabulário fixo)
 * precisaria de <unk>; aqui, codificar sempre adiciona a palavra.
 */
#ifndef ABR_TOKENIZER_H
#define ABR_TOKENIZER_H

#include <stddef.h>
#include "vocabulary.h"

#define TOKENIZER_MAX_WORD 256  /* maior palavra aceita, em bytes */

/* ---- Modo caracteres (geração letra por letra) ----
 *
 * Alfabeto do modo caracteres (requisito do Sergio, 2026-12-13:
 * "todas informações alfabética numéricas imojis etcs"): os 62
 * originais (espaço, quebra de linha, 11 sinais, 10 dígitos, 26
 * letras, 13 acentuadas) na MESMA ordem e nos MESMOS ids de
 * sempre, seguidos dos acréscimos no fim — mais acentuadas
 * (èìòùäëïöÿñ), pontuação e símbolos (%+/=<>^_|~@#$&*[]{}\`°ºª§),
 * matemática (×÷²³⁵⁺π→√∛) e emojis (😀😂😊😍🤔👍👎❤🔥🎉🐱🐶🌍☀🌙⭐💡📚🤖🧠)
 * = 127 caracteres. O vocabulário é FIXO: <bos>=0, <fim>=1 + os
 * 127 caracteres (ids 2..128) = 129 tokens. Ele nunca cresce:
 * palavra nunca vista se soletra com os caracteres que existem
 * ("kkk" é só 'k' três vezes) e emoji é UM token por codepoint
 * UTF-8 (nunca byte solto quebrando a geração).
 *
 * Checkpoint antigo (alfabeto de 62, vocabulário 64) continua
 * carregando: a carga migra o modelo expandindo vocabulário e
 * pesos para 129 (ids antigos intactos, linhas novas zeradas) —
 * ver network/autoregressive.c.
 *
 * Regras de codificação (tokenizer_encode_char):
 * - o texto é quebrado em caracteres UTF-8 individuais
 *   (1 a 4 bytes por codepoint);
 * - maiúsculas viram minúsculas (mesma regra do modo palavra);
 * - caractere fora do alfabeto é DESCARTADO;
 * - "\n" é um token; espaço é um token.
 * A decodificação (tokenizer_decode_char) só concatena os
 * caracteres, sem inserir espaços — o espaço já é um token. */
#define TOKENIZER_CHAR_ALPHABET " \n.,!?;:-'\"()0123456789abcdefghijklmnopqrstuvwxyzáàâãéêíóôõúüçèìòùäëïöÿñ%+/=<>^_|~@#$&*[]{}\\`°ºª§×÷²³⁵⁺π→√∛😀😂😊😍🤔👍👎❤🔥🎉🐱🐶🌍☀🌙⭐💡📚🤖🧠"
#define TOKENIZER_CHAR_N 127      /* caracteres do alfabeto */
#define TOKENIZER_CHAR_VOCAB 129  /* <bos> + <fim> + 127 caracteres */
#define TOKENIZER_CHAR_N_ANTIGO 62    /* alfabeto antes de 2026-12-13 */
#define TOKENIZER_CHAR_VOCAB_ANTIGO 64 /* vocabulário dos checkpoints antigos */
#define TOKENIZER_CHAR_BOS_ID 0
#define TOKENIZER_CHAR_FIM_ID 1

/* Índice de um caractere UTF-8 (já minúsculo, 1-4 bytes + '\0')
 * no alfabeto (0..126), ou -1 se não está no alfabeto. */
int tokenizer_char_index(const char *ch);

/* O i-ésimo caractere do alfabeto (0..126) como string UTF-8, ou
 * NULL se o índice for inválido. */
const char *tokenizer_char_at(int index);

/* Codifica o texto em ids de caracteres (2..128). Não mexe no
 * vocabulário: os ids são posicionais (id = 2 + índice no
 * alfabeto). Retorna o número de tokens, ou -1 se não houver
 * espaço no vetor de saída. */
int tokenizer_encode_char(const char *text, int *out_ids, size_t max_ids);

/* Decodifica ids de caracteres concatenando (sem inserir espaços).
 * Retorna 0, ou -1 se algum id for inválido ou o texto não couber
 * no buffer. */
int tokenizer_decode_char(const Vocabulary *v, const int *ids, size_t n_ids,
                          char *out, size_t out_size);

/* Semeia o vocabulário fixo do modo caracteres (<bos>=0, <fim>=1 +
 * os 127 caracteres, nesta ordem) e o trava. Idempotente: se o
 * vocabulário já é o fixo de 129, não faz nada. Retorna 0 ou -1
 * (vocabulário não vazio e diferente do fixo). */
int tokenizer_vocab_init_char(Vocabulary *v);

/* Codifica o texto em ids de tokens (palavras + pontuação).
 * Retorna o número de tokens, ou -1 se o vocabulário encheu, se uma
 * palavra for maior que TOKENIZER_MAX_WORD, ou se não houver espaço
 * no vetor de saída. */
int tokenizer_encode(Vocabulary *v, const char *text, int *out_ids, size_t max_ids);

/* Decodifica ids em texto: palavras separadas por espaço, pontuação
 * colada na palavra anterior. Retorna 0, ou -1 se algum id for
 * inválido ou o texto não couber no buffer. */
int tokenizer_decode(const Vocabulary *v, const int *ids, size_t n_ids,
                     char *out, size_t out_size);

/* 1 se o token é um sinal de pontuação, 0 caso contrário. */
int tokenizer_is_punct(const char *token);

#endif /* ABR_TOKENIZER_H */

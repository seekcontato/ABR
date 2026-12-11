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
 * Alfabeto EXATO do modo caracteres, nesta ordem: espaço, quebra de
 * linha, 11 sinais (.,!?;:-'"()), 10 dígitos, 26 letras (a-z) e 13
 * acentuadas (áàâãéêíóôõúüç) = 62 caracteres. O vocabulário do modo
 * caracteres é FIXO: <bos>=0, <fim>=1 + os 62 caracteres (ids 2..63)
 * = 64 tokens. Ele nunca cresce: palavra nunca vista não precisa
 * de palavra nova — ela se soletra com os caracteres que já existem
 * ("kkk" é só 'k' três vezes).
 *
 * Regras de codificação (tokenizer_encode_char):
 * - o texto é quebrado em caracteres UTF-8 individuais;
 * - maiúsculas viram minúsculas (mesma regra do modo palavra);
 * - caractere fora do alfabeto é DESCARTADO (ex.: %, @, /, _);
 * - "\n" é um token; espaço é um token.
 * A decodificação (tokenizer_decode_char) só concatena os
 * caracteres, sem inserir espaços — o espaço já é um token. */
#define TOKENIZER_CHAR_ALPHABET " \n.,!?;:-'\"()0123456789abcdefghijklmnopqrstuvwxyzáàâãéêíóôõúüç"
#define TOKENIZER_CHAR_N 62       /* caracteres do alfabeto */
#define TOKENIZER_CHAR_VOCAB 64   /* <bos> + <fim> + 62 caracteres */
#define TOKENIZER_CHAR_BOS_ID 0
#define TOKENIZER_CHAR_FIM_ID 1

/* Índice de um caractere UTF-8 (já minúsculo, 1-2 bytes + '\0')
 * no alfabeto (0..61), ou -1 se não está no alfabeto. */
int tokenizer_char_index(const char *ch);

/* O i-ésimo caractere do alfabeto (0..61) como string UTF-8, ou
 * NULL se o índice for inválido. */
const char *tokenizer_char_at(int index);

/* Codifica o texto em ids de caracteres (2..63). Não mexe no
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
 * os 62 caracteres, nesta ordem) e o trava. Idempotente: se o
 * vocabulário já é o fixo de 64, não faz nada. Retorna 0 ou -1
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

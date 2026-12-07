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

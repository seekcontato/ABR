/* ABR — Artificial Brain Runtime
 * language/vocabulary.h — Vocabulário (PLANO.md §5)
 *
 * O vocabulário guarda as palavras conhecidas e o id de cada uma.
 * Os ids são atribuídos em ordem de chegada (0, 1, 2, ...). Palavra
 * repetida retorna o id que já tinha. Quando o vocabulário chega ao
 * limite configurável, palavras novas são recusadas (retorna -1).
 *
 * A busca é linear (adequada ao tamanho desta versão); um índice
 * rápido vem depois, quando o vocabulário crescer.
 */
#ifndef ABR_VOCABULARY_H
#define ABR_VOCABULARY_H

#include <stddef.h>

#define VOCAB_MAX_DEFAULT 1000000  /* limite padrão de palavras (o armazenamento é dinâmico; o teto antigo de 10 mil abortava o treino com textos grandes — achado de 2026-12-09) */

typedef struct {
    char **words;      /* palavra por id */
    size_t n_words;    /* quantas palavras já existem */
    size_t cap_words;  /* capacidade alocada */
    size_t max_words;  /* limite configurável */
} Vocabulary;

/* Inicializa um vocabulário vazio com o limite dado (0 = padrão). */
int vocab_init(Vocabulary *v, size_t max_words);

/* Libera a memória do vocabulário. */
void vocab_free(Vocabulary *v);

/* Adiciona a palavra (ou retorna o id que ela já tinha).
 * Retorna o id, ou -1 se o vocabulário estiver cheio ou a palavra
 * for vazia/NULL. */
int vocab_add(Vocabulary *v, const char *word);

/* Id de uma palavra (-1 se ela não existe). */
int vocab_id(const Vocabulary *v, const char *word);

/* Palavra de um id (NULL se o id for inválido). */
const char *vocab_word(const Vocabulary *v, int id);

/* Quantas palavras o vocabulário tem. */
size_t vocab_size(const Vocabulary *v);

#endif /* ABR_VOCABULARY_H */

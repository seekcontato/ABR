/* ABR — Artificial Brain Runtime
 * language/vocabulary.c — Vocabulário (PLANO.md §5)
 *
 * Índice hash (endereçamento aberto, sondagem linear) sobre as
 * palavras: slot -> id. Os ids continuam em ordem de chegada
 * (words[id] não muda); o índice só acelera achar o id de uma
 * palavra. Sem ele, vocab_add/vocab_id varriam o vocabulário
 * inteiro a cada chamada e a carga de um modelo custava
 * O(vocab²) (medido em 2026-12-09: 64,7% do CPU de um
 * `continuar` com vocab 81k era essa busca dentro do ar_load).
 * Se o índice não puder ser alocado, a busca cai para a varredura
 * linear antiga — comportamento idêntico, só mais lento.
 */
#include <stdlib.h>
#include <string.h>
#include "vocabulary.h"

static char *copy_str(const char *s)
{
    size_t len = strlen(s) + 1;
    char *p = (char *)malloc(len);
    if (!p)
        return NULL;
    memcpy(p, s, len);
    return p;
}

/* FNV-1a de 64 bits: simples, sem dependência, boa dispersão
 * para palavras curtas. */
static unsigned long long hash_word(const char *s)
{
    unsigned long long h = 1469598103934665603ULL;
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

/* Insere o id no índice dado (cap é potência de 2 e há slot livre). */
static void index_insert(int *index, size_t cap, char **words, int id)
{
    size_t slot = (size_t)hash_word(words[id]) & (cap - 1);
    while (index[slot] >= 0)
        slot = (slot + 1) & (cap - 1);
    index[slot] = id;
}

/* Garante índice com folga para mais uma palavra (carga <= 70%).
 * Retorna 0 se o índice está pronto, -1 se a alocação falhou
 * (nesse caso o vocabulário segue sem índice, busca linear). */
static int index_ensure(Vocabulary *v)
{
    size_t need = v->n_words + 1;
    if (v->index && need * 10 <= v->index_cap * 7)
        return 0;
    size_t ncap = v->index_cap ? v->index_cap : 64;
    while (need * 10 > ncap * 7)
        ncap *= 2;
    int *p = (int *)malloc(ncap * sizeof(int));
    if (!p)
        return -1;
    size_t i;
    for (i = 0; i < ncap; i++)
        p[i] = -1;
    for (i = 0; i < v->n_words; i++)
        index_insert(p, ncap, v->words, (int)i);
    free(v->index);
    v->index = p;
    v->index_cap = ncap;
    return 0;
}

int vocab_init(Vocabulary *v, size_t max_words)
{
    v->words = NULL;
    v->n_words = 0;
    v->cap_words = 0;
    v->max_words = max_words == 0 ? VOCAB_MAX_DEFAULT : max_words;
    v->fixed = 0;
    v->index = NULL;
    v->index_cap = 0;
    return 0;
}

void vocab_free(Vocabulary *v)
{
    size_t i;
    if (v->words) {
        for (i = 0; i < v->n_words; i++)
            free(v->words[i]);
        free(v->words);
    }
    free(v->index);
    v->words = NULL;
    v->n_words = 0;
    v->cap_words = 0;
    v->index = NULL;
    v->index_cap = 0;
}

int vocab_id(const Vocabulary *v, const char *word)
{
    size_t i;
    if (!word)
        return -1;
    if (v->index && v->index_cap) {
        size_t slot = (size_t)hash_word(word) & (v->index_cap - 1);
        while (v->index[slot] >= 0) {
            if (strcmp(v->words[v->index[slot]], word) == 0)
                return v->index[slot];
            slot = (slot + 1) & (v->index_cap - 1);
        }
        return -1;
    }
    for (i = 0; i < v->n_words; i++) {
        if (strcmp(v->words[i], word) == 0)
            return (int)i;
    }
    return -1;
}

int vocab_add(Vocabulary *v, const char *word)
{
    int existing = vocab_id(v, word);
    if (existing >= 0)
        return existing;
    if (!word || !*word)
        return -1;
    if (v->fixed)
        return -1;
    if (v->n_words >= v->max_words)
        return -1;
    if (v->n_words >= v->cap_words) {
        size_t ncap = v->cap_words ? v->cap_words * 2 : 16;
        char **p = (char **)realloc(v->words, ncap * sizeof(char *));
        if (!p)
            return -1;
        v->words = p;
        v->cap_words = ncap;
    }
    char *copy = copy_str(word);
    if (!copy)
        return -1;
    /* Índice é só aceleração, preparado antes de a palavra entrar
     * (a reconstrução indexa só as palavras que já existem). Se a
     * alocação falhar, a palavra entra mesmo assim e a busca volta
     * a ser linear — mas um índice velho, sem a palavra nova,
     * mentiria no vocab_id, então ele é descartado nesse caso. */
    int index_ok = (index_ensure(v) == 0);
    v->words[v->n_words] = copy;
    v->n_words++;
    if (index_ok)
        index_insert(v->index, v->index_cap, v->words,
                     (int)(v->n_words - 1));
    else if (v->index) {
        free(v->index);
        v->index = NULL;
        v->index_cap = 0;
    }
    return (int)(v->n_words - 1);
}

const char *vocab_word(const Vocabulary *v, int id)
{
    if (id < 0 || (size_t)id >= v->n_words)
        return NULL;
    return v->words[id];
}

size_t vocab_size(const Vocabulary *v)
{
    return v->n_words;
}

int vocab_is_fixed(const Vocabulary *v)
{
    return v ? v->fixed : 0;
}

void vocab_set_fixed(Vocabulary *v, int fixed)
{
    if (v)
        v->fixed = fixed ? 1 : 0;
}

/* ABR — Artificial Brain Runtime
 * language/vocabulary.c — Vocabulário (PLANO.md §5)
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

int vocab_init(Vocabulary *v, size_t max_words)
{
    v->words = NULL;
    v->n_words = 0;
    v->cap_words = 0;
    v->max_words = max_words == 0 ? VOCAB_MAX_DEFAULT : max_words;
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
    v->words = NULL;
    v->n_words = 0;
    v->cap_words = 0;
}

int vocab_id(const Vocabulary *v, const char *word)
{
    size_t i;
    if (!word)
        return -1;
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
    v->words[v->n_words] = copy;
    v->n_words++;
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

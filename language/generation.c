/* ABR — Artificial Brain Runtime
 * language/generation.c — Geração com as candidatas visíveis
 * (PLANO.md §5, etapa 11 da v0.8.0)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "generation.h"
#include "tokenizer.h"

/* Minúsculas, mesma regra do tokenizador (tokenizer.c): ASCII A-Z
 * e as maiúsculas acentuadas latinas em UTF-8 (0xC3 0x80..0x9E,
 * exceto 0x97 = '×'). Copia de src para dst (mesmo tamanho). */
static void lower_copy_local(const char *src, char *dst, size_t len)
{
    size_t i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == 0xC3 && i + 1 < len) {
            unsigned char c2 = (unsigned char)src[i + 1];
            if (c2 >= 0x80 && c2 <= 0x9E && c2 != 0x97) {
                dst[i] = (char)c;
                dst[i + 1] = (char)(c2 + 0x20);
                i++;
                continue;
            }
        }
        if (c >= 'A' && c <= 'Z')
            dst[i] = (char)(c - 'A' + 'a');
        else
            dst[i] = (char)c;
    }
    dst[len] = '\0';
}

static int is_space_byte(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int is_punct_byte(unsigned char c)
{
    return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) ||
           (c >= 91 && c <= 96) || (c >= 123 && c <= 126);
}

static int is_word_byte(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c >= 0x80;
}

int gen_encode_prompt(const Vocabulary *v, const char *text,
                      int *out_ids, size_t max_ids)
{
    size_t n = 0;
    const unsigned char *p;
    if (!v || !text || !out_ids)
        return -1;
    p = (const unsigned char *)text;
    while (*p) {
        if (is_space_byte(*p)) {
            p++;
            continue;
        }
        if (is_punct_byte(*p)) {
            char tok[2];
            int id;
            tok[0] = (char)*p;
            tok[1] = '\0';
            id = vocab_id(v, tok);
            if (id >= 0) {
                if (n >= max_ids)
                    return -1;
                out_ids[n++] = id;
            }
            p++;
            continue;
        }
        if (is_word_byte(*p)) {
            char word[TOKENIZER_MAX_WORD + 1];
            size_t len = 0;
            int id;
            while (*p && is_word_byte(*p)) {
                if (len >= TOKENIZER_MAX_WORD)
                    return -1;
                word[len++] = (char)*p;
                p++;
            }
            lower_copy_local(word, word, len);
            id = vocab_id(v, word);
            if (id >= 0) {
                if (n >= max_ids)
                    return -1;
                out_ids[n++] = id;
            }
            continue;
        }
        p++;
    }
    return (int)n;
}

/* Preenche o passo com as 3 maiores probabilidades (sem o <bos>,
 * id 0, que nunca é alvo). As candidatas saem em ordem decrescente.
 * `probs` tem vocab_size(v) entradas. Retorna o id da candidata 0
 * (argmax) ou -1 se não houver nenhuma. */
static int top3_fill(const Vocabulary *v, const float *probs,
                     GenStep *step)
{
    size_t vs = vocab_size(v);
    size_t j;
    int best[GEN_TOP_N];
    float bestp[GEN_TOP_N];
    int k, m;

    for (k = 0; k < GEN_TOP_N; k++) {
        best[k] = -1;
        bestp[k] = -1.0f;
    }
    for (j = 1; j < vs; j++) {
        float p = probs[j];
        for (k = 0; k < GEN_TOP_N; k++) {
            if (p > bestp[k]) {
                for (m = GEN_TOP_N - 1; m > k; m--) {
                    best[m] = best[m - 1];
                    bestp[m] = bestp[m - 1];
                }
                best[k] = (int)j;
                bestp[k] = p;
                break;
            }
        }
    }
    step->n_cand = 0;
    for (k = 0; k < GEN_TOP_N; k++) {
        const char *w;
        if (best[k] < 0)
            break;
        w = vocab_word(v, best[k]);
        if (!w)
            break;
        snprintf(step->cand_word[k], GEN_WORD_MAX, "%s", w);
        step->cand_prob[k] = bestp[k];
        step->n_cand++;
    }
    if (step->n_cand > 0) {
        snprintf(step->chosen, GEN_WORD_MAX, "%s", step->cand_word[0]);
        step->prob_chosen = step->cand_prob[0];
    } else {
        step->chosen[0] = '\0';
        step->prob_chosen = 0.0f;
    }
    return step->n_cand > 0 ? best[0] : -1;
}

int gen_generate_top3(const AutoregressiveNet *net, const Vocabulary *v,
                      const int *prompt_ids, size_t n_prompt,
                      int max_tokens, int *out_ids,
                      GenStep *steps, size_t max_steps,
                      size_t *out_n_steps)
{
    int *window;
    float *probs;
    size_t wlen = 0, n_steps = 0;
    int generated = 0, t, i;

    if (!net || !v || !prompt_ids || n_prompt == 0 || max_tokens < 1 ||
        !out_ids || !steps || max_steps == 0 || !out_n_steps)
        return -1;
    window = (int *)malloc((n_prompt + (size_t)max_tokens) * sizeof(int));
    probs = (float *)malloc(vocab_size(v) * sizeof(float));
    if (!window || !probs) {
        free(window);
        free(probs);
        return -1;
    }
    for (i = 0; i < (int)n_prompt; i++)
        window[wlen++] = prompt_ids[i];

    for (t = 0; t < max_tokens; t++) {
        GenStep *st;
        int best;
        if (n_steps >= max_steps)
            break;
        if (ar_predict(net, v, window, wlen, probs) != 0)
            break;
        st = &steps[n_steps];
        best = top3_fill(v, probs, st);
        if (best < 0)
            break;
        if (best == AR_FIM_ID)
            break;  /* fim da sequência: não entra na saída */
        out_ids[generated++] = best;
        window[wlen++] = best;
        n_steps++;
    }
    free(window);
    free(probs);
    *out_n_steps = n_steps;
    return generated;
}

size_t gen_cut_sentence(const Vocabulary *v, const int *ids, size_t n_ids)
{
    size_t i;
    int id_senhor, id_abr, id_dois;
    if (!v || !ids)
        return 0;
    id_senhor = vocab_id(v, "senhor");
    id_abr = vocab_id(v, "abr");
    id_dois = vocab_id(v, ":");
    for (i = 0; i < n_ids; i++) {
        const char *w = vocab_word(v, ids[i]);
        if (!w)
            continue;
        /* Fim de frase: inclui o sinal e para. */
        if (w[0] != '\0' && w[1] == '\0' &&
            (w[0] == '.' || w[0] == '?' || w[0] == '!'))
            return i + 1;
        /* Próximo turno ("senhor :" / "abr :"): para antes dele. */
        if (i + 1 < n_ids &&
            ((ids[i] == id_senhor && id_senhor >= 0) ||
             (ids[i] == id_abr && id_abr >= 0)) &&
            ids[i + 1] == id_dois && id_dois >= 0)
            return i;
    }
    return n_ids;
}

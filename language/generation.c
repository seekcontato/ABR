/* ABR — Artificial Brain Runtime
 * language/generation.c — Geração com as candidatas visíveis
 * (PLANO.md §5, etapa 11 da v0.8.0)
 */
#include <math.h>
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

int gen_encode_prompt_char(const Vocabulary *v, const char *text,
                           int *out_ids, size_t max_ids)
{
    if (!v || !text || !out_ids)
        return -1;
    return tokenizer_encode_char(text, out_ids, max_ids);
}

/* 1 se a palavra tem ao menos uma letra ou dígito (mesma regra do
 * `has_word` da avaliação de hipóteses, mental/environment.c). */
static int palavra_tem_letra(const char *w)
{
    size_t i;
    if (!w)
        return 0;
    for (i = 0; w[i]; i++) {
        unsigned char c = (unsigned char)w[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c >= 0x80)
            return 1;
    }
    return 0;
}

int gen_tem_conteudo(const Vocabulary *v, const int *ids, size_t n_ids)
{
    size_t i;
    if (!v || !ids)
        return 0;
    for (i = 0; i < n_ids; i++) {
        if (palavra_tem_letra(vocab_word(v, ids[i])))
            return 1;
    }
    return 0;
}

/* Preenche o passo com as 3 maiores probabilidades (sem o <bos>,
 * id 0, que nunca é alvo). As candidatas saem em ordem decrescente.
 * `probs` tem vocab_size(v) entradas. Retorna o id da candidata 0
 * (argmax) ou -1 se não houver nenhuma. */
static int top3_fill(const Vocabulary *v, const float *probs,
                     GenStep *step, int *best_ids)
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
        if (best_ids)
            best_ids[k] = best[k];
    }
    if (best_ids) {
        for (; k < GEN_TOP_N; k++)
            best_ids[k] = -1;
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

/* PRNG determinístico (xorshift32): o sorteio com temperatura
 * precisa ser reproduzível — o mesmo prompt com a mesma semente
 * gera a mesma segunda tentativa, sempre. */
static unsigned int gen_rand(unsigned int *state)
{
    unsigned int x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

/* Escolhe entre as 3 candidatas do passo: com temp <= 1.0, o
 * argmax (comportamento de sempre); com temp > 1.0, sorteia com
 * peso p^(1/temp) — a distribuição achata e as candidatas 2 e 3
 * passam a ter chance real. `ids` são os ids das candidatas, na
 * mesma ordem de `st->cand_prob`. Devolve o id escolhido. */
static int top3_pick(const GenStep *st, const int *ids, float temp,
                     unsigned int *rng)
{
    int k, n = st->n_cand;
    float w[GEN_TOP_N], soma = 0.0f, r;
    if (n <= 1 || temp <= 1.0f)
        return ids[0];
    for (k = 0; k < n; k++) {
        float p = st->cand_prob[k];
        w[k] = (p > 0.0f) ? powf(p, 1.0f / temp) : 0.0f;
        soma += w[k];
    }
    if (soma <= 0.0f)
        return ids[0];
    r = (float)(gen_rand(rng) % 1000000u) / 1000000.0f * soma;
    for (k = 0; k < n; k++) {
        r -= w[k];
        if (r <= 0.0f)
            return ids[k];
    }
    return ids[n - 1];
}

static int gen_generate_top3_impl(const AutoregressiveNet *net,
                                  const Vocabulary *v,
                                  const int *prompt_ids, size_t n_prompt,
                                  int max_tokens, int *out_ids,
                                  GenStep *steps, size_t max_steps,
                                  size_t *out_n_steps, float temp,
                                  unsigned int seed,
                                  const int *boost_ids, size_t n_boost,
                                  size_t *out_n_boosted,
                                  int primeiro_com_conteudo)
{
    int *window;
    float *probs;
    size_t wlen = 0, n_steps = 0, vs;
    size_t n_boosted = 0;
    int generated = 0, t, i;
    unsigned int rng = seed ? seed : 0x9e3779b9u;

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
    vs = vocab_size(v);
    for (i = 0; i < (int)n_prompt; i++)
        window[wlen++] = prompt_ids[i];

    for (t = 0; t < max_tokens; t++) {
        GenStep *st;
        int best_ids[GEN_TOP_N];
        int best, k;
        size_t b;
        if (n_steps >= max_steps)
            break;
        if (ar_predict(net, v, window, wlen, probs) != 0)
            break;
        /* Reforço de conhecimento: as palavras do conjunto ganham
         * GEN_KNOWLEDGE_BOOST na probabilidade deste passo
         * (limitado a 1.0) — antes de escolher as 3 candidatas,
         * para o conhecimento entrar no top-3. Id fora do
         * vocabulário ou <bos> é ignorado. */
        if (boost_ids && n_boost > 0) {
            for (b = 0; b < n_boost; b++) {
                int id = boost_ids[b];
                float p;
                if (id < 1 || (size_t)id >= vs)
                    continue;
                p = probs[id] + GEN_KNOWLEDGE_BOOST;
                probs[id] = p > 1.0f ? 1.0f : p;
            }
        }
        /* Retentativa (`primeiro_com_conteudo`): o primeiro token
         * tem que ter conteúdo (letra ou dígito) — pontuação pura
         * e <fim> são zerados neste passo. Se o modelo saturou
         * numa pontuação ("?" com prob 1.00 depois do treino
         * autônomo de "??"), nenhuma temperatura escapa pelo
         * sorteio entre os top-3: o "?" voltaria e o corte seria
         * vazio de novo. Com o primeiro token de conteúdo, o corte
         * tem pelo menos ele. Os passos seguintes são normais (um
         * "." no meio termina a frase). Só a retentativa usa isto;
         * a tentativa gulosa é o modelo como é. */
        if (primeiro_com_conteudo && t == 0) {
            size_t j;
            for (j = 1; j < vs; j++) {
                if (j == (size_t)AR_FIM_ID ||
                    !palavra_tem_letra(vocab_word(v, (int)j)))
                    probs[j] = 0.0f;
            }
        }
        st = &steps[n_steps];
        best = top3_fill(v, probs, st, best_ids);
        if (best < 0)
            break;
        best = top3_pick(st, best_ids, temp, &rng);
        /* A escolhida pode não ser a candidata 0: registra a
         * palavra e a probabilidade REAL dela no passo (via
         * temporário: origem e destino vivem no mesmo struct). */
        for (k = 0; k < st->n_cand; k++) {
            if (best_ids[k] == best) {
                char tmp[GEN_WORD_MAX];
                snprintf(tmp, GEN_WORD_MAX, "%s", st->cand_word[k]);
                memcpy(st->chosen, tmp, GEN_WORD_MAX);
                st->prob_chosen = st->cand_prob[k];
                break;
            }
        }
        /* Conta a palavra escolhida se ela estava no conjunto de
         * reforço: é a prova de que o conhecimento pesou. */
        if (boost_ids && n_boost > 0) {
            for (b = 0; b < n_boost; b++) {
                if (boost_ids[b] == best) {
                    n_boosted++;
                    break;
                }
            }
        }
        if (best == AR_FIM_ID)
            break;  /* fim da sequência: não entra na saída */
        out_ids[generated++] = best;
        window[wlen++] = best;
        n_steps++;
    }
    free(window);
    free(probs);
    *out_n_steps = n_steps;
    if (out_n_boosted)
        *out_n_boosted = n_boosted;
    return generated;
}

int gen_generate_top3(const AutoregressiveNet *net, const Vocabulary *v,
                      const int *prompt_ids, size_t n_prompt,
                      int max_tokens, int *out_ids,
                      GenStep *steps, size_t max_steps,
                      size_t *out_n_steps)
{
    return gen_generate_top3_impl(net, v, prompt_ids, n_prompt,
                                  max_tokens, out_ids, steps, max_steps,
                                  out_n_steps, 1.0f, 0, NULL, 0, NULL, 0);
}

int gen_generate_top3_temp(const AutoregressiveNet *net,
                           const Vocabulary *v,
                           const int *prompt_ids, size_t n_prompt,
                           int max_tokens, int *out_ids,
                           GenStep *steps, size_t max_steps,
                           size_t *out_n_steps, float temp,
                           unsigned int seed)
{
    return gen_generate_top3_impl(net, v, prompt_ids, n_prompt,
                                  max_tokens, out_ids, steps, max_steps,
                                  out_n_steps, temp, seed, NULL, 0, NULL, 0);
}

int gen_generate_top3_knowledge(const AutoregressiveNet *net,
                                const Vocabulary *v,
                                const int *prompt_ids, size_t n_prompt,
                                int max_tokens, int *out_ids,
                                GenStep *steps, size_t max_steps,
                                size_t *out_n_steps,
                                const int *boost_ids, size_t n_boost,
                                size_t *out_n_boosted)
{
    return gen_generate_top3_impl(net, v, prompt_ids, n_prompt,
                                  max_tokens, out_ids, steps, max_steps,
                                  out_n_steps, 1.0f, 0,
                                  boost_ids, n_boost, out_n_boosted, 0);
}

int gen_generate_top3_temp_knowledge(const AutoregressiveNet *net,
                                     const Vocabulary *v,
                                     const int *prompt_ids, size_t n_prompt,
                                     int max_tokens, int *out_ids,
                                     GenStep *steps, size_t max_steps,
                                     size_t *out_n_steps, float temp,
                                     unsigned int seed,
                                     const int *boost_ids, size_t n_boost,
                                     size_t *out_n_boosted)
{
    return gen_generate_top3_impl(net, v, prompt_ids, n_prompt,
                                  max_tokens, out_ids, steps, max_steps,
                                  out_n_steps, temp, seed,
                                  boost_ids, n_boost, out_n_boosted, 0);
}

/* Retentativa do chat: igual a `gen_generate_top3_temp_knowledge`,
 * mas o primeiro token tem que ter conteúdo (letra ou dígito):
 * pontuação pura e <fim> são zerados no primeiro passo. É o que
 * impede a retentativa de cair no mesmo beco da tentativa gulosa
 * quando o modelo saturou numa pontuação (P("?") = 1.00). */
int gen_generate_top3_temp_knowledge_retry(const AutoregressiveNet *net,
                                     const Vocabulary *v,
                                     const int *prompt_ids, size_t n_prompt,
                                     int max_tokens, int *out_ids,
                                     GenStep *steps, size_t max_steps,
                                     size_t *out_n_steps, float temp,
                                     unsigned int seed,
                                     const int *boost_ids, size_t n_boost,
                                     size_t *out_n_boosted)
{
    return gen_generate_top3_impl(net, v, prompt_ids, n_prompt,
                                  max_tokens, out_ids, steps, max_steps,
                                  out_n_steps, temp, seed,
                                  boost_ids, n_boost, out_n_boosted, 1);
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
        /* Quebra de linha (só existe como token no modo caracteres):
         * a frase acaba antes dela — a resposta não vaza para a
         * linha seguinte. No modo palavra não há token "\n", então
         * nada muda lá. */
        if (w[0] == '\n' && w[1] == '\0')
            return i;
        /* Próximo turno ("senhor :" / "abr :"): para antes dele. */
        if (i + 1 < n_ids &&
            ((ids[i] == id_senhor && id_senhor >= 0) ||
             (ids[i] == id_abr && id_abr >= 0)) &&
            ids[i + 1] == id_dois && id_dois >= 0)
            return i;
    }
    return n_ids;
}

size_t gen_cut_sentence_skip(const Vocabulary *v, const int *ids,
                             size_t n_ids, size_t *out_offset)
{
    size_t off = 0;
    int id_senhor, id_abr, id_dois;
    if (out_offset)
        *out_offset = 0;
    if (!v || !ids)
        return 0;
    id_senhor = vocab_id(v, "senhor");
    id_abr = vocab_id(v, "abr");
    id_dois = vocab_id(v, ":");
    /* Marcadores de turno no começo: o modelo "pegou o turno"
     * antes de responder — descarta e recomeça depois deles.
     * Quebras de linha no começo (só existem como token no modo
     * caracteres): o modelo separa a fala da resposta com "\n"
     * ("oi." -> "\n" -> próxima fala) — descarta e recomeça
     * depois delas. Sem isto, uma geração que começa com "\n"
     * cortava em 0 e caía no "não sei" mesmo com a resposta
     * inteira logo depois. No modo palavra não há token "\n",
     * então nada muda lá. */
    while (off < n_ids) {
        const char *w = vocab_word(v, ids[off]);
        if (w && w[0] == '\n' && w[1] == '\0') {
            off++;
            continue;
        }
        if (off + 1 < n_ids &&
            ((ids[off] == id_senhor && id_senhor >= 0) ||
             (ids[off] == id_abr && id_abr >= 0)) &&
            ids[off + 1] == id_dois && id_dois >= 0) {
            off += 2;
            continue;
        }
        break;
    }
    if (off >= n_ids)
        return 0;
    if (out_offset)
        *out_offset = off;
    return gen_cut_sentence(v, ids + off, n_ids - off);
}

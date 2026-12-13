/* ABR — Artificial Brain Runtime
 * language/sgc.c — Sistema de Geração Contínua (portado da
 * v1.0.0 local em 2026-12-13, adaptado; CEREBRO-COMPLETO.md §9)
 *
 * Geração incremental multi-frase com estado, por cima da geração
 * da base sincronizada — tabela em modo palavras ou caracteres
 * (`gen_generate_top3`) ou geração no cérebro (`cg_gerar`) —, da
 * via estrutural (`struct_fix_sentence`, `struct_pattern`) e da
 * avaliação de hipóteses do ambiente mental
 * (`ment_eval_hypothesis`). Ver sgc.h.
 */
#include <stdio.h>
#include <string.h>
#include "sgc.h"
#include "language/generation.h"
#include "language/structural.h"
#include "language/tokenizer.h"
#include "mental/environment.h"

void sgc_init(Sgc *s, const AutoregressiveNet *net, Vocabulary *vocab,
              const KnowledgeBase *kb, const Concept *target,
              const char *target_name)
{
    if (!s)
        return;
    memset(s, 0, sizeof(*s));
    s->fonte = SGC_FONTE_TABELA;
    s->net = net;
    s->vocab = vocab;
    s->kb = kb;
    s->target = target;
    s->target_name = target_name;
}

void sgc_init_cerebro(Sgc *s, CerebroGen *cg, Vocabulary *vocab,
                      const KnowledgeBase *kb, const Concept *target,
                      const char *target_name)
{
    if (!s)
        return;
    memset(s, 0, sizeof(*s));
    s->fonte = SGC_FONTE_CEREBRO;
    s->cerebro = cg;
    s->vocab = vocab;
    s->kb = kb;
    s->target = target;
    s->target_name = target_name;
}

/* 1 se a fonte está utilizável: tabela com rede e vocabulário do
 * mesmo modo (palavras x caracteres fixo), ou cérebro importado
 * com vocabulário fixo de caracteres. Senão, recusa honesta. */
static int sgc_fonte_valida(const Sgc *s)
{
    if (!s || !s->vocab)
        return 0;
    if (s->fonte == SGC_FONTE_CEREBRO)
        return s->cerebro && s->cerebro->importado &&
               vocab_is_fixed(s->vocab);
    return s->net &&
           ((s->net->char_mode != 0) == (vocab_is_fixed(s->vocab) != 0));
}

static int sgc_modo_char(const Sgc *s)
{
    return vocab_is_fixed(s->vocab) != 0;
}

/* 1 se o texto tem ao menos uma palavra (letra, dígito ou byte
 * >= 0x80). */
static int has_word_local(const char *text)
{
    size_t i, len;
    if (!text)
        return 0;
    len = strlen(text);
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c >= 0x80)
            return 1;
    }
    return 0;
}

int sgc_coerente(const KnowledgeBase *kb, const Concept *target,
                 const char *target_name, const char *sentence,
                 double confidence)
{
    MentEval ev;
    if (!sentence || !has_word_local(sentence))
        return 0;
    /* Com conceito: a regra estrita do ambiente mental — usa os
     * fatos do conceito e rejeita contradição com a base. */
    if (kb && target) {
        if (!ment_eval_hypothesis(kb, target, target_name, sentence,
                                  confidence, MENT_HIP_MODELO, &ev))
            return 0;
        return ev.accepted;
    }
    /* Sem conceito (conversa livre ou sem base): basta não estar
     * vazia e ter confiança suficiente para a regra leve. */
    if (kb)
        return confidence >= MENT_MIN_CONF_LIGHT;
    return 1;
}

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2). */
static void lower_copy_local(char *dst, const char *src, size_t len)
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

/* 1 se a frase (ou o padrão) já foi aceita nesta geração. A
 * comparação não diferencia maiúsculas/minúsculas e acentos. */
static int sgc_ja_tem(const Sgc *s, const char *frase,
                      const char *padrao)
{
    char dobrada[SGC_SENTENCE_MAX];
    size_t i;
    lower_copy_local(dobrada, frase, strlen(frase));
    for (i = 0; i < s->n_sentences; i++) {
        char guardada[SGC_SENTENCE_MAX];
        lower_copy_local(guardada, s->sentences[i],
                         strlen(s->sentences[i]));
        if (strcmp(dobrada, guardada) == 0)
            return 1;
        if (padrao && s->patterns[i][0] &&
            strcmp(padrao, s->patterns[i]) == 0)
            return 1;
    }
    return 0;
}

/* Avança a janela de estado com os ids gerados: os mais antigos
 * saem quando a janela enche (o estado é a cauda do texto). */
static void sgc_avancar_janela(Sgc *s, const int *ids, size_t n_ids)
{
    size_t i;
    for (i = 0; i < n_ids; i++) {
        if (s->n_window >= SGC_WINDOW_MAX) {
            memmove(s->window, s->window + 1,
                    (SGC_WINDOW_MAX - 1) * sizeof(int));
            s->n_window = SGC_WINDOW_MAX - 1;
        }
        s->window[s->n_window++] = ids[i];
    }
}

int sgc_generate(Sgc *s, const char *prompt, size_t max_sentences,
                 char *out, size_t out_size)
{
    int prompt_ids[SGC_WINDOW_MAX];
    int n_prompt, tokens_por_frase, modo_char;
    size_t pos = 0;

    if (!s || !prompt || !out || out_size == 0 || max_sentences == 0)
        return -1;
    if (!sgc_fonte_valida(s))
        return -1;
    if (max_sentences > SGC_MAX_SENTENCES)
        max_sentences = SGC_MAX_SENTENCES;
    out[0] = '\0';
    modo_char = sgc_modo_char(s);
    tokens_por_frase = modo_char ? SGC_CHARS_PER_SENTENCE
                                 : SGC_TOKENS_PER_SENTENCE;

    /* Estado inicial: o prompt, codificado no modo da fonte
     * (palavras: só as do vocabulário, palavra nova é ignorada
     * como na geração; caracteres: letra por letra). */
    n_prompt = modo_char
                   ? tokenizer_encode_char(prompt, prompt_ids,
                                           SGC_WINDOW_MAX)
                   : gen_encode_prompt(s->vocab, prompt, prompt_ids,
                                       SGC_WINDOW_MAX);
    if (n_prompt <= 0)
        return -1;
    memcpy(s->window, prompt_ids, (size_t)n_prompt * sizeof(int));
    s->n_window = (size_t)n_prompt;
    s->n_sentences = 0;
    s->n_rejected = 0;
    s->n_repeated = 0;
    s->n_attempts = 0;

    while (s->n_sentences < max_sentences &&
           s->n_attempts < SGC_MAX_ATTEMPTS) {
        int out_ids[SGC_CHARS_PER_SENTENCE];
        GenStep steps[SGC_CHARS_PER_SENTENCE];
        size_t n_steps = 0, n_cut, offset = 0, i;
        int n_gerados;
        char crua[SGC_SENTENCE_MAX];
        char frase[SGC_SENTENCE_MAX];
        char padrao[SGC_PATTERN_MAX];
        double soma = 0.0, conf;

        s->n_attempts++;
        if (s->fonte == SGC_FONTE_CEREBRO)
            n_gerados = cg_gerar(s->cerebro, s->window, s->n_window,
                                 tokens_por_frase, out_ids, steps,
                                 SGC_CHARS_PER_SENTENCE, &n_steps);
        else
            n_gerados = gen_generate_top3(s->net, s->vocab,
                                          s->window, s->n_window,
                                          tokens_por_frase,
                                          out_ids, steps,
                                          SGC_CHARS_PER_SENTENCE,
                                          &n_steps);
        if (n_gerados <= 0)
            break;
        /* Uma frase por tentativa: corta na primeira completa,
         * ignorando marcador de turno no começo (como no chat). */
        n_cut = gen_cut_sentence_skip(s->vocab, out_ids,
                                      (size_t)n_gerados, &offset);
        if (n_cut == 0 ||
            !gen_tem_conteudo(s->vocab, out_ids + offset, n_cut))
            break;
        if ((modo_char
                 ? tokenizer_decode_char(s->vocab, out_ids + offset,
                                         n_cut, crua, sizeof(crua))
                 : tokenizer_decode(s->vocab, out_ids + offset,
                                    n_cut, crua, sizeof(crua))) != 0)
            break;
        /* Via estrutural: arruma a frase antes de avaliar. */
        if (struct_fix_sentence(crua, frase, sizeof(frase)) != 0)
            break;
        if (n_steps > offset + n_cut)
            n_steps = offset + n_cut;
        for (i = offset; i < n_steps; i++)
            soma += (double)steps[i].prob_chosen;
        conf = n_steps > offset
                   ? soma / (double)(n_steps - offset) : 0.0;
        if (struct_pattern(frase, padrao, sizeof(padrao)) != 0)
            padrao[0] = '\0';

        /* Anti-repetição primeiro: a mesma frase ou o mesmo
         * padrão de frase não entra duas vezes. */
        if (sgc_ja_tem(s, frase, padrao)) {
            s->n_repeated++;
        } else if (!sgc_coerente(s->kb, s->target, s->target_name,
                                 frase, conf)) {
            /* Coerência pelo ambiente mental: contradiz a base ou
             * não usa os fatos do conceito — descartada. */
            s->n_rejected++;
        } else {
            /* Aceita: entra no texto e no registro de frases. */
            size_t flen = strlen(frase);
            if (pos + flen + (s->n_sentences > 0 ? 1 : 0) + 1 >
                out_size)
                break;
            if (s->n_sentences > 0)
                out[pos++] = ' ';
            memcpy(out + pos, frase, flen);
            pos += flen;
            out[pos] = '\0';
            snprintf(s->sentences[s->n_sentences],
                     SGC_SENTENCE_MAX, "%s", frase);
            snprintf(s->patterns[s->n_sentences],
                     SGC_PATTERN_MAX, "%s", padrao);
            s->n_sentences++;
        }

        /* O estado avança com a frase tentada — aceita ou não:
         * a próxima frase continua de onde esta parou, e o
         * gerador não fica preso no mesmo trecho. */
        sgc_avancar_janela(s, out_ids, offset + n_cut);
        /* O modelo parou sozinho (<fim>): não há mais o que
         * continuar — a geração acabou. */
        if (n_gerados < tokens_por_frase)
            break;
    }
    return (int)s->n_sentences;
}

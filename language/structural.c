/* ABR — Artificial Brain Runtime
 * language/structural.c — Via estrutural da linguagem (PLANO.md
 * §18.4, portado da v1.0.0 local em 2026-12-13; CEREBRO-COMPLETO.md §9)
 *
 * Regras de superfície sobre o texto gerado (ver structural.h e
 * MODELO.md §24.2). A via estrutural não sabe o que a frase
 * significa — só a forma dela. Nada aqui toca na rede nem na base.
 */
#include <stdio.h>
#include <string.h>
#include "structural.h"

/* Maior texto que o arranjo aceita de uma vez, em bytes. */
#define STRUCT_WORK_MAX 4096

static int is_space_byte(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int is_punct_byte(unsigned char c)
{
    return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) ||
           (c >= 91 && c <= 96) || (c >= 123 && c <= 126);
}

static int is_terminal_byte(unsigned char c)
{
    return c == '.' || c == '?' || c == '!';
}

static int is_word_byte(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c >= 0x80;
}

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2): ASCII
 * A-Z e as maiúsculas acentuadas latinas em UTF-8 (0xC3
 * 0x80..0x9E, exceto 0x97 = '×'). Copia de src para dst. */
static void lower_copy(char *dst, const char *src, size_t len)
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

/* 1 se as duas palavras são iguais sem diferenciar
 * maiúsculas/minúsculas e acentos. */
static int word_equal_folded(const char *a, size_t la,
                             const char *b, size_t lb)
{
    char fa[256], fb[256];
    if (la != lb || la == 0 || la >= sizeof(fa))
        return 0;
    lower_copy(fa, a, la);
    lower_copy(fb, b, lb);
    return strcmp(fa, fb) == 0;
}

int struct_fix_sentence(const char *in, char *out, size_t out_size)
{
    char tmp[STRUCT_WORK_MAX];
    size_t len, i, pos = 0;
    int tem_palavra = 0;

    if (!in || !out || out_size < 2)
        return -1;
    len = strlen(in);
    if (len == 0 || len >= sizeof(tmp))
        return -1;

    /* Passa o texto limpando: um espaço por corrida de espaços,
     * nenhum espaço antes de pontuação, um só sinal por corrida
     * de pontuação final. */
    i = 0;
    while (i < len && is_space_byte((unsigned char)in[i]))
        i++;
    while (i < len) {
        unsigned char c = (unsigned char)in[i];
        if (is_space_byte(c)) {
            size_t j = i;
            unsigned char prox = 0;
            while (j < len && is_space_byte((unsigned char)in[j]))
                j++;
            if (j < len)
                prox = (unsigned char)in[j];
            /* Espaço some antes de pontuação e no fim; senão,
             * vira um espaço só. */
            if (prox != 0 && !is_punct_byte(prox) && pos > 0 &&
                pos < sizeof(tmp) - 1)
                tmp[pos++] = ' ';
            i = j;
            continue;
        }
        if (is_terminal_byte(c)) {
            /* Uma corrida de ".?!" vira só o primeiro sinal. */
            if (pos < sizeof(tmp) - 1)
                tmp[pos++] = (char)c;
            i++;
            while (i < len && is_terminal_byte((unsigned char)in[i]))
                i++;
            continue;
        }
        if (pos >= sizeof(tmp) - 1)
            return -1;
        tmp[pos++] = (char)c;
        if (is_word_byte(c))
            tem_palavra = 1;
        i++;
    }
    /* Tira o espaço do fim, se sobrou um. */
    while (pos > 0 && tmp[pos - 1] == ' ')
        pos--;
    tmp[pos] = '\0';
    if (!tem_palavra || pos == 0)
        return -1;

    /* Maiúscula na primeira letra (ASCII ou acentuada latina). */
    if (tmp[0] >= 'a' && tmp[0] <= 'z') {
        tmp[0] = (char)(tmp[0] - 'a' + 'A');
    } else if ((unsigned char)tmp[0] == 0xC3 && pos >= 2) {
        unsigned char c2 = (unsigned char)tmp[1];
        if (c2 >= 0xA0 && c2 <= 0xBE)
            tmp[1] = (char)(c2 - 0x20);
    }

    /* Sinal final: se não termina em ".?!", põe ".". */
    if (!is_terminal_byte((unsigned char)tmp[pos - 1])) {
        if (pos + 1 >= sizeof(tmp))
            return -1;
        tmp[pos++] = '.';
        tmp[pos] = '\0';
    }

    if (pos + 1 > out_size)
        return -1;
    memcpy(out, tmp, pos + 1);
    return 0;
}

size_t struct_sentence_count(const char *text)
{
    size_t n = 0, i = 0, len;
    if (!text)
        return 0;
    len = strlen(text);
    while (i < len) {
        if (is_terminal_byte((unsigned char)text[i])) {
            n++;
            while (i < len &&
                   is_terminal_byte((unsigned char)text[i]))
                i++;
            continue;
        }
        i++;
    }
    return n;
}

int struct_nth_sentence(const char *text, size_t n,
                        char *out, size_t out_size)
{
    size_t len, i = 0, qual = 0, inicio, fim;
    if (!text || !out || out_size == 0)
        return -1;
    len = strlen(text);
    while (i < len) {
        /* Pula os espaços entre as frases. */
        while (i < len && is_space_byte((unsigned char)text[i]))
            i++;
        if (i >= len)
            break;
        inicio = i;
        /* Anda até o fim da frase (a corrida de ".?!"). Um trecho
         * sem sinal final não é uma frase completa: não conta. */
        fim = i;
        while (i < len && !is_terminal_byte((unsigned char)text[i]))
            i++;
        if (i >= len)
            break;
        while (i < len && is_terminal_byte((unsigned char)text[i]))
            i++;
        fim = i;
        if (qual == n) {
            size_t slen = fim - inicio;
            /* Tira os espaços do fim (não deve haver, mas garante). */
            while (slen > 0 &&
                   is_space_byte((unsigned char)text[inicio + slen - 1]))
                slen--;
            if (slen + 1 > out_size)
                return -1;
            memcpy(out, text + inicio, slen);
            out[slen] = '\0';
            return 0;
        }
        qual++;
    }
    return -1;
}

int struct_join_first(const char *text, size_t max_sentences,
                      char *out, size_t out_size)
{
    size_t i, pos = 0;
    int juntas = 0;
    if (!text || !out || out_size == 0 || max_sentences == 0)
        return -1;
    out[0] = '\0';
    for (i = 0; i < max_sentences; i++) {
        char frase[STRUCT_SENTENCE_MAX];
        char arrumada[STRUCT_SENTENCE_MAX];
        size_t flen;
        if (struct_nth_sentence(text, i, frase, sizeof(frase)) != 0)
            break;
        if (struct_fix_sentence(frase, arrumada, sizeof(arrumada)) != 0)
            break;
        flen = strlen(arrumada);
        if (pos + flen + (juntas > 0 ? 1 : 0) + 1 > out_size)
            return -1;
        if (juntas > 0)
            out[pos++] = ' ';
        memcpy(out + pos, arrumada, flen);
        pos += flen;
        out[pos] = '\0';
        juntas++;
    }
    return juntas > 0 ? 0 : -1;
}

/* Acrescenta um problema à lista (separado por "; "). */
static void add_issue(char *issues, size_t issues_size, size_t *pos,
                      const char *fmt, const char *arg)
{
    char pedaco[320];
    size_t len;
    if (arg)
        snprintf(pedaco, sizeof(pedaco), fmt, arg);
    else
        snprintf(pedaco, sizeof(pedaco), "%s", fmt);
    len = strlen(pedaco);
    if (*pos > 0 && *pos + 2 < issues_size) {
        memcpy(issues + *pos, "; ", 2);
        *pos += 2;
    }
    if (*pos + len + 1 > issues_size)
        len = issues_size - *pos - 1;
    if (len > 0) {
        memcpy(issues + *pos, pedaco, len);
        *pos += len;
    }
    issues[*pos] = '\0';
}

int struct_check(const char *text, char *issues, size_t issues_size)
{
    size_t len, i = 0, pos = 0;
    int n = 0, tem_palavra = 0;
    if (!text || !issues || issues_size == 0)
        return -1;
    issues[0] = '\0';
    len = strlen(text);

    /* Vazio (sem palavra): é o único problema que dispensa o resto. */
    while (i < len) {
        if (is_word_byte((unsigned char)text[i])) {
            tem_palavra = 1;
            break;
        }
        i++;
    }
    if (!tem_palavra) {
        add_issue(issues, issues_size, &pos, "vazio", NULL);
        return 1;
    }

    /* Começa com pontuação? */
    i = 0;
    while (i < len && is_space_byte((unsigned char)text[i]))
        i++;
    if (i < len && is_punct_byte((unsigned char)text[i])) {
        add_issue(issues, issues_size, &pos,
                  "começa com pontuação", NULL);
        n++;
    }

    /* Espaço duplo, espaço antes de pontuação, pontuação final
     * repetida e palavra repetida em sequência. */
    {
        const char *palavra_ant = NULL;
        size_t palavra_ant_len = 0;
        char palavra_ant_buf[256];
        i = 0;
        while (i < len) {
            unsigned char c = (unsigned char)text[i];
            if (is_space_byte(c)) {
                size_t j = i + 1;
                if (j < len && is_space_byte((unsigned char)text[j])) {
                    add_issue(issues, issues_size, &pos,
                              "espaço duplo", NULL);
                    n++;
                }
                while (j < len && is_space_byte((unsigned char)text[j]))
                    j++;
                if (j < len && is_punct_byte((unsigned char)text[j])) {
                    add_issue(issues, issues_size, &pos,
                              "espaço antes da pontuação", NULL);
                    n++;
                }
                i = j;
                continue;
            }
            if (is_terminal_byte(c)) {
                size_t j = i + 1;
                if (j < len && is_terminal_byte((unsigned char)text[j])) {
                    add_issue(issues, issues_size, &pos,
                              "pontuação final repetida", NULL);
                    n++;
                }
                /* Fim de frase: a palavra seguinte não é repetição
                 * da anterior ("gato. gato" é outra frase). */
                palavra_ant = NULL;
                palavra_ant_len = 0;
                i = j;
                continue;
            }
            if (is_word_byte(c)) {
                size_t inicio = i, wlen = 0;
                while (i < len && is_word_byte((unsigned char)text[i])) {
                    i++;
                    wlen++;
                }
                if (palavra_ant &&
                    word_equal_folded(palavra_ant, palavra_ant_len,
                                      text + inicio, wlen)) {
                    char rep[64];
                    size_t rl = wlen < sizeof(rep) - 1 ? wlen : sizeof(rep) - 1;
                    memcpy(rep, text + inicio, rl);
                    rep[rl] = '\0';
                    add_issue(issues, issues_size, &pos,
                              "palavra repetida: '%s'", rep);
                    n++;
                }
                if (wlen < sizeof(palavra_ant_buf)) {
                    memcpy(palavra_ant_buf, text + inicio, wlen);
                    palavra_ant_buf[wlen] = '\0';
                    palavra_ant = palavra_ant_buf;
                    palavra_ant_len = wlen;
                } else {
                    palavra_ant = NULL;
                    palavra_ant_len = 0;
                }
                continue;
            }
            palavra_ant = NULL;
            palavra_ant_len = 0;
            i++;
        }
    }

    /* Sem pontuação final? */
    {
        size_t fim = len;
        while (fim > 0 && is_space_byte((unsigned char)text[fim - 1]))
            fim--;
        if (fim == 0 || !is_terminal_byte((unsigned char)text[fim - 1])) {
            add_issue(issues, issues_size, &pos,
                      "sem pontuação final", NULL);
            n++;
        }
    }
    return n;
}

int struct_pattern(const char *sentence, char *out, size_t out_size)
{
    size_t len, i = 0, n_pal = 0, pos = 0;
    if (!sentence || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    len = strlen(sentence);
    while (i < len && n_pal < 3) {
        unsigned char c = (unsigned char)sentence[i];
        if (!is_word_byte(c)) {
            i++;
            continue;
        }
        {
            size_t inicio = i, wlen = 0;
            char dobrada[256];
            while (i < len && is_word_byte((unsigned char)sentence[i])) {
                i++;
                wlen++;
            }
            if (wlen == 0 || wlen >= sizeof(dobrada))
                continue;
            lower_copy(dobrada, sentence + inicio, wlen);
            if (pos + wlen + (n_pal > 0 ? 1 : 0) + 1 > out_size)
                return -1;
            if (n_pal > 0)
                out[pos++] = ' ';
            memcpy(out + pos, dobrada, wlen);
            pos += wlen;
            out[pos] = '\0';
            n_pal++;
        }
    }
    return n_pal > 0 ? 0 : -1;
}

/* ABR — Artificial Brain Runtime
 * language/tokenizer.c — Tokenizador por palavras (PLANO.md §5, MODELO.md §11)
 */
#include <string.h>
#include "tokenizer.h"

/* 1 se o byte é espaço em branco (espaço, tab, quebra de linha). */
static int is_space_byte(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/* 1 se o byte é pontuação ASCII (cada sinal vira um token próprio). */
static int is_punct_byte(unsigned char c)
{
    return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) ||
           (c >= 91 && c <= 96) || (c >= 123 && c <= 126);
}

/* 1 se o byte faz parte de uma palavra: letra, dígito ou byte >= 0x80
 * (parte de um caractere UTF-8, como os acentos de "coração"). */
static int is_word_byte(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c >= 0x80;
}

int tokenizer_is_punct(const char *token)
{
    return token && token[0] != '\0' && token[1] == '\0' &&
           is_punct_byte((unsigned char)token[0]);
}

/* 1 se o token é pontuação de abertura (( [ { " '): na decodificação,
 * a palavra seguinte cola nela, sem espaço. */
static int is_opening_punct(const char *token)
{
    return token && token[0] != '\0' && token[1] == '\0' &&
           (token[0] == '(' || token[0] == '[' || token[0] == '{' ||
            token[0] == '"' || token[0] == '\'');
}

/* Minúsculas: ASCII A-Z e as maiúsculas acentuadas latinas em UTF-8
 * (sequência 0xC3 0x80..0x9E, exceto 0x97 = '×', que não é letra).
 * Ex.: "Olá" -> "olá", "É" -> "é". Copia de src para dst (mesmo tamanho,
 * pois a conversão não muda o número de bytes). */
static void lower_copy(const char *src, char *dst, size_t len)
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

int tokenizer_encode(Vocabulary *v, const char *text, int *out_ids, size_t max_ids)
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
            if (n >= max_ids)
                return -1;
            tok[0] = (char)*p;
            tok[1] = '\0';
            id = vocab_add(v, tok);
            if (id < 0)
                return -1;
            out_ids[n++] = id;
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
            lower_copy(word, word, len);
            if (n >= max_ids)
                return -1;
            id = vocab_add(v, word);
            if (id < 0)
                return -1;
            out_ids[n++] = id;
            continue;
        }
        /* Byte que não é espaço, pontuação nem palavra: ignora. */
        p++;
    }
    return (int)n;
}

/* ---- Modo caracteres ---- */

/* Os 127 caracteres do alfabeto, na ordem de
 * TOKENIZER_CHAR_ALPHABET (os 62 originais primeiro, ids
 * estáveis; acréscimos de 2026-12-13 no fim). */
static const char *CHAR_ALPHABET[TOKENIZER_CHAR_N] = {
    " ", "\n", ".", ",", "!", "?", ";", ":", "-", "'", "\"", "(", ")",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
    "n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z",
    "á", "à", "â", "ã", "é", "ê", "í", "ó", "ô", "õ", "ú", "ü", "ç",
    "è", "ì", "ò", "ù", "ä", "ë", "ï", "ö", "ÿ", "ñ",
    "%", "+", "/", "=", "<", ">", "^", "_", "|", "~", "@", "#", "$",
    "&", "*", "[", "]", "{", "}", "\\", "`",
    "°", "º", "ª", "§", "×", "÷", "²", "³", "⁵", "⁺", "π", "→",
    "√", "∛",
    "😀", "😂", "😊", "😍", "🤔", "👍", "👎", "❤", "🔥", "🎉",
    "🐱", "🐶", "🌍", "☀", "🌙", "⭐", "💡", "📚", "🤖", "🧠"
};

const char *tokenizer_char_at(int index)
{
    if (index < 0 || index >= TOKENIZER_CHAR_N)
        return NULL;
    return CHAR_ALPHABET[index];
}

int tokenizer_char_index(const char *ch)
{
    int i;
    size_t len;
    if (!ch || !ch[0])
        return -1;
    len = strlen(ch);
    if (len > 4)
        return -1;
    for (i = 0; i < TOKENIZER_CHAR_N; i++) {
        if (strlen(CHAR_ALPHABET[i]) == len &&
            memcmp(CHAR_ALPHABET[i], ch, len) == 0)
            return i;
    }
    return -1;
}

/* Tamanho da sequência UTF-8 que começa em c (1 a 4 bytes; byte
 * inválido conta como 1, para ser descartado sozinho). */
static size_t utf8_seq_len(unsigned char c)
{
    if (c < 0x80)
        return 1;
    if (c >= 0xC0 && c < 0xE0)
        return 2;
    if (c >= 0xE0 && c < 0xF0)
        return 3;
    if (c >= 0xF0 && c < 0xF8)
        return 4;
    return 1;
}

/* Minúscula de UM caractere UTF-8 (1-4 bytes em `s`, com `len`):
 * escreve em `dst` (4 bytes + '\0') e devolve o tamanho.
 * Sequências de 3-4 bytes (símbolos matemáticos, emojis) passam
 * como estão — não têm minúscula. Mesma regra do modo palavra
 * para letras. */
static size_t lower_char(const unsigned char *s, size_t len, char *dst)
{
    if (len == 1) {
        unsigned char c = s[0];
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c - 'A' + 'a');
        dst[0] = (char)c;
        dst[1] = '\0';
        return 1;
    }
    if (len == 2) {
        if (s[0] == 0xC3 && s[1] >= 0x80 && s[1] <= 0x9E && s[1] != 0x97) {
            dst[0] = (char)s[0];
            dst[1] = (char)(s[1] + 0x20);
            dst[2] = '\0';
            return 2;
        }
        dst[0] = (char)s[0];
        dst[1] = (char)s[1];
        dst[2] = '\0';
        return 2;
    }
    if (len == 3 || len == 4) {
        size_t i;
        for (i = 0; i < len; i++)
            dst[i] = (char)s[i];
        dst[len] = '\0';
        return len;
    }
    return 0;
}

int tokenizer_encode_char(const char *text, int *out_ids, size_t max_ids)
{
    size_t n = 0;
    const unsigned char *p;
    if (!text || !out_ids)
        return -1;
    p = (const unsigned char *)text;
    while (*p) {
        size_t len = utf8_seq_len(*p);
        size_t k;
        char ch[5];
        size_t clen;
        int idx;
        /* Não passa do fim da string (sequência truncada). */
        for (k = 1; k < len; k++) {
            if (p[k] == '\0') {
                len = k;
                break;
            }
        }
        clen = lower_char(p, len, ch);
        if (clen > 0) {
            idx = tokenizer_char_index(ch);
            if (idx >= 0) {
                if (n >= max_ids)
                    return -1;
                out_ids[n++] = 2 + idx;
            }
        }
        p += len;
    }
    return (int)n;
}

int tokenizer_decode_char(const Vocabulary *v, const int *ids, size_t n_ids,
                          char *out, size_t out_size)
{
    size_t pos = 0;
    size_t i;
    if (!v || !ids || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    for (i = 0; i < n_ids; i++) {
        const char *word = vocab_word(v, ids[i]);
        size_t len;
        if (!word)
            return -1;
        len = strlen(word);
        if (pos + len >= out_size)
            return -1;
        memcpy(out + pos, word, len);
        pos += len;
        out[pos] = '\0';
    }
    return 0;
}

int tokenizer_vocab_init_char(Vocabulary *v)
{
    int i;
    if (!v)
        return -1;
    if (vocab_size(v) == TOKENIZER_CHAR_VOCAB && vocab_is_fixed(v))
        return 0;  /* já semeado */
    if (vocab_size(v) != 0)
        return -1;
    if (vocab_add(v, "<bos>") != TOKENIZER_CHAR_BOS_ID)
        return -1;
    if (vocab_add(v, "<fim>") != TOKENIZER_CHAR_FIM_ID)
        return -1;
    for (i = 0; i < TOKENIZER_CHAR_N; i++) {
        if (vocab_add(v, CHAR_ALPHABET[i]) != 2 + i)
            return -1;
    }
    vocab_set_fixed(v, 1);
    return 0;
}

int tokenizer_decode(const Vocabulary *v, const int *ids, size_t n_ids,
                     char *out, size_t out_size)
{
    size_t pos = 0;
    size_t i;
    int prev_open = 0;  /* 1 se o token anterior foi pontuação de abertura */
    if (!v || !ids || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    for (i = 0; i < n_ids; i++) {
        const char *word = vocab_word(v, ids[i]);
        size_t len;
        if (!word)
            return -1;
        len = strlen(word);
        /* Palavra normal depois de outro token: separa com espaço,
         * exceto depois de pontuação de abertura ("(sim)", não "( sim)").
         * Pontuação cola na palavra anterior. */
        if (pos > 0 && !tokenizer_is_punct(word) && !prev_open) {
            if (pos + 1 >= out_size)
                return -1;
            out[pos++] = ' ';
            out[pos] = '\0';
        }
        if (pos + len >= out_size)
            return -1;
        memcpy(out + pos, word, len);
        pos += len;
        out[pos] = '\0';
        prev_open = is_opening_punct(word);
    }
    return 0;
}

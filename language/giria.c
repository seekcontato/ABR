/* ABR — Artificial Brain Runtime
 * language/giria.c — Gírias e abreviações (v0.9.1, MODELO.md §19.1)
 */
#include <string.h>
#include "giria.h"

/* Uma gíria: a palavra como o usuário escreve (dobrada, sem
 * diferenciar maiúsculas/minúsculas) e a expansão. */
typedef struct {
    const char *giria;
    const char *expansao;
} GiriaEntrada;

static const GiriaEntrada GIRIAS[] = {
    { "eai", "e aí" },
    { "pq", "por que" },
    { "ta", "está" },
    { "tá", "está" },
    { "vc", "você" },
    { "blz", "beleza" },
    { "tbm", "também" },
    { "tmb", "também" },
    { "q", "que" },
    { "c", "você" },
    { "kd", "cadê" },
    { "to", "estou" },
    { "tô", "estou" },
    { "vlw", "valeu" },
    { "obg", "obrigado" },
    { "obgd", "obrigado" },
    { "td", "tudo" },
    { "hj", "hoje" },
    { "mto", "muito" },
    { "mt", "muito" },
    { "oq", "o que" },
    { "cm", "com" },
    { "dps", "depois" },
    { "agr", "agora" },
    { "n", "não" },
    { "s", "sim" },
    { "ss", "sim" },
    { "nn", "não" },
    { "pfv", "por favor" },
    { "pf", "por favor" },
    { "flw", "falou" },
    { "né", "não é" },
};

/* 1 se o byte faz parte de uma palavra (mesma regra do
 * tokenizador, MODELO.md §11.1). */
static int eh_letra_byte(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c >= 0x80;
}

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2):
 * ASCII A-Z e as maiúsculas acentuadas latinas em UTF-8. Copia
 * de src para dst (mesmo tamanho). */
static void dobrar_copia(const char *src, char *dst, size_t len)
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

/* A expansão da palavra dobrada `palavra` (len bytes), ou NULL
 * se não é gíria. */
static const char *buscar_expansao(const char *palavra, size_t len)
{
    char dobrada[64];
    size_t i, n = sizeof(GIRIAS) / sizeof(GIRIAS[0]);
    if (len == 0 || len >= sizeof(dobrada))
        return NULL;
    dobrar_copia(palavra, dobrada, len);
    for (i = 0; i < n; i++) {
        if (strlen(GIRIAS[i].giria) == len &&
            strcmp(dobrada, GIRIAS[i].giria) == 0)
            return GIRIAS[i].expansao;
    }
    return NULL;
}

int giria_expandir(const char *texto, char *saida, size_t saida_size)
{
    size_t pos = 0, i = 0;
    if (!texto || !saida || saida_size == 0)
        return -1;
    saida[0] = '\0';
    while (texto[i] != '\0') {
        unsigned char c = (unsigned char)texto[i];
        if (eh_letra_byte(c)) {
            /* Uma palavra: procura a expansão; sem ela, copia a
             * palavra como está. */
            size_t inicio = i, len;
            const char *exp;
            while (texto[i] != '\0' &&
                   eh_letra_byte((unsigned char)texto[i]))
                i++;
            len = i - inicio;
            exp = buscar_expansao(texto + inicio, len);
            if (exp) {
                size_t elen = strlen(exp);
                if (pos + elen + 1 > saida_size)
                    return -1;
                memcpy(saida + pos, exp, elen);
                pos += elen;
            } else {
                if (pos + len + 1 > saida_size)
                    return -1;
                memcpy(saida + pos, texto + inicio, len);
                pos += len;
            }
            saida[pos] = '\0';
        } else {
            /* Espaço, pontuação ou outro byte: passa como está. */
            if (pos + 2 > saida_size)
                return -1;
            saida[pos++] = texto[i++];
            saida[pos] = '\0';
        }
    }
    return 0;
}

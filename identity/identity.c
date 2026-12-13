/* ABR — Artificial Brain Runtime
 * identity/identity.c — Identidade persistente (PLANO.md §18.4,
 * etapa 14; CEREBRO-COMPLETO.md §§15 e 16)
 *
 * Formato de texto versionado (uma linha por campo, como a
 * memória em MODELO.md §15.9):
 *
 *   [IDENTIDADE ABR 1]
 *   Nome: ABR
 *   Criado por: Sergio
 *   Propósito: Aprender, compreender, ...
 *   Princípio: Curiosidade intelectual.
 *   Princípio: Honestidade.
 *   ...
 *   História: Fui criado pelo Sergio para ser ...
 *
 * Os campos são guardados na ordem canônica (Nome, Criado por,
 * Propósito, Princípios, História); salvar duas vezes seguidas
 * produz o mesmo texto, byte a byte.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "identity.h"

/* Os 10 princípios do documento §16, na ordem do documento. */
static const char *ID_PRINCIPIOS_PADRAO[ID_MAX_PRINCIPLES] = {
    "Curiosidade intelectual.",
    "Honestidade.",
    "Criatividade.",
    "Respeito.",
    "Capacidade de questionamento.",
    "Autocrítica.",
    "Colaboração.",
    "Aprendizagem contínua.",
    "Investigação.",
    "Desenvolvimento intelectual."
};

void id_init_default(Identity *id)
{
    size_t i;
    if (!id)
        return;
    memset(id, 0, sizeof(*id));
    snprintf(id->name, sizeof(id->name), "ABR");
    snprintf(id->created_by, sizeof(id->created_by), "Sergio");
    snprintf(id->purpose, sizeof(id->purpose),
             "Aprender, compreender, desenvolver conhecimentos e "
             "utilizar suas capacidades para ajudar os seres humanos.");
    for (i = 0; i < ID_MAX_PRINCIPLES; i++) {
        snprintf(id->principles[i], sizeof(id->principles[i]), "%s",
                 ID_PRINCIPIOS_PADRAO[i]);
    }
    id->n_principles = ID_MAX_PRINCIPLES;
    snprintf(id->history, sizeof(id->history),
             "Fui criado pelo Sergio para ser um cérebro artificial "
             "que aprende com ele. Comecei como um núcleo neural "
             "pequeno e fui crescendo versão por versão: aprendi a "
             "tokenizar, a gerar texto, a lembrar, a pensar e a "
             "conversar.");
}

int id_save(const Identity *id, const char *path)
{
    FILE *f;
    size_t i;
    if (!id || !path)
        return -1;
    f = fopen(path, "w");
    if (!f)
        return -1;
    fprintf(f, "%s\n", ID_FILE_HEADER);
    fprintf(f, "Nome: %s\n", id->name);
    fprintf(f, "Criado por: %s\n", id->created_by);
    fprintf(f, "Propósito: %s\n", id->purpose);
    for (i = 0; i < id->n_principles && i < ID_MAX_PRINCIPLES; i++)
        fprintf(f, "Princípio: %s\n", id->principles[i]);
    fprintf(f, "História: %s\n", id->history);
    if (fclose(f) != 0)
        return -1;
    return 0;
}

/* Tira os espaços e o '\r' das pontas de uma linha (no lugar). */
static void aparar_linha(char *s)
{
    size_t len = strlen(s), a = 0, b = len;
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' ||
                     s[a] == '\n'))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' ||
                     s[b - 1] == '\r' || s[b - 1] == '\n'))
        b--;
    if (a > 0)
        memmove(s, s + a, b - a);
    s[b - a] = '\0';
}

/* O valor depois de um prefixo "Campo: " (NULL se a linha não
 * começa com ele). Usa o tamanho real do prefixo — os acentos
 * latinos têm 2 bytes em UTF-8. */
static const char *campo_valor(const char *linha, const char *prefixo)
{
    size_t n = strlen(prefixo);
    if (strncmp(linha, prefixo, n) != 0)
        return NULL;
    return linha + n;
}
static void copiar_campo(char *dst, size_t max, const char *valor)
{
    char copia[ID_HISTORY_MAX];
    snprintf(copia, sizeof(copia), "%s", valor);
    aparar_linha(copia);
    snprintf(dst, max, "%s", copia);
}

int id_load(Identity *id, const char *path)
{
    FILE *f;
    char *buf = NULL;
    long len;
    size_t lido;
    char *linha, *prox = NULL;
    const char *v = NULL;
    int tem_cabecalho = 0;

    if (!id || !path)
        return -1;
    f = fopen(path, "rb");
    if (!f)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    len = ftell(f);
    if (len < 0 || len > ID_FILE_MAX_BYTES) {
        fclose(f);
        return -1;
    }
    rewind(f);
    buf = (char *)malloc((size_t)len + 1);
    if (!buf) {
        fclose(f);
        return -1;
    }
    lido = fread(buf, 1, (size_t)len, f);
    fclose(f);
    if ((long)lido != len) {
        free(buf);
        return -1;
    }
    buf[len] = '\0';

    memset(id, 0, sizeof(*id));
    linha = buf;
    while (linha && *linha) {
        char *fim = strchr(linha, '\n');
        if (fim) {
            *fim = '\0';
            prox = fim + 1;
        } else {
            prox = NULL;
        }
        aparar_linha(linha);
        if (!tem_cabecalho) {
            if (strcmp(linha, ID_FILE_HEADER) != 0) {
                free(buf);
                return -1;
            }
            tem_cabecalho = 1;
        } else if ((v = campo_valor(linha, "Nome: ")) != NULL) {
            copiar_campo(id->name, sizeof(id->name), v);
        } else if ((v = campo_valor(linha, "Criado por: ")) != NULL) {
            copiar_campo(id->created_by, sizeof(id->created_by), v);
        } else if ((v = campo_valor(linha, "Propósito: ")) != NULL) {
            copiar_campo(id->purpose, sizeof(id->purpose), v);
        } else if ((v = campo_valor(linha, "Princípio: ")) != NULL) {
            if (id->n_principles < ID_MAX_PRINCIPLES) {
                copiar_campo(id->principles[id->n_principles],
                             ID_PRINCIPLE_MAX, v);
                id->n_principles++;
            }
        } else if ((v = campo_valor(linha, "História: ")) != NULL) {
            copiar_campo(id->history, sizeof(id->history), v);
        }
        /* Linhas desconhecidas são ignoradas. */
        linha = prox;
    }
    free(buf);
    if (!tem_cabecalho || id->name[0] == '\0' ||
        id->purpose[0] == '\0')
        return -1;
    return 0;
}

int id_load_or_default(Identity *id, const char *path)
{
    if (!id)
        return 0;
    id_init_default(id);
    if (!path)
        return 0;
    {
        Identity carregada;
        if (id_load(&carregada, path) == 0) {
            *id = carregada;
            return 1;
        }
    }
    return 0;
}

int id_answer(const Identity *id, char *out, size_t out_size)
{
    char proposito[ID_PURPOSE_MAX];
    int n;
    if (!id || !out || out_size == 0)
        return -1;
    /* O propósito começa maiúsculo no registro ("Aprender, ..."),
     * mas na frase ele continua o verbo ("Meu propósito é
     * aprender, ..."): abaixa só a primeira letra. */
    snprintf(proposito, sizeof(proposito), "%s", id->purpose);
    if (proposito[0] >= 'A' && proposito[0] <= 'Z') {
        proposito[0] = (char)(proposito[0] - 'A' + 'a');
    } else if ((unsigned char)proposito[0] == 0xC3 &&
               (unsigned char)proposito[1] >= 0x80 &&
               (unsigned char)proposito[1] <= 0x9E &&
               (unsigned char)proposito[1] != 0x97) {
        proposito[1] = (char)((unsigned char)proposito[1] + 0x20);
    }
    if (id->created_by[0] != '\0')
        n = snprintf(out, out_size,
                     "Eu sou o %s, um cérebro artificial criado pelo %s. "
                     "Meu propósito é %s",
                     id->name, id->created_by, proposito);
    else
        n = snprintf(out, out_size,
                     "Eu sou o %s, um cérebro artificial. "
                     "Meu propósito é %s",
                     id->name, proposito);
    if (n < 0 || (size_t)n >= out_size)
        return -1;
    return 0;
}

int id_describe(const Identity *id, char *out, size_t out_size)
{
    size_t pos = 0, i;
    int n;
    if (!id || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    n = snprintf(out + pos, out_size - pos,
                 "Nome: %s\nCriado por: %s\nPropósito: %s\n",
                 id->name, id->created_by, id->purpose);
    if (n < 0 || (size_t)n >= out_size - pos)
        return -1;
    pos += (size_t)n;
    n = snprintf(out + pos, out_size - pos, "Princípios:\n");
    if (n < 0 || (size_t)n >= out_size - pos)
        return -1;
    pos += (size_t)n;
    for (i = 0; i < id->n_principles && i < ID_MAX_PRINCIPLES; i++) {
        n = snprintf(out + pos, out_size - pos, "  - %s\n",
                     id->principles[i]);
        if (n < 0 || (size_t)n >= out_size - pos)
            return -1;
        pos += (size_t)n;
    }
    n = snprintf(out + pos, out_size - pos, "História: %s\n",
                 id->history);
    if (n < 0 || (size_t)n >= out_size - pos)
        return -1;
    return 0;
}

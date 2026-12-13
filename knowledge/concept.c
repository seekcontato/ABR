/* ABR — Artificial Brain Runtime
 * knowledge/concept.c — Sistema de conhecimento (PLANO.md §6, etapa 8)
 *
 * Conceitos no formato [CONCEITO], com parser tolerante (espaços em
 * branco, campos ausentes, linhas fora dos blocos ignoradas),
 * atualização por nome, relações diretas e reversas, busca por
 * palavra e persistência no mesmo formato (ida e volta exata).
 * Os conceitos alimentam a rede autorregressiva com frases de treino
 * geradas a partir deles. Ver MODELO.md §14.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "knowledge/concept.h"

#define CONCEPT_FILE_MAX_BYTES (1024 * 1024)  /* arquivo de conceitos: até 1 MB */
#define CONCEPT_LINE_MAX 4096                 /* maior linha aceita no parser */

/* ---------------- utilitários de texto ---------------- */

/* Duplica uma string (malloc + cópia; o chamador libera com free).
 * NULL se s for NULL ou sem memória. */
static char *dup_str(const char *s)
{
    size_t len;
    char *p;
    if (!s)
        return NULL;
    len = strlen(s) + 1;
    p = (char *)malloc(len);
    if (!p)
        return NULL;
    memcpy(p, s, len);
    return p;
}

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2): ASCII
 * A-Z -> a-z e UTF-8 latino À-Þ (0xC3 0x80..0x9E, exceto ×) ->
 * à-þ (segundo byte + 0x20). Retorna cópia alocada ou NULL. */
static char *lower_dup(const char *s)
{
    size_t i, len;
    char *out;
    if (!s)
        return NULL;
    len = strlen(s);
    out = (char *)malloc(len + 1);
    if (!out)
        return NULL;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') {
            out[i] = (char)(c + ('a' - 'A'));
        } else if (c == 0xC3 && i + 1 < len) {
            unsigned char c2 = (unsigned char)s[i + 1];
            if (c2 >= 0x80 && c2 <= 0x9E && c2 != 0x97) {
                out[i] = (char)c;
                out[i + 1] = (char)(c2 + 0x20);
                i++;
            } else {
                out[i] = (char)c;
            }
        } else {
            out[i] = (char)c;
        }
    }
    out[len] = '\0';
    return out;
}

/* 1 se a e b são iguais ignorando maiúsculas/minúsculas e acentos. */
static int name_equal(const char *a, const char *b)
{
    char *la, *lb;
    int eq;
    if (!a || !b)
        return 0;
    la = lower_dup(a);
    lb = lower_dup(b);
    if (!la || !lb) {
        free(la);
        free(lb);
        return 0;
    }
    eq = strcmp(la, lb) == 0;
    free(la);
    free(lb);
    return eq;
}

/* 1 se o byte pode fazer parte de uma palavra (letra ASCII,
 * dígito ou byte de sequência UTF-8). */
static int byte_de_palavra(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c >= 0x80;
}

/* 1 se `needle` aparece em `hay` como PALAVRA INTEIRA (fronteira
 * dos dois lados), sem diferenciar maiúsculas/minúsculas. Sem a
 * fronteira, "seu" casava dentro de qualquer texto com "seu" e um
 * conceito ensinado vazava para frases que só tinham a stopword
 * (bug relatado em 2026-12-13). */
static int lower_contains(const char *hay, const char *needle)
{
    char *lh, *ln;
    const char *p;
    size_t nl;
    int found = 0;
    if (!hay || !needle || !*needle)
        return 0;
    lh = lower_dup(hay);
    ln = lower_dup(needle);
    if (!lh || !ln) {
        free(lh);
        free(ln);
        return 0;
    }
    nl = strlen(ln);
    p = lh;
    while ((p = strstr(p, ln)) != NULL) {
        int antes_ok = (p == lh) ||
                       !byte_de_palavra((unsigned char)p[-1]);
        int depois_ok = !byte_de_palavra((unsigned char)p[nl]);
        if (antes_ok && depois_ok) {
            found = 1;
            break;
        }
        p++;
    }
    free(lh);
    free(ln);
    return found;
}

/* Remove espaços em branco das pontas de um trecho [s, s+len).
 * Devolve o trecho aparado em out_start e out_len. */
static void trim_span(const char *s, size_t len,
                      const char **out_start, size_t *out_len)
{
    size_t a = 0, b = len;
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        b--;
    *out_start = s + a;
    *out_len = b - a;
}

/* Copia um trecho aparado para um buffer com '\0' (no máximo
 * buf_size - 1 bytes). Retorna 1 se coube, 0 se o trecho era maior
 * que o buffer. */
static int span_to_buf(const char *s, size_t len, char *buf, size_t buf_size)
{
    const char *start;
    size_t n;
    trim_span(s, len, &start, &n);
    if (n >= buf_size)
        return 0;
    memcpy(buf, start, n);
    buf[n] = '\0';
    return 1;
}

/* Compara um trecho aparado com uma string, sem diferenciar
 * maiúsculas/minúsculas e acentos. */
static int span_equals(const char *s, size_t len, const char *word)
{
    char buf[64];
    if (!span_to_buf(s, len, buf, sizeof(buf)))
        return 0;
    return name_equal(buf, word);
}

/* ---------------- listas de strings ---------------- */

/* Adiciona uma cópia de `item` à lista (sem duplicar: compara sem
 * diferenciar maiúsculas/minúsculas e acentos). Retorna 0 se
 * adicionou, 1 se já existia, -1 em erro. */
static int list_add(char ***list, size_t *n, size_t *cap, const char *item)
{
    size_t i;
    char *copy;
    if (!item || !*item)
        return -1;
    for (i = 0; i < *n; i++) {
        if (name_equal((*list)[i], item))
            return 1;
    }
    if (*n >= CONCEPT_MAX_ITEMS)
        return -1;
    if (*n == *cap) {
        size_t ncap = *cap ? *cap * 2 : 4;
        char **p = (char **)realloc(*list, ncap * sizeof(char *));
        if (!p)
            return -1;
        *list = p;
        *cap = ncap;
    }
    copy = dup_str(item);
    if (!copy)
        return -1;
    (*list)[*n] = copy;
    (*n)++;
    return 0;
}

static void list_free(char **list, size_t n)
{
    size_t i;
    if (!list)
        return;
    for (i = 0; i < n; i++)
        free(list[i]);
    free(list);
}

/* ---------------- conceito ---------------- */

void concept_init(Concept *c)
{
    if (!c)
        return;
    c->name = NULL;
    c->category = NULL;
    c->definition = NULL;
    c->properties = NULL;
    c->n_properties = 0;
    c->cap_properties = 0;
    c->relations = NULL;
    c->n_relations = 0;
    c->cap_relations = 0;
}

void concept_free(Concept *c)
{
    if (!c)
        return;
    free(c->name);
    free(c->category);
    free(c->definition);
    list_free(c->properties, c->n_properties);
    list_free(c->relations, c->n_relations);
    concept_init(c);
}

/* Cópia profunda de src para dst (dst deve estar inicializado ou
 * vazio; em erro, dst fica parcialmente copiado — o chamador deve
 * liberar). Retorna 0 ou -1. */
static int concept_copy(Concept *dst, const Concept *src)
{
    size_t i;
    concept_init(dst);
    if (src->name) {
        dst->name = dup_str(src->name);
        if (!dst->name)
            return -1;
    }
    if (src->category) {
        dst->category = dup_str(src->category);
        if (!dst->category)
            return -1;
    }
    if (src->definition) {
        dst->definition = dup_str(src->definition);
        if (!dst->definition)
            return -1;
    }
    for (i = 0; i < src->n_properties; i++) {
        if (list_add(&dst->properties, &dst->n_properties,
                     &dst->cap_properties, src->properties[i]) < 0)
            return -1;
    }
    for (i = 0; i < src->n_relations; i++) {
        if (list_add(&dst->relations, &dst->n_relations,
                     &dst->cap_relations, src->relations[i]) < 0)
            return -1;
    }
    return 0;
}

/* ---------------- base de conhecimento ---------------- */

int kb_init(KnowledgeBase *kb)
{
    if (!kb)
        return -1;
    kb->concepts = NULL;
    kb->n_concepts = 0;
    kb->cap_concepts = 0;
    return 0;
}

void kb_free(KnowledgeBase *kb)
{
    size_t i;
    if (!kb)
        return;
    for (i = 0; i < kb->n_concepts; i++)
        concept_free(&kb->concepts[i]);
    free(kb->concepts);
    kb_init(kb);
}

size_t kb_count(const KnowledgeBase *kb)
{
    return kb ? kb->n_concepts : 0;
}

const Concept *kb_get(const KnowledgeBase *kb, size_t idx)
{
    if (!kb || idx >= kb->n_concepts)
        return NULL;
    return &kb->concepts[idx];
}

Concept *kb_find(KnowledgeBase *kb, const char *name)
{
    size_t i;
    if (!kb || !name || !*name)
        return NULL;
    for (i = 0; i < kb->n_concepts; i++) {
        if (name_equal(kb->concepts[i].name, name))
            return &kb->concepts[i];
    }
    return NULL;
}

int kb_add(KnowledgeBase *kb, const Concept *c)
{
    Concept *old;
    size_t i;
    if (!kb || !c || !c->name || !*c->name)
        return -1;
    old = kb_find(kb, c->name);
    if (old) {
        /* Atualiza (mescla): campos presentes no novo substituem os
         * antigos; os ausentes são mantidos. */
        char *tmp;
        if (c->category) {
            tmp = dup_str(c->category);
            if (!tmp)
                return -1;
            free(old->category);
            old->category = tmp;
        }
        if (c->definition) {
            tmp = dup_str(c->definition);
            if (!tmp)
                return -1;
            free(old->definition);
            old->definition = tmp;
        }
        if (c->n_properties > 0) {
            list_free(old->properties, old->n_properties);
            old->properties = NULL;
            old->n_properties = 0;
            old->cap_properties = 0;
            for (i = 0; i < c->n_properties; i++) {
                if (list_add(&old->properties, &old->n_properties,
                             &old->cap_properties, c->properties[i]) < 0)
                    return -1;
            }
        }
        if (c->n_relations > 0) {
            list_free(old->relations, old->n_relations);
            old->relations = NULL;
            old->n_relations = 0;
            old->cap_relations = 0;
            for (i = 0; i < c->n_relations; i++) {
                if (list_add(&old->relations, &old->n_relations,
                             &old->cap_relations, c->relations[i]) < 0)
                    return -1;
            }
        }
        return 1;
    }
    if (kb->n_concepts == kb->cap_concepts) {
        size_t ncap = kb->cap_concepts ? kb->cap_concepts * 2 : 8;
        Concept *p = (Concept *)realloc(kb->concepts, ncap * sizeof(Concept));
        if (!p)
            return -1;
        kb->concepts = p;
        kb->cap_concepts = ncap;
    }
    if (concept_copy(&kb->concepts[kb->n_concepts], c) != 0) {
        concept_free(&kb->concepts[kb->n_concepts]);
        return -1;
    }
    kb->n_concepts++;
    return 0;
}

/* ---------------- parser do formato [CONCEITO] ---------------- */

/* Separa um valor de lista em itens e adiciona cada um aparado à
 * lista. Os itens são separados por ',' e o último por " e " (o
 * formato do plano: "Água, atmosfera e solo."). Um ponto final no
 * fim do valor é o ponto da frase, não parte do último item, e é
 * descartado. Retorna 0 ou -1. */
static int parse_list_value(char ***list, size_t *n, size_t *cap,
                            const char *value, size_t value_len)
{
    size_t len = value_len;
    size_t i = 0;
    char item[CONCEPT_MAX_FIELD];
    /* Tira espaços do fim e o ponto final da frase. */
    while (len > 0 && (value[len - 1] == ' ' || value[len - 1] == '\t'))
        len--;
    if (len > 0 && value[len - 1] == '.')
        len--;
    while (i < len) {
        size_t j = i;
        const char *start;
        size_t nlen;
        /* Acha o próximo separador: ',' ou " e " (espaço-e-espaço). */
        while (j < len) {
            if (value[j] == ',')
                break;
            if (value[j] == ' ' && j + 2 < len && value[j + 1] == 'e' &&
                value[j + 2] == ' ')
                break;
            j++;
        }
        trim_span(value + i, j - i, &start, &nlen);
        if (nlen > 0) {
            if (nlen >= sizeof(item))
                return -1;
            memcpy(item, start, nlen);
            item[nlen] = '\0';
            if (list_add(list, n, cap, item) < 0)
                return -1;
        }
        if (j < len && value[j] == ',')
            i = j + 1;
        else if (j < len)
            i = j + 3;  /* pula o " e " */
        else
            i = j;
    }
    return 0;
}

/* Aplica um campo (nome/valor) ao conceito em construção. O nome do
 * campo já vem aparado e em minúsculas em `field` (buffer). Retorna
 * 0 ou -1 (valor grande demais). Campos desconhecidos são
 * ignorados (retorna 0). */
static int apply_field(Concept *c, const char *field,
                       const char *value, size_t value_len)
{
    char buf[CONCEPT_MAX_FIELD];
    const char *start;
    size_t nlen;
    trim_span(value, value_len, &start, &nlen);
    if (nlen >= sizeof(buf))
        return -1;
    memcpy(buf, start, nlen);
    buf[nlen] = '\0';
    if (strcmp(field, "nome") == 0) {
        if (!*buf)
            return 0;
        free(c->name);
        c->name = dup_str(buf);
        return c->name ? 0 : -1;
    }
    if (strcmp(field, "categoria") == 0) {
        if (!*buf)
            return 0;
        free(c->category);
        c->category = dup_str(buf);
        return c->category ? 0 : -1;
    }
    if (strcmp(field, "definição") == 0 || strcmp(field, "definicao") == 0) {
        if (!*buf)
            return 0;
        free(c->definition);
        c->definition = dup_str(buf);
        return c->definition ? 0 : -1;
    }
    if (strcmp(field, "propriedades") == 0) {
        if (!*buf)
            return 0;
        return parse_list_value(&c->properties, &c->n_properties,
                                &c->cap_properties, buf, strlen(buf));
    }
    if (strcmp(field, "relações") == 0 || strcmp(field, "relacoes") == 0) {
        if (!*buf)
            return 0;
        return parse_list_value(&c->relations, &c->n_relations,
                                &c->cap_relations, buf, strlen(buf));
    }
    return 0;  /* campo desconhecido: ignora */
}

/* Finaliza o bloco atual: se tem Nome, adiciona/atualiza na base.
 * Retorna 1 se aproveitou, 0 se descartou (sem Nome), -1 em erro. */
static int finish_block(KnowledgeBase *kb, Concept *cur, int *in_block)
{
    int rc = 0;
    if (*in_block && cur->name && *cur->name) {
        rc = kb_add(kb, cur);
        if (rc < 0)
            rc = -1;
        else
            rc = 1;
    }
    concept_free(cur);
    concept_init(cur);
    *in_block = 0;
    return rc;
}

int kb_parse(KnowledgeBase *kb, const char *text)
{
    Concept cur;
    int in_block = 0;
    int count = 0;
    const char *p;
    if (!kb || !text)
        return -1;
    concept_init(&cur);
    p = text;
    while (*p) {
        const char *line_start = p;
        const char *line_end = strchr(p, '\n');
        size_t line_len;
        char line[CONCEPT_LINE_MAX];
        const char *tstart;
        size_t tlen;
        if (!line_end)
            line_end = p + strlen(p);
        line_len = (size_t)(line_end - line_start);
        p = *line_end ? line_end + 1 : line_end;
        if (line_len >= sizeof(line))
            continue;  /* linha grande demais: ignora */
        memcpy(line, line_start, line_len);
        line[line_len] = '\0';
        trim_span(line, line_len, &tstart, &tlen);
        if (tlen == 0)
            continue;  /* linha em branco */
        if (span_equals(tstart, tlen, "[CONCEITO]")) {
            int rc;
            if (in_block) {
                rc = finish_block(kb, &cur, &in_block);
                if (rc > 0)
                    count++;
                else if (rc < 0) {
                    concept_free(&cur);
                    return -1;
                }
            }
            in_block = 1;
            continue;
        }
        if (span_equals(tstart, tlen, "[/CONCEITO]")) {
            int rc;
            if (in_block) {
                rc = finish_block(kb, &cur, &in_block);
                if (rc > 0)
                    count++;
                else if (rc < 0) {
                    concept_free(&cur);
                    return -1;
                }
            }
            continue;
        }
        if (in_block) {
            const char *colon = NULL;
            size_t i;
            char field[64];
            for (i = 0; i < tlen; i++) {
                if (tstart[i] == ':') {
                    colon = tstart + i;
                    break;
                }
            }
            if (colon) {
                char *flower;
                size_t flen = (size_t)(colon - tstart);
                if (flen >= sizeof(field))
                    continue;
                memcpy(field, tstart, flen);
                field[flen] = '\0';
                flower = lower_dup(field);
                if (!flower) {
                    concept_free(&cur);
                    return -1;
                }
                /* Apara espaços do nome do campo (ex.: "Nome :"). */
                {
                    size_t a = 0, b = strlen(flower);
                    while (a < b && (flower[a] == ' ' || flower[a] == '\t'))
                        a++;
                    while (b > a && (flower[b - 1] == ' ' || flower[b - 1] == '\t'))
                        b--;
                    memmove(flower, flower + a, b - a);
                    flower[b - a] = '\0';
                }
                if (apply_field(&cur, flower, colon + 1,
                                tlen - (size_t)(colon + 1 - tstart)) != 0) {
                    free(flower);
                    concept_free(&cur);
                    return -1;
                }
                free(flower);
            }
            /* linha sem ':' dentro do bloco: ignora */
        }
        /* linhas fora dos blocos: ignora */
    }
    if (in_block) {
        int rc = finish_block(kb, &cur, &in_block);
        if (rc > 0)
            count++;
        else if (rc < 0) {
            concept_free(&cur);
            return -1;
        }
    }
    concept_free(&cur);
    return count;
}

int kb_load(KnowledgeBase *kb, const char *path)
{
    FILE *f;
    long len;
    size_t lido;
    char *buf;
    int rc;
    if (!kb || !path)
        return -1;
    f = fopen(path, "rb");
    if (!f)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    len = ftell(f);
    if (len < 0 || len > CONCEPT_FILE_MAX_BYTES) {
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
    rc = kb_parse(kb, buf);
    free(buf);
    return rc;
}

/* Escreve uma lista ("a, b e c") no arquivo. Retorna 0 ou -1. */
static int write_list(FILE *f, char **items, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (i > 0) {
            if (i == n - 1) {
                if (fputs(" e ", f) == EOF)
                    return -1;
            } else {
                if (fputs(", ", f) == EOF)
                    return -1;
            }
        }
        if (fputs(items[i], f) == EOF)
            return -1;
    }
    return 0;
}

int kb_save(const KnowledgeBase *kb, const char *path)
{
    FILE *f;
    size_t i;
    if (!kb || !path)
        return -1;
    f = fopen(path, "w");
    if (!f)
        return -1;
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *c = &kb->concepts[i];
        if (fprintf(f, "[CONCEITO]\n") < 0)
            goto fail;
        if (fprintf(f, "Nome: %s\n", c->name) < 0)
            goto fail;
        if (c->category && fprintf(f, "Categoria: %s\n", c->category) < 0)
            goto fail;
        if (c->definition && fprintf(f, "Definição: %s\n", c->definition) < 0)
            goto fail;
        if (c->n_properties > 0) {
            if (fputs("Propriedades: ", f) == EOF)
                goto fail;
            if (write_list(f, c->properties, c->n_properties) != 0)
                goto fail;
            if (fputc('\n', f) == EOF)
                goto fail;
        }
        if (c->n_relations > 0) {
            if (fputs("Relações: ", f) == EOF)
                goto fail;
            if (write_list(f, c->relations, c->n_relations) != 0)
                goto fail;
            if (fputc('\n', f) == EOF)
                goto fail;
        }
        if (fprintf(f, "[/CONCEITO]\n\n") < 0)
            goto fail;
    }
    if (fclose(f) != 0)
        return -1;
    return 0;
fail:
    fclose(f);
    return -1;
}

/* ---------------- relações ---------------- */

int kb_add_relation(KnowledgeBase *kb, const char *from, const char *to)
{
    Concept *c;
    if (!kb || !from || !*from || !to || !*to)
        return -1;
    c = kb_find(kb, from);
    if (!c)
        return -1;
    return list_add(&c->relations, &c->n_relations, &c->cap_relations, to);
}

size_t kb_related(const KnowledgeBase *kb, const char *name,
                  const Concept **out, size_t max_out)
{
    const Concept *c;
    size_t i, found = 0;
    if (!kb || !name || !out || max_out == 0)
        return 0;
    c = kb_find((KnowledgeBase *)kb, name);
    if (!c)
        return 0;
    for (i = 0; i < c->n_relations && found < max_out; i++) {
        const Concept *t = kb_find((KnowledgeBase *)kb, c->relations[i]);
        if (t)
            out[found++] = t;
    }
    return found;
}

size_t kb_related_to(const KnowledgeBase *kb, const char *name,
                     const Concept **out, size_t max_out)
{
    size_t i, j, found = 0;
    if (!kb || !name || !out || max_out == 0)
        return 0;
    for (i = 0; i < kb->n_concepts && found < max_out; i++) {
        const Concept *c = &kb->concepts[i];
        if (name_equal(c->name, name))
            continue;  /* não conta a si mesmo */
        for (j = 0; j < c->n_relations; j++) {
            if (name_equal(c->relations[j], name)) {
                out[found++] = c;
                break;
            }
        }
    }
    return found;
}

/* ---------------- busca ---------------- */

size_t kb_search(const KnowledgeBase *kb, const char *word,
                 const Concept **out, size_t max_out)
{
    size_t i, j, found = 0;
    if (!kb || !word || !*word || !out || max_out == 0)
        return 0;
    for (i = 0; i < kb->n_concepts && found < max_out; i++) {
        const Concept *c = &kb->concepts[i];
        int hit = 0;
        if (lower_contains(c->name, word))
            hit = 1;
        else if (c->definition && lower_contains(c->definition, word))
            hit = 1;
        else {
            for (j = 0; j < c->n_properties; j++) {
                if (lower_contains(c->properties[j], word)) {
                    hit = 1;
                    break;
                }
            }
        }
        if (hit)
            out[found++] = c;
    }
    return found;
}

/* ---------------- frases de treino ---------------- */

/* Junta uma lista com ", " e " e " ("a", "a e b", "a, b e c").
 * Devolve quantos bytes escreveu (sem o '\0') ou -1 se não couber. */
static int join_list(char *dst, size_t dst_size, char **items, size_t n)
{
    size_t pos = 0, i;
    for (i = 0; i < n; i++) {
        const char *sep = "";
        size_t slen, ilen;
        if (i > 0)
            sep = (i == n - 1) ? " e " : ", ";
        slen = strlen(sep);
        ilen = strlen(items[i]);
        if (pos + slen + ilen + 1 > dst_size)
            return -1;
        memcpy(dst + pos, sep, slen);
        pos += slen;
        memcpy(dst + pos, items[i], ilen);
        pos += ilen;
    }
    dst[pos] = '\0';
    return (int)pos;
}

/* Adiciona uma frase ao buffer crescente (com '\n' no fim).
 * Retorna 0 ou -1 (sem memória). */
static int append_sentence(char **buf, size_t *len, size_t *cap,
                           const char *sentence)
{
    size_t slen = strlen(sentence);
    size_t need = *len + slen + 2;  /* frase + '\n' + '\0' */
    if (need > *cap) {
        size_t ncap = *cap ? *cap * 2 : 1024;
        char *p;
        while (ncap < need)
            ncap *= 2;
        p = (char *)realloc(*buf, ncap);
        if (!p)
            return -1;
        *buf = p;
        *cap = ncap;
    }
    memcpy(*buf + *len, sentence, slen);
    *len += slen;
    (*buf)[*len] = '\n';
    (*len)++;
    (*buf)[*len] = '\0';
    return 0;
}

size_t kb_training_sentence_count(const KnowledgeBase *kb)
{
    size_t i, count = 0;
    if (!kb)
        return 0;
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *c = &kb->concepts[i];
        if (c->definition)
            count++;
        if (c->category)
            count++;
        if (c->n_properties > 0)
            count++;
        if (c->n_relations > 0)
            count++;
    }
    return count;
}

char *kb_training_text(const KnowledgeBase *kb)
{
    char *buf = NULL;
    size_t len = 0, cap = 0;
    size_t i;
    if (!kb || kb->n_concepts == 0)
        return NULL;
    for (i = 0; i < kb->n_concepts; i++) {
        const Concept *c = &kb->concepts[i];
        char sentence[CONCEPT_MAX_FIELD * 2 + 128];
        char joined[CONCEPT_MAX_FIELD * 2];
        size_t slen;
        if (c->definition) {
            snprintf(sentence, sizeof(sentence), "%s", c->definition);
            slen = strlen(sentence);
            if (slen > 0 && sentence[slen - 1] != '.' &&
                sentence[slen - 1] != '?' && sentence[slen - 1] != '!') {
                if (slen + 1 < sizeof(sentence)) {
                    sentence[slen] = '.';
                    sentence[slen + 1] = '\0';
                }
            }
            if (append_sentence(&buf, &len, &cap, sentence) != 0)
                goto fail;
        }
        if (c->category) {
            snprintf(sentence, sizeof(sentence),
                     "A categoria de %s é %s.", c->name, c->category);
            if (append_sentence(&buf, &len, &cap, sentence) != 0)
                goto fail;
        }
        if (c->n_properties > 0) {
            if (join_list(joined, sizeof(joined),
                          c->properties, c->n_properties) < 0)
                goto fail;
            snprintf(sentence, sizeof(sentence), "%s tem %s.",
                     c->name, joined);
            if (append_sentence(&buf, &len, &cap, sentence) != 0)
                goto fail;
        }
        if (c->n_relations > 0) {
            if (join_list(joined, sizeof(joined),
                          c->relations, c->n_relations) < 0)
                goto fail;
            snprintf(sentence, sizeof(sentence),
                     "%s se relaciona com %s.", c->name, joined);
            if (append_sentence(&buf, &len, &cap, sentence) != 0)
                goto fail;
        }
    }
    if (!buf)
        return NULL;
    return buf;
fail:
    free(buf);
    return NULL;
}

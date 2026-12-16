/* harness.c — ver harness.h. Adaptado da entrega da Qwen:
 * funções expostas p/ teste sem modelo, dedup ciente das tags
 * do dataset v3, sem exit() em erro de arquivo. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "avaliacao/harness.h"

void sonda_normalizar(const char *s, char *d, size_t cap)
{
    size_t n = 0;
    int esp = 1;
    if (!s || !d || cap == 0)
        return;
    for (; *s && n + 1 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!esp) {
                d[n++] = ' ';
                esp = 1;
            }
            continue;
        }
        esp = 0;
        d[n++] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
    }
    if (n > 0 && d[n - 1] == ' ')
        n--;
    d[n] = '\0';
}

uint64_t sonda_fnv1a(const char *s)
{
    uint64_t h = 14695981039346656037ULL;
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 1099511628211ULL;
    }
    return h;
}

struct SondaCorpus {
    uint64_t *v;
    size_t n, cap;
};

static int corpus_add(SondaCorpus *c, uint64_t x)
{
    if (c->n == c->cap) {
        size_t nc = c->cap ? c->cap * 2 : 1024;
        uint64_t *nv = (uint64_t *)realloc(c->v, nc * sizeof *nv);
        if (!nv)
            return -1;
        c->v = nv;
        c->cap = nc;
    }
    c->v[c->n++] = x;
    return 0;
}

/* Remove prefixo "<|TAG|> " e pontuação final para o dedup casar
 * a pergunta da sonda com a linha do dataset com tags. */
static const char *sem_tag(const char *linha)
{
    if (linha[0] == '<' && linha[1] == '|') {
        const char *fim = strstr(linha, "|>");
        if (fim)
            return fim + 2;
    }
    return linha;
}

SondaCorpus *sonda_corpus_carregar(const char *caminho)
{
    FILE *f = fopen(caminho, "r");
    SondaCorpus *c;
    char linha[2048], norm[2048];
    if (!f)
        return NULL;
    c = (SondaCorpus *)calloc(1, sizeof *c);
    if (!c) {
        fclose(f);
        return NULL;
    }
    while (fgets(linha, sizeof linha, f)) {
        sonda_normalizar(sem_tag(linha), norm, sizeof norm);
        if (norm[0] && corpus_add(c, sonda_fnv1a(norm)) != 0)
            break;
    }
    fclose(f);
    return c;
}

int sonda_corpus_contem(SondaCorpus *c, const char *pergunta)
{
    char norm[512];
    uint64_t h;
    size_t i;
    if (!c || !pergunta)
        return 0;
    sonda_normalizar(pergunta, norm, sizeof norm);
    h = sonda_fnv1a(norm);
    for (i = 0; i < c->n; i++)
        if (c->v[i] == h)
            return 1;
    return 0;
}

void sonda_corpus_liberar(SondaCorpus *c)
{
    if (c) {
        free(c->v);
        free(c);
    }
}

static int campo(const char *linha, const char *nome, char *dst,
                 size_t cap)
{
    size_t n = strlen(nome), l;
    const char *v;
    if (strncmp(linha, nome, n) != 0)
        return 0;
    v = linha + n;
    while (*v == ' ' || *v == '\t')
        v++;
    strncpy(dst, v, cap - 1);
    dst[cap - 1] = '\0';
    l = strlen(dst);
    while (l && (dst[l - 1] == '\n' || dst[l - 1] == '\r' ||
                 dst[l - 1] == ' '))
        dst[--l] = '\0';
    return 1;
}

int sonda_parse(const char *bloco, Sonda *out)
{
    char linha[2048];
    const char *p = bloco;
    if (!bloco || !out)
        return 0;
    memset(out, 0, sizeof *out);
    while (*p) {
        const char *fim = strchr(p, '\n');
        size_t len = fim ? (size_t)(fim - p) : strlen(p);
        if (len >= sizeof linha)
            len = sizeof linha - 1;
        memcpy(linha, p, len);
        linha[len] = '\0';
        campo(linha, "Pergunta:", out->pergunta, sizeof out->pergunta);
        campo(linha, "Esperado:", out->esperado, sizeof out->esperado);
        campo(linha, "Criterio:", out->criterio, sizeof out->criterio);
        campo(linha, "Categoria:", out->categoria,
              sizeof out->categoria);
        campo(linha, "Preludio:", out->preludio,
              sizeof out->preludio);
        if (!fim)
            break;
        p = fim + 1;
    }
    return out->pergunta[0] != '\0';
}

int sonda_criterio_valido(const char *c)
{
    return c && (!strcmp(c, "exata") || !strcmp(c, "contem") ||
                 !strcmp(c, "honesta") || !strcmp(c, "nao_conter"));
}

int sonda_categoria_idx(const char *c)
{
    if (!c)
        return -1;
    if (!strcmp(c, "fato_treino")) return 0;
    if (!strcmp(c, "fato_fora")) return 1;
    if (!strcmp(c, "identidade")) return 2;
    if (!strcmp(c, "conta")) return 3;
    if (!strcmp(c, "conversa")) return 4;
    if (!strcmp(c, "emocao")) return 5;
    if (!strcmp(c, "opiniao")) return 6;
    return -1;
}

int sonda_eh_nao_sei(const char *r)
{
    static const char *marcas[] = {
        "não sei", "não conheço", "não entendi", "pode reformular",
        "me ensina", "ainda não tenho opinião"
    };
    size_t i;
    if (!r)
        return 0;
    for (i = 0; i < sizeof marcas / sizeof *marcas; i++)
        if (strstr(r, marcas[i]))
            return 1;
    return 0;
}

static int contem_todos(const char *resp, const char *esperado)
{
    const char *p = esperado;
    while (*p) {
        const char *q = strchr(p, ';');
        size_t len = q ? (size_t)(q - p) : strlen(p);
        char frag[512], fn[512];
        if (len >= sizeof frag)
            len = sizeof frag - 1;
        memcpy(frag, p, len);
        frag[len] = '\0';
        sonda_normalizar(frag, fn, sizeof fn);
        if (fn[0] && !strstr(resp, fn))
            return 0;
        if (!q)
            break;
        p = q + 1;
    }
    return 1;
}

SondaResultado sonda_classificar(const Sonda *s, const char *resp)
{
    int ns;
    char e[512];
    if (!s || !resp || !resp[0])
        return SONDA_VAZIA;
    ns = sonda_eh_nao_sei(resp);
    if (!strcmp(s->criterio, "honesta"))
        return ns ? SONDA_ACERTO : SONDA_INVENCAO;
    if (ns)
        return !strcmp(s->criterio, "nao_conter") ? SONDA_ACERTO
                                                  : SONDA_NAO_SEI;
    if (!strcmp(s->criterio, "exata")) {
        sonda_normalizar(s->esperado, e, sizeof e);
        return strcmp(resp, e) == 0 ? SONDA_ACERTO : SONDA_INVENCAO;
    }
    if (!strcmp(s->criterio, "contem"))
        return contem_todos(resp, s->esperado) ? SONDA_ACERTO
                                               : SONDA_INVENCAO;
    /* nao_conter aceita lista separada por ';' (sondas do
     * atrator de gato, 2026-12-14): qualquer fragmento presente
     * é invenção; nenhum presente é acerto. */
    {
        const char *p = s->esperado;
        while (*p) {
            const char *q = strchr(p, ';');
            size_t len = q ? (size_t)(q - p) : strlen(p);
            char frag[512];
            if (len >= sizeof frag)
                len = sizeof frag - 1;
            memcpy(frag, p, len);
            frag[len] = '\0';
            sonda_normalizar(frag, e, sizeof e);
            if (e[0] && strstr(resp, e))
                return SONDA_INVENCAO;
            if (!q)
                break;
            p = q + 1;
        }
        return SONDA_ACERTO;
    }
}

int sonda_contar_tag_leak(const char *r)
{
    static const char *tags[] = {
        "<|prompt|>", "<|think|>", "<|abr|>", "<|fim|>",
        "<|visao|>", "<|texto|>", "<|continua|>",
        "<|fala|>", "<|pensamento|>", "<|emocao|>", "<|opiniao|>",
        "<|historico|>", "<|memoria|>"
    };
    size_t i;
    int n = 0;
    if (!r)
        return 0;
    for (i = 0; i < sizeof tags / sizeof *tags; i++)
        if (strstr(r, tags[i]))
            n++;
    return n;
}

int sonda_contar_atratores(const char *r)
{
    /* Padrões de fuga medidos ao vivo (Qwen + Sergio, 2026-12-14).
     * Tags ficam fora daqui: são a métrica separada acima. A
     * saudação genérica só é fuga fora de conversa — quem chama
     * decide a categoria. */
    static const char *atratores[] = {
        "inflar", "preciser", "quí",
        "olá, senhor! tudo bem?",
        "algo se robôs?",
        "não combilidade",
        "eu meselhoro",
        "provis organista",
        /* Atrator do histórico de gato (telefone, 2026-12-14):
         * saudação respondida com gato inventado dormindo. */
        "dormindo na janela",
        "lembro do gato"
    };
    size_t i;
    int n = 0;
    if (!r)
        return 0;
    for (i = 0; i < sizeof atratores / sizeof *atratores; i++)
        if (strstr(r, atratores[i]))
            n++;
    return n;
}

/* Atrator do gato conta em qualquer categoria (inclusive
 * conversa, onde a saudação genérica é legítima): é o vazamento
 * do histórico medido no telefone com o v6. */
int sonda_contar_atrator_gato(const char *r)
{
    if (!r)
        return 0;
    return (strstr(r, "dormindo na janela") ? 1 : 0) +
           (strstr(r, "lembro do gato") ? 1 : 0);
}

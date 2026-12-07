/* ABR — Artificial Brain Runtime
 * memory/memory.c — Sistema de memória (PLANO.md §10, etapa 9)
 *
 * Seis tipos de memória (ver MODELO.md §15): sensorial (estímulos
 * recentes com TTL), curto prazo (temporário, consolida com uso),
 * longo prazo (conhecimentos consolidados), associativa (ligações
 * "A lembra B" com força), episódica (experiências em ordem) e
 * contextual (a atividade atual). Persistência em texto versionado
 * (só longo prazo, episódios e associações).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "memory/memory.h"

#define MEM_FILE_HEADER "[MEMORIA ABR 1]"

/* ---------------- utilitários de texto ---------------- */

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
static int text_equal(const char *a, const char *b)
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

/* 1 se `needle` aparece em `hay` (substring, sem diferenciar
 * maiúsculas/minúsculas e acentos). */
static int lower_contains(const char *hay, const char *needle)
{
    char *lh, *ln;
    int found;
    if (!hay || !needle)
        return 0;
    lh = lower_dup(hay);
    ln = lower_dup(needle);
    if (!lh || !ln) {
        free(lh);
        free(ln);
        return 0;
    }
    found = strstr(lh, ln) != NULL;
    free(lh);
    free(ln);
    return found;
}

/* Limpa um texto para guardar: troca '\n', '\r' e '|' por espaço
 * (o formato de arquivo usa '|' como separador e uma linha por
 * item), apara os espaços das pontas e trunca em MEM_TEXT_MAX
 * bytes. Retorna cópia alocada ou NULL (texto NULL ou vazio depois
 * da limpeza). */
static char *clean_text(const char *s)
{
    size_t i, len, a, b;
    char *out;
    if (!s)
        return NULL;
    len = strlen(s);
    if (len > MEM_TEXT_MAX)
        len = MEM_TEXT_MAX;
    out = (char *)malloc(len + 1);
    if (!out)
        return NULL;
    for (i = 0; i < len; i++) {
        char c = s[i];
        if (c == '\n' || c == '\r' || c == '|')
            c = ' ';
        out[i] = c;
    }
    out[len] = '\0';
    /* Apara as pontas. */
    a = 0;
    b = len;
    while (a < b && out[a] == ' ')
        a++;
    while (b > a && out[b - 1] == ' ')
        b--;
    if (a > 0)
        memmove(out, out + a, b - a);
    out[b - a] = '\0';
    if (out[0] == '\0') {
        free(out);
        return NULL;
    }
    return out;
}

/* ---------------- itens ---------------- */

static void item_free(MemItem *it)
{
    free(it->text);
    it->text = NULL;
    it->tick = 0;
    it->uses = 0;
}

/* Procura um item com o mesmo texto (dobra) num vetor. Retorna o
 * índice ou -1. */
static long find_item(MemItem *items, size_t n, const char *text)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (text_equal(items[i].text, text))
            return (long)i;
    }
    return -1;
}

/* Adiciona um item a um vetor com capacidade `cap` (ou conta como
 * uso se o texto já existe). Quando cheio, o item mais antigo sai.
 * `tick` é o tick do registro; `uses_inicial` é o uso inicial de
 * um item novo. Retorna 0 se é novo, 1 se já existia, -1 em erro. */
static int add_item(MemItem *items, size_t *n, size_t cap,
                    const char *text, uint64_t tick, uint64_t uses_inicial)
{
    char *clean;
    long idx;
    if (!text)
        return -1;
    clean = clean_text(text);
    if (!clean)
        return -1;
    idx = find_item(items, *n, clean);
    if (idx >= 0) {
        items[idx].uses++;
        free(clean);
        return 1;
    }
    if (*n >= cap) {
        /* Cheio: o mais antigo sai (desloca tudo uma posição). */
        item_free(&items[0]);
        memmove(&items[0], &items[1], (*n - 1) * sizeof(MemItem));
        (*n)--;
    }
    items[*n].text = clean;
    items[*n].tick = tick;
    items[*n].uses = uses_inicial;
    (*n)++;
    return 0;
}

/* ---------------- ciclo de vida ---------------- */

int mem_init(Memory *m)
{
    if (!m)
        return -1;
    memset(m, 0, sizeof(*m));
    return 0;
}

void mem_free(Memory *m)
{
    size_t i;
    if (!m)
        return;
    for (i = 0; i < m->n_sensorial; i++)
        item_free(&m->sensorial[i]);
    for (i = 0; i < m->n_short; i++)
        item_free(&m->short_term[i]);
    for (i = 0; i < m->n_long; i++)
        item_free(&m->long_term[i]);
    for (i = 0; i < m->n_assocs; i++) {
        free(m->assocs[i].from);
        free(m->assocs[i].to);
    }
    for (i = 0; i < m->n_episodes; i++)
        free(m->episodes[i].text);
    free(m->context);
    memset(m, 0, sizeof(*m));
}

void mem_tick(Memory *m)
{
    size_t i = 0;
    if (!m)
        return;
    m->tick++;
    /* Expira os estímulos com mais de MEM_SENSORIAL_TTL ticks. */
    while (i < m->n_sensorial) {
        if (m->tick - m->sensorial[i].tick > MEM_SENSORIAL_TTL) {
            item_free(&m->sensorial[i]);
            memmove(&m->sensorial[i], &m->sensorial[i + 1],
                    (m->n_sensorial - i - 1) * sizeof(MemItem));
            m->n_sensorial--;
        } else {
            i++;
        }
    }
}

int mem_stimulus(Memory *m, const char *text)
{
    int rc;
    if (!m)
        return -1;
    rc = add_item(m->sensorial, &m->n_sensorial, MEM_SENSORIAL_MAX,
                  text, m->tick, 1);
    return rc < 0 ? -1 : 0;
}

int mem_remember(Memory *m, const char *text)
{
    int rc;
    if (!m)
        return -1;
    rc = add_item(m->short_term, &m->n_short, MEM_SHORT_MAX,
                  text, m->tick, 1);
    return rc < 0 ? -1 : 0;
}

size_t mem_recall(Memory *m, const char *word,
                  const MemItem **out, size_t max_out)
{
    size_t i, n = 0;
    if (!m || !word || word[0] == '\0' || !out || max_out == 0)
        return 0;
    for (i = 0; i < m->n_short && n < max_out; i++) {
        if (lower_contains(m->short_term[i].text, word)) {
            m->short_term[i].uses++;
            out[n++] = &m->short_term[i];
        }
    }
    for (i = 0; i < m->n_long && n < max_out; i++) {
        if (lower_contains(m->long_term[i].text, word)) {
            m->long_term[i].uses++;
            out[n++] = &m->long_term[i];
        }
    }
    return n;
}

int mem_associate(Memory *m, const char *from, const char *to)
{
    char *cfrom, *cto;
    size_t i;
    if (!m)
        return -1;
    cfrom = clean_text(from);
    cto = clean_text(to);
    if (!cfrom || !cto) {
        free(cfrom);
        free(cto);
        return -1;
    }
    for (i = 0; i < m->n_assocs; i++) {
        if (text_equal(m->assocs[i].from, cfrom) &&
            text_equal(m->assocs[i].to, cto)) {
            m->assocs[i].strength += 1.0;
            free(cfrom);
            free(cto);
            return 1;
        }
    }
    if (m->n_assocs >= MEM_ASSOC_MAX) {
        free(cfrom);
        free(cto);
        return -1;
    }
    m->assocs[m->n_assocs].from = cfrom;
    m->assocs[m->n_assocs].to = cto;
    m->assocs[m->n_assocs].strength = 1.0;
    m->n_assocs++;
    return 0;
}

size_t mem_recall_assoc(Memory *m, const char *key,
                        const MemAssoc **out, size_t max_out)
{
    /* Índices dos que batem, ordenados por força (maior primeiro).
     * Seleção simples: poucos itens (no máximo MEM_ASSOC_MAX). */
    size_t idx[MEM_ASSOC_MAX];
    size_t n = 0, i, j, k;
    if (!m || !key || key[0] == '\0' || !out || max_out == 0)
        return 0;
    for (i = 0; i < m->n_assocs; i++) {
        if (text_equal(m->assocs[i].from, key))
            idx[n++] = i;
    }
    for (i = 0; i < n; i++) {
        size_t best = i;
        for (j = i + 1; j < n; j++) {
            if (m->assocs[idx[j]].strength > m->assocs[idx[best]].strength)
                best = j;
        }
        if (best != i) {
            size_t tmp = idx[i];
            idx[i] = idx[best];
            idx[best] = tmp;
        }
    }
    for (k = 0; k < n && k < max_out; k++)
        out[k] = &m->assocs[idx[k]];
    return k;
}

int mem_episode(Memory *m, const char *text)
{
    char *clean;
    if (!m)
        return -1;
    clean = clean_text(text);
    if (!clean)
        return -1;
    if (m->n_episodes >= MEM_EPISODE_MAX) {
        /* Cheio: o episódio mais antigo sai. */
        free(m->episodes[0].text);
        memmove(&m->episodes[0], &m->episodes[1],
                (m->n_episodes - 1) * sizeof(MemEpisode));
        m->n_episodes--;
    }
    m->episodes[m->n_episodes].tick = m->tick;
    m->episodes[m->n_episodes].text = clean;
    m->n_episodes++;
    return 0;
}

int mem_set_context(Memory *m, const char *text)
{
    char *clean;
    if (!m)
        return -1;
    free(m->context);
    m->context = NULL;
    if (!text)
        return 0;
    clean = clean_text(text);
    if (!clean)
        return -1;
    m->context = clean;
    return 0;
}

const char *mem_context(const Memory *m)
{
    if (!m)
        return NULL;
    return m->context;
}

int mem_consolidate(Memory *m)
{
    size_t i;
    int n = 0;
    if (!m)
        return -1;
    for (i = 0; i < m->n_short; i++) {
        if (m->short_term[i].uses >= MEM_CONSOLIDATE_USES) {
            /* Idempotente: se já está no longo prazo, não conta
             * como uso nem consolida de novo. */
            if (find_item(m->long_term, m->n_long,
                          m->short_term[i].text) >= 0)
                continue;
            if (add_item(m->long_term, &m->n_long, MEM_LONG_MAX,
                         m->short_term[i].text, m->tick,
                         m->short_term[i].uses) == 0)
                n++;
        }
    }
    return n;
}

void mem_new_activity(Memory *m)
{
    size_t i;
    if (!m)
        return;
    for (i = 0; i < m->n_sensorial; i++)
        item_free(&m->sensorial[i]);
    m->n_sensorial = 0;
    for (i = 0; i < m->n_short; i++)
        item_free(&m->short_term[i]);
    m->n_short = 0;
    free(m->context);
    m->context = NULL;
    /* Longo prazo, associações e episódios ficam. */
}

int mem_import_kb(Memory *m, const KnowledgeBase *kb)
{
    size_t i, j;
    int n = 0;
    if (!m || !kb)
        return -1;
    for (i = 0; i < kb_count(kb); i++) {
        const Concept *c = kb_get(kb, i);
        char fato[MEM_TEXT_MAX + 64];
        if (!c || !c->name)
            continue;
        /* Fato: "Nome: definição" (ou "Nome (Categoria)" sem definição). */
        if (c->definition)
            snprintf(fato, sizeof(fato), "%s: %s", c->name, c->definition);
        else if (c->category)
            snprintf(fato, sizeof(fato), "%s (%s)", c->name, c->category);
        else
            snprintf(fato, sizeof(fato), "%s", c->name);
        if (add_item(m->long_term, &m->n_long, MEM_LONG_MAX,
                     fato, m->tick, 1) < 0)
            return -1;
        for (j = 0; j < c->n_relations; j++) {
            if (mem_associate(m, c->name, c->relations[j]) < 0)
                return -1;
        }
        n++;
    }
    return n;
}

size_t mem_count(const Memory *m, MemKind kind)
{
    if (!m)
        return 0;
    switch (kind) {
    case MEM_SENSORIAL:
        return m->n_sensorial;
    case MEM_CURTO_PRAZO:
        return m->n_short;
    case MEM_LONGO_PRAZO:
        return m->n_long;
    case MEM_ASSOCIATIVA:
        return m->n_assocs;
    case MEM_EPISODICA:
        return m->n_episodes;
    case MEM_CONTEXTUAL:
        return m->context ? 1 : 0;
    }
    return 0;
}

const MemItem *mem_get(const Memory *m, MemKind kind, size_t idx)
{
    if (!m)
        return NULL;
    switch (kind) {
    case MEM_SENSORIAL:
        return idx < m->n_sensorial ? &m->sensorial[idx] : NULL;
    case MEM_CURTO_PRAZO:
        return idx < m->n_short ? &m->short_term[idx] : NULL;
    case MEM_LONGO_PRAZO:
        return idx < m->n_long ? &m->long_term[idx] : NULL;
    default:
        return NULL;
    }
}

const MemAssoc *mem_assoc_get(const Memory *m, size_t idx)
{
    if (!m)
        return NULL;
    return idx < m->n_assocs ? &m->assocs[idx] : NULL;
}

const MemEpisode *mem_episode_get(const Memory *m, size_t idx)
{
    if (!m)
        return NULL;
    return idx < m->n_episodes ? &m->episodes[idx] : NULL;
}

/* ---------------- persistência ---------------- */

/* Lê um arquivo inteiro (até MEM_FILE_MAX_BYTES). Retorna o buffer
 * alocado (com '\0' no fim) ou NULL. */
static char *ler_arquivo_mem(const char *path, long *out_len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long len;
    size_t lido;

    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len < 0 || len > MEM_FILE_MAX_BYTES) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (char *)malloc((size_t)len + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    lido = fread(buf, 1, (size_t)len, f);
    fclose(f);
    if ((long)lido != len) {
        free(buf);
        return NULL;
    }
    buf[len] = '\0';
    if (out_len)
        *out_len = len;
    return buf;
}

int mem_save(const Memory *m, const char *path)
{
    FILE *f;
    size_t i;
    if (!m || !path)
        return -1;
    f = fopen(path, "w");
    if (!f)
        return -1;
    fprintf(f, "%s\n", MEM_FILE_HEADER);
    fprintf(f, "[LONGO]\n");
    for (i = 0; i < m->n_long; i++)
        fprintf(f, "%s | %llu\n", m->long_term[i].text,
                (unsigned long long)m->long_term[i].uses);
    fprintf(f, "[/LONGO]\n");
    fprintf(f, "[EPISODIO]\n");
    for (i = 0; i < m->n_episodes; i++)
        fprintf(f, "%llu | %s\n",
                (unsigned long long)m->episodes[i].tick,
                m->episodes[i].text);
    fprintf(f, "[/EPISODIO]\n");
    fprintf(f, "[ASSOCIACAO]\n");
    for (i = 0; i < m->n_assocs; i++)
        fprintf(f, "%s | %s | %.4f\n", m->assocs[i].from,
                m->assocs[i].to, m->assocs[i].strength);
    fprintf(f, "[/ASSOCIACAO]\n");
    if (fclose(f) != 0)
        return -1;
    return 0;
}

/* Divide uma linha "a | b" (ou "a | b | c") nos separadores " | ".
 * Escreve os campos em out[] (no máximo max_campos) e retorna
 * quantos encontrou. A linha é modificada no lugar. */
static int split_pipe(char *linha, char **out, int max_campos)
{
    int n = 0;
    char *p = linha;
    while (n < max_campos) {
        char *sep = strstr(p, " | ");
        out[n++] = p;
        if (!sep)
            break;
        *sep = '\0';
        p = sep + 3;
    }
    return n;
}

int mem_load(Memory *m, const char *path)
{
    char *texto, *linha;
    int secao = 0; /* 0 = nenhuma, 1 = longo, 2 = episódio, 3 = associação */
    int viu_cabecalho = 0;
    if (!m || !path)
        return -1;
    texto = ler_arquivo_mem(path, NULL);
    if (!texto)
        return -1;
    /* Divide o texto em linhas à mão (strtok_r é POSIX, não C11
     * estrito — o projeto compila com -std=c11). */
    linha = texto;
    while (linha) {
        char *prox = strchr(linha, '\n');
        if (prox)
            *prox = '\0';
        /* Tira o '\r' do fim (arquivo com CRLF). */
        size_t len = strlen(linha);
        if (len > 0 && linha[len - 1] == '\r')
            linha[len - 1] = '\0';
        if (strcmp(linha, MEM_FILE_HEADER) == 0) {
            viu_cabecalho = 1;
        } else if (strcmp(linha, "[LONGO]") == 0) {
            secao = 1;
        } else if (strcmp(linha, "[/LONGO]") == 0) {
            secao = 0;
        } else if (strcmp(linha, "[EPISODIO]") == 0) {
            secao = 2;
        } else if (strcmp(linha, "[/EPISODIO]") == 0) {
            secao = 0;
        } else if (strcmp(linha, "[ASSOCIACAO]") == 0) {
            secao = 3;
        } else if (strcmp(linha, "[/ASSOCIACAO]") == 0) {
            secao = 0;
        } else if (secao == 1 && linha[0] != '\0') {
            char *campos[2];
            if (split_pipe(linha, campos, 2) == 2) {
                unsigned long long usos = 1;
                sscanf(campos[1], "%llu", &usos);
                add_item(m->long_term, &m->n_long, MEM_LONG_MAX,
                         campos[0], m->tick, usos);
            }
        } else if (secao == 2 && linha[0] != '\0') {
            char *campos[2];
            if (split_pipe(linha, campos, 2) == 2) {
                unsigned long long tick = 0;
                char *clean;
                sscanf(campos[0], "%llu", &tick);
                clean = clean_text(campos[1]);
                if (clean) {
                    if (m->n_episodes >= MEM_EPISODE_MAX) {
                        free(m->episodes[0].text);
                        memmove(&m->episodes[0], &m->episodes[1],
                                (m->n_episodes - 1) * sizeof(MemEpisode));
                        m->n_episodes--;
                    }
                    m->episodes[m->n_episodes].tick = tick;
                    m->episodes[m->n_episodes].text = clean;
                    m->n_episodes++;
                    if (tick > m->tick)
                        m->tick = tick;
                }
            }
        } else if (secao == 3 && linha[0] != '\0') {
            char *campos[3];
            if (split_pipe(linha, campos, 3) == 3) {
                double forca = 1.0;
                char *cfrom, *cto;
                size_t i;
                int existe = 0;
                sscanf(campos[2], "%lf", &forca);
                cfrom = clean_text(campos[0]);
                cto = clean_text(campos[1]);
                if (cfrom && cto) {
                    for (i = 0; i < m->n_assocs; i++) {
                        if (text_equal(m->assocs[i].from, cfrom) &&
                            text_equal(m->assocs[i].to, cto)) {
                            m->assocs[i].strength = forca;
                            existe = 1;
                            break;
                        }
                    }
                    if (!existe && m->n_assocs < MEM_ASSOC_MAX) {
                        m->assocs[m->n_assocs].from = cfrom;
                        m->assocs[m->n_assocs].to = cto;
                        m->assocs[m->n_assocs].strength = forca;
                        m->n_assocs++;
                        cfrom = NULL;
                        cto = NULL;
                    }
                }
                free(cfrom);
                free(cto);
            }
        }
        if (prox)
            linha = prox + 1;
        else
            linha = NULL;
    }
    free(texto);
    if (!viu_cabecalho)
        return -1;
    return 0;
}

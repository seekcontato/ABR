/* ABR — cognition/preferencia.c: ver preferencia.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cognition/preferencia.h"

static double clamp(double v, double lo, double hi)
{
    if (!(v >= lo))
        return lo;
    if (v > hi)
        return hi;
    return v;
}

/* Minúsculas ASCII + acentuadas (mesma regra do tokenizador). */
static void dobrar(char *s)
{
    size_t i, len = strlen(s);
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < len) {
            unsigned char c2 = (unsigned char)s[i + 1];
            if (c2 >= 0x80 && c2 <= 0x9E && c2 != 0x97) {
                s[i + 1] = (char)(c2 + 0x20);
                i++;
                continue;
            }
        }
        if (c >= 'A' && c <= 'Z')
            s[i] = (char)(c - 'A' + 'a');
    }
}

static uint64_t fnv64(const char *s)
{
    uint64_t h = 14695981039346656037ULL;
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 1099511628211ULL;
    }
    return h;
}

void pref_init(Preferencias *p)
{
    if (p)
        memset(p, 0, sizeof(*p));
}

int pref_normalizar_tema(const char *texto, char *out, size_t cap)
{
    size_t n = 0;
    const char *s = texto;
    if (!texto || !out || cap < 2)
        return 0;
    while (*s == ' ' || *s == '\t')
        s++;
    for (; *s && n + 1 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            c >= 0x80 || c == '-')
            out[n++] = (char)c;
        else if (c == ' ' && n > 0 && out[n - 1] != ' ')
            out[n++] = ' ';
        else if (n > 0)
            break; /* pontuação encerra o tema */
    }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '-'))
        n--;
    out[n] = '\0';
    dobrar(out);
    /* Singular simples da última palavra: gatos -> gato,
     * casas -> casa. "ônibus"/"lápis" escapam pelo tamanho e
     * pela terminação em vogal+s só quando há vogal antes. */
    if (n >= 4 && out[n - 1] == 's') {
        char antes = out[n - 2];
        if (antes == 'a' || antes == 'e' || antes == 'i' ||
            antes == 'o' || antes == 'u')
            out[--n] = '\0';
    }
    return n >= 2;
}

static PrefTema *achar(Preferencias *p, const char *tema_norm)
{
    uint64_t chave = fnv64(tema_norm);
    size_t i;
    for (i = 0; i < p->n; i++)
        if (p->temas[i].chave == chave &&
            strcmp(p->temas[i].tema, tema_norm) == 0)
            return &p->temas[i];
    return NULL;
}

const PrefTema *pref_buscar(const Preferencias *p, const char *tema)
{
    char norm[PREF_TEMA_MAX];
    uint64_t chave;
    size_t i;
    if (!p || !pref_normalizar_tema(tema, norm, sizeof(norm)))
        return NULL;
    chave = fnv64(norm);
    for (i = 0; i < p->n; i++)
        if (p->temas[i].chave == chave &&
            strcmp(p->temas[i].tema, norm) == 0)
            return &p->temas[i];
    return NULL;
}

static PrefTema *criar(Preferencias *p, const char *tema_norm)
{
    PrefTema *t;
    if (p->n < PREF_MAX_TEMAS) {
        t = &p->temas[p->n++];
    } else {
        /* Despeja o menos confiante; empate, o mais antigo. */
        size_t i, pior = 0;
        for (i = 1; i < p->n; i++) {
            if (p->temas[i].confianca < p->temas[pior].confianca ||
                (p->temas[i].confianca == p->temas[pior].confianca &&
                 p->temas[i].ultimo_tick < p->temas[pior].ultimo_tick))
                pior = i;
        }
        t = &p->temas[pior];
    }
    memset(t, 0, sizeof(*t));
    t->chave = fnv64(tema_norm);
    snprintf(t->tema, sizeof(t->tema), "%s", tema_norm);
    return t;
}

PrefTema *pref_registrar_sinal(Preferencias *p, const char *tema,
                               double recompensa, double alfa)
{
    char norm[PREF_TEMA_MAX];
    PrefTema *t;
    double passo_conf;
    if (!p || !pref_normalizar_tema(tema, norm, sizeof(norm)))
        return NULL;
    t = achar(p, norm);
    if (!t)
        t = criar(p, norm);
    recompensa = clamp(recompensa, -1.0, 1.0);
    alfa = clamp(alfa, 0.0, 1.0);
    t->valencia = clamp(t->valencia + alfa * (recompensa - t->valencia),
                        -1.0, 1.0);
    /* Confiança satura com experiência; sinal fraco conta menos. */
    passo_conf = alfa >= 0.25 ? 0.25 : alfa >= 0.1 ? 0.15 : 0.08;
    t->confianca = clamp(t->confianca +
                         (1.0 - t->confianca) * passo_conf, 0.0, 1.0);
    t->experiencias++;
    if (recompensa > 0)
        t->positivas++;
    else if (recompensa < 0)
        t->negativas++;
    t->ultimo_tick = ++p->tick;
    return t;
}

void pref_registrar_posicao_sergio(Preferencias *p,
                                   const char *tema, int posicao)
{
    char norm[PREF_TEMA_MAX];
    PrefTema *t;
    if (!p || !pref_normalizar_tema(tema, norm, sizeof(norm)))
        return;
    t = achar(p, norm);
    if (!t)
        t = criar(p, norm);
    /* Só a posição dele: valência e confiança intactas. */
    t->posicao_sergio = posicao > 0 ? 1 : posicao < 0 ? -1 : 0;
    t->ultimo_tick = ++p->tick;
}

PrefPosicao pref_posicao(const Preferencias *p, const char *tema)
{
    const PrefTema *t = pref_buscar(p, tema);
    if (!t || t->confianca < PREF_CONFIANCA_MIN)
        return PREF_SEM_OPINIAO;
    if (t->valencia >= PREF_VALENCIA_MIN)
        return PREF_GOSTO;
    if (t->valencia <= -PREF_VALENCIA_MIN)
        return PREF_NAO_GOSTO;
    return PREF_NEUTRO;
}

const char *pref_posicao_nome(PrefPosicao pos)
{
    switch (pos) {
    case PREF_GOSTO: return "gosto";
    case PREF_NAO_GOSTO: return "não gosto";
    case PREF_NEUTRO: return "neutro";
    default: return "ainda não tenho opinião";
    }
}

/* Palavras sem tema: enchimento, pronomes, verbos genéricos e
 * o vocabulário da própria pergunta de opinião/estado. */
static int palavra_sem_tema(const char *w)
{
    static const char *const lista[] = {
        "o", "a", "os", "as", "um", "uma", "uns", "umas", "de",
        "do", "da", "dos", "das", "e", "em", "no", "na", "nos",
        "nas", "por", "para", "pra", "com", "que", "ao", "aos",
        "ou", "mas", "já", "ja", "há", "me", "te", "se", "eu",
        "você", "voce", "vc", "ele", "ela", "eles", "elas",
        "isso", "esse", "essa", "este", "esta", "isto", "aquele",
        "aquela", "senhor", "abr", "muito", "muita", "mais",
        "menos", "bem", "mal", "hoje", "ontem", "amanhã", "agora",
        "depois", "antes", "aqui", "ali", "lá", "la", "sim",
        "não", "nao", "também", "tbm", "só", "so", "ainda",
        "sempre", "nunca", "tudo", "nada", "algo", "coisa",
        "fazer", "faz", "fez", "ser", "é", "era", "foi", "ter",
        "tem", "tinha", "estar", "está", "esta", "estou", "tá",
        "ta", "tô", "to", "quer", "quero", "querer", "pode",
        "poder", "vai", "vou", "ir", "ver", "vi", "saber", "sei",
        "sabe", "acho", "acha", "achar", "gosto", "gosta",
        "gostar", "prefere", "prefiro", "preferir", "opinião",
        "opiniao", "curte", "curto", "adoro", "odeio", "amo",
        "diz", "diga", "fala", "falar", "conta", "contar",
        "como", "qual", "quem", "onde", "quando", "porque",
        "porquê", "obrigado", "obrigada", "perfeito", "certo",
        "errado", "verdade", "mesmo", "mesma", "outro", "outra",
        "meu", "minha", "seu", "sua", "dele", "dela", "nosso",
        "resposta", "pergunta", "estado", "senhor.", NULL
    };
    size_t i;
    for (i = 0; lista[i]; i++)
        if (strcmp(w, lista[i]) == 0)
            return 1;
    return 0;
}

size_t pref_extrair_temas(const char *texto,
                          char temas[][PREF_TEMA_MAX], size_t max)
{
    char buf[2048];
    size_t n = 0;
    char *p;
    if (!texto || !temas || max == 0)
        return 0;
    snprintf(buf, sizeof(buf), "%s", texto);
    dobrar(buf);
    p = buf;
    while (*p && n < max) {
        char tok[PREF_TEMA_MAX];
        size_t tn = 0;
        while (*p && !((*p >= 'a' && *p <= 'z') ||
                       (unsigned char)*p >= 0x80))
            p++;
        if (!*p)
            break;
        while (*p && ((*p >= 'a' && *p <= 'z') ||
                      (unsigned char)*p >= 0x80)) {
            if (tn + 1 < sizeof(tok))
                tok[tn++] = *p;
            p++;
        }
        tok[tn] = '\0';
        if (tn < 3 || palavra_sem_tema(tok))
            continue;
        {
            char norm[PREF_TEMA_MAX];
            size_t i;
            int repetido = 0;
            if (!pref_normalizar_tema(tok, norm, sizeof(norm)))
                continue;
            for (i = 0; i < n; i++)
                if (strcmp(temas[i], norm) == 0)
                    repetido = 1;
            if (!repetido)
                snprintf(temas[n++], PREF_TEMA_MAX, "%s", norm);
        }
    }
    return n;
}

/* Primeiro tema de conteúdo depois de um marcador na fala
 * dobrada; devolve ponteiro para depois do marcador ou NULL. */
static const char *depois_de(const char *dobrada, const char *marca)
{
    const char *p = strstr(dobrada, marca);
    return p ? p + strlen(marca) : NULL;
}

static int tema_depois(const char *trecho, char *tema, size_t cap,
                       char *resto, size_t resto_cap)
{
    char temas[4][PREF_TEMA_MAX];
    size_t n;
    if (!trecho)
        return 0;
    n = pref_extrair_temas(trecho, temas, 4);
    if (n == 0)
        return 0;
    snprintf(tema, cap, "%s", temas[0]);
    if (resto && resto_cap > 0) {
        /* Resto cru depois da primeira palavra de conteúdo,
         * para achar o "ou Y" da preferência entre dois. */
        const char *p = trecho;
        snprintf(resto, resto_cap, "%s", p);
    }
    return 1;
}

int pref_pergunta_opiniao(const char *fala, char *tema, size_t cap,
                          char *tema2, size_t cap2)
{
    static const char *const marcas[] = {
        "o que você acha de ", "o que vc acha de ",
        "o que você acha sobre ", "o que vc acha sobre ",
        "o que acha de ", "o que acha sobre ",
        "qual sua opinião sobre ", "qual a sua opinião sobre ",
        "qual sua opinião de ", "qual a sua opinião de ",
        "sua opinião sobre ", "opinião sobre ",
        "você gosta de ", "vc gosta de ", "você gosta do ",
        "você gosta da ", "gosta de ", "você curte ",
        "vc curte ", "curte ", NULL
    };
    char dobrada[1024];
    size_t i;
    const char *trecho;
    if (tema && cap)
        tema[0] = '\0';
    if (tema2 && cap2)
        tema2[0] = '\0';
    if (!fala)
        return 0;
    snprintf(dobrada, sizeof(dobrada), "%s", fala);
    dobrar(dobrada);
    /* Preferência entre dois: "prefere X ou Y". */
    trecho = depois_de(dobrada, "prefere ");
    if (!trecho)
        trecho = depois_de(dobrada, "prefiro ");
    if (trecho && tema_depois(trecho, tema, cap, NULL, 0)) {
        const char *ou = strstr(trecho, " ou ");
        if (ou)
            tema_depois(ou + 4, tema2, cap2, NULL, 0);
        return 1;
    }
    for (i = 0; marcas[i]; i++) {
        trecho = depois_de(dobrada, marcas[i]);
        if (trecho && tema_depois(trecho, tema, cap, NULL, 0))
            return 1;
    }
    return 0;
}

int pref_posicao_declarada(const char *fala, char *tema, size_t cap,
                           int *sinal)
{
    static const struct { const char *marca; int sinal; } marcas[] = {
        {"eu não gosto de ", -1}, {"eu nao gosto de ", -1},
        {"não gosto de ", -1}, {"nao gosto de ", -1},
        {"eu odeio ", -1}, {"odeio ", -1},
        {"não curto ", -1}, {"nao curto ", -1},
        {"eu gosto muito de ", 1}, {"gosto muito de ", 1},
        {"eu não gosto muito de ", -1},
        {"eu gosto de ", 1}, {"gosto de ", 1},
        {"eu adoro ", 1}, {"adoro ", 1},
        {"eu amo ", 1}, {"amo ", 1},
        {"eu curto ", 1}, {"curto ", 1},
        {NULL, 0}
    };
    char dobrada[1024];
    size_t i;
    if (!fala)
        return 0;
    /* Pergunta de opinião não é posição declarada. */
    {
        char t[PREF_TEMA_MAX];
        if (pref_pergunta_opiniao(fala, t, sizeof(t), NULL, 0))
            return 0;
    }
    snprintf(dobrada, sizeof(dobrada), "%s", fala);
    dobrar(dobrada);
    for (i = 0; marcas[i].marca; i++) {
        const char *trecho = depois_de(dobrada, marcas[i].marca);
        if (trecho && tema_depois(trecho, tema, cap, NULL, 0)) {
            if (sinal)
                *sinal = marcas[i].sinal;
            return 1;
        }
    }
    return 0;
}

int pref_texto_sem_opiniao(const char *texto)
{
    static const char *const marcas[] = {
        "ainda não tenho opinião", "ainda nao tenho opiniao",
        "não tenho opinião", "nao tenho opiniao",
        "sem opinião formada", "não formei opinião",
        "ainda não formei", NULL
    };
    char dobrada[2048];
    size_t i;
    if (!texto)
        return 0;
    snprintf(dobrada, sizeof(dobrada), "%s", texto);
    dobrar(dobrada);
    for (i = 0; marcas[i]; i++)
        if (strstr(dobrada, marcas[i]))
            return 1;
    return 0;
}

int pref_polaridade_texto(const char *texto)
{
    static const char *const negativas[] = {
        "não gosto", "nao gosto", "não curto", "nao curto",
        "não prefiro", "odeio", "evito", "não me agrada",
        "não tenho gosto", NULL
    };
    static const char *const positivas[] = {
        "eu gosto", "gosto de", "gosto do", "gosto da",
        "adoro", "prefiro", "curto", "me agrada",
        "tenho gosto", NULL
    };
    char dobrada[2048];
    size_t i;
    if (!texto || pref_texto_sem_opiniao(texto))
        return 0;
    snprintf(dobrada, sizeof(dobrada), "%s", texto);
    dobrar(dobrada);
    for (i = 0; negativas[i]; i++)
        if (strstr(dobrada, negativas[i]))
            return -1;
    for (i = 0; positivas[i]; i++)
        if (strstr(dobrada, positivas[i]))
            return 1;
    return 0;
}

/* Aplica recompensa/alfa aos temas de um texto: primeiro tema
 * (o da fala) cheio, demais com fração 0,3 do alfa. */
static void sinal_texto(Preferencias *p, const char *texto,
                        double recompensa, double alfa, int cheio)
{
    char temas[8][PREF_TEMA_MAX];
    size_t n = pref_extrair_temas(texto, temas, 8), i;
    for (i = 0; i < n; i++)
        pref_registrar_sinal(p, temas[i], recompensa,
                             (cheio && i == 0) ? alfa : alfa * 0.3);
}

void pref_sinais_troca(Preferencias *p,
                       const char *fala_anterior,
                       const char *resposta_anterior,
                       const char *fala_atual,
                       int corrigido, int elogio, double saliencia)
{
    double mod = clamp(0.5 + saliencia, 0.5, 1.5);
    char tema_decl[PREF_TEMA_MAX];
    int sinal_decl = 0;
    if (!p || !fala_atual)
        return;
    /* Posição declarada dele: registra, não move valência. */
    if (pref_posicao_declarada(fala_atual, tema_decl,
                               sizeof(tema_decl), &sinal_decl))
        pref_registrar_posicao_sergio(p, tema_decl, sinal_decl);

    if (fala_anterior && fala_anterior[0]) {
        if (corrigido) {
            sinal_texto(p, fala_anterior, -0.7, 0.30 * mod, 1);
            if (resposta_anterior)
                sinal_texto(p, resposta_anterior, -0.7,
                            0.30 * mod * 0.3, 0);
        } else if (elogio) {
            sinal_texto(p, fala_anterior, 0.8, 0.30 * mod, 1);
            if (resposta_anterior)
                sinal_texto(p, resposta_anterior, 0.8,
                            0.30 * mod * 0.3, 0);
        } else {
            /* Troca pendente validada: não foi corrigida. */
            sinal_texto(p, fala_anterior, 0.25, 0.10 * mod, 1);
        }
    }

    /* Retorno voluntário: tema conhecido reaparece na fala dele
     * sem ser pergunta de opinião nem posição declarada, e sem
     * já estar na troca anterior (continuação não é retorno). */
    {
        char tema_op[PREF_TEMA_MAX];
        if (!pref_pergunta_opiniao(fala_atual, tema_op,
                                   sizeof(tema_op), NULL, 0) &&
            !sinal_decl) {
            char temas[8][PREF_TEMA_MAX];
            char anteriores[8][PREF_TEMA_MAX];
            size_t n = pref_extrair_temas(fala_atual, temas, 8);
            size_t na = fala_anterior
                ? pref_extrair_temas(fala_anterior, anteriores, 8)
                : 0;
            size_t i, j;
            for (i = 0; i < n; i++) {
                const PrefTema *t = pref_buscar(p, temas[i]);
                int estava = 0;
                if (!t || t->experiencias == 0)
                    continue;
                for (j = 0; j < na; j++)
                    if (strcmp(anteriores[j], temas[i]) == 0)
                        estava = 1;
                if (!estava)
                    pref_registrar_sinal(p, temas[i], 0.2, 0.05);
            }
        }
    }
}

void pref_sinal_rejeicao(Preferencias *p, const char *fala,
                         const char *resposta)
{
    if (!p)
        return;
    if (fala)
        sinal_texto(p, fala, -0.3, 0.10, 1);
    if (resposta)
        sinal_texto(p, resposta, -0.3, 0.03, 0);
}

void pref_sinal_acao(Preferencias *p, const char *contexto,
                     const char *acao, double recompensa)
{
    char junto[160];
    if (!p)
        return;
    snprintf(junto, sizeof(junto), "%s %s",
             contexto ? contexto : "", acao ? acao : "");
    /* Ação é nome sem espaço: o tema é o nome da ação. */
    if (acao && acao[0])
        pref_registrar_sinal(p, acao, recompensa, 0.20);
    else
        sinal_texto(p, junto, recompensa, 0.20, 1);
}

size_t pref_listar(const Preferencias *p, char *out, size_t cap)
{
    size_t usados[ PREF_MAX_TEMAS ];
    size_t i, n = 0, pos = 0;
    if (!p || !out || cap == 0)
        return 0;
    out[0] = '\0';
    for (i = 0; i < p->n; i++)
        usados[n++] = i;
    /* Ordena por confiança desc, depois |valência| desc. */
    for (i = 0; i < n; i++) {
        size_t j;
        for (j = i + 1; j < n; j++) {
            const PrefTema *a = &p->temas[usados[i]];
            const PrefTema *b = &p->temas[usados[j]];
            double va = a->valencia < 0 ? -a->valencia : a->valencia;
            double vb = b->valencia < 0 ? -b->valencia : b->valencia;
            if (b->confianca > a->confianca ||
                (b->confianca == a->confianca && vb > va)) {
                size_t tmp = usados[i];
                usados[i] = usados[j];
                usados[j] = tmp;
            }
        }
    }
    for (i = 0; i < n && pos + 1 < cap; i++) {
        const PrefTema *t = &p->temas[usados[i]];
        int w = snprintf(out + pos, cap - pos,
                         "%s: %s (valência %+.2f, confiança %.2f, "
                         "%d experiência(s)%s)\n",
                         t->tema,
                         pref_posicao_nome(pref_posicao(p, t->tema)),
                         t->valencia, t->confianca, t->experiencias,
                         t->posicao_sergio > 0
                             ? "; senhor gosta"
                             : t->posicao_sergio < 0
                                   ? "; senhor não gosta" : "");
        if (w < 0 || (size_t)w >= cap - pos)
            break;
        pos += (size_t)w;
    }
    return pos;
}

/* ---------------- persistência versionada ---------------- */

#define PREF_MAGIC "ABRPREF1"
#define PREF_VERSAO 1u
/* Registro: tema 64 + valência f64 + confiança f64 +
 * experiencias i32 + positivas i32 + negativas i32 +
 * posicao_sergio i32 + ultimo_tick u64. */
#define PREF_REG (64 + 8 + 8 + 4 + 4 + 4 + 4 + 8)

static uint32_t fnv32(const unsigned char *p, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

int pref_salvar(const Preferencias *p, const char *path)
{
    static unsigned char buf[8 + 4 + 4 + 8 +
                             PREF_MAX_TEMAS * PREF_REG + 4];
    size_t pos = 0, i;
    uint32_t v;
    char tmp[512];
    FILE *f;
    if (!p || !path)
        return -1;
    memcpy(buf + pos, PREF_MAGIC, 8);
    pos += 8;
    v = PREF_VERSAO;
    memcpy(buf + pos, &v, 4); pos += 4;
    v = (uint32_t)p->n;
    memcpy(buf + pos, &v, 4); pos += 4;
    memcpy(buf + pos, &p->tick, 8); pos += 8;
    for (i = 0; i < p->n; i++) {
        const PrefTema *t = &p->temas[i];
        int32_t iv;
        memset(buf + pos, 0, 64);
        memcpy(buf + pos, t->tema, strlen(t->tema));
        pos += 64;
        memcpy(buf + pos, &t->valencia, 8); pos += 8;
        memcpy(buf + pos, &t->confianca, 8); pos += 8;
        iv = t->experiencias; memcpy(buf + pos, &iv, 4); pos += 4;
        iv = t->positivas; memcpy(buf + pos, &iv, 4); pos += 4;
        iv = t->negativas; memcpy(buf + pos, &iv, 4); pos += 4;
        iv = t->posicao_sergio; memcpy(buf + pos, &iv, 4); pos += 4;
        memcpy(buf + pos, &t->ultimo_tick, 8); pos += 8;
    }
    v = fnv32(buf, pos);
    memcpy(buf + pos, &v, 4);
    pos += 4;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f)
        return -1;
    if (fwrite(buf, 1, pos, f) != pos || fclose(f) != 0) {
        remove(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

int pref_carregar(Preferencias *p, const char *path)
{
    static unsigned char buf[8 + 4 + 4 + 8 +
                             PREF_MAX_TEMAS * PREF_REG + 4];
    size_t pos = 0, lidos, i;
    uint32_t versao, n, soma;
    FILE *f;
    if (!p || !path)
        return -1;
    pref_init(p);
    f = fopen(path, "rb");
    if (!f)
        return 1; /* sem arquivo: começa vazio */
    lidos = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if (lidos < 8 + 4 + 4 + 8 + 4 || memcmp(buf, PREF_MAGIC, 8) != 0)
        return -1;
    pos = 8;
    memcpy(&versao, buf + pos, 4); pos += 4;
    memcpy(&n, buf + pos, 4); pos += 4;
    if (versao != PREF_VERSAO || n > PREF_MAX_TEMAS ||
        lidos != 8 + 4 + 4 + 8 + (size_t)n * PREF_REG + 4)
        return -1;
    memcpy(&soma, buf + lidos - 4, 4);
    if (soma != fnv32(buf, lidos - 4))
        return -1;
    memcpy(&p->tick, buf + pos, 8); pos += 8;
    for (i = 0; i < n; i++) {
        PrefTema *t = &p->temas[p->n];
        int32_t iv;
        memset(t, 0, sizeof(*t));
        memcpy(t->tema, buf + pos, 63);
        t->tema[63] = '\0';
        pos += 64;
        if (!t->tema[0]) {
            pref_init(p);
            return -1;
        }
        t->chave = fnv64(t->tema);
        memcpy(&t->valencia, buf + pos, 8); pos += 8;
        memcpy(&t->confianca, buf + pos, 8); pos += 8;
        memcpy(&iv, buf + pos, 4); t->experiencias = iv; pos += 4;
        memcpy(&iv, buf + pos, 4); t->positivas = iv; pos += 4;
        memcpy(&iv, buf + pos, 4); t->negativas = iv; pos += 4;
        memcpy(&iv, buf + pos, 4); t->posicao_sergio = iv; pos += 4;
        memcpy(&t->ultimo_tick, buf + pos, 8); pos += 8;
        t->valencia = clamp(t->valencia, -1.0, 1.0);
        t->confianca = clamp(t->confianca, 0.0, 1.0);
        p->n++;
    }
    return 0;
}

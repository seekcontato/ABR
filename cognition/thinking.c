/* ABR — Artificial Brain Runtime
 * cognition/thinking.c — Motor cognitivo (PLANO.md §8, etapa 10)
 *
 * Fluxo neural de pensamento sequencial (ver thinking.h e
 * MODELO.md §16): interpretar a pergunta, identificar o conceito,
 * recuperar conhecimentos, ativar associações, produzir os
 * pensamentos intermediários, inferir e responder.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "thinking.h"
#include "association.h"
#include "reasoning.h"
#include "language/giria.h"
#include "language/tokenizer.h"
#include "identity/autobiografia.h"

/* ---------------- dobra (minúsculas) ---------------- */

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2). */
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

/* ---------------- utilitários de texto ---------------- */

/* Junta uma lista com ", " e " e " ("a", "a e b", "a, b e c").
 * Devolve quantos bytes escreveu (sem o '\0') ou -1. */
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

/* Acrescenta texto formatado a `dst` (com '\0'), sem passar do fim.
 * `pos` é atualizado. */
static void append_text(char *dst, size_t dst_size, size_t *pos,
                        const char *fmt, ...)
{
    va_list ap;
    int n;
    if (*pos >= dst_size)
        return;
    va_start(ap, fmt);
    n = vsnprintf(dst + *pos, dst_size - *pos, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if ((size_t)n >= dst_size - *pos)
        *pos = dst_size - 1;
    else
        *pos += (size_t)n;
}

/* Adiciona um pensamento à resposta (sem passar do limite). */
static void add_thought(CogAnswer *ans, CogThoughtKind kind,
                        double confidence, const char *fmt, ...)
{
    va_list ap;
    CogThought *t;
    if (ans->n_thoughts >= COG_MAX_THOUGHTS)
        return;
    t = &ans->thoughts[ans->n_thoughts];
    t->kind = kind;
    t->confidence = confidence;
    va_start(ap, fmt);
    vsnprintf(t->text, sizeof(t->text), fmt, ap);
    va_end(ap);
    ans->n_thoughts++;
}

/* 1 se `s` é espaço em branco ou pontuação final de pergunta. */
static int is_sep_byte(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
           c == '?' || c == '.' || c == '!';
}

/* Tira os separadores das pontas de `s` (no lugar). */
static void trim_seps(char *s)
{
    size_t len = strlen(s), a = 0, b = len;
    while (a < b && is_sep_byte((unsigned char)s[a]))
        a++;
    while (b > a && is_sep_byte((unsigned char)s[b - 1]))
        b--;
    if (a > 0)
        memmove(s, s + a, b - a);
    s[b - a] = '\0';
}

/* ---------------- interpretação da pergunta ---------------- */

/* Prefixos de pergunta (dobrados), do mais longo para o mais curto
 * — a ordem importa ("o que é" antes de "o que"). */
typedef struct {
    const char *prefix;
    CogQType type;
} CogPrefix;

static const CogPrefix COG_PREFIXES[] = {
    { "o que significa", COG_O_QUE },
    { "o que é", COG_O_QUE },
    { "o que e", COG_O_QUE },
    { "o que sao", COG_O_QUE },
    { "quais são", COG_O_QUE },
    { "quais sao", COG_O_QUE },
    { "qual é", COG_O_QUE },
    { "qual e", COG_O_QUE },
    /* Sem "o que" sozinho (v0.9.1): sem o verbo, não é pergunta
     * de definição — "o que você faz?", "o que tem de novo?" são
     * perguntas de ação, e a resposta está no corpus de
     * conversa; classificá-las como O_QUE caía no "não sei"
     * antes de gerar. */
    { "qual", COG_O_QUE },
    { "quem foi", COG_QUEM },
    { "quem é", COG_QUEM },
    { "quem e", COG_QUEM },
    { "quem", COG_QUEM },
    { "onde está", COG_ONDE },
    { "onde esta", COG_ONDE },
    { "onde fica", COG_ONDE },
    { "onde", COG_ONDE },
    { "como", COG_COMO },
    { "por que", COG_PORQUE },
    { "porque", COG_PORQUE },
};

/* Palavras que não fazem parte do alvo e são descartadas do começo
 * dele ("o que é *a* Terra?" -> alvo "Terra"). */
static const char *COG_STOP_WORDS[] = {
    "a", "o", "os", "as", "um", "uma",
    "de", "do", "da", "dos", "das",
    "é", "e", "são", "sao", "está", "esta", "fica", "tem", "significa",
    NULL
};

/* 1 se `s` (dobrado) começa com a palavra `w` seguida de espaço
 * ou fim. Devolve o tamanho a pular (palavra + espaço) ou 0. */
static size_t skip_stop_word(const char *s, const char *w)
{
    size_t wl = strlen(w);
    if (strncmp(s, w, wl) != 0)
        return 0;
    if (s[wl] == ' ' || s[wl] == '\0')
        return wl + (s[wl] == ' ' ? 1 : 0);
    return 0;
}

CogQType cog_parse_question(const char *question, char *target,
                            size_t target_size)
{
    char *folded, *orig;
    size_t i, plen = 0;
    CogQType type = COG_OUTRO;
    size_t n_prefix = sizeof(COG_PREFIXES) / sizeof(COG_PREFIXES[0]);

    if (target && target_size > 0)
        target[0] = '\0';
    if (!question || !*question)
        return COG_OUTRO;

    /* A dobra preserva o número de bytes: os índices da cópia
     * dobrada valem para a pergunta original. */
    folded = lower_dup(question);
    orig = (char *)malloc(strlen(question) + 1);
    if (!folded || !orig) {
        free(folded);
        free(orig);
        return COG_OUTRO;
    }
    strcpy(orig, question);
    trim_seps(folded);
    trim_seps(orig);

    for (i = 0; i < n_prefix; i++) {
        size_t pl = strlen(COG_PREFIXES[i].prefix);
        if (strncmp(folded, COG_PREFIXES[i].prefix, pl) == 0 &&
            (folded[pl] == ' ' || folded[pl] == '\0')) {
            type = COG_PREFIXES[i].type;
            plen = pl;
            break;
        }
    }

    /* O alvo é o resto da pergunta (original, com maiúsculas),
     * sem artigos e sem '?'. */
    if (plen > 0) {
        char *r_fold = folded + plen;
        char *r_orig = orig + plen;
        int mudou;
        while (*r_fold == ' ') {
            r_fold++;
            r_orig++;
        }
        do {
            size_t skip;
            mudou = 0;
            for (i = 0; COG_STOP_WORDS[i]; i++) {
                skip = skip_stop_word(r_fold, COG_STOP_WORDS[i]);
                if (skip > 0) {
                    r_fold += skip;
                    r_orig += skip;
                    mudou = 1;
                    break;
                }
            }
        } while (mudou);
        trim_seps(r_orig);
        if (target && target_size > 0)
            snprintf(target, target_size, "%s", r_orig);
    } else if (target && target_size > 0) {
        snprintf(target, target_size, "%s", orig);
    }

    free(folded);
    free(orig);
    return type;
}

const char *cog_type_name(CogQType type)
{
    switch (type) {
    case COG_O_QUE: return "o que é";
    case COG_QUEM: return "quem é";
    case COG_ONDE: return "onde";
    case COG_COMO: return "como";
    case COG_PORQUE: return "por que";
    default: return "outra";
    }
}

const char *cog_thought_kind_name(CogThoughtKind kind)
{
    switch (kind) {
    case COG_PENS_FATO: return "fato";
    case COG_PENS_MEMORIA: return "memória";
    case COG_PENS_ASSOCIACAO: return "associação";
    case COG_PENS_INFERENCIA: return "inferência";
    case COG_PENS_MODELO: return "modelo";
    default: return "?";
    }
}

/* ---------------- identificação do conceito ---------------- */

/* Divide `s` em palavras (separadas por espaço e pontuação).
 * Escreve até max_words palavras de até 63 bytes. Retorna quantas. */
static size_t split_words(const char *s, char words[][64], size_t max_words)
{
    size_t n = 0, i = 0, len = strlen(s);
    while (i < len && n < max_words) {
        unsigned char c = (unsigned char)s[i];
        size_t wlen = 0;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
            c == '?' || c == '.' || c == '!' || c == ',' || c == ';' ||
            c == ':' || c == '(' || c == ')' || c == '"' || c == '\'') {
            i++;
            continue;
        }
        while (i < len && wlen < 63) {
            c = (unsigned char)s[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
                c == '?' || c == '.' || c == '!' || c == ',' || c == ';' ||
                c == ':' || c == '(' || c == ')' || c == '"' || c == '\'')
                break;
            words[n][wlen++] = s[i++];
        }
        words[n][wlen] = '\0';
        if (wlen > 0)
            n++;
    }
    return n;
}

/* Palavras que nunca identificam um conceito na busca por
 * substring: enchimento da pergunta ("que", "por", "você"...).
 * Sem isso, "dormir por que?" casava com o Gato só porque a
 * definição dele tem "que dorme no sofá" — e o seguimento virava
 * um fato aleatório em vez de gerar no fio da conversa (v0.9.1). */
static const char *COG_SUBSTRING_SKIP[] = {
    "a", "o", "os", "as", "um", "uma",
    "de", "do", "da", "dos", "das",
    "é", "e", "são", "sao", "está", "esta", "fica", "tem", "significa",
    "que", "por", "para", "com", "em", "no", "na", "nos", "nas",
    "se", "ao", "aos", "ou", "mas", "já", "há", "lhe", "me", "te",
    "este", "esta", "isto", "isso", "esse", "essa",
    "como", "quando", "onde", "quem", "qual", "porque",
    "você", "voce", "eu", "ele", "ela", "não", "nao", "sim",
    "seu", "sua", "seus", "suas", "meu", "minha", "meus", "minhas",
    "teu", "tua", "nosso", "nossa", "dele", "dela", "deles", "delas",
    /* Genéricas de pergunta factual: aparecem em definição de
     * qualquer conceito e geravam falso positivo com a base
     * expandida (2026-12-14: "capital da Mongólia" -> Brasil,
     * "quadro mais famoso" -> Céu pelo "mais"). */
    "mais", "nome", "capital", "cidade", "quadro", "famoso",
    "famosa", "fundada", "ganhou", "venceu", "habitantes",
    "população", "populacao", "atual", "hoje", "ano", "anos",
    "tudo", "bem", "logo", "agora", "muito", "muita", "pouco",
    "grande", "pequeno", "pequena", "primeiro", "segundo",
    "terceiro", "quarto", "quinto", "longo", "longa", "alta",
    "alto", "outra", "outro", "mesmo", "mesma", "coisa",
    /* Verbos genéricos e pronomes vagos: aparecem em qualquer
     * definição e disparavam conceito errado com confiança 1.00
     * (telefone, 2026-12-14: "fazer algo" -> Fotossíntese pelo
     * "fazer" da definição). Conceito só casa por palavra
     * distintiva do nome/propriedades/definição. */
    "fazer", "faz", "fazem", "feito", "feita", "algo", "alguma",
    "algum", "ser", "estar", "ter", "haver", "querer", "poder",
    "serve", "servem", "usar", "usa", "usado", "usada",
    NULL
};

/* 1 se a palavra (dobrada) é só enchimento e não pode identificar
 * um conceito na busca por substring. */
static int eh_skip_substring(const char *palavra)
{
    int i;
    for (i = 0; COG_SUBSTRING_SKIP[i]; i++) {
        if (strcmp(palavra, COG_SUBSTRING_SKIP[i]) == 0)
            return 1;
    }
    return 0;
}

/* 1 se o alvo da pergunta é o próprio ABR ("você") ou está vazio:
 * não é um conceito para procurar na base — a resposta está na
 * identidade formalizada (portada da v1.0.0 local), não no corpus
 * de conversa. */
static int alvo_eh_voce(const char *alvo)
{
    char *dobrado;
    size_t len;
    int eh;
    if (!alvo)
        return 1;
    dobrado = lower_dup(alvo);
    if (!dobrado)
        return 0;
    len = strlen(dobrado);
    while (len > 0 && (dobrado[len - 1] == '?' || dobrado[len - 1] == ' ' ||
                       dobrado[len - 1] == '.' || dobrado[len - 1] == '!'))
        dobrado[--len] = '\0';
    if (len == 0)
        eh = 1;
    else
        eh = strcmp(dobrado, "você") == 0 || strcmp(dobrado, "voce") == 0;
    free(dobrado);
    return eh;
}

/* 1 se `a` e `b` são a mesma palavra ou estão a no máximo 1
 * edição (troca, falta ou sobra de 1 letra: "swu" ≈ "seu",
 * "nomr" ≈ "nome"). A tolerância só vale para palavras de 3+
 * letras dos dois lados: palavra curta ("se", "me", "eh") só
 * casa exata, senão qualquer sílaba viraria enchimento. */
static int palavra_perto(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b), i, j, dif = 0;
    const char *curta = a, *longa = b;
    size_t lcurta = la, llonga = lb;

    if (strcmp(a, b) == 0)
        return 1;
    if (la < 3 || lb < 3)
        return 0;
    if (la > lb + 1 || lb > la + 1)
        return 0;
    if (la == lb) {
        for (i = 0; i < la; i++)
            if (a[i] != b[i])
                dif++;
        return dif <= 1;
    }
    /* Tamanhos diferem de 1: percorre as duas pulando no máximo
     * 1 letra da maior. */
    if (la > lb) {
        curta = b;
        longa = a;
        lcurta = lb;
        llonga = la;
    }
    i = j = 0;
    while (i < lcurta && j < llonga) {
        if (curta[i] == longa[j]) {
            i++;
            j++;
        } else {
            dif++;
            j++;
            if (dif > 1)
                return 0;
        }
    }
    return 1;
}

/* Normaliza a pergunta dobrada para comparar identidade: tira
 * acentos (á→a, é→e, ç→c etc., UTF-8), pontuação e qualquer
 * outro símbolo viram espaço, espaços colapsam e palavra
 * repetida em seguida some ("qual qual e..." → "qual e...").
 * Escreve as palavras em `palavras` e devolve quantas são;
 * devolve 0 se passar dos limites (pergunta longa demais não
 * é pergunta de identidade). */
static size_t normalizar_identidade(const char *dobrada,
                                    char palavras[][32],
                                    size_t max_palavras)
{
    size_t n = 0, i = 0, len = strlen(dobrada);

    while (i < len) {
        char palavra[32];
        size_t wlen = 0;
        /* Pula separadores: tudo que não é letra ou dígito. */
        while (i < len) {
            unsigned char c = (unsigned char)dobrada[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == 0xC3)
                break;
            /* Byte solto de UTF-8 (emoji etc.): pula a sequência
             * inteira para não virar letra falsa. */
            i++;
            while (i < len &&
                   ((unsigned char)dobrada[i] & 0xC0) == 0x80)
                i++;
        }
        if (i >= len)
            break;
        while (i < len) {
            unsigned char c = (unsigned char)dobrada[i];
            char base = '\0';
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                base = (char)c;
                i++;
            } else if (c >= 'A' && c <= 'Z') {
                base = (char)(c + ('a' - 'A'));
                i++;
            } else if (c == 0xC3 && i + 1 < len) {
                /* Latim-1 em UTF-8: o segundo byte diz a letra.
                 * A pergunta já vem dobrada (minúsculas), mas
                 * aceita maiúscula também (0x80..0x9E → +0x20). */
                unsigned char c2 = (unsigned char)dobrada[i + 1];
                if (c2 >= 0x80 && c2 <= 0x9E && c2 != 0x97)
                    c2 = (unsigned char)(c2 + 0x20);
                if (c2 >= 0xA0 && c2 <= 0xA5)
                    base = 'a';        /* à á â ã ä å */
                else if (c2 == 0xA7)
                    base = 'c';        /* ç */
                else if (c2 >= 0xA8 && c2 <= 0xAB)
                    base = 'e';        /* è é ê ë */
                else if (c2 >= 0xAC && c2 <= 0xAF)
                    base = 'i';        /* ì í î ï */
                else if (c2 == 0xB1)
                    base = 'n';        /* ñ */
                else if (c2 >= 0xB2 && c2 <= 0xB6)
                    base = 'o';        /* ò ó ô õ ö */
                else if (c2 >= 0xB9 && c2 <= 0xBC)
                    base = 'u';        /* ù ú û ü */
                else if (c2 == 0xBD || c2 == 0xBF)
                    base = 'y';        /* ý ÿ */
                i += 2;
                if (base == '\0')
                    break;  /* æ, ð, ø, þ, ß: separador */
            } else {
                break;
            }
            if (wlen + 1 >= sizeof(palavra))
                return 0;  /* palavra longa demais */
            palavra[wlen++] = base;
        }
        palavra[wlen] = '\0';
        if (wlen == 0)
            continue;
        /* Repetição em seguida ("seu seu nome") não muda a
         * pergunta; a frase repetida ("qual e qual e o swu
         * nome") o casamento por conjunto abaixo já absorve. */
        if (n > 0 && strcmp(palavras[n - 1], palavra) == 0)
            continue;
        if (n >= max_palavras)
            return 0;
        strcpy(palavras[n], palavra);
        n++;
    }
    return n;
}

/* 1 se a pergunta (já dobrada) é sobre a identidade do ABR, nas
 * formas que o Sergio usa: "qual é o seu nome", "como você se
 * chama", "seu nome" etc. Sem isto, "qual é o seu nome" caía no
 * alvo "seu nome" e gerava qualquer coisa (bug de 2026-12-13).
 *
 * Além das formas exatas, o casamento é tolerante a erro de
 * digitação e falta de acento (bug do telefone, 2026-12-13:
 * "qual e o swu nome" caiu num fato velho "seu nome = abr" da
 * base): normaliza (sem acento/pontuação/repetição) e aceita se
 * TODAS as palavras pertencem ao conjunto permitido — com
 * tolerância de 1 edição nas de 3+ letras — E há sinal de
 * identidade ("nome", "chama", "quem"+"voce" ou "que"+"voce").
 * Palavra fora do conjunto derruba o casamento, então "como se
 * chama o seu gato?" e "qual é o nome do gato?" NÃO são
 * identidade: o nome pedido é do gato, não do ABR. */
static int eh_pergunta_identidade(const char *dobrada)
{
    static const char *const formas[] = {
        "qual é o seu nome", "qual e o seu nome", "qual o seu nome",
        "qual seu nome", "qual é seu nome", "qual e seu nome",
        "como você se chama", "como voce se chama",
        "como se chama", "me diz seu nome", "diga seu nome",
        "fala seu nome", "seu nome", "o seu nome",
        "quem é você", "quem e voce", "o que é você", "o que e voce",
        NULL
    };
    static const char *const permitidas[] = {
        "qual", "e", "o", "a", "seu", "sua", "teu", "tua",
        "nome", "como", "voce", "se", "chama", "quem", "que",
        "me", "diz", "diga", "fala", "eh", "ai",
        /* Formas do telefone (2026-12-14): "mas que é vc",
         * "quem te criou", "como você se chama mesmo",
         * "me fala seu nome, vai", "sua origem é qual". */
        "mas", "vc", "te", "criou", "criador", "origem",
        "proposito", "mesmo", "vai", "aqui", "comigo",
        /* Formas da matriz 2026-12-17: "quem foi que te criou",
         * "quem é o seu criador, abr", "você é humano ou
         * máquina", "sua origem é qual, abr", "qual e o swu
         * nome" (swu ~ seu por 1 edição). */
        "foi", "abr", "humano", "maquina", "ou",
        NULL
    };
    char buf[256];
    char palavras[16][32];
    size_t n, i, j;
    int tem_nome = 0, tem_chama = 0, tem_quem = 0, tem_que = 0;
    int tem_voce = 0, tem_criador = 0, tem_origem = 0;
    int tem_humano = 0;

    if (!dobrada)
        return 0;
    if (strlen(dobrada) >= sizeof(buf))
        return 0;
    snprintf(buf, sizeof(buf), "%s", dobrada);
    trim_seps(buf);
    for (i = 0; formas[i]; i++)
        if (strcmp(buf, formas[i]) == 0)
            return 1;

    n = normalizar_identidade(dobrada, palavras, 16);
    if (n == 0)
        return 0;
    for (i = 0; i < n; i++) {
        int permitida = 0;
        for (j = 0; permitidas[j]; j++) {
            if (palavra_perto(palavras[i], permitidas[j])) {
                permitida = 1;
                break;
            }
        }
        if (!permitida)
            return 0;
        if (palavra_perto(palavras[i], "nome"))
            tem_nome = 1;
        if (palavra_perto(palavras[i], "chama"))
            tem_chama = 1;
        if (palavra_perto(palavras[i], "quem"))
            tem_quem = 1;
        if (palavra_perto(palavras[i], "que"))
            tem_que = 1;
        if (palavra_perto(palavras[i], "voce") ||
            strcmp(palavras[i], "vc") == 0)
            tem_voce = 1;
        if (palavra_perto(palavras[i], "criou") ||
            palavra_perto(palavras[i], "criador"))
            tem_criador = 1;
        if (palavra_perto(palavras[i], "origem") ||
            palavra_perto(palavras[i], "proposito"))
            tem_origem = 1;
        if (palavra_perto(palavras[i], "humano") ||
            palavra_perto(palavras[i], "maquina"))
            tem_humano = 1;
    }
    return tem_nome || tem_chama || tem_criador || tem_origem ||
           (tem_humano && tem_voce) ||
           ((tem_quem || tem_que) && tem_voce);
}

/* Intenção "conhece X" / "sabe sobre X" / "X existe": extrai a
 * entidade X da pergunta dobrada (os índices valem para a
 * original, a dobra preserva bytes). Devolve 1 e escreve X
 * (sem artigo) em `entidade`, ou 0. */
static int extrair_entidade_conhece(const char *dobrada,
                                    const char *original,
                                    char *entidade, size_t cap)
{
    static const char *const gatilhos[] = {
        "conhece ", "sabe sobre ", "sabe o que é ", "sabe o que e ",
        "já ouviu falar de ", "ja ouviu falar de ",
        "ouviu falar de ", NULL
    };
    static const char *const artigos[] = {
        "o ", "a ", "os ", "as ", "um ", "uma ", NULL
    };
    const char *ini = NULL;
    size_t i, len;
    if (!dobrada || !original || !entidade || cap == 0)
        return 0;
    for (i = 0; gatilhos[i]; i++) {
        const char *p = strstr(dobrada, gatilhos[i]);
        if (p) {
            ini = original + (p - dobrada) + strlen(gatilhos[i]);
            break;
        }
    }
    if (!ini) {
        /* "X existe?" — a entidade é o começo. */
        const char *p = strstr(dobrada, " existe");
        if (p && p > dobrada) {
            size_t n = (size_t)(p - dobrada);
            if (n >= cap)
                n = cap - 1;
            memcpy(entidade, original, n);
            entidade[n] = '\0';
            trim_seps(entidade);
            return entidade[0] != '\0';
        }
        return 0;
    }
    for (i = 0; artigos[i]; i++) {
        size_t al = strlen(artigos[i]);
        /* compara na dobrada, avança na original (mesmos bytes) */
        const char *d = dobrada + (ini - original);
        if (strncmp(d, artigos[i], al) == 0) {
            ini += al;
            break;
        }
    }
    snprintf(entidade, cap, "%s", ini);
    trim_seps(entidade);
    len = strlen(entidade);
    while (len > 0 && (entidade[len - 1] == '?' ||
                       entidade[len - 1] == '.' ||
                       entidade[len - 1] == '!'))
        entidade[--len] = '\0';
    trim_seps(entidade);
    return entidade[0] != '\0';
}

/* 1 se `palavra` (já dobrada) aparece como palavra inteira em
 * `texto` (dobra o texto antes de comparar). */
static int palavra_inteira_em(const char *texto, const char *palavra)
{
    char *dobrado;
    const char *p;
    size_t lp;
    int achou = 0;
    if (!texto || !palavra || !*palavra)
        return 0;
    dobrado = lower_dup(texto);
    if (!dobrado)
        return 0;
    lp = strlen(palavra);
    p = dobrado;
    while ((p = strstr(p, palavra)) != NULL) {
        unsigned char antes = p == dobrado ? ' ' : (unsigned char)p[-1];
        unsigned char depois = (unsigned char)p[lp];
        int antes_palavra = (antes >= 'a' && antes <= 'z') ||
                            antes >= 0x80;
        int depois_palavra = (depois >= 'a' && depois <= 'z') ||
                             depois >= 0x80;
        if (!antes_palavra && !depois_palavra) {
            achou = 1;
            break;
        }
        p++;
    }
    free(dobrado);
    return achou;
}

/* Identifica o conceito perguntado, nesta ordem: o alvo inteiro,
 * pares de palavras do alvo, palavras soltas e busca por palavra.
 * Retorna o conceito ou NULL. */
static const Concept *identify_concept(KnowledgeBase *kb,
                                       const char *target,
                                       int permitir_palavra_def)
{
    char words[32][64];
    const Concept *found[8];
    size_t n_words, i;
    char par[130];

    if (!kb || !target || !*target)
        return NULL;
    if (kb_find(kb, target))
        return kb_find(kb, target);

    n_words = split_words(target, words, 32);
    /* Pares de palavras ("sistema solar") antes das soltas. */
    for (i = 0; i + 1 < n_words; i++) {
        snprintf(par, sizeof(par), "%.63s %.63s", words[i], words[i + 1]);
        if (kb_find(kb, par))
            return kb_find(kb, par);
    }
    for (i = 0; i < n_words; i++) {
        if (kb_find(kb, words[i]))
            return kb_find(kb, words[i]);
    }
    /* Busca por palavra na definição/propriedades: só palavra
     * inteira com 5 ou mais bytes, fora do enchimento/genéricas.
     * Substring solta com base grande vira falso positivo em
     * massa (medido 2026-12-14: fato_fora honesto 10 -> 5 e
     * conversa 9 -> 7 só de expandir conceitos.txt). Nome de
     * conceito já casou acima (alvo inteiro/pares/soltas). */
    if (!permitir_palavra_def)
        return NULL; /* conversa comum: palavra da prosa da
                      * definição não identifica conceito
                      * ("se chama" -> Tédio, medido) */
    for (i = 0; i < n_words; i++) {
        char *dobrada;
        int pula;
        size_t achados, j;
        if (strlen(words[i]) < 5)
            continue;
        dobrada = lower_dup(words[i]);
        if (!dobrada)
            continue;
        pula = eh_skip_substring(dobrada);
        if (pula) {
            free(dobrada);
            continue;
        }
        achados = kb_search(kb, words[i], found, 8);
        for (j = 0; j < achados; j++) {
            const Concept *c = found[j];
            if (palavra_inteira_em(c->name, dobrada) ||
                (c->definition &&
                 palavra_inteira_em(c->definition, dobrada))) {
                free(dobrada);
                return c;
            }
            {
                size_t k;
                for (k = 0; k < c->n_properties; k++) {
                    if (palavra_inteira_em(c->properties[k], dobrada)) {
                        free(dobrada);
                        return c;
                    }
                }
            }
        }
        free(dobrada);
    }
    return NULL;
}

/* ---------------- sugestão do modelo ---------------- */

/* Pergunta à rede autorregressiva qual a continuação mais provável
 * do texto (últimos K tokens como contexto). Devolve 1 e escreve
 * a palavra e a probabilidade, ou 0 (sem modelo, sem texto, ou a
 * melhor continuação é um token especial). O melhor token
 * especial (<bos>/<fim>) é pulado: a sugestão é sempre uma palavra
 * de verdade. */
static int model_suggest(const AutoregressiveNet *net, Vocabulary *vocab,
                         const char *text, char *word, size_t word_size,
                         double *prob_out)
{
    int *ids = NULL, *ctx = NULL;
    float *probs = NULL;
    size_t cap, n_ids = 0, vsize, i;
    int best_id = -1;
    float best_p = 0.0f;
    int n_ctx, n_enc, rc = 0;

    if (!net || !vocab || !text || !*text)
        return 0;
    cap = strlen(text) + 1;
    ids = (int *)malloc(cap * sizeof(int));
    ctx = (int *)malloc((size_t)net->context * sizeof(int));
    if (!ids || !ctx)
        goto fim;
    /* No modo caracteres o vocabulário é fixo e a codificação é
     * letra por letra. */
    n_enc = net->char_mode
                ? tokenizer_encode_char(text, ids, cap)
                : tokenizer_encode(vocab, text, ids, cap);
    if (n_enc <= 0)
        goto fim;
    n_ids = (size_t)n_enc;
    /* O vocabulário pode ter crescido com a codificação: o vetor
     * de probabilidades é alocado depois dela. */
    vsize = vocab_size(vocab);
    probs = (float *)malloc((vsize > 0 ? vsize : 1) * sizeof(float));
    if (!probs)
        goto fim;
    n_ctx = net->context;
    /* Últimos K ids como contexto (com <bos> à esquerda se o texto
     * é mais curto que K). */
    for (i = 0; i < (size_t)n_ctx; i++) {
        if (n_ids < (size_t)n_ctx && i < (size_t)n_ctx - n_ids)
            ctx[i] = AR_BOS_ID;
        else if (n_ids >= (size_t)n_ctx)
            ctx[i] = ids[n_ids - (size_t)n_ctx + i];
        else
            ctx[i] = ids[i - ((size_t)n_ctx - n_ids)];
    }
    if (ar_predict(net, vocab, ctx, (size_t)n_ctx, probs) != 0)
        goto fim;
    for (i = 0; i < vsize; i++) {
        int id = (int)i;
        if (id == AR_BOS_ID || id == AR_FIM_ID)
            continue;
        if (best_id < 0 || probs[i] > best_p) {
            best_id = id;
            best_p = probs[i];
        }
    }
    if (best_id < 0)
        goto fim;
    {
        const char *w = vocab_word(vocab, (size_t)best_id);
        if (!w)
            goto fim;
        snprintf(word, word_size, "%s", w);
        *prob_out = (double)best_p;
        rc = 1;
    }
fim:
    free(ids);
    free(ctx);
    free(probs);
    return rc;
}

/* ---------------- o fluxo ---------------- */

int cog_init(CogEngine *e, KnowledgeBase *kb, Memory *mem,
             const AutoregressiveNet *net, Vocabulary *vocab)
{
    if (!e || !kb)
        return -1;
    e->kb = kb;
    e->mem = mem;
    e->net = net;
    e->vocab = vocab;
    e->brain = NULL;
    e->nucleo5 = NULL;
    e->cerebro = NULL;
    e->pensamento = NULL;
    e->calculo = NULL;
    e->imaginacao = NULL;
    e->identity = NULL;
    e->registro_adiado = 0;
    e->registro_pendente = 0;
    e->pend_fala[0] = '\0';
    e->pend_resposta[0] = '\0';
    e->pend_saliencia = 0.0;
    e->log_path = NULL;
    e->bio_vm_associacoes = 0;
    e->bio_vm_forte[0] = '\0';
    e->bio_vm_peso = 0.0;
    ch_init(&e->ch);
    emocao_init(&e->emocao);
    pref_init(&e->preferencias);
    return 0;
}

void cog_attach_identity(CogEngine *e, const Identity *id)
{
    if (e)
        e->identity = id;
}

void cog_set_log_path(CogEngine *e, const char *log_path)
{
    if (e)
        e->log_path = log_path;
}

void cog_definir_bio_vm(CogEngine *e, size_t n_associacoes,
                        const char *de, const char *para, double peso)
{
    if (!e)
        return;
    e->bio_vm_associacoes = n_associacoes;
    if (de && para)
        snprintf(e->bio_vm_forte, sizeof(e->bio_vm_forte),
                 "%s -> %s", de, para);
    else
        e->bio_vm_forte[0] = '\0';
    e->bio_vm_peso = peso;
}

void cog_usar_nucleo(CogEngine *e, Brain *b)
{
    if (!e)
        return;
    e->brain = b;
}

void cog_usar_nucleo5(CogEngine *e, Nucleo5 *n)
{
    if (!e)
        return;
    e->nucleo5 = n;
}

void cog_usar_cerebro(CogEngine *e, CerebroGen *cg)
{
    if (!e)
        return;
    e->cerebro = cg;
}

void cog_usar_pensamento(CogEngine *e, ModeloPensamento *mp)
{
    if (!e)
        return;
    e->pensamento = mp;
}

void cog_usar_calculo(CogEngine *e, ModeloCalculo *mc)
{
    if (!e)
        return;
    e->calculo = mc;
}

void cog_usar_imaginacao(CogEngine *e, ModeloImaginacao *mi)
{
    if (!e)
        return;
    e->imaginacao = mi;
}

/* Episódio "pergunta:" na memória — adiado quando o gate mental
 * ainda vai julgar o turno (registro_adiado): a confirmação
 * (chat_confirmar_registro) grava estímulo+pergunta+resposta
 * final de uma vez, sem duplicar. */
static void registrar_pergunta(CogEngine *e, const char *question)
{
    char episodio[1024];
    if (!e->mem || e->registro_adiado)
        return;
    snprintf(episodio, sizeof(episodio), "pergunta: %.1000s", question);
    mem_episode(e->mem, episodio);
}


/* Intenção POSITIVA de fato (2026-12-18, conceito espúrio):
 * menção não é pergunta. Só injeta sinal de fato quem pede
 * definição/explicação; conversa comum ("meu gato dormiu",
 * "boa noite!", "ele se chama torrada") não injeta nada e o
 * gate não cobra ancoragem em fato que ninguém pediu.
 * ABR_CONCEITO_ESPURIO=0 restaura o comportamento antigo
 * (menção injeta) para ablação. */
static int conceito_espurio_ligado(void)
{
    const char *e = getenv("ABR_CONCEITO_ESPURIO");
    return !(e && strcmp(e, "0") == 0);
}

static int comeca_com(const char *s, const char *prefixo)
{
    size_t n = strlen(prefixo);
    return strncmp(s, prefixo, n) == 0 &&
           (s[n] == ' ' || s[n] == '\0' || s[n] == '?' ||
            s[n] == ',' || s[n] == '!');
}

static int eh_pergunta_fato(const char *dobrada, CogQType type)
{
    static const char *const definicao[] = {
        "o que é", "o que e", "o que significa", "o que são",
        "o que sao", "quais são", "quais sao", "qual é", "qual e",
        "quem é", "quem e", "quem foi", "me explica",
        "explica o que é", "explica o que e", "fala sobre",
        "conta sobre", "o que sabe sobre", "sabe o que é",
        "sabe o que e", "como funciona", "como acontece",
        "como se forma", NULL
    };
    const char *s = dobrada;
    size_t i;
    if (!s)
        return 0;
    while (*s == ' ')
        s++;
    /* Cláusula inicial de saudação/elogio separada por vírgula
     * não bloqueia a pergunta ("oi, o que é fotossíntese?"). */
    {
        const char *virg = strchr(s, ',');
        if (virg && virg - s <= 24)
            s = virg + 1;
        while (*s == ' ')
            s++;
    }
    for (i = 0; definicao[i]; i++)
        if (comeca_com(s, definicao[i]) ||
            strstr(s, definicao[i]))
            return 1;
    if (type == COG_PORQUE)
        return 1; /* causal: só casa por NOME (def-word barrada
                   * fora de definição, ver cog_ask) */
    return 0;
}

/* Cerca do conhece/sabe/existe: declarativa de terceiro e
 * negação não são pergunta ("isso não existe", "meu amigo
 * conhece café" voltam a ser conversa). */
static int conhece_valido(const char *dobrada, const char *entidade)
{
    static const char *const vazias[] = {
        "isso", "não", "nao", "nada", "ele", "ela", "problema",
        NULL
    };
    char *ent;
    size_t i;
    int ok = 1;
    if (!dobrada || !entidade || !entidade[0])
        return 0;
    if (strstr(dobrada, "não ") || strstr(dobrada, "nao ") ||
        strstr(dobrada, "não existe") ||
        strstr(dobrada, "nao existe"))
        return 0;
    ent = lower_dup(entidade);
    if (!ent)
        return 0;
    trim_seps(ent);
    for (i = 0; vazias[i]; i++)
        if (strcmp(ent, vazias[i]) == 0)
            ok = 0;
    free(ent);
    if (!ok)
        return 0;
    /* Sem "?" e sem 2ª pessoa no começo, "conhece X" de
     * terceiro é declarativa, não pergunta ao ABR. */
    if (!strchr(dobrada, '?') &&
        !comeca_com(dobrada, "você") && !comeca_com(dobrada, "voce") &&
        !comeca_com(dobrada, "vc") &&
        !comeca_com(dobrada, "conhece") &&
        !comeca_com(dobrada, "sabe"))
        return 0;
    return 1;
}

int cog_ask(CogEngine *e, const char *question, CogAnswer *ans)
{
    const Concept *c = NULL;
    const Concept *rel[8];
    const MemItem *hits[3];
    CogLink links[16];
    CogThought inf[16];
    char lista[1024];
    size_t n_links, n_inf, n_hits, n_rel, i;
    size_t pos = 0;
    char *pergunta_exp = NULL;  /* pergunta com as gírias expandidas */

    if (!e || !e->kb || !question || !ans)
        return -1;
    memset(ans, 0, sizeof(*ans));

    /* Expande as gírias antes de entender a fala ("o que é vc?"
     * vira "o que é você?" — MODELO.md §19.1). Se a expansão
     * falhar, usa a pergunta como está. */
    {
        size_t qlen = strlen(question);
        pergunta_exp = (char *)malloc(qlen * 4 + 64);
        if (pergunta_exp) {
            if (giria_expandir(question, pergunta_exp, qlen * 4 + 64) == 0)
                question = pergunta_exp;
            else {
                free(pergunta_exp);
                pergunta_exp = NULL;
            }
        }
    }

    ans->type = cog_parse_question(question, ans->target, sizeof(ans->target));
    ans->confidence = 0.0;
    {
        char *dobrada_f = lower_dup(question);
        ans->pergunta_fato = !conceito_espurio_ligado() ||
            eh_pergunta_fato(dobrada_f, ans->type);
        /* Tópico pelado = nome do conceito sozinho ("fotossíntese?",
         * "buraco negro"): pedido de fato. */
        if (!ans->pergunta_fato && dobrada_f) {
            char topico[COG_TARGET_MAX];
            size_t lt;
            snprintf(topico, sizeof(topico), "%s", dobrada_f);
            trim_seps(topico);
            lt = strlen(topico);
            while (lt > 0 && (topico[lt-1] == '?' ||
                              topico[lt-1] == '!' ||
                              topico[lt-1] == '.'))
                topico[--lt] = '\0';
            trim_seps(topico);
            if (topico[0] && kb_find(e->kb, topico))
                ans->pergunta_fato = 1;
        }
        free(dobrada_f);
    }

    add_thought(ans, COG_PENS_FATO, ans->target[0] ? 1.0 : 0.5,
                "pergunta do tipo '%s' sobre '%s'.",
                cog_type_name(ans->type),
                ans->target[0] ? ans->target : "(não identificado)");

    /* A pergunta é um estímulo: registra na memória (adiado se o
     * gate mental ainda vai julgar o turno). */
    if (e->mem && !e->registro_adiado)
        mem_stimulus(e->mem, question);

    /* Conta NÃO é respondida aqui: nenhuma regra de cálculo
     * passa na frente dos neurônios. Quem calcula é o modelo de
     * cálculo (cognition/modelo_calculo.c), no turno da conversa;
     * o conferente exato só valida internamente. cog_ask só
     * interpreta a fala e recupera sinais. */

    /* Identidade e autobiografia (portadas da v1.0.0 local):
     * perguntas sobre o próprio ABR não passam pela base — a
     * sinal interno é a identidade formalizada ou o resumo dos
     * episódios REAIS do hipocampo (anel de 512, incluindo os
     * sensoriais da VM). Sem identidade anexada, "quem é você?"
     * segue o caminho de antes (o corpus de conversa, via
     * chat_reply). A pergunta já virou estímulo; o episódio da
     * memória é registrado como nas outras respostas. */
    {
        char *dobrada_id = lower_dup(question);
        int pergunta_id = dobrada_id &&
                          eh_pergunta_identidade(dobrada_id);
        free(dobrada_id);
        if (e->identity &&
            (pergunta_id ||
             ((ans->type == COG_QUEM || ans->type == COG_O_QUE) &&
              alvo_eh_voce(ans->target)))) {
        char resposta[ID_ANSWER_MAX];
        if (id_answer(e->identity, resposta, sizeof(resposta)) == 0) {
            add_thought(ans, COG_PENS_FATO, 1.0,
                        "identidade: sinal interno da identidade formalizada para os neurônios verbalizarem.");
            snprintf(ans->sinal, sizeof(ans->sinal), "%s", resposta);
            ans->confidence = 1.0;
            ans->identidade = 1;
            registrar_pergunta(e, question);
            free(pergunta_exp);
            return 0;
        }
        }
    }
    /* Intenção conhece/sabe sobre/existe: entidade fora da base
     * vira sinal de limite; conhecida vira sinal de fato. Quem
     * fala é a rede de linguagem, nunca este texto pronto. */
    {
        char entidade[COG_TARGET_MAX];
        char *dobrada_c = lower_dup(question);
        int tem = dobrada_c &&
                  extrair_entidade_conhece(dobrada_c, question,
                                           entidade,
                                           sizeof(entidade));
        if (tem && !alvo_eh_voce(entidade) &&
            (!conceito_espurio_ligado() ||
             conhece_valido(dobrada_c ? dobrada_c : "", entidade))) {
            const Concept *c_ent = identify_concept(e->kb, entidade, 1);
            ans->pergunta_fato = 1;
            snprintf(ans->target, sizeof(ans->target), "%s", entidade);
            if (c_ent && c_ent->definition) {
                add_thought(ans, COG_PENS_FATO, 1.0,
                            "conheço '%s': está na base.", entidade);
                snprintf(ans->sinal, sizeof(ans->sinal),
                         "Conheço sim, Senhor. %s", c_ent->definition);
                ans->confidence = 1.0;
                ans->found = 1;
                ans->concept = c_ent;
            } else {
                add_thought(ans, COG_PENS_FATO, 0.0,
                            "'%s' não está na minha base.", entidade);
                snprintf(ans->sinal, sizeof(ans->sinal),
                         "Não conheço %s, Senhor.", entidade);
                ans->confidence = 0.0;
                ans->nao_conhece = 1;
            }
            registrar_pergunta(e, question);
            free(dobrada_c);
            free(pergunta_exp);
            return 0;
        }
        free(dobrada_c);
    }
    {
        char tema[BIO_TEMA_MAX];
        int bio_tipo = bio_eh_pergunta(question, tema, sizeof(tema));
        if (bio_tipo > 0) {
            char resumo[BIO_TEXTO_MAX];
            int ok = 0;
            if (bio_tipo == 2) {
                BioResumo r;
                bio_resumo(&e->ch, e->log_path, &r);
                if (e->bio_vm_associacoes > 0) {
                    char de[64] = "", para[64] = "";
                    /* bio_vm_forte guarda "de -> para". */
                    if (sscanf(e->bio_vm_forte, "%63s -> %63s",
                               de, para) == 2)
                        bio_definir_vm(&r, e->bio_vm_associacoes,
                                       de, para, e->bio_vm_peso);
                    else
                        bio_definir_vm(&r, e->bio_vm_associacoes,
                                       NULL, NULL, 0.0);
                }
                ok = bio_texto(&r, resumo, sizeof(resumo)) == 0;
            } else {
                ok = bio_lembra(&e->ch, tema, resumo,
                                sizeof(resumo)) >= 0;
            }
            if (ok) {
                size_t alen;
                add_thought(ans, COG_PENS_MEMORIA, 1.0,
                            "memória autobiográfica: respondo com os episódios do hipocampo.");
                alen = strlen(resumo);
                if (alen >= sizeof(ans->sinal))
                    alen = sizeof(ans->sinal) - 1;
                memcpy(ans->sinal, resumo, alen);
                ans->sinal[alen] = '\0';
                ans->confidence = 1.0;
                ans->bio = 1;
                registrar_pergunta(e, question);
                free(pergunta_exp);
                return 0;
            }
        }
    }

    /* 2. Identificar o conceito. */
    c = identify_concept(e->kb, ans->target,
                         ans->pergunta_fato &&
                         ans->type != COG_PORQUE);
    if (c) {
        ans->concept = c;
        ans->found = 1;
        if (c->category) {
            add_thought(ans, COG_PENS_FATO, 1.0,
                        "conceito '%s' encontrado na base (categoria: %s).",
                        c->name, c->category);
        } else {
            add_thought(ans, COG_PENS_FATO, 1.0,
                        "conceito '%s' encontrado na base.", c->name);
        }
    } else {
        add_thought(ans, COG_PENS_FATO, 0.0,
                    "nenhum conceito encontrado para '%s'.",
                    ans->target[0] ? ans->target : "(vazio)");
        /* Quem se relaciona com o alvo pode ajudar mesmo sem o
         * conceito existir. */
        n_rel = kb_related_to(e->kb, ans->target, rel, 8);
        if (n_rel > 0) {
            char nomes[512];
            size_t p2 = 0;
            for (i = 0; i < n_rel; i++)
                append_text(nomes, sizeof(nomes), &p2, "%s%s",
                            i ? ", " : "", rel[i]->name);
            add_thought(ans, COG_PENS_ASSOCIACAO, 0.3,
                        "%s se relaciona(m) com '%s'.", nomes, ans->target);
        }
    }

    if (c) {
        /* 3. Recuperar conhecimentos: definição, propriedades,
         * relações e o que a memória lembra. */
        if (c->definition) {
            add_thought(ans, COG_PENS_FATO, 1.0, "definição: %s",
                        c->definition);
            /* Relembrar o fato fortalece a memória dele. */
            if (e->mem && ans->pergunta_fato)
                mem_remember(e->mem, c->definition);
        }
        if (c->n_properties > 0 &&
            join_list(lista, sizeof(lista), c->properties,
                      c->n_properties) >= 0) {
            add_thought(ans, COG_PENS_FATO, 1.0, "propriedades: %s.",
                        lista);
        }
        if (c->n_relations > 0 &&
            join_list(lista, sizeof(lista), c->relations,
                      c->n_relations) >= 0) {
            add_thought(ans, COG_PENS_ASSOCIACAO, 0.7, "relações: %s.",
                        lista);
        }
        if (e->mem) {
            n_hits = mem_recall(e->mem, c->name, hits, 3);
            for (i = 0; i < n_hits; i++) {
                add_thought(ans, COG_PENS_MEMORIA, 0.9, "memória: %s",
                            hits[i]->text);
            }
        }

        /* 4. Ativar associações. */
        n_links = cog_activate(e->kb, e->mem, c->name, links, 16);
        for (i = 0; i < n_links; i++) {
            if (links[i].from_memory) {
                add_thought(ans, COG_PENS_ASSOCIACAO, links[i].confidence,
                            "memória: %s lembra %s.", c->name, links[i].name);
            } else if (links[i].depth == 1) {
                add_thought(ans, COG_PENS_ASSOCIACAO, links[i].confidence,
                            "%s também se relaciona com %s.",
                            links[i].name, c->name);
            } else {
                add_thought(ans, COG_PENS_ASSOCIACAO, links[i].confidence,
                            "%s lembra %s (associação indireta).",
                            c->name, links[i].name);
            }
        }

        /* 6. Desenvolver novos pensamentos (inferências). */
        n_inf = cog_infer(e->kb, c, inf, 16);
        for (i = 0; i < n_inf; i++)
            add_thought(ans, inf[i].kind, inf[i].confidence, "%s",
                        inf[i].text);

        /* Sugestão do modelo (se houver rede): a continuação mais
         * provável da definição. */
        if (e->net && e->vocab && c->definition) {
            char palavra[128];
            double prob = 0.0;
            if (model_suggest(e->net, e->vocab, c->definition,
                              palavra, sizeof(palavra), &prob)) {
                add_thought(ans, COG_PENS_MODELO, prob,
                            "o modelo sugere a continuação '%s' (prob. %.2f).",
                            palavra, prob);
            }
        }

        /* 7. Construir a conclusão e responder. */
        if (c->definition) {
            append_text(ans->sinal, sizeof(ans->sinal), &pos, "%s",
                        c->definition);
            ans->confidence = 1.0;
        } else if (c->category) {
            append_text(ans->sinal, sizeof(ans->sinal), &pos,
                        "%s é da categoria %s.", c->name, c->category);
            ans->confidence = 0.8;
        } else if (c->n_properties > 0 &&
                   join_list(lista, sizeof(lista), c->properties,
                             c->n_properties) >= 0) {
            append_text(ans->sinal, sizeof(ans->sinal), &pos,
                        "%s tem %s.", c->name, lista);
            ans->confidence = 0.8;
        } else {
            append_text(ans->sinal, sizeof(ans->sinal), &pos,
                        "%s está na base, mas não tenho definição nem propriedades dele.",
                        c->name);
            ans->confidence = 0.5;
        }
        if (c->definition && c->n_properties > 0 &&
            join_list(lista, sizeof(lista), c->properties,
                      c->n_properties) >= 0) {
            append_text(ans->sinal, sizeof(ans->sinal), &pos,
                        " %s tem %s.", c->name, lista);
        }
        if (c->n_relations > 0 &&
            join_list(lista, sizeof(lista), c->relations,
                      c->n_relations) >= 0) {
            append_text(ans->sinal, sizeof(ans->sinal), &pos,
                        " %s se relaciona com %s.", c->name, lista);
        }
        if (n_inf > 0) {
            append_text(ans->sinal, sizeof(ans->sinal), &pos,
                        " Possível inferência: %s (confiança %.1f — é uma sugestão, não um fato.)",
                        inf[0].text, inf[0].confidence);
        }
    } else {
        /* Sem conceito: resposta honesta de "não sei". */
        if (!ans->target[0]) {
            snprintf(ans->sinal, sizeof(ans->sinal),
                     "Não consegui identificar sobre o que é a pergunta.");
            ans->confidence = 0.0;
        } else {
            n_rel = kb_related_to(e->kb, ans->target, rel, 8);
            if (n_rel > 0) {
                char nomes[512];
                size_t p2 = 0;
                for (i = 0; i < n_rel; i++)
                    append_text(nomes, sizeof(nomes), &p2, "%s%s",
                                i ? ", " : "", rel[i]->name);
                snprintf(ans->sinal, sizeof(ans->sinal),
                         "Não encontrei '%s' na base de conhecimento, mas %s se relaciona(m) com %s.",
                         ans->target, nomes, ans->target);
                ans->confidence = 0.3;
            } else {
                snprintf(ans->sinal, sizeof(ans->sinal),
                         "Não encontrei '%s' na base de conhecimento.",
                         ans->target);
                ans->confidence = 0.0;
            }
        }
    }

    /* A troca vira um episódio da memória. */
    registrar_pergunta(e, question);
    free(pergunta_exp);
    return 0;
}

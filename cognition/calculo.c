/* ABR — Artificial Brain Runtime
 * cognition/calculo.c — Conta simples (v0.9.1, MODELO.md §19.3)
 *
 * Aritmética por REGRA: detecta a conta na pergunta e calcula.
 * Não é aprendizado — é um avaliador pequeno e documentado:
 * números e operadores com precedência (* e / antes de + e -).
 */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "calculo.h"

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

/* ---------------- limpeza da pergunta ---------------- */

/* Tira espaços (e vírgulas soltas) das pontas, no lugar. */
static void trim_espacos(char *s)
{
    size_t len = strlen(s), a = 0, b = len;
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == ',' ||
                     s[a] == '\n' || s[a] == '\r'))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' ||
                     s[b - 1] == ',' || s[b - 1] == '\n' ||
                     s[b - 1] == '\r'))
        b--;
    if (a > 0)
        memmove(s, s + a, b - a);
    s[b - a] = '\0';
}

/* Aberturas que podem vir antes da conta ("quanto é 3 + 5?",
 * "ta mas 2+2", "calcule 10 - 3") e enchimento de conversa
 * ("e", "mas", "olha"). Do mais longo para o mais curto — a
 * ordem importa ("quanto é" antes de "quanto"). */
static const char *CALC_PREFIXOS[] = {
    "quantos são", "quantos sao", "quanto é", "quanto e",
    "quanto dá", "quanto da", "quanto", "qual é", "qual e",
    "qual", "o que é", "o que e", "calcule", "calcula",
    "me diz", "me diga", "diga", "responda", "soma", "some",
    "está", "ta", "tá", "mas", "então", "entao", "olha",
    "bom", "ora", "agora", "senhor", "e aí", "e",
    NULL
};

/* Tira um prefixo do começo de `s` (no lugar): o prefixo tem
 * que ser seguido de espaço, vírgula ou fim. Devolve 1 se
 * tirou. */
static int tira_prefixo(char *s)
{
    int i;
    for (i = 0; CALC_PREFIXOS[i]; i++) {
        size_t pl = strlen(CALC_PREFIXOS[i]);
        if (strncmp(s, CALC_PREFIXOS[i], pl) == 0 &&
            (s[pl] == ' ' || s[pl] == ',' || s[pl] == '\0')) {
            memmove(s, s + pl, strlen(s + pl) + 1);
            trim_espacos(s);
            return 1;
        }
    }
    return 0;
}

/* Tira o fim da pergunta: "?", ".", "!", "=" e os fechos
 * "é quanto" / "quanto" / "é" ("2+2 é quanto?"). */
static void tira_fim(char *s)
{
    size_t len;
    int mudou;
    do {
        mudou = 0;
        trim_espacos(s);
        len = strlen(s);
        if (len > 0 && (s[len - 1] == '?' || s[len - 1] == '.' ||
                        s[len - 1] == '!' || s[len - 1] == '=')) {
            s[len - 1] = '\0';
            mudou = 1;
            continue;
        }
        /* Fecho em palavras: tem que ter espaço antes. */
        {
            const char *fechos[] = { " é quanto", " quanto", " é", NULL };
            int i;
            for (i = 0; fechos[i]; i++) {
                size_t fl = strlen(fechos[i]);
                if (len > fl && strcmp(s + len - fl, fechos[i]) == 0) {
                    s[len - fl] = '\0';
                    mudou = 1;
                    break;
                }
            }
        }
    } while (mudou);
    trim_espacos(s);
}

/* ---------------- avaliação ---------------- */

#define CALC_MAX_TERMOS 32      /* números da conta */
#define CALC_MAX_VALOR 1000000000.0  /* maior número aceito */

enum { OP_SOMA = 0, OP_SUB, OP_MULT, OP_DIV };

typedef struct {
    double nums[CALC_MAX_TERMOS];
    int ops[CALC_MAX_TERMOS];           /* OP_* entre nums[i] e nums[i+1] */
    char op_txt[CALC_MAX_TERMOS][16];   /* como mostrar o operador */
    int n_digitos[CALC_MAX_TERMOS];     /* dígitos da parte inteira */
    int n_frac[CALC_MAX_TERMOS];        /* 1 se tinha casa decimal */
    int n_nums;
    int n_ops;
} CalcExpr;

/* 1 se o byte é letra (ASCII ou byte >= 0x80, parte de UTF-8). */
static int eh_letra(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}

/* Lê um número em `*p`: sinal opcional colado, dígitos, ponto ou
 * vírgula decimal opcional. Escreve o valor e quantos dígitos
 * tinha a parte inteira (0 se não era número). Avança `*p`. */
static int ler_numero(const char **p, double *valor, int *digitos,
                      int *tem_frac)
{
    const char *s = *p;
    int sinal = 1, ndig = 0, nfrac = 0;
    double v = 0.0, frac = 0.0, div = 1.0;
    if (*s == '+' || *s == '-') {
        if (s[1] >= '0' && s[1] <= '9')
            sinal = (*s == '-') ? -1 : 1;
        else
            return 0;
        s++;
    }
    if (!(*s >= '0' && *s <= '9'))
        return 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10.0 + (*s - '0');
        ndig++;
        s++;
    }
    if ((*s == '.' || *s == ',') && s[1] >= '0' && s[1] <= '9') {
        s++;
        while (*s >= '0' && *s <= '9') {
            frac = frac * 10.0 + (*s - '0');
            div *= 10.0;
            nfrac++;
            s++;
        }
        v += frac / div;
    }
    if (ndig > 9 || v > CALC_MAX_VALOR)
        return 0;
    *valor = sinal * v;
    *digitos = ndig;
    *tem_frac = nfrac > 0;
    *p = s;
    return 1;
}

/* Lê uma palavra (letras) em `*p` para `buf` (até 31 bytes).
 * Devolve 1 se leu alguma. */
static int ler_palavra(const char **p, char *buf, size_t buf_size)
{
    const char *s = *p;
    size_t n = 0;
    if (!eh_letra((unsigned char)*s))
        return 0;
    while (eh_letra((unsigned char)*s) && n + 1 < buf_size)
        buf[n++] = *s++;
    buf[n] = '\0';
    *p = s;
    return n > 0;
}

/* Lê um operador em `*p`: símbolo (+ - * / x ×) ou palavra
 * (mais, menos, vezes, dividido [por], sobre). Escreve o tipo e
 * o texto para mostrar. Devolve 1 ou 0. */
static int ler_operador(const char **p, int *op, char *txt,
                        size_t txt_size)
{
    const char *s = *p;
    char palavra[32];
    if (*s == '+') { *op = OP_SOMA; snprintf(txt, txt_size, "+"); *p = s + 1; return 1; }
    if (*s == '-') { *op = OP_SUB; snprintf(txt, txt_size, "-"); *p = s + 1; return 1; }
    if (*s == '*') { *op = OP_MULT; snprintf(txt, txt_size, "*"); *p = s + 1; return 1; }
    if (*s == '/') { *op = OP_DIV; snprintf(txt, txt_size, "/"); *p = s + 1; return 1; }
    if (*s == 'x' || *s == 'X') { *op = OP_MULT; snprintf(txt, txt_size, "x"); *p = s + 1; return 1; }
    if ((unsigned char)s[0] == 0xC3 && (unsigned char)s[1] == 0x97) {
        *op = OP_MULT; snprintf(txt, txt_size, "×"); *p = s + 2; return 1;
    }
    if (!ler_palavra(&s, palavra, sizeof(palavra)))
        return 0;
    if (strcmp(palavra, "mais") == 0) { *op = OP_SOMA; snprintf(txt, txt_size, "mais"); }
    else if (strcmp(palavra, "menos") == 0) { *op = OP_SUB; snprintf(txt, txt_size, "menos"); }
    else if (strcmp(palavra, "vezes") == 0) { *op = OP_MULT; snprintf(txt, txt_size, "vezes"); }
    else if (strcmp(palavra, "sobre") == 0) { *op = OP_DIV; snprintf(txt, txt_size, "sobre"); }
    else if (strcmp(palavra, "dividido") == 0) {
        /* "dividido por 3": o "por" é parte do operador. */
        const char *t = s;
        char prox[32];
        while (*t == ' ')
            t++;
        if (ler_palavra(&t, prox, sizeof(prox)) &&
            strcmp(prox, "por") == 0)
            s = t;
        *op = OP_DIV;
        snprintf(txt, txt_size, "dividido por");
    } else {
        return 0;
    }
    *p = s;
    return 1;
}

/* Avalia a expressão com precedência (* e / antes de + e -).
 * Devolve 1 e o resultado, ou 0 (divisão por zero). */
static int avaliar(CalcExpr *e, double *resultado)
{
    double nums[CALC_MAX_TERMOS];
    int ops[CALC_MAX_TERMOS];
    int n_nums = e->n_nums, n_ops = e->n_ops, i, j;
    for (i = 0; i < n_nums; i++)
        nums[i] = e->nums[i];
    for (i = 0; i < n_ops; i++)
        ops[i] = e->ops[i];
    /* Primeiro * e /. */
    for (i = 0; i < n_ops; i++) {
        if (ops[i] == OP_MULT || ops[i] == OP_DIV) {
            if (ops[i] == OP_DIV && nums[i + 1] == 0.0)
                return 0;
            nums[i] = (ops[i] == OP_MULT)
                          ? nums[i] * nums[i + 1]
                          : nums[i] / nums[i + 1];
            for (j = i + 1; j < n_nums - 1; j++)
                nums[j] = nums[j + 1];
            for (j = i; j < n_ops - 1; j++)
                ops[j] = ops[j + 1];
            n_nums--;
            n_ops--;
            i--;
        }
    }
    /* Depois + e -, da esquerda para a direita. */
    for (i = 0; i < n_ops; i++) {
        if (ops[i] == OP_SOMA)
            nums[0] += nums[i + 1];
        else if (ops[i] == OP_SUB)
            nums[0] -= nums[i + 1];
    }
    *resultado = nums[0];
    return 1;
}

/* Escreve o número em pt-BR: inteiro sem casas ("4"), decimal
 * com vírgula e até 2 casas, sem zeros à toa ("2,5", "3,33"). */
static void formatar_numero(double v, char *out, size_t out_size)
{
    double arred = round(v);
    if (fabs(v - arred) < 1e-9 && fabs(v) < 1e15) {
        snprintf(out, out_size, "%lld", (long long)arred);
        return;
    }
    {
        char tmp[64];
        size_t len, i;
        snprintf(tmp, sizeof(tmp), "%.2f", v);
        len = strlen(tmp);
        while (len > 0 && tmp[len - 1] == '0')
            tmp[--len] = '\0';
        if (len > 0 && tmp[len - 1] == '.')
            tmp[--len] = '\0';
        for (i = 0; i < len; i++) {
            if (tmp[i] == '.')
                tmp[i] = ',';
        }
        snprintf(out, out_size, "%s", tmp);
    }
}

/* 1 se a expressão parece uma data (2026-12-07): 3 números,
 * todos os operadores '-', o primeiro com 4 dígitos inteiros.
 * Data não é conta. */
static int parece_data(const CalcExpr *e)
{
    int i;
    if (e->n_nums != 3 || e->n_ops != 2)
        return 0;
    if (e->n_digitos[0] != 4 || e->n_frac[0])
        return 0;
    for (i = 0; i < 2; i++) {
        if (e->ops[i] != OP_SUB)
            return 0;
    }
    return 1;
}

int cog_calcular(const char *texto, char *resposta, size_t resposta_size)
{
    char *doblado = NULL;
    CalcExpr e;
    const char *p;
    double resultado = 0.0;
    int rc = 0;

    if (!texto || !resposta || resposta_size == 0)
        return 0;
    doblado = lower_dup(texto);
    if (!doblado)
        return 0;

    /* Limpa a pergunta: tira aberturas e fechos, sobra a conta. */
    trim_espacos(doblado);
    while (tira_prefixo(doblado))
        ;
    tira_fim(doblado);
    while (tira_prefixo(doblado))
        ;
    tira_fim(doblado);
    if (doblado[0] == '\0')
        goto fim;

    /* A conta: número (operador número)+ e nada mais. */
    memset(&e, 0, sizeof(e));
    p = doblado;
    while (*p == ' ')
        p++;
    for (;;) {
        double valor = 0.0;
        int digitos = 0, tem_frac = 0;
        if (e.n_nums >= CALC_MAX_TERMOS)
            goto fim;
        if (!ler_numero(&p, &valor, &digitos, &tem_frac))
            goto fim;
        e.nums[e.n_nums] = valor;
        e.n_digitos[e.n_nums] = digitos;
        e.n_frac[e.n_nums] = tem_frac;
        e.n_nums++;
        while (*p == ' ')
            p++;
        if (*p == '\0')
            break;
        if (e.n_ops >= CALC_MAX_TERMOS)
            goto fim;
        if (!ler_operador(&p, &e.ops[e.n_ops],
                          e.op_txt[e.n_ops],
                          sizeof(e.op_txt[e.n_ops])))
            goto fim;
        e.n_ops++;
        while (*p == ' ')
            p++;
        if (*p == '\0')
            goto fim;  /* operador sem número depois */
    }
    if (e.n_nums < 2 || e.n_ops != e.n_nums - 1)
        goto fim;
    if (parece_data(&e))
        goto fim;

    /* Monta a resposta: "<conta> = <resultado>, Senhor." */
    {
        char conta[512];
        size_t pos = 0;
        int i;
        conta[0] = '\0';
        for (i = 0; i < e.n_nums; i++) {
            char num[64];
            formatar_numero(e.nums[i], num, sizeof(num));
            if (i > 0) {
                size_t l = strlen(e.op_txt[i - 1]);
                if (pos + l + 3 >= sizeof(conta))
                    goto fim;
                memcpy(conta + pos, " ", 1);
                pos += 1;
                memcpy(conta + pos, e.op_txt[i - 1], l);
                pos += l;
                memcpy(conta + pos, " ", 1);
                pos += 1;
            }
            if (pos + strlen(num) + 1 >= sizeof(conta))
                goto fim;
            memcpy(conta + pos, num, strlen(num));
            pos += strlen(num);
            conta[pos] = '\0';
        }
        if (!avaliar(&e, &resultado)) {
            snprintf(resposta, resposta_size,
                     "Não dá para dividir por zero, Senhor.");
            rc = 1;
            goto fim;
        }
        {
            char res_txt[64];
            formatar_numero(resultado, res_txt, sizeof(res_txt));
            snprintf(resposta, resposta_size, "%s = %s, Senhor.",
                     conta, res_txt);
            rc = 1;
        }
    }

fim:
    free(doblado);
    return rc;
}

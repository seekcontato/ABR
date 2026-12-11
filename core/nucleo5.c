/* ABR — Artificial Brain Runtime
 * core/nucleo5.c — Núcleo compacto de 5M (v1.0.0, modo único)
 *
 * Implementação da divisão do Sergio (ver nucleo5.h):
 * - neurônio: 4 B (potencial int8 escala 1/32, energia, limiar,
 *   flags); sinapse: 4 B (peso int8, alvo uint16 LOCAL ao bloco,
 *   traço int8 de aprendizado);
 * - 3 regiões (Ativação 50% / Memória 45% / Tokens 5%) com
 *   densidades 32/8/8, todas as sinapses locais ao bloco;
 * - pontes entre regiões no passo (o motor estimula o espelho do
 *   neurônio que disparou na próxima região do ciclo);
 * - crescimento em degraus de +327.680 por sqrt(livros), máx 4
 *   degraus, guarda de 512 MiB, e reciclagem/poda no teto.
 *
 * Tudo determinístico (hash splitmix64, nada de rand()): a mesma
 * semeadura gera sempre o mesmo núcleo.
 */
#include <stdlib.h>
#include <string.h>
#include "nucleo5.h"

/* Neurônios por degrau em cada região (50/45/5 de 327.680). */
static const size_t n5_degrau_regiao[N5_N_REGIOES] =
    {163840, 147456, 16384};

/* Constantes da dinâmica compacta (espelho do modelo float). */
#define N5_DECAIMENTO 85    /* potencial x 0,85 por passo */
#define N5_LIMIAR_BASE 32   /* limiar 1,0 em unidades de 1/32 */
#define N5_LIMIAR_MIN -16   /* limiar 0,5 */
#define N5_LIMIAR_MAX 32    /* limiar 2,0 */
#define N5_ENERGIA_MIN 51   /* 0,2 x 255: energia mínima p/ disparar */
#define N5_ENERGIA_CUSTO 38 /* 0,15 x 255 por disparo */
#define N5_ENERGIA_RECUP 13 /* 0,05 x 255 por passo em repouso */
#define N5_ESTIMULO 64      /* estímulo 2,0 em unidades de 1/32 */
#define N5_HEBB_LTP 6       /* traço por disparo conjunto */
#define N5_HEBB_LTD 2       /* traço por disparo sem resposta */
#define N5_RECICLAR_MAX 64  /* neurônios reciclados por chamada */

/* --- utilidades --- */

/* splitmix64: hash determinístico de 64 bits. */
static uint64_t n5_hash(uint64_t x)
{
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

/* Raiz quadrada inteira (Newton): floor(sqrt(x)). */
static size_t n5_isqrt(size_t x)
{
    size_t r, y;
    if (x == 0)
        return 0;
    r = x;
    y = (r + 1) / 2;
    while (y < r) {
        r = y;
        y = (r + x / r) / 2;
    }
    return r;
}

/* Soma saturante em int8. */
static int8_t n5_s8(int v)
{
    if (v > 127)
        return 127;
    if (v < -128)
        return -128;
    return (int8_t)v;
}

int8_t n5_q8(double peso)
{
    double q;
    if (peso > 1.0)
        peso = 1.0;
    if (peso < -1.0)
        peso = -1.0;
    q = peso * 127.0;
    return (int8_t)(q >= 0.0 ? q + 0.5 : q - 0.5);
}

double n5_dq8(int8_t q)
{
    return (double)q / 127.0;
}

const char *n5_regiao_nome(int regiao)
{
    switch (regiao) {
    case N5_ATIVACAO:
        return "ativacao";
    case N5_MEMORIA:
        return "memoria";
    case N5_TOKENS:
        return "tokens";
    default:
        return "?";
    }
}

size_t n5_regiao_fracao(int regiao)
{
    switch (regiao) {
    case N5_ATIVACAO:
        return 50;
    case N5_MEMORIA:
        return 45;
    case N5_TOKENS:
        return 5;
    default:
        return 0;
    }
}

int n5_densidade(int regiao)
{
    switch (regiao) {
    case N5_ATIVACAO:
        return N5_DENS_ATIVACAO;
    case N5_MEMORIA:
        return N5_DENS_MEMORIA;
    case N5_TOKENS:
        return N5_DENS_TOKENS;
    default:
        return 0;
    }
}

size_t n5_base_neuronios(int regiao)
{
    return (size_t)N5_BASE_NEURONIOS * n5_regiao_fracao(regiao) / 100;
}

size_t n5_degraus_para_livros(size_t n_livros)
{
    size_t d = n5_isqrt(n_livros);
    return d > N5_MAX_DEGRAUS ? N5_MAX_DEGRAUS : d;
}

/* --- estrutura --- */

void n5_init(Nucleo5 *n)
{
    const char *env;
    memset(n, 0, sizeof *n);
    n->ram_max_bytes = (size_t)N5_RAM_MAX_MB * 1024u * 1024u;
    env = getenv("ABR_NUCLEO5_RAM_MAX_MB");
    if (env && env[0]) {
        long mb = atol(env);
        if (mb > 0)
            n->ram_max_bytes = (size_t)mb * 1024u * 1024u;
    }
}

static void n5_liberar_bloco(N5Bloco *b)
{
    free(b->v);
    free(b->e);
    free(b->th);
    free(b->fl);
    free(b->w);
    free(b->tgt);
    free(b->tr);
    memset(b, 0, sizeof *b);
}

void n5_free(Nucleo5 *n)
{
    int r;
    size_t b;
    if (!n)
        return;
    for (r = 0; r < N5_N_REGIOES; r++) {
        for (b = 0; b < n->regiao[r].n_blocos; b++)
            n5_liberar_bloco(&n->regiao[r].blocos[b]);
        free(n->regiao[r].blocos);
    }
    free(n->token_palavra);
    free(n->ativos);
    memset(n, 0, sizeof *n);
}

/* Resolve (região, índice) -> bloco e índice local. 0 = inválido. */
static int n5_resolver(Nucleo5 *n, int r, size_t idx, N5Bloco **bp,
                       size_t *lip)
{
    size_t bloco, li;
    if (r < 0 || r >= N5_N_REGIOES)
        return 0;
    bloco = idx / N5_BLOCK;
    li = idx % N5_BLOCK;
    if (bloco >= n->regiao[r].n_blocos)
        return 0;
    *bp = &n->regiao[r].blocos[bloco];
    if (li >= (*bp)->n_neuronios)
        return 0;
    *lip = li;
    return 1;
}

/* Traz um neurônio para a fileira (se já não estiver). */
static void n5_tocar(Nucleo5 *n, int r, size_t idx)
{
    N5Bloco *b;
    size_t li;
    if (!n5_resolver(n, r, idx, &b, &li))
        return;
    if (b->fl[li] & N5_FL_ATIVO)
        return;
    if (n->n_ativos >= n->cap_ativos) {
        size_t ncap = n->cap_ativos ? n->cap_ativos * 2 : 1024;
        uint32_t *p =
            (uint32_t *)realloc(n->ativos, ncap * sizeof(uint32_t));
        if (!p)
            return;
        n->ativos = p;
        n->cap_ativos = ncap;
    }
    b->fl[li] |= N5_FL_ATIVO;
    n->ativos[n->n_ativos++] = ((uint32_t)r << 24) | (uint32_t)idx;
}

/* --- contagem e RAM --- */

size_t n5_n_neuronios_regiao(const Nucleo5 *n, int regiao)
{
    if (regiao < 0 || regiao >= N5_N_REGIOES)
        return 0;
    return n->regiao[regiao].n_neuronios;
}

size_t n5_n_neuronios(const Nucleo5 *n)
{
    size_t total = 0;
    int r;
    for (r = 0; r < N5_N_REGIOES; r++)
        total += n->regiao[r].n_neuronios;
    return total;
}

size_t n5_n_sinapses_regiao(const Nucleo5 *n, int regiao)
{
    if (regiao < 0 || regiao >= N5_N_REGIOES)
        return 0;
    return n->regiao[regiao].n_neuronios *
           (size_t)n5_densidade(regiao);
}

size_t n5_n_sinapses(const Nucleo5 *n)
{
    size_t total = 0;
    int r;
    for (r = 0; r < N5_N_REGIOES; r++)
        total += n5_n_sinapses_regiao(n, r);
    return total;
}

size_t n5_n_ativos(const Nucleo5 *n)
{
    return n->n_ativos;
}

uint64_t n5_disparos(const Nucleo5 *n)
{
    return n->disparos;
}

size_t n5_bytes_estimados(size_t total_neuronios)
{
    size_t ativ = total_neuronios * 50 / 100;
    size_t mem = total_neuronios * 45 / 100;
    size_t tok = total_neuronios - ativ - mem;
    size_t sinapses = ativ * (size_t)N5_DENS_ATIVACAO +
                      mem * (size_t)N5_DENS_MEMORIA +
                      tok * (size_t)N5_DENS_TOKENS;
    /* neurônios 4 B + sinapses 4 B + mapa token->palavra 4 B. */
    return total_neuronios * 4 + sinapses * 4 + tok * 4;
}

size_t n5_bytes(const Nucleo5 *n)
{
    size_t bytes = 0;
    int r;
    size_t b;
    for (r = 0; r < N5_N_REGIOES; r++) {
        int dens = n5_densidade(r);
        for (b = 0; b < n->regiao[r].n_blocos; b++) {
            size_t nn = n->regiao[r].blocos[b].n_neuronios;
            bytes += nn * 4; /* neurônio */
            bytes += nn * (size_t)dens * 4; /* sinapse 4 B */
        }
    }
    bytes += n->token_cap * 4; /* mapa palavra->token */
    bytes += n->cap_ativos * 4; /* fileira */
    return bytes;
}

void n5_set_ram_max(Nucleo5 *n, size_t bytes)
{
    if (n)
        n->ram_max_bytes = bytes;
}

/* --- construção --- */

/* Anexa um bloco de `n_neuronios` neurônios à região r (energia
 * cheia, resto zerado). Retorna o índice do bloco ou -1. */
static int n5_alocar_bloco(Nucleo5 *n, int r, size_t n_neuronios)
{
    N5RegiaoSt *reg = &n->regiao[r];
    N5Bloco *bl;
    size_t dens = (size_t)n5_densidade(r);
    size_t total;
    if (reg->n_blocos >= reg->cap_blocos) {
        size_t ncap = reg->cap_blocos ? reg->cap_blocos * 2 : 4;
        N5Bloco *p = (N5Bloco *)realloc(reg->blocos,
                                        ncap * sizeof(N5Bloco));
        if (!p)
            return -1;
        reg->blocos = p;
        reg->cap_blocos = ncap;
    }
    bl = &reg->blocos[reg->n_blocos];
    memset(bl, 0, sizeof *bl);
    bl->n_neuronios = n_neuronios;
    total = n_neuronios * dens;
    bl->v = (int8_t *)calloc(n_neuronios, sizeof(int8_t));
    bl->e = (uint8_t *)malloc(n_neuronios * sizeof(uint8_t));
    bl->th = (int8_t *)calloc(n_neuronios, sizeof(int8_t));
    bl->fl = (uint8_t *)calloc(n_neuronios, sizeof(uint8_t));
    bl->w = (int8_t *)malloc(total * sizeof(int8_t));
    bl->tgt = (uint16_t *)malloc(total * sizeof(uint16_t));
    bl->tr = (int8_t *)calloc(total, sizeof(int8_t));
    if (!bl->v || !bl->e || !bl->th || !bl->fl || !bl->w || !bl->tgt ||
        !bl->tr) {
        n5_liberar_bloco(bl);
        return -1;
    }
    memset(bl->e, 0xFF, n_neuronios * sizeof(uint8_t));
    reg->n_neuronios += n_neuronios;
    reg->n_blocos++;
    return (int)(reg->n_blocos - 1);
}

/* Gera as sinapses de um bloco (determinísticas): cada neurônio
 * liga-se a `dens` alvos dentro do PRÓPRIO bloco (o índice uint16
 * só endereça o bloco), com peso pseudo-aleatório em [-0,25, 0,75].
 * Bloco com 1 neurônio: sinapses zeradas (sem auto-ligação). */
static void n5_gerar_sinapses_bloco(Nucleo5 *n, int r, size_t b)
{
    N5Bloco *bl = &n->regiao[r].blocos[b];
    int dens = n5_densidade(r);
    size_t base_idx = b * N5_BLOCK;
    size_t li;
    int k;
    for (li = 0; li < bl->n_neuronios; li++) {
        size_t idx = base_idx + li;
        for (k = 0; k < dens; k++) {
            uint64_t key =
                ((uint64_t)(r + 1) << 56) ^ ((uint64_t)idx << 16) ^
                ((uint64_t)(k + 1) * 0x9E3779B97F4A7C15ull);
            size_t t = li * (size_t)dens + (size_t)k;
            uint64_t h1 = n5_hash(key ^ 0xA0761D6478BD642Full);
            uint64_t h2 = n5_hash(key ^ 0xE7037ED1A0B428DBull);
            uint16_t alvo;
            if (bl->n_neuronios < 2) {
                bl->tgt[t] = (uint16_t)li;
                bl->w[t] = 0;
                bl->tr[t] = 0;
                continue;
            }
            alvo = (uint16_t)(h1 % (uint64_t)bl->n_neuronios);
            if (alvo == li)
                alvo = (uint16_t)((alvo + 1) % bl->n_neuronios);
            bl->tgt[t] = alvo;
            /* peso em [-32, 96] (q8 de [-0,25, 0,75]). */
            bl->w[t] = (int8_t)((int)(h2 % 129u) - 32);
            bl->tr[t] = 0;
        }
    }
}

int n5_reservar_bloco(Nucleo5 *n, int regiao, size_t n_neuronios)
{
    if (!n || regiao < 0 || regiao >= N5_N_REGIOES ||
        n_neuronios == 0 || n_neuronios > N5_BLOCK)
        return -1;
    return n5_alocar_bloco(n, regiao, n_neuronios);
}

int n5_estender_bloco0(Nucleo5 *n, int regiao, size_t minimo)
{
    N5RegiaoSt *reg;
    N5Bloco *bl;
    size_t dens, velho, i;
    int8_t *nv, *nth, *nw, *ntr;
    uint8_t *ne, *nfl;
    uint16_t *ntgt;
    if (!n || regiao < 0 || regiao >= N5_N_REGIOES || minimo == 0 ||
        minimo > N5_BLOCK)
        return -1;
    reg = &n->regiao[regiao];
    if (reg->n_blocos == 0)
        return -1;
    bl = &reg->blocos[0];
    if (bl->n_neuronios >= minimo)
        return 0;
    dens = (size_t)n5_densidade(regiao);
    velho = bl->n_neuronios;
    /* Realloc de cada array primeiro (ponteiros temporários): se
     * um falhar, o bloco segue intacto (n_neuronios não muda). */
    nv = (int8_t *)realloc(bl->v, minimo * sizeof(int8_t));
    ne = (uint8_t *)realloc(bl->e, minimo * sizeof(uint8_t));
    nth = (int8_t *)realloc(bl->th, minimo * sizeof(int8_t));
    nfl = (uint8_t *)realloc(bl->fl, minimo * sizeof(uint8_t));
    nw = (int8_t *)realloc(bl->w, minimo * dens * sizeof(int8_t));
    ntgt =
        (uint16_t *)realloc(bl->tgt, minimo * dens * sizeof(uint16_t));
    ntr = (int8_t *)realloc(bl->tr, minimo * dens * sizeof(int8_t));
    if (!nv || !ne || !nth || !nfl || !nw || !ntgt || !ntr)
        return -1;
    bl->v = nv;
    bl->e = ne;
    bl->th = nth;
    bl->fl = nfl;
    bl->w = nw;
    bl->tgt = ntgt;
    bl->tr = ntr;
    for (i = velho; i < minimo; i++) {
        size_t t;
        bl->v[i] = 0;
        bl->e[i] = 0xFF;
        bl->th[i] = 0;
        bl->fl[i] = 0;
        for (t = 0; t < dens; t++) {
            bl->w[i * dens + t] = 0;
            bl->tgt[i * dens + t] = 0;
            bl->tr[i * dens + t] = 0;
        }
    }
    reg->n_neuronios += minimo - velho;
    bl->n_neuronios = minimo;
    return 0;
}

int n5_semear(Nucleo5 *n, size_t total)
{
    size_t quant[N5_N_REGIOES];
    int r;
    size_t b;
    if (!n || total == 0)
        return -1;
    if (n5_n_neuronios(n) > 0)
        return -1;
    quant[N5_ATIVACAO] = total * 50 / 100;
    quant[N5_MEMORIA] = total * 45 / 100;
    quant[N5_TOKENS] = total - quant[N5_ATIVACAO] - quant[N5_MEMORIA];
    for (r = 0; r < N5_N_REGIOES; r++) {
        size_t falta = quant[r];
        while (falta > 0) {
            size_t nb = falta > N5_BLOCK ? N5_BLOCK : falta;
            if (n5_alocar_bloco(n, r, nb) < 0)
                return -1;
            falta -= nb;
        }
        for (b = 0; b < n->regiao[r].n_blocos; b++)
            n5_gerar_sinapses_bloco(n, r, b);
    }
    /* Mapa palavra->token (só Tokens): -1 = sem rótulo. */
    n->token_cap = quant[N5_TOKENS];
    n->token_palavra =
        (int32_t *)malloc(n->token_cap * sizeof(int32_t));
    if (n->token_cap > 0 && !n->token_palavra)
        return -1;
    {
        size_t i;
        for (i = 0; i < n->token_cap; i++)
            n->token_palavra[i] = -1;
    }
    return 0;
}

/* --- crescimento --- */

/* Quantos blocos há no núcleo (teto: N5_MAX_BLOCOS). */
static size_t n5_n_blocos_total(const Nucleo5 *n)
{
    size_t total = 0;
    int r;
    for (r = 0; r < N5_N_REGIOES; r++)
        total += n->regiao[r].n_blocos;
    return total;
}

int n5_crescer_degrau(Nucleo5 *n)
{
    size_t bytes_add = 0;
    size_t blocos_add = 0;
    int r;
    size_t b;
    if (!n)
        return -1;
    if (n->degraus >= N5_MAX_DEGRAUS) {
        n->teto_travado = 1;
        return 1;
    }
    /* Custo do degrau: neurônios 4 B + sinapses 4 B (+ mapa). */
    for (r = 0; r < N5_N_REGIOES; r++) {
        size_t add = n5_degrau_regiao[r];
        size_t nb = (add + N5_BLOCK - 1) / N5_BLOCK;
        bytes_add += add * (4u + 4u * (size_t)n5_densidade(r));
        if (r == N5_TOKENS)
            bytes_add += add * 4u;
        blocos_add += nb;
    }
    if (n5_n_blocos_total(n) + blocos_add > N5_MAX_BLOCOS) {
        n->teto_travado = 1;
        return 1;
    }
    if (n5_bytes(n) + bytes_add > n->ram_max_bytes) {
        n->teto_travado = 1;
        return 1;
    }
    for (r = 0; r < N5_N_REGIOES; r++) {
        size_t falta = n5_degrau_regiao[r];
        size_t b0 = n->regiao[r].n_blocos;
        while (falta > 0) {
            size_t nb = falta > N5_BLOCK ? N5_BLOCK : falta;
            if (n5_alocar_bloco(n, r, nb) < 0)
                return -1;
            falta -= nb;
        }
        if (r == N5_TOKENS) {
            size_t antes = n->token_cap;
            size_t agora = n->regiao[r].n_neuronios;
            int32_t *p = (int32_t *)realloc(
                n->token_palavra, agora * sizeof(int32_t));
            size_t i;
            if (agora > 0 && !p)
                return -1;
            n->token_palavra = p;
            n->token_cap = agora;
            for (i = antes; i < agora; i++)
                n->token_palavra[i] = -1;
        }
        for (b = b0; b < n->regiao[r].n_blocos; b++)
            n5_gerar_sinapses_bloco(n, r, b);
    }
    n->degraus++;
    return 0;
}

int n5_crescer_livros(Nucleo5 *n, size_t n_livros)
{
    size_t alvo, antes;
    if (!n)
        return -1;
    alvo = n5_degraus_para_livros(n_livros);
    antes = n->degraus;
    while (n->degraus < alvo) {
        if (n5_crescer_degrau(n) != 0)
            break;
    }
    return (int)(n->degraus - antes);
}

/* --- reciclagem / poda --- */

/* Reconstrói a fileira a partir dos bits FL_ATIVO (depois de uma
 * reciclagem que pode ter tirado neurônios dela). */
static void n5_rebuild_ativos(Nucleo5 *n)
{
    int r;
    size_t b, i;
    n->n_ativos = 0;
    for (r = 0; r < N5_N_REGIOES; r++) {
        for (b = 0; b < n->regiao[r].n_blocos; b++) {
            N5Bloco *bl = &n->regiao[r].blocos[b];
            for (i = 0; i < bl->n_neuronios; i++) {
                size_t idx;
                if (!(bl->fl[i] & N5_FL_ATIVO))
                    continue;
                idx = b * N5_BLOCK + i;
                if (n->n_ativos >= n->cap_ativos) {
                    size_t ncap =
                        n->cap_ativos ? n->cap_ativos * 2 : 1024;
                    uint32_t *p = (uint32_t *)realloc(
                        n->ativos, ncap * sizeof(uint32_t));
                    if (!p)
                        return;
                    n->ativos = p;
                    n->cap_ativos = ncap;
                }
                n->ativos[n->n_ativos++] =
                    ((uint32_t)r << 24) | (uint32_t)idx;
            }
        }
    }
}

int n5_reciclar(Nucleo5 *n)
{
    int reciclados = 0;
    uint64_t podadas = 0;
    int r;
    size_t b, i;
    if (!n)
        return -1;
    /* 1. Substituição com herança (a regra do life.c): até 64
     * neurônios fracos (nunca dispararam, nunca reciclados)
     * renascem no mesmo lugar — estado fresco, mesmas conexões
     * (mesmos alvos), peso inicial 0,1. O velho não sai do array:
     * o índice não muda, só o estado. */
    for (r = 0; r < N5_N_REGIOES && reciclados < N5_RECICLAR_MAX;
         r++) {
        int dens = n5_densidade(r);
        for (b = 0; b < n->regiao[r].n_blocos &&
                    reciclados < N5_RECICLAR_MAX;
             b++) {
            N5Bloco *bl = &n->regiao[r].blocos[b];
            for (i = 0; i < bl->n_neuronios &&
                        reciclados < N5_RECICLAR_MAX;
                 i++) {
                size_t k;
                if (bl->fl[i] &
                    (N5_FL_JA_DISPAROU | N5_FL_RECICLADO))
                    continue;
                bl->v[i] = 0;
                bl->e[i] = 255;
                bl->th[i] = 0;
                bl->fl[i] = N5_FL_RECICLADO;
                for (k = 0; k < (size_t)dens; k++) {
                    bl->w[i * (size_t)dens + k] =
                        N5_RECICLADO_PESO_Q;
                    bl->tr[i * (size_t)dens + k] = 0;
                }
                reciclados++;
            }
        }
    }
    /* 2. Poda das sinapses mais fracas: |peso| <= 2 vira 0 (um
     * peso desses já não contribui nada: |w|/4 == 0 na propagação
     * inteira, então podar não muda o comportamento — só limpa). */
    for (r = 0; r < N5_N_REGIOES; r++) {
        int dens = n5_densidade(r);
        for (b = 0; b < n->regiao[r].n_blocos; b++) {
            N5Bloco *bl = &n->regiao[r].blocos[b];
            size_t total = bl->n_neuronios * (size_t)dens;
            size_t t;
            for (t = 0; t < total; t++) {
                int8_t w = bl->w[t];
                if (w != 0 && w >= -N5_PODA_LIMIAR_Q &&
                    w <= N5_PODA_LIMIAR_Q) {
                    bl->w[t] = 0;
                    bl->tr[t] = 0;
                    podadas++;
                }
            }
        }
    }
    n->reciclados += (uint64_t)reciclados;
    n->podadas += podadas;
    n5_rebuild_ativos(n);
    return reciclados;
}

/* --- passo esparso --- */

/* Propaga um neurônio que disparou no passo anterior: suas
 * sinapses (locais ao bloco) somam w/4 ao potencial do destino. */
static void n5_propagar_fonte(Nucleo5 *n, int r, size_t idx)
{
    N5Bloco *b;
    size_t li, bloco, k;
    int dens;
    if (!n5_resolver(n, r, idx, &b, &li))
        return;
    dens = n5_densidade(r);
    bloco = idx / N5_BLOCK;
    for (k = 0; k < (size_t)dens; k++) {
        size_t t = li * (size_t)dens + k;
        uint16_t alvo = b->tgt[t];
        int8_t w = b->w[t];
        if (w == 0)
            continue;
        if (alvo >= b->n_neuronios)
            continue;
        b->v[alvo] = n5_s8((int)b->v[alvo] + w / 4);
        if (b->v[alvo] != 0)
            n5_tocar(n, r, bloco * N5_BLOCK + (size_t)alvo);
    }
}

/* Ponte entre regiões: 1 em cada 8 neurônios que dispararam
 * estimula o seu espelho (mesmo bloco, mesmo índice local) na
 * próxima região do ciclo Tokens -> Ativação -> Memória -> Tokens,
 * com peso fixo 0,5. É o que liga as regiões apesar do índice
 * local da sinapse. */
static void n5_ponte(Nucleo5 *n, int r, size_t idx)
{
    uint64_t h = n5_hash(((uint64_t)(r + 1) << 56) ^
                         ((uint64_t)idx << 8) ^ 0x5EEDB10C5EEDB10Cull);
    int nr;
    size_t bloco, li;
    N5Bloco *mb;
    if ((h & 7u) != 0)
        return;
    nr = (r + 1) % N5_N_REGIOES;
    bloco = idx / N5_BLOCK;
    li = idx % N5_BLOCK;
    if (bloco >= n->regiao[nr].n_blocos)
        return;
    mb = &n->regiao[nr].blocos[bloco];
    if (li >= mb->n_neuronios)
        return;
    mb->v[li] = n5_s8((int)mb->v[li] + N5_PONTE_PESO);
    n5_tocar(n, nr, bloco * N5_BLOCK + li);
}

/* Hebb de uma fonte: o traço da sinapse sobe quando pré e pós
 * dispararam juntos, desce quando só o pré disparou. */
static void n5_hebb_fonte(Nucleo5 *n, int r, size_t idx)
{
    N5Bloco *b;
    size_t li, k;
    int dens;
    if (!n5_resolver(n, r, idx, &b, &li))
        return;
    dens = n5_densidade(r);
    for (k = 0; k < (size_t)dens; k++) {
        size_t t = li * (size_t)dens + k;
        uint16_t alvo = b->tgt[t];
        if (alvo >= b->n_neuronios)
            continue;
        if (b->fl[alvo] & N5_FL_DISPAROU)
            b->tr[t] = n5_s8((int)b->tr[t] + N5_HEBB_LTP);
        else
            b->tr[t] = n5_s8((int)b->tr[t] - N5_HEBB_LTD);
    }
}

void n5_passo(Nucleo5 *n)
{
    size_t i, n_fontes;
    uint64_t disparos = 0;
    size_t total;
    if (!n)
        return;
    n_fontes = n->n_ativos;

    /* 1. Propagação das fontes (dispararam no passo anterior) +
     * pontes entre regiões. */
    for (i = 0; i < n_fontes; i++) {
        uint32_t aid = n->ativos[i];
        int r = (int)((aid >> 24) & 3u);
        size_t idx = (size_t)(aid & 0xFFFFFFu);
        N5Bloco *b;
        size_t li;
        if (!n5_resolver(n, r, idx, &b, &li))
            continue;
        if (!(b->fl[li] & N5_FL_PRE))
            continue;
        n5_propagar_fonte(n, r, idx);
        /* Pontes desligadas na pontuação isolada (geração no
         * cérebro): só os neurônios do modelo disparam. */
        if (!n->sem_pontes)
            n5_ponte(n, r, idx);
    }

    /* 2. Atualização da fileira: decaimento, disparo, energia. */
    for (i = 0; i < n->n_ativos; i++) {
        uint32_t aid = n->ativos[i];
        int r = (int)((aid >> 24) & 3u);
        size_t idx = (size_t)(aid & 0xFFFFFFu);
        N5Bloco *b;
        size_t li;
        int limiar, disparou = 0;
        if (!n5_resolver(n, r, idx, &b, &li))
            continue;
        b->v[li] = (int8_t)(b->v[li] * N5_DECAIMENTO / 100);
        if (b->fl[li] & N5_FL_REPOUSO) {
            b->fl[li] &= (uint8_t)~N5_FL_REPOUSO;
        } else {
            limiar = N5_LIMIAR_BASE + (int)b->th[li];
            if (b->v[li] >= limiar && b->e[li] >= N5_ENERGIA_MIN) {
                b->fl[li] |=
                    (uint8_t)(N5_FL_DISPAROU | N5_FL_JA_DISPAROU |
                              N5_FL_REPOUSO);
                b->e[li] = (uint8_t)(b->e[li] >= N5_ENERGIA_CUSTO
                                         ? b->e[li] - N5_ENERGIA_CUSTO
                                         : 0);
                b->v[li] = 0;
                disparou = 1;
                disparos++;
                n->disp_regiao[r]++;
            }
        }
        if (!disparou) {
            int e2 = (int)b->e[li] + N5_ENERGIA_RECUP;
            b->e[li] = (uint8_t)(e2 > 255 ? 255 : e2);
        }
    }

    /* 3. Hebb: as fontes do passo anterior deixam traço. */
    for (i = 0; i < n_fontes; i++) {
        uint32_t aid = n->ativos[i];
        int r = (int)((aid >> 24) & 3u);
        size_t idx = (size_t)(aid & 0xFFFFFFu);
        N5Bloco *b;
        size_t li;
        if (!n5_resolver(n, r, idx, &b, &li))
            continue;
        if (!(b->fl[li] & N5_FL_PRE))
            continue;
        n5_hebb_fonte(n, r, idx);
    }

    /* 4. Regulação: atividade alta eleva os limiares, baixa reduz
     * (só a fileira, como no Brain). */
    total = n5_n_neuronios(n);
    if (total > 0) {
        double atv = (double)disparos / (double)total;
        int delta = 0;
        if (atv > 0.8)
            delta = 1;
        else if (atv < 0.1)
            delta = -1;
        if (delta != 0) {
            for (i = 0; i < n->n_ativos; i++) {
                uint32_t aid = n->ativos[i];
                int r = (int)((aid >> 24) & 3u);
                size_t idx = (size_t)(aid & 0xFFFFFFu);
                N5Bloco *b;
                size_t li;
                int th;
                if (!n5_resolver(n, r, idx, &b, &li))
                    continue;
                th = (int)b->th[li] + delta;
                if (th > N5_LIMIAR_MAX)
                    th = N5_LIMIAR_MAX;
                if (th < N5_LIMIAR_MIN)
                    th = N5_LIMIAR_MIN;
                b->th[li] = (int8_t)th;
            }
        }
    }

    /* 5. Fim do passo: o disparo de agora vira o "pré" do próximo
     * passo; quem ficou quieto (potencial zero e sem disparo) sai
     * da fileira. */
    {
        size_t w = 0;
        for (i = 0; i < n->n_ativos; i++) {
            uint32_t aid = n->ativos[i];
            int r = (int)((aid >> 24) & 3u);
            size_t idx = (size_t)(aid & 0xFFFFFFu);
            N5Bloco *b;
            size_t li;
            if (!n5_resolver(n, r, idx, &b, &li))
                continue;
            if (b->fl[li] & N5_FL_DISPAROU)
                b->fl[li] |= N5_FL_PRE;
            else
                b->fl[li] &= (uint8_t)~N5_FL_PRE;
            b->fl[li] &= (uint8_t)~N5_FL_DISPAROU;
            if (b->v[li] != 0 || (b->fl[li] & N5_FL_PRE)) {
                n->ativos[w++] = aid;
            } else {
                b->fl[li] &= (uint8_t)~N5_FL_ATIVO;
            }
        }
        n->n_ativos = w;
    }
    n->disparos += disparos;
    n->passos++;
}

void n5_aprender(Nucleo5 *n)
{
    int r;
    size_t b, t;
    if (!n)
        return;
    for (r = 0; r < N5_N_REGIOES; r++) {
        int dens = n5_densidade(r);
        for (b = 0; b < n->regiao[r].n_blocos; b++) {
            N5Bloco *bl = &n->regiao[r].blocos[b];
            size_t total = bl->n_neuronios * (size_t)dens;
            for (t = 0; t < total; t++) {
                if (bl->tr[t] != 0) {
                    bl->w[t] = n5_s8((int)bl->w[t] + (int)bl->tr[t]);
                    bl->tr[t] = 0;
                }
            }
        }
    }
}

/* --- reconstrução compacta --- */

int n5_injetar(Nucleo5 *n, int regiao, size_t idx, int valor)
{
    N5Bloco *b;
    size_t li;
    if (!n || !n5_resolver(n, regiao, idx, &b, &li))
        return -1;
    b->v[li] = n5_s8((int)b->v[li] + valor);
    n5_tocar(n, regiao, idx);
    return 0;
}

void n5_sem_pontes(Nucleo5 *n, int sem)
{
    if (!n)
        return;
    n->sem_pontes = sem ? 1 : 0;
}

int n5_estimular_palavra(Nucleo5 *n, int word_id)
{
    size_t n_tok, idx;
    N5Bloco *b;
    size_t li;
    if (!n || word_id < 0)
        return -1;
    n_tok = n5_n_neuronios_regiao(n, N5_TOKENS);
    if (n_tok == 0)
        return -1;
    idx = (size_t)(n5_hash((uint64_t)(word_id + 0x9e3779b9u)) %
                   (uint64_t)n_tok);
    if (idx >= n->token_cap)
        return -1;
    n->token_palavra[idx] = word_id;
    if (!n5_resolver(n, N5_TOKENS, idx, &b, &li))
        return -1;
    b->v[li] = n5_s8((int)b->v[li] + N5_ESTIMULO);
    n5_tocar(n, N5_TOKENS, idx);
    return 0;
}

void n5_reconstruir(Nucleo5 *n, const int *word_ids, size_t n_ids,
                    int passos, N5Rec *out)
{
    size_t i, p;
    uint64_t disp_total_antes, disp_antes[N5_N_REGIOES];
    size_t vistos[512];
    size_t n_vistos = 0;
    memset(out, 0, sizeof *out);
    if (!n || !word_ids || n_ids == 0)
        return;
    if (n5_n_neuronios_regiao(n, N5_TOKENS) == 0)
        return;
    if (passos < 1)
        passos = 1;
    if (passos > 16)
        passos = 16;
    if (n_ids > 512)
        n_ids = 512;

    /* 1. Estimular: cada palavra acorda e rotula o seu neurônio
     * de Tokens (mesma palavra, mesmo neurônio — hash) E os seus
     * espelhos em Ativação e Memória (mesmo bloco, mesmo índice
     * local): as três regiões processam a fala em paralelo e as
     * pontes trocam o sinal entre elas durante os passos. */
    for (i = 0; i < n_ids; i++) {
        size_t n_tok = n5_n_neuronios_regiao(n, N5_TOKENS);
        size_t idx, k;
        int ja = 0;
        if (n_tok == 0)
            continue;
        idx = (size_t)(n5_hash((uint64_t)(word_ids[i] + 0x9e3779b9u)) %
                       (uint64_t)n_tok);
        for (k = 0; k < n_vistos; k++) {
            if (vistos[k] == idx) {
                ja = 1;
                break;
            }
        }
        if (ja)
            continue;
        if (n5_estimular_palavra(n, word_ids[i]) != 0)
            continue;
        vistos[n_vistos++] = idx;
        out->estimulados++;
        /* Espelhos: o mesmo neurônio (bloco/índice) nas outras
         * regiões recebe o mesmo estímulo — sem rótulo (só Tokens
         * carrega palavra), mas processando junto. */
        {
            size_t bloco = idx / N5_BLOCK;
            size_t li = idx % N5_BLOCK;
            int rr;
            for (rr = 0; rr < N5_N_REGIOES; rr++) {
                N5Bloco *mb;
                if (rr == N5_TOKENS)
                    continue;
                if (bloco >= n->regiao[rr].n_blocos)
                    continue;
                mb = &n->regiao[rr].blocos[bloco];
                if (li >= mb->n_neuronios)
                    continue;
                mb->v[li] = n5_s8((int)mb->v[li] + N5_ESTIMULO);
                n5_tocar(n, rr, bloco * N5_BLOCK + li);
            }
        }
    }
    if (out->estimulados == 0)
        return;

    /* 2. Processar: os passos atravessam as regiões pelas pontes.
     * As palavras são coletadas APÓS CADA passo — um neurônio que
     * disparou no passo 1 e ficou quieto depois também trabalhou
     * nesta reconstrução (o critério é "disparou durante", não
     * "disparou no último passo": a ativação do último passo já
     * voltou a zero, como no núcleo float). */
    disp_total_antes = n->disparos;
    for (i = 0; i < (size_t)N5_N_REGIOES; i++)
        disp_antes[i] = n->disp_regiao[i];
    for (p = 0; p < (size_t)passos; p++) {
        n5_passo(n);
        /* Palavras dos neurônios de Tokens que dispararam NESTE
         * passo — as que voltaram do núcleo até agora. */
        for (i = 0; i < n->n_ativos; i++) {
            uint32_t aid = n->ativos[i];
            int r = (int)((aid >> 24) & 3u);
            size_t idx = (size_t)(aid & 0xFFFFFFu);
            N5Bloco *b;
            size_t li, k;
            int w, dup = 0;
            if (r != N5_TOKENS)
                continue;
            if (!n5_resolver(n, r, idx, &b, &li))
                continue;
            if (!(b->fl[li] & N5_FL_PRE))
                continue;
            if (idx >= n->token_cap)
                continue;
            w = n->token_palavra[idx];
            if (w < 0)
                continue;
            for (k = 0; k < out->n_palavras; k++) {
                if (out->palavras[k] == w) {
                    dup = 1;
                    break;
                }
            }
            if (!dup && out->n_palavras < 32)
                out->palavras[out->n_palavras++] = w;
        }
    }
    out->disparos = n->disparos - disp_total_antes;
    for (i = 0; i < (size_t)N5_N_REGIOES; i++)
        out->disp_regiao[i] = (size_t)(n->disp_regiao[i] - disp_antes[i]);
    out->ativos = n->n_ativos;
}

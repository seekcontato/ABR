/* ABR novo — cérebro de neurônios que disparam.
 *
 * Uma população só. Toda influência entre neurônios passa por sinapse com
 * peso e atraso. Aprender é mudar peso de sinapse coativa; lembrar é
 * reativar padrão; gerar é a ativação chegar aos neurônios de saída.
 * Nenhuma tabela, nenhum órgão simulado por fórmula. */
#include "cerebro.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

#define ATRASO_MAX 12        /* atrasos 0..11 passos: o contexto é anatomia */
#define FILEIRA_K 24         /* vencedores por passo (ativação esparsa) */
#define DECAI_ASSOC 0.82f
#define DECAI_SAIDA 0.25f
#define TEMP_SAIDA 3.0f
#define LR_SAIDA 0.06f
#define LR_STDP 0.02f
#define PESO_MAX 6.0f
#define MAX_EPISODIOS 256
#define SEMEADURA_ASSOC 1871 /* 64 entrada + 1 tônico + 64 saída + 1871 = 2000 */

#define IDX_TONICO NTOK
#define IDX_SAIDA0 (NTOK + 1)
#define IDX_ASSOC0 (NTOK + 1 + NTOK)

typedef struct {
    float pot;
    float limiar;
    uint32_t usos;
    int16_t rotulo;      /* token, para entrada/saída; -1 senão */
    uint8_t regiao;
    uint8_t refr;
} Neuronio;

typedef struct {
    uint32_t pre, pos;
    float peso;
    uint8_t atraso;
    uint8_t ativa;
} Sinapse;

typedef struct { int *idx; int n, cap; } Lista;

typedef struct {
    uint8_t *tok;        /* fala + '\n' + resposta + '\n' */
    int n, n_fala;
} Episodio;

struct Cerebro {
    Neuronio *neu;
    uint32_t n_neu, cap_neu, teto;
    Sinapse *sin;
    uint32_t n_sin, cap_sin;
    Lista *adj_saida;        /* sinapses que saem de cada neurônio */
    Lista *adj_entrada;      /* sinapses que chegam a cada neurônio */
    Lista *adj_para_saida;   /* subconjunto: destino é região de saída */
    Lista baldes[ATRASO_MAX + 1];
    uint64_t tempo;
    int hist[16];
    int venc_ant[2][FILEIRA_K];
    int n_venc_ant[2];
    Episodio ep[MAX_EPISODIOS];
    int ep_n, ep_pos;
    uint64_t nascidos, substituidos, passos, disparos;
    uint64_t ultimo_nascimento;
    uint32_t rng;
    float limiar_honestidade; /* prob. mínima para não dizer "não sei" */
};

/* ---------- utilidades ---------- */

static uint32_t rng_next(Cerebro *c) {
    uint32_t x = c->rng ? c->rng : 2463534242u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    c->rng = x;
    return x;
}
static float rng_f(Cerebro *c) { return (rng_next(c) >> 8) * (1.0f / 16777216.0f); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void lista_push(Lista *l, int v) {
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 16;
        l->idx = realloc(l->idx, (size_t)l->cap * sizeof(int));
    }
    l->idx[l->n++] = v;
}

/* ---------- alfabeto do Sergio ---------- */

static const int ALFABETO[62] = {
    ' ', '\n', '.', ',', '!', '?', ';', ':', '-', '\'', '"', '(', ')',
    '0','1','2','3','4','5','6','7','8','9',
    'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o','p','q',
    'r','s','t','u','v','w','x','y','z',
    0xE1,0xE0,0xE2,0xE3,0xE9,0xEA,0xED,0xF3,0xF4,0xF5,0xFA,0xFC,0xE7
};
static const char *TOKEN_TEXTO[NTOK] = {
    "<bos>", "<fim>", " ", "\n", ".", ",", "!", "?", ";", ":", "-", "'",
    "\"", "(", ")", "0","1","2","3","4","5","6","7","8","9",
    "a","b","c","d","e","f","g","h","i","j","k","l","m","n","o","p","q",
    "r","s","t","u","v","w","x","y","z",
    "á","à","â","ã","é","ê","í","ó","ô","õ","ú","ü","ç"
};
const char *cerebro_token_texto(int token) {
    if (token < 0 || token >= NTOK) return "?";
    return TOKEN_TEXTO[token];
}

int cerebro_codificar(const char *texto, uint8_t *tokens, int max) {
    int n = 0;
    const unsigned char *p = (const unsigned char *)texto;
    while (*p && n < max) {
        int cp;
        if (*p < 0x80) { cp = *p++; }
        else if ((*p & 0xE0) == 0xC0 && p[1]) { cp = ((*p & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
        else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) {
            cp = ((*p & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3;
        } else { p++; continue; }
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) cp += 32;
        if (cp == '\r') continue;
        if (cp == '\t') cp = ' ';
        for (int i = 0; i < 62; i++)
            if (ALFABETO[i] == cp) { tokens[n++] = (uint8_t)(i + 2); break; }
    }
    return n;
}

/* ---------- construção ---------- */

static int novo_neuronio(Cerebro *c, int regiao, float limiar, int rotulo) {
    if (c->n_neu >= c->teto) return -1;
    if (c->n_neu == c->cap_neu) {
        uint32_t nova = c->cap_neu ? c->cap_neu * 2 : 4096;
        c->neu = realloc(c->neu, (size_t)nova * sizeof(Neuronio));
        c->adj_saida = realloc(c->adj_saida, (size_t)nova * sizeof(Lista));
        c->adj_entrada = realloc(c->adj_entrada, (size_t)nova * sizeof(Lista));
        c->adj_para_saida = realloc(c->adj_para_saida, (size_t)nova * sizeof(Lista));
        for (uint32_t i = c->cap_neu; i < nova; i++) {
            memset(&c->adj_saida[i], 0, sizeof(Lista));
            memset(&c->adj_entrada[i], 0, sizeof(Lista));
            memset(&c->adj_para_saida[i], 0, sizeof(Lista));
        }
        c->cap_neu = nova;
    }
    uint32_t id = c->n_neu++;
    Neuronio *n = &c->neu[id];
    n->pot = 0; n->limiar = limiar; n->usos = 0;
    n->rotulo = (int16_t)rotulo; n->regiao = (uint8_t)regiao; n->refr = 0;
    return (int)id;
}

static void nova_sinapse(Cerebro *c, uint32_t pre, uint32_t pos, float peso, int atraso) {
    if (c->n_sin == c->cap_sin) {
        c->cap_sin = c->cap_sin ? c->cap_sin * 2 : 65536;
        c->sin = realloc(c->sin, (size_t)c->cap_sin * sizeof(Sinapse));
    }
    uint32_t id = c->n_sin++;
    c->sin[id].pre = pre; c->sin[id].pos = pos;
    c->sin[id].peso = peso; c->sin[id].atraso = (uint8_t)atraso;
    c->sin[id].ativa = 1;
    lista_push(&c->adj_saida[pre], (int)id);
    lista_push(&c->adj_entrada[pos], (int)id);
    if (c->neu[pos].regiao == REG_SAIDA)
        lista_push(&c->adj_para_saida[pre], (int)id);
}

Cerebro *cerebro_novo(uint32_t teto, uint32_t semente) {
    Cerebro *c = calloc(1, sizeof(Cerebro));
    c->teto = teto < 2000 ? 2000 : teto;
    c->rng = semente ? semente : 123456789u;
    c->limiar_honestidade = 0.10f;
    for (int i = 0; i < 16; i++) c->hist[i] = TOK_BOS;

    for (int t = 0; t < NTOK; t++) novo_neuronio(c, REG_ENTRADA, 1.0f, t);
    novo_neuronio(c, REG_ENTRADA, 0.0f, -1);              /* tônico */
    for (int t = 0; t < NTOK; t++) novo_neuronio(c, REG_SAIDA, 1e9f, t);
    for (int i = 0; i < SEMEADURA_ASSOC; i++)
        novo_neuronio(c, REG_ASSOCIACAO, 0.9f, -1);

    /* Entrada -> saída com atrasos: o contexto temporal é anatomia.
     * Peso nasce zero; quem ensina é a plasticidade. */
    for (int atraso = 0; atraso < ATRASO_MAX; atraso++)
        for (int t = 0; t < NTOK; t++)
            for (int s = 0; s < NTOK; s++)
                nova_sinapse(c, (uint32_t)t, (uint32_t)(IDX_SAIDA0 + s), 0.0f, atraso);
    for (int s = 0; s < NTOK; s++)
        nova_sinapse(c, IDX_TONICO, (uint32_t)(IDX_SAIDA0 + s), 0.0f, 0);

    /* Associação: seletiva a padrões temporais, recorrente, projeta à saída. */
    for (int i = 0; i < SEMEADURA_ASSOC; i++) {
        uint32_t id = (uint32_t)(IDX_ASSOC0 + i);
        for (int j = 0; j < 24; j++) {
            int t = (int)(rng_next(c) % NTOK);
            int atraso = (int)(rng_next(c) % ATRASO_MAX);
            nova_sinapse(c, (uint32_t)t, id, -0.3f + 1.3f * rng_f(c), atraso);
        }
        for (int j = 0; j < 6; j++) {
            uint32_t outro = (uint32_t)(IDX_ASSOC0 + (rng_next(c) % SEMEADURA_ASSOC));
            nova_sinapse(c, outro, id, -0.25f + 0.6f * rng_f(c),
                         1 + (int)(rng_next(c) % 3));
        }
        for (int s = 0; s < NTOK; s++)
            nova_sinapse(c, id, (uint32_t)(IDX_SAIDA0 + s), 0.0f, 0);
    }
    return c;
}

void cerebro_liberar(Cerebro *c) {
    if (!c) return;
    for (uint32_t i = 0; i < c->cap_neu; i++) {
        free(c->adj_saida[i].idx);
        free(c->adj_entrada[i].idx);
        free(c->adj_para_saida[i].idx);
    }
    for (int i = 0; i <= ATRASO_MAX; i++) free(c->baldes[i].idx);
    for (int i = 0; i < MAX_EPISODIOS; i++) free(c->ep[i].tok);
    free(c->adj_saida); free(c->adj_entrada); free(c->adj_para_saida);
    free(c->neu); free(c->sin); free(c);
}

void cerebro_reset_contexto(Cerebro *c) {
    for (uint32_t i = 0; i < c->n_neu; i++) { c->neu[i].pot = 0; c->neu[i].refr = 0; }
    for (int i = 0; i <= ATRASO_MAX; i++) c->baldes[i].n = 0;
    for (int i = 0; i < 16; i++) c->hist[i] = TOK_BOS;
    c->n_venc_ant[0] = c->n_venc_ant[1] = 0;
}

/* ---------- recrutamento e substituição com herança ---------- */

static int token_no_atraso(Cerebro *c, int atraso) {
    long t = (long)c->tempo - atraso;
    if (t < 0) return TOK_BOS;
    return c->hist[t & 15];
}

static void recrutar(Cerebro *c, PassoInfo *info) {
    /* Padrão = contexto recente (tokens distintos, com seus atrasos). */
    int toks[8], atrasos[8], n = 0;
    for (int atraso = 0; atraso < 8 && n < 8; atraso++) {
        int t = token_no_atraso(c, atraso);
        if (t == TOK_BOS) continue;
        int dup = 0;
        for (int i = 0; i < n; i++) if (toks[i] == t) dup = 1;
        if (!dup) { toks[n] = t; atrasos[n] = atraso; n++; }
    }
    if (n < 3) return;
    float limiar = 0.55f * (float)n;

    int id = novo_neuronio(c, REG_MEMORIA, limiar, -1);
    if (id >= 0) {
        for (int i = 0; i < n; i++)
            nova_sinapse(c, (uint32_t)toks[i], (uint32_t)id, 1.0f, atrasos[i]);
        for (int s = 0; s < NTOK; s++)
            nova_sinapse(c, (uint32_t)id, (uint32_t)(IDX_SAIDA0 + s), 0.0f, 0);
        c->nascidos++;
    } else {
        /* No teto: o mais fraco é substituído e o novo herda lugar e
         * conexões de saída (enfraquecidas); as de entrada são do padrão. */
        uint32_t fraco = IDX_ASSOC0;
        for (uint32_t i = IDX_ASSOC0; i < c->n_neu; i++)
            if (c->neu[i].usos < c->neu[fraco].usos) fraco = i;
        Lista *ent = &c->adj_entrada[fraco];
        for (int i = 0; i < ent->n; i++) c->sin[ent->idx[i]].ativa = 0;
        ent->n = 0;
        Lista *sai = &c->adj_saida[fraco];
        for (int i = 0; i < sai->n; i++) c->sin[sai->idx[i]].peso *= 0.5f;
        c->neu[fraco].regiao = REG_MEMORIA;
        c->neu[fraco].limiar = limiar;
        c->neu[fraco].usos = 0;
        c->neu[fraco].pot = 0;
        for (int i = 0; i < n; i++)
            nova_sinapse(c, (uint32_t)toks[i], fraco, 1.0f, atrasos[i]);
        c->substituidos++;
    }
    if (info) info->nasceu = 1;
}

/* ---------- um passo do cérebro ---------- */

static void disparar(Cerebro *c, uint32_t id, PassoInfo *info) {
    Lista *l = &c->adj_saida[id];
    for (int i = 0; i < l->n; i++) {
        Sinapse *s = &c->sin[l->idx[i]];
        if (!s->ativa) continue;
        if (s->atraso == 0) c->neu[s->pos].pot += s->peso;
        else lista_push(&c->baldes[(c->tempo + s->atraso) % (ATRASO_MAX + 1)], l->idx[i]);
    }
    if (info) info->disparos++;
    c->disparos++;
}

int cerebro_passo(Cerebro *c, int token_entrada, int alvo, float escala_lr,
                  PassoInfo *info) {
    PassoInfo local;
    if (!info) info = &local;
    memset(info, 0, sizeof(*info));
    c->tempo++;
    c->passos++;

    /* Entregas cujo atraso venceu. */
    for (int s = 0; s < NTOK; s++) c->neu[IDX_SAIDA0 + s].pot *= DECAI_SAIDA;
    Lista *balde = &c->baldes[c->tempo % (ATRASO_MAX + 1)];
    for (int i = 0; i < balde->n; i++) {
        Sinapse *s = &c->sin[balde->idx[i]];
        if (s->ativa) c->neu[s->pos].pot += s->peso;
    }
    balde->n = 0;

    /* O caractere atual estimula a entrada; o tônico dispara sempre. */
    c->hist[c->tempo & 15] = token_entrada;
    disparar(c, (uint32_t)token_entrada, info);
    disparar(c, IDX_TONICO, info);

    /* Fileira ativa numa varredura só: decaimento, refratário e competição.
     * Inibição lateral cala os candidatos que perderam. */
    int vencedores[FILEIRA_K];
    float pots[FILEIRA_K];
    int n_venc = 0;
    for (uint32_t i = IDX_ASSOC0; i < c->n_neu; i++) {
        Neuronio *n = &c->neu[i];
        n->pot *= DECAI_ASSOC;
        if (n->refr > 0) { n->refr--; continue; }
        if (n->pot <= n->limiar) continue;
        int pos = n_venc;
        while (pos > 0 && pots[pos - 1] < n->pot) pos--;
        if (pos < FILEIRA_K) {
            int fim = n_venc < FILEIRA_K ? n_venc : FILEIRA_K - 1;
            for (int j = fim; j > pos; j--) {
                vencedores[j] = vencedores[j - 1];
                pots[j] = pots[j - 1];
            }
            vencedores[pos] = (int)i;
            pots[pos] = n->pot;
            if (n_venc < FILEIRA_K) n_venc++;
            else n->pot *= 0.5f; /* candidato que perdeu: inibição lateral */
        } else {
            n->pot *= 0.5f;
        }
    }
    /* Quem entrou na fileira mas foi empurrado para fora também é inibido:
     * o decaimento do próximo passo cuida do resto. */
    for (int j = 0; j < n_venc; j++) {
        Neuronio *n = &c->neu[vencedores[j]];
        n->pot = 0; n->refr = 2; n->usos++;
        disparar(c, (uint32_t)vencedores[j], info);
    }
    info->fileira = n_venc;

    /* Saída: o potencial acumulado é a previsão do próximo caractere. */
    float prob[NTOK], soma = 0, maior = -1e30f, segundo = -1e30f;
    int previsto = 0;
    for (int s = 0; s < NTOK; s++) {
        float p = c->neu[IDX_SAIDA0 + s].pot;
        if (p > maior) { segundo = maior; maior = p; previsto = s; }
        else if (p > segundo) segundo = p;
    }
    for (int s = 0; s < NTOK; s++) {
        prob[s] = expf((c->neu[IDX_SAIDA0 + s].pot - maior) / TEMP_SAIDA);
        soma += prob[s];
    }
    for (int s = 0; s < NTOK; s++) prob[s] /= soma;
    info->token = previsto;
    info->prob = prob[previsto];
    info->potencial = maior;
    info->segundo = segundo;

    if (alvo >= 0 && escala_lr > 0) {
        float surpresa = 1.0f - prob[alvo];
        info->surpresa = surpresa;
        float lr = LR_SAIDA * escala_lr * (0.25f + surpresa);

        /* Delta local nas sinapses que chegam à saída, a partir de quem
         * estava ativo (traço de elegibilidade). */
        struct { int pre; float traco; int atraso; } pres[ATRASO_MAX + 1 + 3 * FILEIRA_K];
        int n_pres = 0;
        for (int atraso = 0; atraso < ATRASO_MAX; atraso++) {
            pres[n_pres].pre = token_no_atraso(c, atraso);
            pres[n_pres].traco = powf(0.75f, (float)atraso);
            pres[n_pres].atraso = atraso;
            n_pres++;
        }
        pres[n_pres].pre = IDX_TONICO; pres[n_pres].traco = 1.0f;
        pres[n_pres].atraso = 0; n_pres++;
        for (int j = 0; j < n_venc; j++) {
            pres[n_pres].pre = vencedores[j]; pres[n_pres].traco = 1.0f;
            pres[n_pres].atraso = 0; n_pres++;
        }
        for (int h = 0; h < 1; h++)
            for (int j = 0; j < c->n_venc_ant[h]; j++) {
                pres[n_pres].pre = c->venc_ant[h][j];
                pres[n_pres].traco = h == 0 ? 0.6f : 0.36f;
                pres[n_pres].atraso = 0; n_pres++;
            }
        for (int i = 0; i < n_pres; i++) {
            Lista *l = &c->adj_para_saida[pres[i].pre];
            for (int j = 0; j < l->n; j++) {
                Sinapse *s = &c->sin[l->idx[j]];
                if (!s->ativa || s->atraso != pres[i].atraso) continue;
                int tok = c->neu[s->pos].rotulo;
                float erro = (tok == alvo ? 1.0f : 0.0f) - prob[tok];
                s->peso = clampf(s->peso + lr * pres[i].traco * erro,
                                 -PESO_MAX, PESO_MAX);
            }
        }

        /* Hebb/STDP: quem disparou pouco antes do vencedor liga mais forte. */
        for (int j = 0; j < n_venc; j++) {
            Lista *l = &c->adj_entrada[vencedores[j]];
            for (int i = 0; i < l->n; i++) {
                Sinapse *s = &c->sin[l->idx[i]];
                if (!s->ativa) continue;
                float traco = 0;
                if (c->neu[s->pre].regiao == REG_ENTRADA) {
                    if (token_no_atraso(c, s->atraso) == c->neu[s->pre].rotulo)
                        traco = powf(0.75f, (float)s->atraso);
                } else {
                    for (int h = 0; h < c->n_venc_ant[0]; h++)
                        if (c->venc_ant[0][h] == (int)s->pre) traco = 0.6f;
                }
                if (traco > 0)
                    s->peso = clampf(s->peso + LR_STDP * escala_lr * traco *
                                     (1.0f - s->peso / 2.5f), -PESO_MAX, PESO_MAX);
            }
        }

        /* Padrão que a rede não reconhece recruta neurônio novo: novidade
         * é a surpresa dela mesma, com respiro entre nascimentos para o
         * crescimento ser gradual. */
        if (surpresa > 0.85f && c->tempo - c->ultimo_nascimento >= 200) {
            recrutar(c, info);
            if (info->nasceu) c->ultimo_nascimento = c->tempo;
        }
    }

    /* Histórico da fileira para o traço de elegibilidade. */
    memcpy(c->venc_ant[1], c->venc_ant[0], sizeof(c->venc_ant[0]));
    c->n_venc_ant[1] = c->n_venc_ant[0];
    memcpy(c->venc_ant[0], vencedores, sizeof(int) * (size_t)n_venc);
    c->n_venc_ant[0] = n_venc;
    return previsto;
}

/* ---------- alimentação, ensino, geração ---------- */

static void guardar_episodio(Cerebro *c, const uint8_t *fala, int n_fala,
                             const uint8_t *resp, int n_resp) {
    Episodio *e = &c->ep[c->ep_pos];
    free(e->tok);
    e->n = n_fala + 1 + n_resp + 1;
    e->n_fala = n_fala;
    e->tok = malloc((size_t)e->n);
    memcpy(e->tok, fala, (size_t)n_fala);
    e->tok[n_fala] = TOK_QUEBRA;
    memcpy(e->tok + n_fala + 1, resp, (size_t)n_resp);
    e->tok[e->n - 1] = TOK_QUEBRA;
    c->ep_pos = (c->ep_pos + 1) % MAX_EPISODIOS;
    if (c->ep_n < MAX_EPISODIOS) c->ep_n++;
}

static void treinar_par_lr(Cerebro *c, const uint8_t *fala, int n_fala,
                           const uint8_t *resp, int n_resp, int epocas,
                           float escala, float *acc, int guardar) {
    if (guardar) guardar_episodio(c, fala, n_fala, resp, n_resp);
    int total = n_fala + 1 + n_resp + 1;
    uint8_t *seq = malloc((size_t)total);
    memcpy(seq, fala, (size_t)n_fala);
    seq[n_fala] = TOK_QUEBRA;
    memcpy(seq + n_fala + 1, resp, (size_t)n_resp);
    seq[total - 1] = TOK_QUEBRA;
    for (int ep = 0; ep < epocas; ep++) {
        cerebro_reset_contexto(c);
        for (int i = 0; i < ATRASO_MAX; i++) cerebro_passo(c, TOK_BOS, -1, 0, NULL);
        int acertos = 0, contados = 0;
        for (int i = 0; i < total - 1; i++) {
            int alvo = seq[i + 1];
            float esc = escala * (i > n_fala ? 1.0f : (i == n_fala ? 2.0f : 0.3f));
            int previsto = cerebro_passo(c, seq[i], alvo, esc, NULL);
            if (i >= n_fala) { contados++; if (previsto == alvo) acertos++; }
        }
        if (acc && ep == epocas - 1)
            *acc = contados ? (float)acertos / (float)contados : 0;
    }
    free(seq);
}

void cerebro_treinar_par(Cerebro *c, const uint8_t *fala, int n_fala,
                         const uint8_t *resp, int n_resp, int epocas, float *acc) {
    treinar_par_lr(c, fala, n_fala, resp, n_resp, epocas, 1.0f, acc, 1);
}

void cerebro_ensinar(Cerebro *c, const uint8_t *fala, int n_fala,
                     const uint8_t *resp, int n_resp) {
    treinar_par_lr(c, fala, n_fala, resp, n_resp, 40, 1.5f, NULL, 1);
}

int cerebro_gerar_resposta(Cerebro *c, const uint8_t *fala, int n_fala,
                           uint8_t *saida, int max_saida, PassoInfo *resumo,
                           int *honesto) {
    PassoInfo info;
    if (resumo) memset(resumo, 0, sizeof(*resumo));
    *honesto = 0;
    cerebro_reset_contexto(c);
    for (int i = 0; i < ATRASO_MAX; i++) cerebro_passo(c, TOK_BOS, -1, 0, NULL);
    for (int i = 0; i < n_fala; i++) cerebro_passo(c, fala[i], -1, 0, NULL);
    int previsto = cerebro_passo(c, TOK_QUEBRA, -1, 0, &info);
    int n = 0;
    float soma_prob = 0;
    while (n < max_saida) {
        if (resumo) {
            resumo->fileira += info.fileira;
            resumo->disparos += info.disparos;
            resumo->nasceu += info.nasceu;
        }
        if (previsto == TOK_QUEBRA || previsto == TOK_FIM) break;
        if (n == 0 && info.prob < c->limiar_honestidade) {
            *honesto = 1;
            return -1;
        }
        saida[n++] = (uint8_t)previsto;
        soma_prob += info.prob;
        previsto = cerebro_passo(c, previsto, -1, 0, &info);
    }
    if (n == 0) { *honesto = 1; return -1; }
    if (resumo) resumo->prob = soma_prob / (float)n;
    return n;
}

/* ---------- sono: replay + poda ---------- */

void cerebro_dormir(Cerebro *c, int *replay, int *podadas) {
    /* Fotografa os episódios: o replay regrava no anel enquanto lê. */
    Episodio copia[MAX_EPISODIOS];
    int n = c->ep_n;
    for (int i = 0; i < n; i++) {
        copia[i] = c->ep[i];
        copia[i].tok = malloc((size_t)c->ep[i].n);
        memcpy(copia[i].tok, c->ep[i].tok, (size_t)c->ep[i].n);
    }
    for (int i = 0; i < n; i++) {
        const uint8_t *fala = copia[i].tok;
        const uint8_t *resp = copia[i].tok + copia[i].n_fala + 1;
        int n_resp = copia[i].n - copia[i].n_fala - 2;
        treinar_par_lr(c, fala, copia[i].n_fala, resp, n_resp, 1, 0.15f, NULL, 0);
        free(copia[i].tok);
    }
    if (replay) *replay = n;

    /* Poda: sinapse fraca de associação/memória e inativa sai. As de
     * entrada ficam: são o caminho para aprender transições futuras. */
    uint32_t antes = c->n_sin, escrita = 0;
    for (uint32_t i = 0; i < c->n_sin; i++) {
        Sinapse s = c->sin[i];
        /* Sinapses para a saída, mesmo fracas, somam em conjunto: ficam.
         * Poda só recorrente fraca e inativa. */
        int fraca = c->neu[s.pre].regiao != REG_ENTRADA &&
                    c->neu[s.pos].regiao != REG_SAIDA && fabsf(s.peso) < 0.01f;
        if (!s.ativa || fraca) continue;
        c->sin[escrita++] = s;
    }
    c->n_sin = escrita;
    for (uint32_t i = 0; i < c->cap_neu; i++) {
        c->adj_saida[i].n = 0;
        c->adj_entrada[i].n = 0;
        c->adj_para_saida[i].n = 0;
    }
    for (uint32_t i = 0; i < c->n_sin; i++) {
        Sinapse *s = &c->sin[i];
        lista_push(&c->adj_saida[s->pre], (int)i);
        lista_push(&c->adj_entrada[s->pos], (int)i);
        if (c->neu[s->pos].regiao == REG_SAIDA)
            lista_push(&c->adj_para_saida[s->pre], (int)i);
    }
    if (podadas) *podadas = (int)(antes - escrita);
    cerebro_reset_contexto(c);
}

/* ---------- estatísticas e persistência ---------- */

void cerebro_stats(const Cerebro *c, CerebroStats *st) {
    memset(st, 0, sizeof(*st));
    st->neuronios = c->n_neu;
    st->sinapses = c->n_sin;
    st->teto = c->teto;
    st->nascidos = c->nascidos;
    st->substituidos = c->substituidos;
    st->passos = c->passos;
    st->disparos = c->disparos;
    st->episodios = c->ep_n;
    for (uint32_t i = 0; i < c->n_neu; i++) st->por_regiao[c->neu[i].regiao]++;
}

int cerebro_salvar(const Cerebro *c, const char *caminho) {
    FILE *f = fopen(caminho, "wb");
    if (!f) return -1;
    fwrite("ABRNOVO1", 1, 8, f);
    fwrite(&c->teto, 4, 1, f);
    fwrite(&c->n_neu, 4, 1, f);
    fwrite(&c->n_sin, 4, 1, f);
    fwrite(&c->nascidos, 8, 1, f);
    fwrite(&c->substituidos, 8, 1, f);
    fwrite(&c->passos, 8, 1, f);
    fwrite(&c->disparos, 8, 1, f);
    fwrite(&c->rng, 4, 1, f);
    for (uint32_t i = 0; i < c->n_neu; i++) {
        const Neuronio *n = &c->neu[i];
        fwrite(&n->limiar, 4, 1, f);
        fwrite(&n->usos, 4, 1, f);
        fwrite(&n->rotulo, 2, 1, f);
        fwrite(&n->regiao, 1, 1, f);
        uint8_t zero = 0;
        fwrite(&zero, 1, 1, f);
    }
    for (uint32_t i = 0; i < c->n_sin; i++) {
        const Sinapse *s = &c->sin[i];
        fwrite(&s->pre, 4, 1, f);
        fwrite(&s->pos, 4, 1, f);
        fwrite(&s->peso, 4, 1, f);
        fwrite(&s->atraso, 1, 1, f);
        fwrite(&s->ativa, 1, 1, f);
        uint16_t zero = 0;
        fwrite(&zero, 2, 1, f);
    }
    fwrite(&c->ep_n, 4, 1, f);
    fwrite(&c->ep_pos, 4, 1, f);
    for (int i = 0; i < MAX_EPISODIOS; i++) {
        int n = c->ep[i].tok ? c->ep[i].n : 0;
        fwrite(&n, 4, 1, f);
        fwrite(&c->ep[i].n_fala, 4, 1, f);
        if (n > 0) fwrite(c->ep[i].tok, 1, (size_t)n, f);
    }
    int ok = fclose(f) == 0;
    return ok ? 0 : -1;
}

Cerebro *cerebro_carregar(const char *caminho) {
    FILE *f = fopen(caminho, "rb");
    if (!f) return NULL;
    char magic[8];
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "ABRNOVO1", 8) != 0) {
        fclose(f);
        return NULL;
    }
    Cerebro *c = calloc(1, sizeof(Cerebro));
    uint32_t n_neu, n_sin;
    if (fread(&c->teto, 4, 1, f) != 1 || fread(&n_neu, 4, 1, f) != 1 ||
        fread(&n_sin, 4, 1, f) != 1 || n_neu > c->teto || n_neu < IDX_ASSOC0) {
        fclose(f); free(c); return NULL;
    }
    if (fread(&c->nascidos, 8, 1, f) != 1 ||
        fread(&c->substituidos, 8, 1, f) != 1 ||
        fread(&c->passos, 8, 1, f) != 1 ||
        fread(&c->disparos, 8, 1, f) != 1 ||
        fread(&c->rng, 4, 1, f) != 1) {
        fclose(f); free(c); return NULL;
    }
    c->limiar_honestidade = 0.10f;
    for (int i = 0; i < 16; i++) c->hist[i] = TOK_BOS;
    for (uint32_t i = 0; i < n_neu; i++) {
        float limiar; uint32_t usos; int16_t rotulo; uint8_t regiao, zero;
        if (fread(&limiar, 4, 1, f) != 1 || fread(&usos, 4, 1, f) != 1 ||
            fread(&rotulo, 2, 1, f) != 1 || fread(&regiao, 1, 1, f) != 1 ||
            fread(&zero, 1, 1, f) != 1) {
            fclose(f); cerebro_liberar(c); return NULL;
        }
        int id = novo_neuronio(c, regiao, limiar, rotulo);
        if (id < 0) { fclose(f); cerebro_liberar(c); return NULL; }
        c->neu[id].usos = usos;
    }
    for (uint32_t i = 0; i < n_sin; i++) {
        uint32_t pre, pos; float peso; uint8_t atraso, ativa; uint16_t zero;
        if (fread(&pre, 4, 1, f) != 1 || fread(&pos, 4, 1, f) != 1 ||
            fread(&peso, 4, 1, f) != 1 || fread(&atraso, 1, 1, f) != 1 ||
            fread(&ativa, 1, 1, f) != 1 || fread(&zero, 2, 1, f) != 1 ||
            pre >= n_neu || pos >= n_neu) {
            fclose(f); cerebro_liberar(c); return NULL;
        }
        nova_sinapse(c, pre, pos, peso, atraso);
        c->sin[c->n_sin - 1].ativa = ativa;
    }
    if (fread(&c->ep_n, 4, 1, f) != 1 || fread(&c->ep_pos, 4, 1, f) != 1) {
        fclose(f); cerebro_liberar(c); return NULL;
    }
    for (int i = 0; i < MAX_EPISODIOS; i++) {
        int n, n_fala;
        if (fread(&n, 4, 1, f) != 1 || fread(&n_fala, 4, 1, f) != 1) {
            fclose(f); cerebro_liberar(c); return NULL;
        }
        c->ep[i].n = n;
        c->ep[i].n_fala = n_fala;
        if (n > 0) {
            c->ep[i].tok = malloc((size_t)n);
            if (fread(c->ep[i].tok, 1, (size_t)n, f) != (size_t)n) {
                fclose(f); cerebro_liberar(c); return NULL;
            }
        }
    }
    fclose(f);
    return c;
}

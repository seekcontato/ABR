/* ABR — Assistente Bioinspirado Reativo
 * cognition/cerebro_humano.c — Sistemas do cérebro humano.
 * Ver cerebro_humano.h e CEREBRO-HUMANO.md. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cognition/cerebro_humano.h"
#include "training/continuous.h"
#include "network/tags_abr.h"

static double clamp01(double x)
{
    if (x < 0.0) return 0.0;
    if (x > 1.0) return 1.0;
    return x;
}

/* Decai para o basal: o modulador não fica preso no pico. */
static double decair(double atual, double basal, double taxa)
{
    return atual + (basal - atual) * taxa;
}

void ch_init(CerebroHumano *ch)
{
    if (!ch)
        return;
    memset(ch, 0, sizeof(*ch));
    ch->mod.dopamina = 0.3;
    ch->mod.acetilcolina = 0.3;
    ch->mod.noradrenalina = 0.2;
    ch->mod.serotonina = 0.6;
    ch->mod.saliencia = 0.3;
    ch->hom.energia = 1.0;
    ch->hom.necessidade_sono = 0.0;
}

/* ---------------- 1. neuromoduladores ---------------- */

double ch_observar_turno(CerebroHumano *ch, double novidade,
                         double surpresa, int corrigido,
                         int rejeitado)
{
    Neuromoduladores *m;
    if (!ch)
        return 0.0;
    m = &ch->mod;
    novidade = clamp01(novidade);
    surpresa = clamp01(surpresa);
    /* Decaimento para o basal a cada turno. */
    m->dopamina = decair(m->dopamina, 0.3, 0.25);
    m->acetilcolina = decair(m->acetilcolina, 0.3, 0.25);
    m->noradrenalina = decair(m->noradrenalina, 0.2, 0.3);
    m->serotonina = decair(m->serotonina, 0.6, 0.2);
    /* Sinais do turno. */
    m->acetilcolina = clamp01(m->acetilcolina + 0.6 * novidade);
    m->noradrenalina = clamp01(m->noradrenalina + 0.6 * surpresa);
    if (corrigido) {
        /* Erro de previsão: a dopamina marca "presta atenção,
         * isto importa" e a calma cai. */
        m->dopamina = clamp01(m->dopamina + 0.6);
        m->serotonina = clamp01(m->serotonina - 0.3);
        m->noradrenalina = clamp01(m->noradrenalina + 0.3);
    }
    if (rejeitado) {
        m->dopamina = clamp01(m->dopamina + 0.35);
        m->noradrenalina = clamp01(m->noradrenalina + 0.25);
    }
    if (!corrigido && !rejeitado && surpresa < 0.35) {
        /* Rotina calma sobe a serotonina — mas +0,12 saturava:
         * ponto fixo 1,2 > clamp 1,0, presa no teto em ~5 turnos
         * (medido na auditoria 2026-12-17). +0,04 tem ponto fixo
         * 0,80: calma alta sem saturar. ABR_SEROTONINA_ROTINA
         * sobrescreve p/ ablação (ex.: =0.12 restaura o antigo e
         * mede a correção separada do sono automático). */
        double rotina = 0.04;
        const char *env = getenv("ABR_SEROTONINA_ROTINA");
        if (env && *env) {
            char *fim = NULL;
            double v = strtod(env, &fim);
            if (fim != env && v >= 0.0 && v <= 0.5)
                rotina = v;
        }
        m->serotonina = clamp01(m->serotonina + rotina);
    }
    /* Amígdala: a saliência mistura os sinais; a serotonina
     * amortece (calma = grava menos forte). */
    m->saliencia = clamp01(0.35 * m->dopamina +
                           0.30 * m->acetilcolina +
                           0.25 * m->noradrenalina +
                           0.35 * novidade +
                           0.25 * surpresa -
                           0.20 * m->serotonina);
    if (corrigido && m->saliencia < 0.75)
        m->saliencia = 0.75; /* correção sempre importa */
    return m->saliencia;
}

double ch_forca_treino(const CerebroHumano *ch)
{
    double f;
    if (!ch)
        return 1.0;
    /* Três fatores: a força cresce com a saliência e com a
     * dopamina; rotina calma treina fraco (anti-deriva), mas
     * nunca zero — o treino autônomo fica ligado. */
    f = 0.35 + 1.5 * ch->mod.saliencia + 0.35 * ch->mod.dopamina -
        0.25 * ch->mod.serotonina;
    if (f < 0.35) f = 0.35;
    if (f > 2.2) f = 2.2;
    return f;
}

int ch_epocas_treino(const CerebroHumano *ch, int base)
{
    int e;
    if (base < 1)
        base = 1;
    e = (int)(base * ch_forca_treino(ch) + 0.5);
    if (e < 1) e = 1;
    if (e > 2 * base) e = 2 * base;
    return e;
}

/* ---------------- palavras e assinaturas ---------------- */

/* Hash FNV-1a de uma palavra dobrada (minúsculas ASCII). */
static uint32_t hash_palavra(const char *p, size_t len)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)p[i];
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c - 'A' + 'a');
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

static int eh_letra(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c >= 0x80;
}

/* Extrai hashes das palavras (>=2 bytes, sem duplicatas). */
static size_t extrair_palavras(const char *texto, uint32_t *out,
                               size_t max)
{
    size_t n = 0, i = 0, len;
    if (!texto || !out || max == 0)
        return 0;
    len = strlen(texto);
    while (i < len && n < max) {
        size_t ini, j;
        uint32_t h;
        int dup = 0;
        while (i < len && !eh_letra((unsigned char)texto[i]))
            i++;
        ini = i;
        while (i < len && eh_letra((unsigned char)texto[i]))
            i++;
        if (i - ini < 2)
            continue;
        h = hash_palavra(texto + ini, i - ini);
        for (j = 0; j < n; j++)
            if (out[j] == h)
                dup = 1;
        if (!dup)
            out[n++] = h;
    }
    return n;
}

/* Assinatura esparsa do episódio: cada palavra acende bits em
 * posições próprias (separação de padrões — episódios parecidos
 * não colidem na mesma assinatura). */
static uint64_t assinatura(const uint32_t *palavras, size_t n)
{
    uint64_t s = 0;
    size_t i;
    for (i = 0; i < n; i++) {
        uint32_t h = palavras[i];
        s |= 1ull << (h % 64);
        s |= 1ull << ((h >> 8) % 64);
    }
    return s;
}

static uint64_t chave_texto(const char *texto)
{
    uint32_t pals[CH_EP_PALAVRAS];
    size_t n = extrair_palavras(texto, pals, CH_EP_PALAVRAS);
    uint64_t h = 14695981039346656037ull;
    size_t i;
    /* Ordena para a chave não depender da ordem das palavras. */
    for (i = 1; i < n; i++) {
        uint32_t v = pals[i];
        size_t j = i;
        while (j > 0 && pals[j - 1] > v) {
            pals[j] = pals[j - 1];
            j--;
        }
        pals[j] = v;
    }
    for (i = 0; i < n; i++) {
        h ^= (uint64_t)pals[i];
        h *= 1099511628211ull;
    }
    return h;
}

/* ---------------- 2. hipocampo ---------------- */

int ch_hip_registrar(CerebroHumano *ch, Nucleo5 *n5,
                     const char *fala, const char *resposta,
                     double saliencia)
{
    ChEpisodio *ep;
    char junto[768];
    size_t i;
    if (!ch || !fala || !*fala || !resposta || !*resposta)
        return -1;
    ep = &ch->hip.eps[ch->hip.proximo];
    memset(ep, 0, sizeof(*ep));
    snprintf(ep->fala, sizeof(ep->fala), "%s", fala);
    snprintf(ep->resposta, sizeof(ep->resposta), "%s", resposta);
    snprintf(junto, sizeof(junto), "%s %s", fala, resposta);
    ep->n_palavras = extrair_palavras(junto, ep->palavras,
                                      CH_EP_PALAVRAS);
    ep->assinatura = assinatura(ep->palavras, ep->n_palavras);
    ep->saliencia = clamp01(saliencia);
    ep->tick = ++ch->hip.tick;
    ch->hip.proximo = (ch->hip.proximo + 1) % CH_MAX_EPISODIOS;
    if (ch->hip.n < CH_MAX_EPISODIOS)
        ch->hip.n++;
    ch->hom.episodios_desde_sono++;
    ch->hom.necessidade_sono =
        clamp01(ch->hom.necessidade_sono + 0.04 + 0.10 * ep->saliencia);
    /* O padrão acende neurônios da região de Memória do núcleo
     * compacto: o episódio mora também nos neurônios, não só no
     * índice. */
    if (n5) {
        size_t n_mem = n5_n_neuronios_regiao(n5, N5_MEMORIA);
        if (n_mem > 0) {
            for (i = 0; i < ep->n_palavras; i++) {
                size_t idx = (size_t)(ep->palavras[i] % n_mem);
                n5_injetar(n5, N5_MEMORIA, idx, 32);
            }
            n5_passo(n5);
            n5_aprender(n5); /* Hebb: quem disparou junto, liga */
        }
    }
    return 0;
}

int ch_hip_recuperar(const CerebroHumano *ch, const char *fala,
                     ChEpisodio *out, double *similaridade)
{
    uint32_t pista[CH_EP_PALAVRAS];
    size_t n_pista, i, j;
    double melhor = 0.0;
    const ChEpisodio *melhor_ep = NULL;
    if (similaridade)
        *similaridade = 0.0;
    if (!ch || !fala || ch->hip.n == 0)
        return 0;
    n_pista = extrair_palavras(fala, pista, CH_EP_PALAVRAS);
    if (n_pista == 0)
        return 0;
    for (i = 0; i < ch->hip.n; i++) {
        const ChEpisodio *ep = &ch->hip.eps[i];
        size_t comuns = 0;
        double sim;
        if (ep->n_palavras == 0)
            continue;
        for (j = 0; j < n_pista; j++) {
            size_t k;
            for (k = 0; k < ep->n_palavras; k++)
                if (ep->palavras[k] == pista[j]) {
                    comuns++;
                    break;
                }
        }
        /* Cosseno sobre os conjuntos de palavras. */
        sim = (double)comuns /
              sqrt((double)n_pista * (double)ep->n_palavras);
        /* Episódio saliente é mais fácil de recuperar. */
        sim *= 0.85 + 0.3 * ep->saliencia;
        if (sim > melhor) {
            melhor = sim;
            melhor_ep = ep;
        }
    }
    if (!melhor_ep || melhor < 0.45)
        return 0;
    if (out)
        *out = *melhor_ep;
    if (similaridade)
        *similaridade = melhor > 1.0 ? 1.0 : melhor;
    return 1;
}

/* ---------------- 4. gânglios da base ---------------- */

static ChValor *gan_buscar(CerebroHumano *ch, uint64_t cf,
                           uint64_t cr, int criar)
{
    size_t i;
    for (i = 0; i < ch->gan.n; i++)
        if (ch->gan.valores[i].chave_fala == cf &&
            ch->gan.valores[i].chave_resposta == cr)
            return &ch->gan.valores[i];
    if (!criar)
        return NULL;
    if (ch->gan.n < CH_MAX_VALORES) {
        ChValor *v = &ch->gan.valores[ch->gan.n++];
        memset(v, 0, sizeof(*v));
        v->chave_fala = cf;
        v->chave_resposta = cr;
        return v;
    }
    /* Cheio: substitui o de menor valor (esquecimento seletivo). */
    {
        size_t pior = 0;
        for (i = 1; i < ch->gan.n; i++)
            if (ch->gan.valores[i].valor <
                ch->gan.valores[pior].valor)
                pior = i;
        memset(&ch->gan.valores[pior], 0, sizeof(ChValor));
        ch->gan.valores[pior].chave_fala = cf;
        ch->gan.valores[pior].chave_resposta = cr;
        return &ch->gan.valores[pior];
    }
}

double ch_gan_valor(const CerebroHumano *ch, const char *fala,
                    const char *resposta)
{
    size_t i;
    uint64_t cf, cr;
    if (!ch || !fala || !resposta)
        return 0.0;
    cf = chave_texto(fala);
    cr = chave_texto(resposta);
    for (i = 0; i < ch->gan.n; i++)
        if (ch->gan.valores[i].chave_fala == cf &&
            ch->gan.valores[i].chave_resposta == cr)
            return ch->gan.valores[i].valor;
    return 0.0;
}

void ch_gan_atualizar(CerebroHumano *ch, const char *fala,
                      const char *resposta, double recompensa)
{
    ChValor *v;
    if (!ch || !fala || !resposta || !*resposta)
        return;
    if (recompensa > 1.0) recompensa = 1.0;
    if (recompensa < -1.0) recompensa = -1.0;
    v = gan_buscar(ch, chave_texto(fala), chave_texto(resposta), 1);
    if (!v)
        return;
    snprintf(v->resposta, sizeof(v->resposta), "%s", resposta);
    /* Erro de previsão de recompensa (dopamina): o valor anda na
     * direção da recompensa, proporcional ao erro. */
    v->valor += 0.3 * (recompensa - v->valor);
    v->usos++;
    if (recompensa > 0.0)
        v->sucessos++;
}

void ch_gan_definir(CerebroHumano *ch, const char *fala,
                    const char *resposta, double valor)
{
    ChValor *v;
    if (!ch || !fala || !resposta || !*resposta)
        return;
    if (valor > 1.0) valor = 1.0;
    if (valor < -1.0) valor = -1.0;
    v = gan_buscar(ch, chave_texto(fala), chave_texto(resposta), 1);
    if (!v)
        return;
    snprintf(v->resposta, sizeof(v->resposta), "%s", resposta);
    v->valor = valor;
}

int ch_gan_habito(const CerebroHumano *ch, const char *fala,
                  char *out, size_t out_size)
{
    size_t i;
    uint64_t cf;
    const ChValor *melhor = NULL;
    if (!ch || !fala || !out || out_size == 0)
        return 0;
    cf = chave_texto(fala);
    for (i = 0; i < ch->gan.n; i++) {
        const ChValor *v = &ch->gan.valores[i];
        if (v->chave_fala != cf)
            continue;
        if (v->usos >= 3 && v->valor > 0.65 &&
            (!melhor || v->valor > melhor->valor))
            melhor = v;
    }
    if (!melhor)
        return 0;
    snprintf(out, out_size, "%s", melhor->resposta);
    return 1;
}

/* ---------------- 5. tálamo + homeostase ---------------- */

int ch_talamo_limite(const CerebroHumano *ch)
{
    double k;
    if (!ch)
        return 32;
    /* Portão de atenção: saliência e acetilcolina abrem (mais
     * sinais passam); energia baixa fecha (poucos sinais, foco
     * estreito). */
    k = 20.0 + 28.0 * ch->mod.saliencia +
        16.0 * ch->mod.acetilcolina - 14.0 * (1.0 - ch->hom.energia);
    if (k < 8.0) k = 8.0;
    if (k > 64.0) k = 64.0;
    return (int)(k + 0.5);
}

void ch_homeostase_turno(CerebroHumano *ch, double custo)
{
    if (!ch)
        return;
    if (custo < 0.0) custo = 0.0;
    if (custo > 1.0) custo = 1.0;
    ch->hom.turnos++;
    ch->hom.energia = clamp01(ch->hom.energia - 0.01 - 0.05 * custo);
    ch->hom.necessidade_sono =
        clamp01(ch->hom.necessidade_sono + 0.01 + 0.03 * custo);
}

int ch_precisa_dormir(const CerebroHumano *ch)
{
    if (!ch)
        return 0;
    return ch->hom.necessidade_sono > 0.7 || ch->hom.energia < 0.25;
}

int ch_sono_automatico_devido(const CerebroHumano *ch)
{
    const char *env;
    if (!ch)
        return 0;
    env = getenv("ABR_SONO_AUTO");
    if (env && strcmp(env, "0") == 0)
        return 0;
    /* Gatilho único: ch_precisa_dormir (necessidade > 0,7 ou
     * energia < 0,25; o piso energia < 0,10 está contido). */
    return ch_precisa_dormir(ch);
}

/* ---------------- 3. sono / consolidação ---------------- */

int ch_dormir(CerebroHumano *ch, AutoregressiveNet *net,
              Vocabulary *vocab, Memory *mem, Nucleo5 *n5,
              int max_replay, ChSonoResultado *res)
{
    size_t idx[CH_MAX_EPISODIOS];
    size_t i, n = 0;
    double soma_perda = 0.0;
    double soma_antes = 0.0;
    int n_perda = 0;
    int n_antes = 0;
    if (!ch)
        return -1;
    if (res)
        memset(res, 0, sizeof(*res));
    if (max_replay < 1)
        max_replay = 16;
    /* Replay: os episódios mais salientes primeiro (o hipocampo
     * reativa o que a amígdala marcou). */
    for (i = 0; i < ch->hip.n; i++)
        idx[n++] = i;
    for (i = 1; i < n; i++) {
        size_t v = idx[i], j = i;
        while (j > 0 && ch->hip.eps[idx[j - 1]].saliencia <
                        ch->hip.eps[v].saliencia) {
            idx[j] = idx[j - 1];
            j--;
        }
        idx[j] = v;
    }
    if (net && vocab) {
        int feitos = 0;
        for (i = 0; i < n && feitos < max_replay; i++) {
            const ChEpisodio *ep = &ch->hip.eps[idx[i]];
            /* Replay seletivo (medido: replay de tudo degrada a
             * saudação): recusa ("não sei...") nunca entra — é o
             * ciclo vicioso já conhecido; fato longo da base
             * também não (não é fala gerada, é verbatim). Só
             * trocas curtas geradas consolidam na rede lenta. */
            if (strncmp(ep->resposta, "não sei", 8) == 0 ||
                strncmp(ep->resposta, "Não sei", 8) == 0 ||
                strlen(ep->resposta) > 90)
                continue;
            char texto[1024];
            int epocas;
            double perda;
            /* Texto de treino no formato do modelo: com tags
             * (dataset v3) ou fala/resposta, uma linha cada. */
            if (net->formato_tags)
                snprintf(texto, sizeof(texto),
                         "%s %s%s\n%s Respondo ao "
                         "Senhor.\n<|ABR|> %s%s\n<|FIM|>",
                         abr_tag_fala(net->formato_tags), ep->fala,
                         strchr(".?!", ep->fala[strlen(ep->fala) - 1])
                             ? "" : ".",
                         abr_tag_pensamento(net->formato_tags),
                         ep->resposta,
                         strchr(".?!", ep->resposta[strlen(ep->resposta) - 1])
                             ? "" : ".");
            else
            snprintf(texto, sizeof(texto), "%s%s\n%s%s",
                     ep->fala,
                     strchr(".?!", ep->fala[strlen(ep->fala) - 1])
                         ? "" : ".",
                     ep->resposta,
                     strchr(".?!", ep->resposta[strlen(ep->resposta) - 1])
                         ? "" : ".");
            epocas = ep->saliencia > 0.75 ? 2 : 1;
            /* Consolidação de verdade: o replay TREINA (gradiente
             * via cont_resume_text). Mede a perda antes (0 épocas
             * de avaliação) e depois para provar. */
            {
                double antes = cont_avaliar_texto(net, vocab, texto);
                if (antes >= 0.0) {
                    soma_antes += antes;
                    n_antes++;
                }
            }
            perda = cont_resume_text(net, vocab, texto, epocas,
                                     NULL);
            if (perda >= 0.0) {
                soma_perda += perda;
                n_perda++;
                feitos++;
            }
        }
        if (res) {
            res->episodios_replay = feitos;
            res->perda_media = n_perda ? soma_perda / n_perda : -1.0;
            res->perda_antes = n_antes ? soma_antes / n_antes : -1.0;
        }
    }
    if (mem && res)
        res->consolidados = mem_consolidate(mem);
    else if (mem)
        mem_consolidate(mem);
    /* Poda: sinapses fracas do núcleo somem, neurônios fracos são
     * reciclados com herança (regra que já existia). */
    if (n5) {
        int rec = n5_reciclar(n5);
        if (res)
            res->reciclados = rec > 0 ? rec : 0;
    }
    /* Acorda descansado: homeostase restaurada, moduladores no
     * basal calmo. */
    ch->hom.energia = 1.0;
    ch->hom.necessidade_sono = 0.0;
    ch->hom.episodios_desde_sono = 0;
    ch->mod.dopamina = 0.3;
    ch->mod.acetilcolina = 0.3;
    ch->mod.noradrenalina = 0.2;
    ch->mod.serotonina = 0.7;
    ch->mod.saliencia = 0.25;
    return 0;
}

/* ---------------- persistência ----------------
 * v1 (até 2026-12-14): dump cru da struct com anel de 256
 * episódios. v2: campos um a um com contadores — o anel pode
 * crescer (512) sem quebrar o arquivo do telefone, e o loader
 * aceita o v1 migrando os episódios na ordem do anel. Salvar é
 * sempre v2, atômico (.tmp + rename). */

#define CH_MAGIC "ABRCH001"
#define CH_VERSAO 2u
#define CH_V1_EPISODIOS 256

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

/* Layout v1 exato (anel de 256) para migração. */
typedef struct {
    char fala[256];
    char resposta[512];
    uint32_t palavras[CH_EP_PALAVRAS];
    size_t n_palavras;
    uint64_t assinatura;
    double saliencia;
    uint64_t tick;
} ChEpisodioV1;
typedef struct {
    Neuromoduladores mod;
    struct {
        ChEpisodioV1 eps[CH_V1_EPISODIOS];
        size_t n;
        size_t proximo;
        uint64_t tick;
    } hip;
    GangliosBase gan;
    Homeostase hom;
} CerebroHumanoV1;

typedef struct {
    FILE *f;
    uint32_t checksum;
    int erro;
} EscritorV2;

static void esc( EscritorV2 *e, const void *p, size_t n)
{
    if (e->erro)
        return;
    if (fwrite(p, 1, n, e->f) != n) {
        e->erro = 1;
        return;
    }
    /* FNV incremental sobre o payload. */
    {
        const unsigned char *b = (const unsigned char *)p;
        size_t i;
        for (i = 0; i < n; i++) {
            e->checksum ^= b[i];
            e->checksum *= 16777619u;
        }
    }
}
static void esc_u32(EscritorV2 *e, uint32_t v) { esc(e, &v, 4); }
static void esc_u64(EscritorV2 *e, uint64_t v) { esc(e, &v, 8); }
static void esc_f64(EscritorV2 *e, double v) { esc(e, &v, 8); }
static void esc_str(EscritorV2 *e, const char *s, size_t cap)
{
    uint32_t len = (uint32_t)strlen(s);
    if (len >= cap)
        len = (uint32_t)cap - 1;
    esc_u32(e, len);
    esc(e, s, len);
}

int ch_salvar(const CerebroHumano *ch, const char *path)
{
    FILE *f;
    char tmp[1024];
    uint32_t versao = CH_VERSAO;
    EscritorV2 e;
    size_t i;
    long pos_checksum;
    if (!ch || !path)
        return -1;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb+");
    if (!f)
        return -1;
    if (fwrite(CH_MAGIC, 1, 8, f) != 8 ||
        fwrite(&versao, 4, 1, f) != 1) {
        fclose(f);
        remove(tmp);
        return -1;
    }
    pos_checksum = ftell(f);
    {
        uint32_t zero = 0;
        if (fwrite(&zero, 4, 1, f) != 1) {
            fclose(f);
            remove(tmp);
            return -1;
        }
    }
    e.f = f;
    e.checksum = 2166136261u;
    e.erro = 0;
    esc_f64(&e, ch->mod.dopamina);
    esc_f64(&e, ch->mod.acetilcolina);
    esc_f64(&e, ch->mod.noradrenalina);
    esc_f64(&e, ch->mod.serotonina);
    esc_f64(&e, ch->mod.saliencia);
    esc_u32(&e, (uint32_t)ch->hip.n);
    esc_u32(&e, (uint32_t)ch->hip.proximo);
    esc_u64(&e, ch->hip.tick);
    for (i = 0; i < ch->hip.n && i < CH_MAX_EPISODIOS; i++) {
        const ChEpisodio *ep = &ch->hip.eps[i];
        size_t k;
        esc_str(&e, ep->fala, sizeof(ep->fala));
        esc_str(&e, ep->resposta, sizeof(ep->resposta));
        esc_u32(&e, (uint32_t)ep->n_palavras);
        for (k = 0; k < CH_EP_PALAVRAS; k++)
            esc_u32(&e, ep->palavras[k]);
        esc_u64(&e, ep->assinatura);
        esc_f64(&e, ep->saliencia);
        esc_u64(&e, ep->tick);
    }
    esc_u32(&e, (uint32_t)ch->gan.n);
    for (i = 0; i < ch->gan.n && i < CH_MAX_VALORES; i++) {
        const ChValor *v = &ch->gan.valores[i];
        esc_u64(&e, v->chave_fala);
        esc_u64(&e, v->chave_resposta);
        esc_str(&e, v->resposta, sizeof(v->resposta));
        esc_f64(&e, v->valor);
        esc_u32(&e, (uint32_t)v->usos);
        esc_u32(&e, (uint32_t)v->sucessos);
    }
    esc_f64(&e, ch->hom.energia);
    esc_f64(&e, ch->hom.necessidade_sono);
    esc_u64(&e, ch->hom.turnos);
    esc_u64(&e, ch->hom.episodios_desde_sono);
    if (e.erro || fseek(f, pos_checksum, SEEK_SET) != 0 ||
        fwrite(&e.checksum, 4, 1, f) != 1) {
        fclose(f);
        remove(tmp);
        return -1;
    }
    if (fclose(f) != 0 || rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

typedef struct {
    FILE *f;
    uint32_t checksum;
    int erro;
} LeitorV2;

static void ler(LeitorV2 *l, void *p, size_t n)
{
    if (l->erro)
        return;
    if (fread(p, 1, n, l->f) != n) {
        l->erro = 1;
        return;
    }
    {
        const unsigned char *b = (const unsigned char *)p;
        size_t i;
        for (i = 0; i < n; i++) {
            l->checksum ^= b[i];
            l->checksum *= 16777619u;
        }
    }
}
static uint32_t ler_u32(LeitorV2 *l)
{
    uint32_t v = 0;
    ler(l, &v, 4);
    return v;
}
static uint64_t ler_u64(LeitorV2 *l)
{
    uint64_t v = 0;
    ler(l, &v, 8);
    return v;
}
static double ler_f64(LeitorV2 *l)
{
    double v = 0;
    ler(l, &v, 8);
    return v;
}
static void ler_str(LeitorV2 *l, char *dst, size_t cap)
{
    uint32_t len = ler_u32(l);
    if (l->erro || len >= cap) {
        l->erro = 1;
        dst[0] = '\0';
        return;
    }
    ler(l, dst, len);
    dst[len] = '\0';
}

static int carregar_v2(CerebroHumano *ch, FILE *f, uint32_t checksum)
{
    LeitorV2 l;
    CerebroHumano novo;
    uint32_t n, i;
    ch_init(&novo);
    l.f = f;
    l.checksum = 2166136261u;
    l.erro = 0;
    novo.mod.dopamina = ler_f64(&l);
    novo.mod.acetilcolina = ler_f64(&l);
    novo.mod.noradrenalina = ler_f64(&l);
    novo.mod.serotonina = ler_f64(&l);
    novo.mod.saliencia = ler_f64(&l);
    n = ler_u32(&l);
    novo.hip.proximo = ler_u32(&l);
    novo.hip.tick = ler_u64(&l);
    if (n > CH_MAX_EPISODIOS || novo.hip.proximo >= CH_MAX_EPISODIOS)
        return -1;
    novo.hip.n = n;
    for (i = 0; i < n; i++) {
        ChEpisodio *ep = &novo.hip.eps[i];
        size_t k;
        ler_str(&l, ep->fala, sizeof(ep->fala));
        ler_str(&l, ep->resposta, sizeof(ep->resposta));
        ep->n_palavras = ler_u32(&l);
        if (ep->n_palavras > CH_EP_PALAVRAS)
            return -1;
        for (k = 0; k < CH_EP_PALAVRAS; k++)
            ep->palavras[k] = ler_u32(&l);
        ep->assinatura = ler_u64(&l);
        ep->saliencia = ler_f64(&l);
        ep->tick = ler_u64(&l);
    }
    n = ler_u32(&l);
    if (n > CH_MAX_VALORES)
        return -1;
    novo.gan.n = n;
    for (i = 0; i < n; i++) {
        ChValor *v = &novo.gan.valores[i];
        v->chave_fala = ler_u64(&l);
        v->chave_resposta = ler_u64(&l);
        ler_str(&l, v->resposta, sizeof(v->resposta));
        v->valor = ler_f64(&l);
        v->usos = (int)ler_u32(&l);
        v->sucessos = (int)ler_u32(&l);
    }
    novo.hom.energia = ler_f64(&l);
    novo.hom.necessidade_sono = ler_f64(&l);
    novo.hom.turnos = ler_u64(&l);
    novo.hom.episodios_desde_sono = ler_u64(&l);
    if (l.erro || l.checksum != checksum)
        return -1;
    *ch = novo;
    return 0;
}

static int carregar_v1(CerebroHumano *ch, FILE *f, uint32_t checksum)
{
    CerebroHumanoV1 *lido =
        (CerebroHumanoV1 *)malloc(sizeof(CerebroHumanoV1));
    CerebroHumano novo;
    size_t i;
    if (!lido)
        return -1;
    if (fread(lido, sizeof(*lido), 1, f) != 1 ||
        fnv32((const unsigned char *)lido, sizeof(*lido)) != checksum ||
        lido->hip.n > CH_V1_EPISODIOS ||
        lido->hip.proximo >= CH_V1_EPISODIOS ||
        lido->gan.n > CH_MAX_VALORES) {
        free(lido);
        return -1;
    }
    ch_init(&novo);
    novo.mod = lido->mod;
    novo.gan = lido->gan;
    novo.hom = lido->hom;
    novo.hip.tick = lido->hip.tick;
    /* Migra na ordem cronológica do anel antigo para o começo do
     * anel novo: o mais velho em eps[0], proximo depois do último. */
    for (i = 0; i < lido->hip.n; i++) {
        size_t idx = lido->hip.n < CH_V1_EPISODIOS
            ? i
            : (lido->hip.proximo + i) % CH_V1_EPISODIOS;
        const ChEpisodioV1 *v1 = &lido->hip.eps[idx];
        ChEpisodio *ep = &novo.hip.eps[i];
        memcpy(ep->fala, v1->fala, sizeof(ep->fala));
        memcpy(ep->resposta, v1->resposta, sizeof(ep->resposta));
        memcpy(ep->palavras, v1->palavras, sizeof(ep->palavras));
        ep->n_palavras = v1->n_palavras;
        ep->assinatura = v1->assinatura;
        ep->saliencia = v1->saliencia;
        ep->tick = v1->tick;
    }
    novo.hip.n = lido->hip.n;
    novo.hip.proximo = lido->hip.n % CH_MAX_EPISODIOS;
    free(lido);
    *ch = novo;
    return 0;
}

int ch_carregar(CerebroHumano *ch, const char *path)
{
    FILE *f;
    char magic[9];
    uint32_t versao, checksum;
    int rc;
    if (!ch || !path)
        return -1;
    f = fopen(path, "rb");
    if (!f)
        return 1; /* sem arquivo: estado basal */
    if (fread(magic, 1, 8, f) != 8) {
        fclose(f);
        return -1;
    }
    magic[8] = '\0';
    if (strcmp(magic, CH_MAGIC) != 0 ||
        fread(&versao, 4, 1, f) != 1 ||
        fread(&checksum, 4, 1, f) != 1) {
        fclose(f);
        return -1;
    }
    if (versao == 1)
        rc = carregar_v1(ch, f, checksum);
    else if (versao == CH_VERSAO)
        rc = carregar_v2(ch, f, checksum);
    else
        rc = -1;
    fclose(f);
    return rc;
}

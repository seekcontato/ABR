/* ABR — Assistente Bioinspirado Reativo
 * cognition/cerebro_humano.c — Sistemas do cérebro humano.
 * Ver cerebro_humano.h e CEREBRO-HUMANO.md. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cognition/cerebro_humano.h"
#include "training/continuous.h"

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
    if (!corrigido && !rejeitado && surpresa < 0.35)
        m->serotonina = clamp01(m->serotonina + 0.12); /* rotina */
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
                         "<|PROMPT|> %s%s\n<|THINK|> Respondo ao "
                         "Senhor.\n<|ABR|> %s%s\n<|FIM|>",
                         ep->fala,
                         strchr(".?!", ep->fala[strlen(ep->fala) - 1])
                             ? "" : ".",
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

/* ---------------- persistência ---------------- */

#define CH_MAGIC "ABRCH001"
#define CH_VERSAO 1u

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

int ch_salvar(const CerebroHumano *ch, const char *path)
{
    FILE *f;
    char tmp[1024];
    uint32_t versao = CH_VERSAO, checksum;
    if (!ch || !path)
        return -1;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f)
        return -1;
    checksum = fnv32((const unsigned char *)ch, sizeof(*ch));
    if (fwrite(CH_MAGIC, 1, 8, f) != 8 ||
        fwrite(&versao, 4, 1, f) != 1 ||
        fwrite(&checksum, 4, 1, f) != 1 ||
        fwrite(ch, sizeof(*ch), 1, f) != 1) {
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

int ch_carregar(CerebroHumano *ch, const char *path)
{
    FILE *f;
    char magic[9];
    uint32_t versao, checksum;
    CerebroHumano lido;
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
        fread(&versao, 4, 1, f) != 1 || versao != CH_VERSAO ||
        fread(&checksum, 4, 1, f) != 1 ||
        fread(&lido, sizeof(lido), 1, f) != 1) {
        fclose(f);
        return -1;
    }
    fclose(f);
    if (fnv32((const unsigned char *)&lido, sizeof(lido)) != checksum)
        return -1;
    /* Sanidade dos contadores (arquivo de outra versão do struct
     * com o mesmo tamanho não pode quebrar os anéis). */
    if (lido.hip.n > CH_MAX_EPISODIOS ||
        lido.hip.proximo >= CH_MAX_EPISODIOS ||
        lido.gan.n > CH_MAX_VALORES)
        return -1;
    *ch = lido;
    return 0;
}

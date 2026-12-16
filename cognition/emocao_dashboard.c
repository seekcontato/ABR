/* ABR — cognition/emocao_dashboard.c: as 29 emoções em
 * porcentagem a partir do motor. Ver emocao_dashboard.h. */
#include <stdio.h>
#include <string.h>
#include "cognition/emocao_dashboard.h"

/* Mesma tabela de valência do motor (emocao.c VALENCIA), na
 * ordem da lista do Sergio. Se o motor mudar, mudar aqui — o
 * teste confere a dominante contra EmocaoAtual.valencia. */
static const double VALENCIA[EMO_N] = {
    0.7, 0.8, 0.6, -0.2, -0.6,
    0.6, 0.8, 0.5, -0.5, -0.5,
    0.3, 0.4, 0.8, -0.4, 0.1,
    -0.2, 0.6, -0.9, 0.5, -0.6,
    -0.8, -0.7, 0.2, -0.8, 0.7,
    0.7, 0.1, -0.4, -0.7
};

/* Estado basal sem conversa (mesmos números do protótipo
 * dashboard.html): calma manda, o resto respira baixo. */
static double basal(EmocaoNome nome)
{
    if (!emocao_alcancavel(nome))
        return 0.0; /* vocabulário nunca é estado */
    switch (nome) {
    case EMO_CALMA:     return 55.0;
    case EMO_INTERESSE: return 18.0;
    case EMO_SATISFACAO: return 14.0;
    case EMO_TEDIO:     return 8.0;
    case EMO_NOSTALGIA: return 6.0;
    default:            return 2.0;
    }
}

static double clamp_pct(double v)
{
    if (v < 0.0) return 0.0;
    if (v > 100.0) return 100.0;
    return v;
}

double emocao_dashboard_valencia(EmocaoNome nome)
{
    if (nome < 0 || nome >= EMO_N)
        return 0.0;
    return VALENCIA[nome];
}

static void recalcular(EmocaoDashboard *d)
{
    double soma = 0.0, peso = 0.0;
    for (int i = 0; i < EMO_N; i++) {
        d->pct[i] = clamp_pct(d->pct[i]);
        if (!emocao_alcancavel((EmocaoNome)i))
            d->pct[i] = 0.0;
        soma += VALENCIA[i] * d->pct[i];
        peso += d->pct[i];
    }
    d->valencia_geral = peso > 0.0 ? soma / peso : 0.0;
    d->dominante_pct = d->pct[d->dominante];
}

static void historico_empurrar(EmocaoDashboard *d)
{
    d->hist[d->hist_proximo].intensidade = d->dominante_pct;
    d->hist[d->hist_proximo].valencia = d->valencia_geral;
    d->hist[d->hist_proximo].dominante = (uint8_t)d->dominante;
    d->hist_proximo = (d->hist_proximo + 1) % EMO_DASH_HIST_MAX;
    if (d->hist_n < EMO_DASH_HIST_MAX)
        d->hist_n++;
}

void emocao_dashboard_init(EmocaoDashboard *d)
{
    if (!d)
        return;
    memset(d, 0, sizeof(*d));
    for (int i = 0; i < EMO_N; i++)
        d->pct[i] = basal((EmocaoNome)i);
    d->dominante = EMO_CALMA;
    snprintf(d->motivo, sizeof(d->motivo),
             "estado basal, sem conversa");
    recalcular(d);
}

void emocao_dashboard_atualizar(EmocaoDashboard *d,
                                const EmocaoEstado *e)
{
    if (!d)
        return;
    for (int i = 0; i < EMO_N; i++)
        d->pct[i] = basal((EmocaoNome)i);
    d->dominante = EMO_CALMA;
    snprintf(d->motivo, sizeof(d->motivo),
             "estado basal, sem conversa");
    if (e) {
        /* Histórico curto do motor: registro recente empurra
         * mais (peso cai com a idade no anel). */
        for (size_t k = 0; k < e->n; k++) {
            size_t idx = (e->proximo + EMOCAO_HIST_MAX - 1 - k) %
                         EMOCAO_HIST_MAX;
            int nome = e->hist[idx].nome;
            if (nome < 0 || nome >= EMO_N ||
                !emocao_alcancavel((EmocaoNome)nome))
                continue;
            double peso = 1.0 / (1.0 + 0.35 * (double)k);
            d->pct[nome] += 45.0 * (double)e->hist[idx].intensidade *
                            peso;
        }
        if (e->tem_atual) {
            d->dominante = e->atual.nome;
            /* Intensidade do motor vira piso da dominante. */
            double piso = 25.0 + 65.0 * e->atual.intensidade;
            if (d->pct[d->dominante] < piso)
                d->pct[d->dominante] = piso;
            snprintf(d->motivo, sizeof(d->motivo), "%s",
                     e->atual.motivo);
            /* Teto visual: nenhuma barra passa a dominante do
             * motor (o dashboard não inventa outro vencedor). */
            for (int i = 0; i < EMO_N; i++) {
                if (i != (int)d->dominante &&
                    d->pct[i] >= d->pct[d->dominante])
                    d->pct[i] = d->pct[d->dominante] > 1.0
                        ? d->pct[d->dominante] - 1.0 : 0.0;
            }
        }
    }
    recalcular(d);
    historico_empurrar(d);
}

EmocaoAtual emocao_dashboard_evento(EmocaoDashboard *d,
                                    EmocaoEstado *e,
                                    EmocaoDashEvento evento)
{
    /* Sinais reais do turno, mesmos campos que a conversa
     * preenche — o evento não finge emoção, ele alimenta o
     * motor e o motor nomeia. */
    EmocaoSinais s;
    memset(&s, 0, sizeof(s));
    s.energia = 0.8;
    s.serotonina = 0.6;
    switch (evento) {
    case EMO_DASH_ELOGIO:
        s.elogio = 1; s.sucesso = 1; s.dopamina = 0.8;
        s.saliencia = 0.7; s.serotonina = 0.8;
        break;
    case EMO_DASH_CORRECAO:
        s.corrigido = 1; s.dopamina = 0.7; s.saliencia = 0.7;
        s.serotonina = 0.3; s.noradrenalina = 0.4;
        break;
    case EMO_DASH_CONVERSA_TRISTE:
        s.fala_triste = 1; s.saliencia = 0.8; s.serotonina = 0.35;
        break;
    case EMO_DASH_NOVIDADE:
        s.novidade = 0.9; s.acetilcolina = 0.9; s.surpresa = 0.5;
        s.saliencia = 0.6;
        break;
    case EMO_DASH_SONO:
        s.necessidade_sono = 0.9; s.energia = 0.3;
        s.serotonina = 0.9; s.lembranca = 1;
        break;
    case EMO_DASH_PESADELO:
        s.noradrenalina = 0.95; s.surpresa = 0.9;
        s.energia = 0.35; s.saliencia = 0.9; s.serotonina = 0.15;
        break;
    }
    EmocaoAtual atual;
    memset(&atual, 0, sizeof(atual));
    atual.nome = EMO_CALMA;
    if (e)
        atual = emocao_registrar(e, &s);
    if (d)
        emocao_dashboard_atualizar(d, e);
    return atual;
}

void emocao_dashboard_decair(EmocaoDashboard *d, double fracao)
{
    if (!d)
        return;
    if (fracao < 0.0) fracao = 0.0;
    if (fracao > 1.0) fracao = 1.0;
    int mudou = 0;
    for (int i = 0; i < EMO_N; i++) {
        double alvo = basal((EmocaoNome)i);
        double novo = d->pct[i] + (alvo - d->pct[i]) * fracao;
        if (novo - d->pct[i] > 0.05 || d->pct[i] - novo > 0.05)
            mudou = 1;
        d->pct[i] = novo;
    }
    /* Dominante volta a ser a maior barra alcançável. */
    for (int i = 0; i < EMO_N; i++)
        if (emocao_alcancavel((EmocaoNome)i) &&
            d->pct[i] > d->pct[d->dominante])
            d->dominante = (EmocaoNome)i;
    recalcular(d);
    if (mudou)
        historico_empurrar(d);
}

int emocao_dashboard_json(const EmocaoDashboard *d,
                          char *out, size_t out_cap)
{
    if (!d || !out || out_cap == 0)
        return -1;
    size_t pos = 0;
#define ESCREVER(...)                                              \
    do {                                                           \
        int w_ = snprintf(out + pos, out_cap - pos, __VA_ARGS__);  \
        if (w_ < 0 || (size_t)w_ >= out_cap - pos)                 \
            return -1;                                             \
        pos += (size_t)w_;                                         \
    } while (0)
    ESCREVER("{\"dominante\":\"%s\",\"dominante_pct\":%.1f,"
             "\"valencia\":%.3f,\"motivo\":\"%s\",\"emocoes\":[",
             emocao_nome(d->dominante), d->dominante_pct,
             d->valencia_geral, d->motivo);
    for (int i = 0; i < EMO_N; i++) {
        ESCREVER("%s{\"nome\":\"%s\",\"pct\":%.1f,"
                 "\"valencia\":%.2f,\"alcancavel\":%s}",
                 i ? "," : "", emocao_nome((EmocaoNome)i),
                 d->pct[i], VALENCIA[i],
                 emocao_alcancavel((EmocaoNome)i) ? "true"
                                                  : "false");
    }
    ESCREVER("],\"historico\":[");
    for (size_t k = 0; k < d->hist_n; k++) {
        size_t idx = (d->hist_proximo + EMO_DASH_HIST_MAX -
                      d->hist_n + k) % EMO_DASH_HIST_MAX;
        ESCREVER("%s{\"dominante\":\"%s\",\"intensidade\":%.1f,"
                 "\"valencia\":%.3f}",
                 k ? "," : "",
                 emocao_nome((EmocaoNome)d->hist[idx].dominante),
                 d->hist[idx].intensidade,
                 d->hist[idx].valencia);
    }
    ESCREVER("]}");
#undef ESCREVER
    return (int)pos;
}

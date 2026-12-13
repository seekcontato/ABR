/* ABR — Assistente Bioinspirado Reativo
 * visao/movimento.c — movimento/mudança entre quadros (fase 4)
 *
 * Método clássico e barato (telefone): diferença de luminância
 * pixel a pixel com amostragem em imagem grande. "Apareceu" é a
 * massa que clareou, "sumiu" a que escureceu; a direção vem do
 * deslocamento entre o centro de massa do que sumiu (onde o
 * objeto estava) e o do que apareceu (para onde foi). Quando só
 * aparece (objeto novo) ou só some, a direção é fraca/zero e
 * quem fala é apareceu/sumiu.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "visao/movimento.h"

static double clamp01(double v)
{
    if (!(v >= 0.0))
        return 0.0;
    return v > 1.0 ? 1.0 : v;
}

static double luminancia(const unsigned char *px)
{
    return (0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2]) /
           255.0;
}

int visao_movimento(const VisaoImagem *anterior,
                    const VisaoImagem *atual, VisaoMovimento *out)
{
    int w, h, x, y, passo;
    double amostras = 0, mudados = 0;
    double massa_apareceu = 0, massa_sumiu = 0;
    double ap_x = 0, ap_y = 0, su_x = 0, su_y = 0;
    double mu_x = 0, mu_y = 0, mu_massa = 0;

    if (!anterior || !atual || !out || !anterior->rgb ||
        !atual->rgb)
        return -1;
    memset(out, 0, sizeof(*out));
    out->centro_x = 0.5;
    out->centro_y = 0.5;
    if (anterior->largura != atual->largura ||
        anterior->altura != atual->altura) {
        out->movimento = 1.0;
        out->apareceu = 1.0;
        out->dimensoes_iguais = 0;
        return 0;
    }
    out->dimensoes_iguais = 1;
    w = atual->largura;
    h = atual->altura;
    passo = 1;
    while ((w / passo) * (h / passo) > 262144)
        passo++;
    for (y = 0; y < h; y += passo) {
        for (x = 0; x < w; x += passo) {
            size_t off = ((size_t)y * (size_t)w + (size_t)x) * 3;
            double antes = luminancia(anterior->rgb + off);
            double agora = luminancia(atual->rgb + off);
            double d = agora - antes;
            double nx = w > 1 ? (double)x / (double)(w - 1) : 0.5;
            double ny = h > 1 ? (double)y / (double)(h - 1) : 0.5;
            amostras++;
            if (fabs(d) <= VISAO_MOV_PIXEL_LIMIAR)
                continue;
            mudados++;
            mu_x += nx * fabs(d);
            mu_y += ny * fabs(d);
            mu_massa += fabs(d);
            if (d > 0) {
                massa_apareceu += d;
                ap_x += nx * d;
                ap_y += ny * d;
            } else {
                massa_sumiu += -d;
                su_x += nx * -d;
                su_y += ny * -d;
            }
        }
    }
    if (amostras <= 0)
        return -1;
    out->movimento = clamp01(mudados / amostras);
    /* Massa normalizada: objeto ocupando ~1/4 da tela com
     * contraste total satura apareceu/sumiu. */
    out->apareceu = clamp01(massa_apareceu / amostras * 4.0);
    out->sumiu = clamp01(massa_sumiu / amostras * 4.0);
    if (mu_massa > 0) {
        out->centro_x = mu_x / mu_massa;
        out->centro_y = mu_y / mu_massa;
    }
    if (massa_apareceu > 0 && massa_sumiu > 0) {
        out->dx = ap_x / massa_apareceu - su_x / massa_sumiu;
        out->dy = ap_y / massa_apareceu - su_y / massa_sumiu;
        if (out->dx > 1.0) out->dx = 1.0;
        if (out->dx < -1.0) out->dx = -1.0;
        if (out->dy > 1.0) out->dy = 1.0;
        if (out->dy < -1.0) out->dy = -1.0;
    }
    return 0;
}

int visao_movimento_vale_sinal(const VisaoMovimento *mov,
                               double limiar)
{
    if (!mov)
        return 0;
    if (limiar < 0.0)
        limiar = 0.0;
    return mov->movimento > limiar;
}

static int comparar_feature(const void *a, const void *b)
{
    double d = ((const VmFeature *)b)->intensidade -
               ((const VmFeature *)a)->intensidade;
    return d > 0.0 ? 1 : d < 0.0 ? -1 : 0;
}

int visao_movimento_features(const VisaoMovimento *mov,
                             VmFeature *feats, int n, int max)
{
    struct { const char *nome; double valor; } cand[7];
    int i;
    if (!mov || !feats || max <= 0)
        return n > 0 ? n : 0;
    if (n < 0)
        n = 0;
    if (n > max)
        n = max;
    cand[0].nome = "movimento";
    cand[0].valor = clamp01(mov->movimento * 3.0);
    cand[1].nome = "apareceu";
    cand[1].valor = mov->apareceu;
    cand[2].nome = "sumiu";
    cand[2].valor = mov->sumiu;
    cand[3].nome = "movimento-direita";
    cand[3].valor = clamp01(mov->dx * 2.0) *
                    clamp01(mov->movimento * 3.0);
    cand[4].nome = "movimento-esquerda";
    cand[4].valor = clamp01(-mov->dx * 2.0) *
                    clamp01(mov->movimento * 3.0);
    cand[5].nome = "movimento-baixo";
    cand[5].valor = clamp01(mov->dy * 2.0) *
                    clamp01(mov->movimento * 3.0);
    cand[6].nome = "movimento-cima";
    cand[6].valor = clamp01(-mov->dy * 2.0) *
                    clamp01(mov->movimento * 3.0);
    for (i = 0; i < 7 && n < max; i++) {
        if (cand[i].valor <= VISAO_LIMIAR)
            continue;
        memset(&feats[n], 0, sizeof(feats[n]));
        snprintf(feats[n].nome, VM_NOME_MAX, "%s", cand[i].nome);
        feats[n].intensidade = cand[i].valor;
        n++;
    }
    /* Reordena tudo (clássicas + movimento) por intensidade. */
    {
        int a, b;
        for (a = 1; a < n; a++) {
            VmFeature tmp = feats[a];
            for (b = a - 1; b >= 0 &&
                 comparar_feature(&tmp, &feats[b]) < 0; b--)
                feats[b + 1] = feats[b];
            feats[b + 1] = tmp;
        }
    }
    return n;
}

/* ABR — cabeça de cópia treinada (ver copia_cabeca.h).
 * Forward adaptado da referência do protótipo (abr-copia-cabeca):
 * chave com vizinhos, query trigrama+janela+posição, viés de
 * match exato aprendido (wm), gate aprendido. Só p_copy e gate
 * saem daqui; quem gera continua sendo o modelo de linguagem,
 * misturado como (1-g)·p_modelo + g·p_copy. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "copia_cabeca.h"

struct CopiaCabeca {
    int vocab, d_emb, d, d_pos, d_hid, l_max;
    float *E, *Pos, *Wk, *bk, *Wq, *bq, *Wh, *bh, *Wo, *bo;
    float *wg, *bg, *wm;
};

static float *ler(FILE *f, size_t n)
{
    float *v = (float *)malloc(n * sizeof(float));
    if (!v || fread(v, sizeof(float), n, f) != n) {
        free(v);
        return NULL;
    }
    return v;
}

void copia_cabeca_liberar(CopiaCabeca *cc)
{
    if (!cc)
        return;
    free(cc->E); free(cc->Pos); free(cc->Wk); free(cc->bk);
    free(cc->Wq); free(cc->bq); free(cc->Wh); free(cc->bh);
    free(cc->Wo); free(cc->bo); free(cc->wg); free(cc->bg);
    free(cc->wm); free(cc);
}

CopiaCabeca *copia_cabeca_carregar(const char *path)
{
    FILE *f;
    char magic[8];
    uint32_t ver, vocab, d_emb, d, d_pos, d_hid, l_max;
    CopiaCabeca *cc;
    if (!path)
        return NULL;
    f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fread(magic, 1, 8, f) != 8 ||
        memcmp(magic, "ABRCOP1\0", 8) != 0 ||
        fread(&ver, 4, 1, f) != 1 || fread(&vocab, 4, 1, f) != 1 ||
        fread(&d_emb, 4, 1, f) != 1 || fread(&d, 4, 1, f) != 1 ||
        fread(&d_pos, 4, 1, f) != 1 || fread(&d_hid, 4, 1, f) != 1 ||
        fread(&l_max, 4, 1, f) != 1 || ver != 2 ||
        vocab < 3 || vocab > 1024 || d_emb < 1 || d_emb > 64 ||
        d < 1 || d > 128 || d_pos < 1 || d_pos > 64 ||
        d_hid < 1 || d_hid > 256 || l_max < 1 || l_max > 512) {
        fclose(f);
        return NULL;
    }
    cc = (CopiaCabeca *)calloc(1, sizeof(*cc));
    if (!cc) {
        fclose(f);
        return NULL;
    }
    cc->vocab = (int)vocab; cc->d_emb = (int)d_emb;
    cc->d = (int)d; cc->d_pos = (int)d_pos;
    cc->d_hid = (int)d_hid; cc->l_max = (int)l_max;
    cc->E = ler(f, (size_t)vocab * d_emb);
    cc->Pos = ler(f, (size_t)l_max * d_pos);
    cc->Wk = ler(f, (size_t)(3 * d_emb + d_pos) * d);
    cc->bk = ler(f, d);
    cc->Wq = ler(f, (size_t)(4 * d_emb + d_pos) * d);
    cc->bq = ler(f, d);
    cc->Wh = ler(f, (size_t)(d + 2 * d_emb) * d_hid);
    cc->bh = ler(f, d_hid);
    cc->Wo = ler(f, (size_t)d_hid * vocab);
    cc->bo = ler(f, vocab);
    cc->wg = ler(f, d + 2 * d_emb);
    cc->bg = ler(f, 1);
    cc->wm = ler(f, 3);
    fclose(f);
    if (!cc->E || !cc->Pos || !cc->Wk || !cc->bk || !cc->Wq ||
        !cc->bq || !cc->Wh || !cc->bh || !cc->Wo || !cc->bo ||
        !cc->wg || !cc->bg || !cc->wm) {
        copia_cabeca_liberar(cc);
        return NULL;
    }
    return cc;
}

int copia_cabeca_dist(CopiaCabeca *cc, const int *fonte,
                      size_t n_fonte, const int *prefixo,
                      size_t n_prefixo, float *dist, int vocab,
                      float *gate_out)
{
    int de, d, dp, L, np, ultimo, penultimo, antepenultimo, l, j;
    float q_in[4 * 64 + 64], q[128], alpha[512], h_in[128 + 2 * 64];
    float esc_max = -1e30f, soma_alpha = 0.0f, gate_pre;
    int pref[513];
    if (!cc || !fonte || n_fonte < 1 || n_fonte > (size_t)cc->l_max ||
        !dist || vocab != cc->vocab || n_prefixo > 512)
        return -1;
    de = cc->d_emb; d = cc->d; dp = cc->d_pos; L = (int)n_fonte;
    pref[0] = 0;
    if (n_prefixo)
        memcpy(pref + 1, prefixo, n_prefixo * sizeof(int));
    np = (int)n_prefixo + 1;
    for (l = 0; l < np; l++)
        if (pref[l] < 0 || pref[l] >= vocab)
            pref[l] = 0;
    ultimo = pref[np - 1];
    penultimo = np >= 2 ? pref[np - 2] : 0;
    antepenultimo = np >= 3 ? pref[np - 3] : 0;
    memcpy(q_in, cc->E + (size_t)ultimo * de, de * sizeof(float));
    memcpy(q_in + de, cc->E + (size_t)penultimo * de,
           de * sizeof(float));
    memcpy(q_in + 2 * de, cc->E + (size_t)antepenultimo * de,
           de * sizeof(float));
    {
        int ini = np > 8 ? np - 8 : 0, t;
        for (j = 0; j < de; j++) {
            float soma = 0.0f;
            for (t = ini; t < np; t++)
                soma += cc->E[(size_t)pref[t] * de + j];
            q_in[3 * de + j] = soma / (float)(np - ini);
        }
    }
    memcpy(q_in + 4 * de,
           cc->Pos + (size_t)((np - 1) % cc->l_max) * dp,
           dp * sizeof(float));
    for (j = 0; j < d; j++) {
        float soma = cc->bq[j];
        int i;
        for (i = 0; i < 4 * de + dp; i++)
            soma += q_in[i] * cc->Wq[(size_t)i * d + j];
        q[j] = tanhf(soma);
    }
    for (l = 0; l < L; l++) {
        int prev = l > 0 ? fonte[l - 1] : 0;
        int prev2 = l > 1 ? fonte[l - 2] : 0;
        int prev3 = l > 2 ? fonte[l - 3] : 0;
        int next = l + 1 < L ? fonte[l + 1] : 0;
        int tok = fonte[l];
        float esc = 0.0f;
        if (tok < 0 || tok >= vocab)
            tok = 0;
        if (prev < 0 || prev >= vocab) prev = 0;
        if (prev2 < 0 || prev2 >= vocab) prev2 = 0;
        if (prev3 < 0 || prev3 >= vocab) prev3 = 0;
        if (next < 0 || next >= vocab) next = 0;
        for (j = 0; j < d; j++) {
            float soma = cc->bk[j];
            int i;
            for (i = 0; i < de; i++) {
                soma += cc->E[(size_t)tok * de + i] *
                        cc->Wk[(size_t)i * d + j];
                soma += cc->E[(size_t)prev * de + i] *
                        cc->Wk[(size_t)(de + i) * d + j];
                soma += cc->E[(size_t)next * de + i] *
                        cc->Wk[(size_t)(2 * de + i) * d + j];
            }
            for (i = 0; i < dp; i++)
                soma += cc->Pos[(size_t)l * dp + i] *
                        cc->Wk[(size_t)(3 * de + i) * d + j];
            esc += tanhf(soma) * q[j];
        }
        alpha[l] = esc / sqrtf((float)d)
            + cc->wm[0] * (prev == ultimo)
            + cc->wm[1] * (prev2 == penultimo)
            + cc->wm[2] * (prev3 == antepenultimo);
        if (alpha[l] > esc_max)
            esc_max = alpha[l];
    }
    for (l = 0; l < L; l++) {
        alpha[l] = expf(alpha[l] - esc_max);
        soma_alpha += alpha[l];
    }
    memset(dist, 0, (size_t)vocab * sizeof(float));
    for (l = 0; l < L; l++) {
        int tok = fonte[l];
        alpha[l] /= soma_alpha;
        if (tok > 0 && tok < vocab)
            dist[tok] += alpha[l];
    }
    memcpy(h_in, q, d * sizeof(float));
    for (j = 0; j < de; j++) {
        float soma = 0.0f;
        for (l = 0; l < L; l++) {
            int tok = fonte[l];
            if (tok < 0 || tok >= vocab)
                tok = 0;
            soma += alpha[l] * cc->E[(size_t)tok * de + j];
        }
        h_in[d + j] = soma;
    }
    memcpy(h_in + d + de, cc->E + (size_t)ultimo * de,
           de * sizeof(float));
    gate_pre = cc->bg[0];
    for (j = 0; j < d + 2 * de; j++)
        gate_pre += h_in[j] * cc->wg[j];
    if (gate_out)
        *gate_out = 1.0f / (1.0f + expf(-gate_pre));
    return 0;
}

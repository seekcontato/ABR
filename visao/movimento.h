/* ABR — Assistente Bioinspirado Reativo
 * visao/movimento.h — VM fase 4: visão em fluxo
 *
 * Compara quadros consecutivos e extrai movimento/mudança dos
 * pixels: fração que mudou, região que apareceu/sumiu (centro de
 * massa do que mudou em relação ao fundo) e direção aproximada
 * (deslocamento do centro de massa da mudança). Também decide o
 * limiar anti-inundação: quadro igual (ou quase) não vira sinal.
 *
 * Limite honesto: é diferença de pixels, não rastreamento de
 * objeto — luz mudando na cena também conta como "movimento".
 */
#ifndef ABR_VISAO_MOVIMENTO_H
#define ABR_VISAO_MOVIMENTO_H

#include "visao/visao.h"

/* Diferença de luminância (0..1) para um pixel contar como
 * mudado. Abaixo disso é ruído/compressão. */
#define VISAO_MOV_PIXEL_LIMIAR 0.18
/* Mudança mínima (fração de pixels) para o quadro virar sinal
 * no fluxo. Quadro repetido fica em ~0 e é pulado. */
#define VISAO_MOV_LIMIAR_PADRAO 0.01

typedef struct {
    double movimento;        /* fração de pixels que mudou 0..1 */
    double apareceu;         /* massa nova (escuro->claro) 0..1 */
    double sumiu;            /* massa que saiu (claro->escuro) 0..1 */
    double dx;               /* deslocamento -1..1 (+ = direita) */
    double dy;               /* deslocamento -1..1 (+ = baixo) */
    double centro_x;         /* centro da mudança 0..1 */
    double centro_y;
    int dimensoes_iguais;    /* 0 = tamanhos diferentes (cena nova) */
} VisaoMovimento;

/* Compara `atual` com `anterior`. Retorna 0 ou -1 (inválido).
 * Tamanhos diferentes: movimento=1, apareceu=1 (cena nova). */
int visao_movimento(const VisaoImagem *anterior,
                    const VisaoImagem *atual, VisaoMovimento *out);

/* 1 se a mudança passa do limiar anti-inundação (vale mandar
 * sinal); 0 se é quadro repetido/quase igual. */
int visao_movimento_vale_sinal(const VisaoMovimento *mov,
                               double limiar);

/* Acrescenta as características de movimento a `feats` (que já
 * traz `n` clássicas), até `max`, mantendo ordem decrescente de
 * intensidade. Nomes: movimento, apareceu, sumiu,
 * movimento-direita/esquerda/baixo/cima.
 * Retorna o novo total. */
int visao_movimento_features(const VisaoMovimento *mov,
                             VmFeature *feats, int n, int max);

#endif /* ABR_VISAO_MOVIMENTO_H */

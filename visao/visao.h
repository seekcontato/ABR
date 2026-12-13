/* ABR — Assistente Bioinspirado Reativo
 * visao/visao.h — Plugin de visão de verdade (VM fase 2)
 *
 * Processo separado do cérebro: lê uma imagem de arquivo
 * (PPM/PGM, sem biblioteca externa), extrai características
 * REAIS dos pixels e manda características nomeadas com
 * intensidades calculadas para a porta VISAO, pelo transporte
 * por socket (vm/cliente.h). Nada de roteiro fixo: a saída muda
 * conforme a imagem.
 *
 * Limite honesto: são características clássicas de visão
 * computacional — cores dominantes, brilho, contraste, bordas e
 * orientação, regiões claras, proporção. NÃO é reconhecimento
 * semântico: ele não sabe dizer "gato". Regra do Sergio
 * (2026-12-13): não misturar modelos — nenhum modelo externo
 * pluga no ABR; a visão que pluga é código próprio, como este.
 * A entrada é arquivo de imagem; a câmera do telefone alimenta
 * a pasta de quadros (ver CAMERA.md).
 *
 * Fase 4 (fluxo): `--fluxo <pasta>` observa uma pasta de quadros
 * PPM/PGM e manda um sinal por quadro novo que passar do limiar
 * de mudança (quadro repetido não inunda o cérebro), com
 * características de movimento/mudança/direção calculadas dos
 * pixels (visao/movimento.h).
 *
 * Uso como processo (mesmo binário, processo separado — o
 * isolamento é o do sistema operacional, sem alvo novo no
 * Makefile; no telefone é só outro processo `abr`):
 *   abr visao [host] <porta> [--nome N] [--saliencia X]
 *             [--segurar] <imagem.ppm> [imagem2.pgm ...]
 *   abr visao [host] <porta> --fluxo <pasta>
 *             [--intervalo-ms N] [--limiar X] [--max-quadros N]
 *             [--uma-vez]
 * Pluga como "visao-classica", manda um sinal por imagem (com
 * movimento entre imagens consecutivas), despluga e sai. No
 * fluxo, observa a pasta até --max-quadros quadros enviados
 * (ou para sempre; Ctrl+C encerra). --segurar mantém a conexão
 * aberta depois de mandar (testar matar o plugin no meio).
 */
#ifndef ABR_VISAO_H
#define ABR_VISAO_H

#include <stddef.h>
#include "vm/vm.h"

/* Teto de imagem (RAM do telefone): 2048x2048. */
#define VISAO_MAX_LADO 2048
#define VISAO_MAX_PIXELS (2048 * 2048)
/* Intensidade mínima para uma característica entrar no sinal. */
#define VISAO_LIMIAR 0.05

/* Imagem RGB em memória (3 bytes por pixel, linha a linha). */
typedef struct {
    int largura;
    int altura;
    unsigned char *rgb;       /* dono: liberar com visao_liberar */
} VisaoImagem;

/* Carrega PPM (P6 binário / P3 texto) ou PGM (P5 / P2), com
 * maxval de 1 a 255 (escala para 0..255). Comentários '#' no
 * cabeçalho são aceitos. Retorna 0 ou -1 (arquivo inválido,
 * formato não suportado, imagem grande demais). */
int visao_carregar(const char *path, VisaoImagem *out);
void visao_liberar(VisaoImagem *img);
/* Salva como PPM binário (P6). Demo/testes geram imagens assim. */
int visao_salvar_ppm(const char *path, const VisaoImagem *img);

/* Características que o plugin declara no manifesto. */
extern const char *const visao_caracteristicas[];
extern const size_t visao_n_caracteristicas;

/* Extrai as características da imagem: preenche `out` (até
 * `max`) ordenado da maior intensidade para a menor, só com
 * intensidade acima de VISAO_LIMIAR, e a saliência calculada
 * (contraste/bordas/saturação) em `saliencia_out` (pode ser
 * NULL). Retorna quantas características. */
int visao_extrair(const VisaoImagem *img, VmFeature *out, int max,
                  double *saliencia_out);

/* O processo cliente (`abr visao ...`): pluga na porta VISAO do
 * cérebro em host:porta e manda um sinal por imagem. Retorna o
 * código de saída do processo. */
int visao_executar(int argc, char **argv);

#endif /* ABR_VISAO_H */

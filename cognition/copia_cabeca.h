/* ABR — cabeça de cópia treinada (pointer-generator).
 * Peça própria: atenção aprendida sobre o rascunho/sinal + gate
 * aprendido, checkpoint copia.bin (formato ABRCOP1 v2). Sem o
 * arquivo, a peça fica desligada e a geração é a de sempre. */
#ifndef ABR_COPIA_CABECA_H
#define ABR_COPIA_CABECA_H
#include <stddef.h>

typedef struct CopiaCabeca CopiaCabeca;

/* Carrega copia.bin; NULL se ausente/corrompido. */
CopiaCabeca *copia_cabeca_carregar(const char *path);
void copia_cabeca_liberar(CopiaCabeca *cc);

/* Distribuição de cópia sobre o vocab + gate aprendido, dado o
 * rascunho (fonte) e o prefixo já gerado da resposta (ids char,
 * sem <bos>). Retorna 0 ou -1. */
int copia_cabeca_dist(CopiaCabeca *cc, const int *fonte, size_t n_fonte,
                      const int *prefixo, size_t n_prefixo,
                      float *dist, int vocab, float *gate_out);

#endif

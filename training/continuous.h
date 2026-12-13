/* ABR — Artificial Brain Runtime
 * training/continuous.h — Treinamento contínuo (PLANO.md §7.2, etapa 7)
 *
 * O treino inicial (`abr treinar`) sempre começa do zero. O treino
 * contínuo carrega um modelo salvo e continua aprendendo com textos
 * novos, sem apagar o que já aprendeu:
 *
 *   - taxa de aprendizagem menor no contínuo (metade da do modelo),
 *     para os pesos antigos se moverem pouco;
 *   - mistura (replay) opcional de um texto antigo a cada época, para
 *     os padrões antigos continuarem sendo reforçados;
 *   - registro de textos treinados: o hash (FNV-1a) de cada texto
 *     treinado fica guardado no modelo (weights.bin v2) e o treino
 *     contínuo recusa um texto já treinado, para não treinar duas
 *     vezes a mesma coisa sem necessidade;
 *   - checkpoints: o treino salva o modelo a cada 10 épocas no
 *     arquivo de checkpoint, e `abr retomar` continua de onde parou
 *     se o treino for interrompido.
 *
 * Ver MODELO.md §13.
 */
#ifndef ABR_CONTINUOUS_H
#define ABR_CONTINUOUS_H

#include <stddef.h>
#include <stdint.h>
#include "network/autoregressive.h"
#include "language/vocabulary.h"

#define CONT_CHECKPOINT_EVERY 10   /* épocas entre checkpoints */
#define CONT_LR_FACTOR 0.5f        /* lr do contínuo = metade da do modelo */
#define CONT_DUPLICADO (-2.0)      /* retorno de cont_train_new_text: texto já treinado */

/* Hash FNV-1a (64 bits) de um buffer. */
uint64_t cont_hash(const char *data, size_t len);

/* Codifica um texto com <bos> no começo e <fim> no fim (mesma
 * codificação do treino inicial). Retorna os ids alocados (o chamador
 * libera com free) ou NULL em erro; *out_n recebe a quantidade. */
int *cont_encode_text(AutoregressiveNet *net, Vocabulary *v,
                      const char *text, size_t *out_n);

/* Treina os ids em blocos de até CONT_CHECKPOINT_EVERY épocas,
 * salvando o modelo em ckpt_path depois de cada bloco (NULL = sem
 * checkpoint). Retorna a perda média da última época ou -1.0 em
 * erro. */
double cont_train_ids_chunked(AutoregressiveNet *net, Vocabulary *v,
                              const int *ids, size_t n_ids, int epochs,
                              const char *ckpt_path);

/* Treino contínuo de um texto novo sobre um modelo já carregado:
 * recusa o texto se o hash dele já estiver registrado (retorna
 * CONT_DUPLICADO); usa lr reduzida (fator CONT_LR_FACTOR); mistura
 * replay_text (pode ser NULL) em cada época; registra o hash do texto
 * novo no modelo. Retorna a perda média da última época, CONT_DUPLICADO
 * ou -1.0 em erro. */
double cont_train_new_text(AutoregressiveNet *net, Vocabulary *v,
                           const char *text, const char *replay_text,
                           int epochs, const char *ckpt_path);

/* Retomada de um treino interrompido: treina o texto com a lr do
 * modelo (sem reduzir) e sem recusar texto já registrado — é o mesmo
 * treino continuando, não um treino novo. Registra o hash se ainda
 * não estiver registrado. Retorna a perda média da última época ou
 * -1.0 em erro. */
double cont_resume_text(AutoregressiveNet *net, Vocabulary *v,
                        const char *text, int epochs,
                        const char *ckpt_path);

/* Perda média do texto SEM treinar (só previsão): mede o antes/
 * depois da consolidação do sono. Retorna -1.0 em erro. */
double cont_avaliar_texto(AutoregressiveNet *net, Vocabulary *v,
                          const char *text);

/* Salva o modelo de forma atômica (v0.9.3): escreve em
 * "<path>.tmp" e renomeia por cima de `path`. Se o processo
 * morrer no meio da escrita (Ctrl+C no `servir`, por exemplo),
 * o arquivo antigo fica intacto — sem ele, o `fopen(path, "wb")`
 * do `ar_save` truncaria o modelo na hora e uma morte no meio
 * deixaria um arquivo vazio ou parcial (foi o que aconteceu com
 * o conversa.bin num teste do servidor). Retorna 0 ou -1. */
int cont_save_atomic(AutoregressiveNet *net, Vocabulary *v,
                     const char *path);

#endif /* ABR_CONTINUOUS_H */

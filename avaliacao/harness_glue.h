/* harness_glue.h — ligação do harness ao ABR real.
 * Carrega modelo + base de conceitos como o conversar, mas NÃO
 * treina, NÃO salva modelo/memória/núcleo: medição pura. */
#ifndef ABR_AVALIACAO_HARNESS_GLUE_H
#define ABR_AVALIACAO_HARNESS_GLUE_H

#include <stddef.h>

/* 1 = ok. memoria é aceito por compatibilidade e ignorado de
 * propósito (memória fresca: o passado do Senhor não entra na
 * medição nem é alterado por ela). */
int abr_harness_init(const char *modelo, const char *conceitos,
                     const char *memoria);
/* Ablação dos quatro modelos pequenos: 1 = liga pensamento/
 * cálculo/imaginação no turno (carrega os .bin da pasta do
 * modelo, do cwd ou de ~/workspace), 0 = desliga todos.
 * Chamar antes de abr_harness_init; sem chamar, vale a env
 * ABR_MODELOS (padrão: ligado). */
void abr_harness_definir_modelos(int ligar);
/* Responde pelo caminho real (ment_reply). 1 = ok. */
int abr_harness_responder(const char *pergunta, char *resposta,
                          size_t cap);
/* Zera memória/hipocampo/gânglios entre sondas: cada sonda mede
 * o modelo, não o acúmulo das sondas anteriores. */
void abr_harness_reset(void);
void abr_harness_fim(void);

#endif

/* ABR — Assistente Bioinspirado Reativo
 * vm/visao_falsa.h — Plugin falso de visão (fase 1 da VM)
 *
 * Sinais roteirizados para provar o ciclo da cirurgia sem câmera:
 * plugar -> características nomeadas na porta VISAO -> associação
 * -> episódio no hipocampo -> desplugar sem parar o núcleo.
 * A visão de verdade (projeto externo por socket) é a fase 2.
 */
#ifndef ABR_VM_VISAO_FALSA_H
#define ABR_VM_VISAO_FALSA_H

#include "vm/vm.h"

/* Registra o plugin falso na porta VISAO. Retorna o plugin_id
 * (ainda pendente: entra na fronteira do próximo vm_tick). */
int vm_visao_falsa_plugar(Vm *vm);

/* Envia um quadro roteirizado (0, 1 ou 2; fora disso repete o 0):
 *   0: {gato:0,9, sofá:0,6, borda-h:0,3} saliência 0,85
 *   1: {gato:0,8, sofá:0,5}             saliência 0,75
 *   2: {cachorro:0,7, rosto:0,4}         saliência 0,6
 * Retorna o resultado de vm_enviar. */
int vm_visao_falsa_quadro(Vm *vm, int plugin_id, int quadro);

#endif /* ABR_VM_VISAO_FALSA_H */

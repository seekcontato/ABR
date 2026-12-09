/* ABR — Artificial Brain Runtime
 * network/gpu_vulkan.h — Aceleração Vulkan compute do treino da
 * rede autorregressiva (ver GPU.md, seção Vulkan).
 *
 * Backend ADICIONAL ao OpenCL (gpu_opencl.h): expõe exatamente a
 * mesma interface (abr_gpu_available / abr_gpu_device_name /
 * abr_gpu_train), para o gancho em autoregressive.c escolher a
 * implementação pela macro do build — ABR_HAVE_OPENCL ou
 * ABR_HAVE_VULKAN, um backend por binário. Só entra no build com
 * `make vulkan` (-DABR_HAVE_VULKAN). Sem ele, o ABR é o de sempre.
 *
 * Por que Vulkan: no Android, o loader Vulkan é API pública de app
 * (o driver do vendor é descoberto oficialmente), enquanto a
 * libOpenCL do vendor fica atrás do linker namespace — no aparelho
 * MediaTek de referência o caminho OpenCL morreu numa cadeia de
 * dependências (ver GPU.md). No desktop, Vulkan cobre NVIDIA, AMD,
 * Intel e Mali igualmente.
 *
 * Desenho: idêntico ao do backend OpenCL — matrizes (emb, W, bias)
 * e a sequência de ids residentes no dispositivo durante toda a
 * chamada; 6 dispatches compute por passo SGD, em ordem; perda
 * acumulada no dispositivo e lida uma vez por época. A semântica é
 * a MESMA do caminho CPU (ar_step_bufs): SGD sequencial, gradiente
 * com os pesos de antes da atualização — só a ordem de soma dos
 * produtos em ponto flutuante pode diferir.
 */
#ifndef ABR_GPU_VULKAN_H
#define ABR_GPU_VULKAN_H

#include <stddef.h>
#include <stdint.h>

/* Inicialização preguiçosa: cria a instância Vulkan, procura um
 * dispositivo com fila compute (GPU discreta/integrada primeiro;
 * qualquer dispositivo — ex.: lavapipe/llvmpipe, o Vulkan de
 * software — se não houver GPU) e cria os pipelines dos shaders.
 * Retorna 1 se o caminho GPU está utilizável, 0 se não (o chamador
 * cai para a CPU, silenciosamente). O resultado fica em cache. */
int abr_gpu_available(void);

/* Nome do dispositivo em uso (ex.: "Mali-G710", "llvmpipe ...").
 * NULL se indisponível. Ponteiro para buffer estático. */
const char *abr_gpu_device_name(void);

/* Treina `epochs` épocas sobre ids[0..n_ids) com SGD idêntico ao de
 * ar_train_ids, usando a GPU. emb/w/bias são as matrizes do modelo
 * (vocab linhas de dim floats; bias com vocab floats): são enviadas
 * no início e DEVOLVIDAS atualizadas no fim — em caso de erro (-1)
 * elas ficam INTOCADAS, para o chamador poder refazer tudo na CPU.
 * Em sucesso (0): *out_last_loss recebe a perda média da última
 * época e *out_steps o total de passos executados. */
int abr_gpu_train(float *emb, float *w, float *bias,
                  int vocab, int dim, int context,
                  const int *ids, size_t n_ids, int epochs, float lr,
                  double *out_last_loss, uint64_t *out_steps);

#endif /* ABR_GPU_VULKAN_H */

/* ABR — Artificial Brain Runtime
 * network/gpu_vulkan.c — Aceleração Vulkan compute do treino
 * (ver GPU.md, seção Vulkan).
 *
 * Só é compilado no build `make vulkan` (-DABR_HAVE_VULKAN
 * -lvulkan). Expõe a mesma interface de gpu_opencl.c — o seletor
 * em autoregressive.c escolhe um backend por binário.
 *
 * Desenho (espelho do backend OpenCL):
 * - Dados residentes: emb, W, bias e ids são copiados para buffers
 *   do dispositivo uma vez por chamada e só voltam no fim; a perda
 *   acumula no dispositivo e é lida uma vez por época.
 * - 6 dispatches por passo SGD, em ordem, separados por barreiras
 *   compute→compute (a fila é em-ordem, como a do OpenCL): nada de
 *   batch de gradientes — o SGD continua estritamente sequencial.
 * - Os shaders (fontes .comp em network/shaders) espelham os 6
 *   kernels OpenCL; o SPIR-V vai embutido (gpu_vulkan_shaders.h).
 * - Buffers em memória HOST_VISIBLE|HOST_COHERENT (em GPUs
 *   integradas — Mali, lavapipe — é a própria memória do
 *   dispositivo; sem staging). Upload/download viram memcpy.
 * - Os passos são gravados em command buffers de até
 *   ABR_VK_CHUNK passos e submetidos com fence — sem gravar a
 *   época inteira de uma vez (livros têm ~184 mil passos).
 * - Qualquer erro: retorna -1 com as matrizes do hospedeiro
 *   INTOCADAS (a cópia de volta só acontece no sucesso total) e
 *   ar_train_ids refaz tudo na CPU, silenciosamente.
 */
#define _POSIX_C_SOURCE 199309L /* clock_gettime com -std=c11 */
#include <vulkan/vulkan.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gpu_vulkan.h"
#include "gpu_vulkan_shaders.h"

/* Push constants: MESMO layout do bloco `Push` dos shaders
 * (network/shaders/push.glsl). */
typedef struct {
    int32_t dim;
    int32_t context;
    int32_t pos;
    int32_t vocab;
    float wsum;
    float lr;
} AbrVkPush;

/* Índices dos kernels/pipelines, na ordem de execução do passo. */
enum {
    K_HIDDEN = 0, K_LOGITS, K_SOFTMAX, K_DH, K_UPDATE, K_EMB, K_COUNT
};
static const uint32_t *const K_SPV[K_COUNT] = {
    k_hidden_spv, k_logits_spv, k_softmax_spv,
    k_dh_spv, k_update_spv, k_emb_spv
};
static const size_t K_SPV_LEN[K_COUNT] = {
    k_hidden_spv_len, k_logits_spv_len, k_softmax_spv_len,
    k_dh_spv_len, k_update_spv_len, k_emb_spv_len
};
/* Nº de SSBOs por kernel, na ordem dos bindings dos .comp. */
static const uint32_t K_NBIND[K_COUNT] = { 3, 4, 3, 4, 5, 3 };
#define ABR_VK_LOCAL 64u /* local_size_x dos kernels paralelos */
#define ABR_VK_CHUNK 128 /* passos por command buffer */

/* ---- Estado global (inicialização preguiçosa, uma vez) ---- */
static int g_state = 0; /* 0 = não tentou, 1 = ok, -1 = indisponível */
static VkInstance g_inst = VK_NULL_HANDLE;
static VkPhysicalDevice g_phys = VK_NULL_HANDLE;
static VkDevice g_dev = VK_NULL_HANDLE;
static VkQueue g_queue = VK_NULL_HANDLE;
static uint32_t g_qfamily = 0;
static VkCommandPool g_pool = VK_NULL_HANDLE;
static VkCommandBuffer g_cmd = VK_NULL_HANDLE;
static VkFence g_fence = VK_NULL_HANDLE;
static VkDescriptorPool g_descpool = VK_NULL_HANDLE;
static VkDescriptorSetLayout g_dsl[K_COUNT];
static VkPipelineLayout g_playout[K_COUNT];
static VkPipeline g_pipe[K_COUNT];
static VkDescriptorSet g_dset[K_COUNT];
static char g_devname[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE] = "";

static int find_mem_type(uint32_t type_bits, VkMemoryPropertyFlags want,
                         uint32_t *out)
{
    VkPhysicalDeviceMemoryProperties mp;
    uint32_t i;
    int fallback = -1;
    vkGetPhysicalDeviceMemoryProperties(g_phys, &mp);
    for (i = 0; i < mp.memoryTypeCount; i++) {
        if (!(type_bits & (1u << i)))
            continue;
        if ((mp.memoryTypes[i].propertyFlags & want) != want)
            continue;
        /* Prefere DEVICE_LOCAL junto (integradas: é a mesma
         * memória, sem cópia extra). */
        if (mp.memoryTypes[i].propertyFlags &
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) {
            *out = i;
            return 1;
        }
        if (fallback < 0)
            fallback = (int)i;
    }
    if (fallback >= 0) {
        *out = (uint32_t)fallback;
        return 1;
    }
    return 0;
}

static int make_pipeline(int k)
{
    VkDescriptorSetLayoutBinding binds[5];
    VkDescriptorSetLayoutCreateInfo dsl_info;
    VkPipelineLayoutCreateInfo pl_info;
    VkPushConstantRange pcr;
    VkShaderModuleCreateInfo sm_info;
    VkShaderModule shader = VK_NULL_HANDLE;
    VkComputePipelineCreateInfo cp_info;
    uint32_t i;

    for (i = 0; i < K_NBIND[k]; i++) {
        memset(&binds[i], 0, sizeof(binds[i]));
        binds[i].binding = i;
        binds[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        binds[i].descriptorCount = 1;
        binds[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    memset(&dsl_info, 0, sizeof(dsl_info));
    dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dsl_info.bindingCount = K_NBIND[k];
    dsl_info.pBindings = binds;
    if (vkCreateDescriptorSetLayout(g_dev, &dsl_info, NULL,
                                    &g_dsl[k]) != VK_SUCCESS)
        return 0;

    memset(&pcr, 0, sizeof(pcr));
    pcr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(AbrVkPush);
    memset(&pl_info, 0, sizeof(pl_info));
    pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl_info.setLayoutCount = 1;
    pl_info.pSetLayouts = &g_dsl[k];
    pl_info.pushConstantRangeCount = 1;
    pl_info.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(g_dev, &pl_info, NULL,
                               &g_playout[k]) != VK_SUCCESS)
        return 0;

    memset(&sm_info, 0, sizeof(sm_info));
    sm_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    sm_info.codeSize = K_SPV_LEN[k];
    sm_info.pCode = K_SPV[k];
    if (vkCreateShaderModule(g_dev, &sm_info, NULL, &shader) !=
        VK_SUCCESS)
        return 0;

    memset(&cp_info, 0, sizeof(cp_info));
    cp_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp_info.stage.sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp_info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp_info.stage.module = shader;
    cp_info.stage.pName = "main";
    cp_info.layout = g_playout[k];
    {
        VkResult r = vkCreateComputePipelines(g_dev, VK_NULL_HANDLE, 1,
                                              &cp_info, NULL,
                                              &g_pipe[k]);
        vkDestroyShaderModule(g_dev, shader, NULL);
        if (r != VK_SUCCESS)
            return 0;
    }
    return 1;
}

static int gpu_init(void)
{
    VkApplicationInfo app;
    VkInstanceCreateInfo inst_info;
    VkPhysicalDevice devs[16];
    uint32_t ndev = 0, i;
    int pass, best_score = -1, best_qf = -1;
    VkPhysicalDevice best = VK_NULL_HANDLE;
    VkDeviceQueueCreateInfo q_info;
    VkDeviceCreateInfo dev_info;
    float prio = 1.0f;
    VkCommandPoolCreateInfo pool_info;
    VkCommandBufferAllocateInfo cb_info;
    VkFenceCreateInfo fence_info;
    VkDescriptorPoolSize pool_size;
    VkDescriptorPoolCreateInfo dp_info;
    VkDescriptorSetAllocateInfo ds_info;
    int k;

    if (g_state != 0)
        return g_state > 0;

    memset(&app, 0, sizeof(app));
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "abr";
    app.applicationVersion = 1;
    app.pEngineName = "abr-vulkan";
    app.apiVersion = VK_API_VERSION_1_0;
    memset(&inst_info, 0, sizeof(inst_info));
    inst_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    inst_info.pApplicationInfo = &app;
    if (vkCreateInstance(&inst_info, NULL, &g_inst) != VK_SUCCESS)
        goto fail;

    if (vkEnumeratePhysicalDevices(g_inst, &ndev, NULL) != VK_SUCCESS ||
        ndev == 0)
        goto fail;
    if (ndev > 16)
        ndev = 16;
    if (vkEnumeratePhysicalDevices(g_inst, &ndev, devs) != VK_SUCCESS)
        goto fail;

    /* Passada 1: dispositivos "GPU" (discreta/integrada/virtual).
     * Passada 2: qualquer um — lavapipe se anuncia como CPU e é o
     * Vulkan de software usado para validar os shaders. */
    for (pass = 0; pass < 2 && !best; pass++) {
        for (i = 0; i < ndev; i++) {
            VkPhysicalDeviceProperties props;
            VkQueueFamilyProperties qfs[16];
            uint32_t nqf = 0, q;
            int score, qf = -1;
            vkGetPhysicalDeviceProperties(devs[i], &props);
            switch (props.deviceType) {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   score = 4; break;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score = 3; break;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    score = 2; break;
            case VK_PHYSICAL_DEVICE_TYPE_CPU:            score = 1; break;
            default:                                     score = 0; break;
            }
            if (pass == 0 && score < 2)
                continue;
            vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &nqf, NULL);
            if (nqf > 16)
                nqf = 16;
            vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &nqf, qfs);
            for (q = 0; q < nqf; q++) {
                if (qfs[q].queueFlags & VK_QUEUE_COMPUTE_BIT) {
                    qf = (int)q;
                    /* Prefere fila só-compute (não rouba a gráfica). */
                    if (!(qfs[q].queueFlags & VK_QUEUE_GRAPHICS_BIT))
                        break;
                }
            }
            if (qf < 0)
                continue;
            if (score > best_score) {
                best_score = score;
                best = devs[i];
                best_qf = qf;
                memcpy(g_devname, props.deviceName, sizeof(g_devname));
                g_devname[sizeof(g_devname) - 1] = '\0';
            }
        }
    }
    if (!best)
        goto fail;
    g_phys = best;
    g_qfamily = (uint32_t)best_qf;

    memset(&q_info, 0, sizeof(q_info));
    q_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    q_info.queueFamilyIndex = g_qfamily;
    q_info.queueCount = 1;
    q_info.pQueuePriorities = &prio;
    memset(&dev_info, 0, sizeof(dev_info));
    dev_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dev_info.queueCreateInfoCount = 1;
    dev_info.pQueueCreateInfos = &q_info;
    if (vkCreateDevice(g_phys, &dev_info, NULL, &g_dev) != VK_SUCCESS)
        goto fail;
    vkGetDeviceQueue(g_dev, g_qfamily, 0, &g_queue);

    memset(&pool_info, 0, sizeof(pool_info));
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = g_qfamily;
    if (vkCreateCommandPool(g_dev, &pool_info, NULL, &g_pool) !=
        VK_SUCCESS)
        goto fail;
    memset(&cb_info, 0, sizeof(cb_info));
    cb_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cb_info.commandPool = g_pool;
    cb_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cb_info.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(g_dev, &cb_info, &g_cmd) != VK_SUCCESS)
        goto fail;
    memset(&fence_info, 0, sizeof(fence_info));
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (vkCreateFence(g_dev, &fence_info, NULL, &g_fence) != VK_SUCCESS)
        goto fail;

    for (k = 0; k < K_COUNT; k++)
        if (!make_pipeline(k))
            goto fail;

    memset(&pool_size, 0, sizeof(pool_size));
    pool_size.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    pool_size.descriptorCount = 22; /* 3+4+3+4+5+3 */
    memset(&dp_info, 0, sizeof(dp_info));
    dp_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dp_info.poolSizeCount = 1;
    dp_info.pPoolSizes = &pool_size;
    dp_info.maxSets = K_COUNT;
    if (vkCreateDescriptorPool(g_dev, &dp_info, NULL, &g_descpool) !=
        VK_SUCCESS)
        goto fail;
    memset(&ds_info, 0, sizeof(ds_info));
    ds_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ds_info.descriptorPool = g_descpool;
    ds_info.descriptorSetCount = K_COUNT;
    ds_info.pSetLayouts = g_dsl;
    if (vkAllocateDescriptorSets(g_dev, &ds_info, g_dset) != VK_SUCCESS)
        goto fail;

    g_state = 1;
    if (getenv("ABR_GPU_DEBUG"))
        fprintf(stderr, "[gpu] dispositivo (vulkan): %s\n", g_devname);
    return 1;

fail:
    g_state = -1;
    return 0;
}

int abr_gpu_available(void)
{
    return gpu_init();
}

const char *abr_gpu_device_name(void)
{
    if (!gpu_init())
        return NULL;
    return g_devname;
}

/* ---- Buffers (memória hospedeira coerente: upload/download = memcpy) ---- */
typedef struct {
    VkBuffer buf;
    VkDeviceMemory mem;
    void *mapped;
    VkDeviceSize size;
} AbrVkBuf;

static int buf_create(AbrVkBuf *b, VkDeviceSize size)
{
    VkBufferCreateInfo info;
    VkMemoryRequirements req;
    VkMemoryAllocateInfo alloc;
    uint32_t mt;

    b->buf = VK_NULL_HANDLE;
    b->mem = VK_NULL_HANDLE;
    b->mapped = NULL;
    b->size = size;
    memset(&info, 0, sizeof(info));
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(g_dev, &info, NULL, &b->buf) != VK_SUCCESS)
        return 0;
    vkGetBufferMemoryRequirements(g_dev, b->buf, &req);
    if (!find_mem_type(req.memoryTypeBits,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                           VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                       &mt)) {
        vkDestroyBuffer(g_dev, b->buf, NULL);
        b->buf = VK_NULL_HANDLE;
        return 0;
    }
    memset(&alloc, 0, sizeof(alloc));
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = mt;
    if (vkAllocateMemory(g_dev, &alloc, NULL, &b->mem) != VK_SUCCESS) {
        vkDestroyBuffer(g_dev, b->buf, NULL);
        b->buf = VK_NULL_HANDLE;
        return 0;
    }
    if (vkBindBufferMemory(g_dev, b->buf, b->mem, 0) != VK_SUCCESS ||
        vkMapMemory(g_dev, b->mem, 0, size, 0, &b->mapped) !=
            VK_SUCCESS) {
        vkFreeMemory(g_dev, b->mem, NULL);
        vkDestroyBuffer(g_dev, b->buf, NULL);
        b->buf = VK_NULL_HANDLE;
        b->mem = VK_NULL_HANDLE;
        return 0;
    }
    return 1;
}

static void buf_free(AbrVkBuf *b)
{
    if (b->mem != VK_NULL_HANDLE) {
        vkUnmapMemory(g_dev, b->mem);
        vkFreeMemory(g_dev, b->mem, NULL);
    }
    if (b->buf != VK_NULL_HANDLE)
        vkDestroyBuffer(g_dev, b->buf, NULL);
    b->buf = VK_NULL_HANDLE;
    b->mem = VK_NULL_HANDLE;
    b->mapped = NULL;
}

/* Liga os buffers de um kernel ao seu descriptor set (bindings na
 * ordem declarada nos .comp). */
static void write_set(int k, AbrVkBuf **bufs)
{
    VkDescriptorBufferInfo infos[5];
    VkWriteDescriptorSet writes[5];
    uint32_t i;
    for (i = 0; i < K_NBIND[k]; i++) {
        memset(&infos[i], 0, sizeof(infos[i]));
        infos[i].buffer = bufs[i]->buf;
        infos[i].offset = 0;
        infos[i].range = VK_WHOLE_SIZE;
        memset(&writes[i], 0, sizeof(writes[i]));
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = g_dset[k];
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &infos[i];
    }
    vkUpdateDescriptorSets(g_dev, K_NBIND[k], writes, 0, NULL);
}

/* Barreira compute→compute: o próximo dispatch só lê/escreve
 * depois que o anterior terminou de escrever (fila em-ordem já
 * garante a ordem de execução, não a visibilidade). */
static void barrier_rw(void)
{
    VkMemoryBarrier mb;
    memset(&mb, 0, sizeof(mb));
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT |
                       VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(g_cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1,
                         &mb, 0, NULL, 0, NULL);
}

static void dispatch(int k, AbrVkPush *push, uint32_t groups)
{
    vkCmdBindPipeline(g_cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_pipe[k]);
    vkCmdBindDescriptorSets(g_cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                            g_playout[k], 0, 1, &g_dset[k], 0, NULL);
    vkCmdPushConstants(g_cmd, g_playout[k],
                       VK_SHADER_STAGE_COMPUTE_BIT, 0,
                       sizeof(AbrVkPush), push);
    vkCmdDispatch(g_cmd, groups, 1, 1);
    barrier_rw();
}

static uint32_t groups_for(uint32_t n)
{
    return (n + ABR_VK_LOCAL - 1) / ABR_VK_LOCAL;
}

int abr_gpu_train(float *emb, float *w, float *bias,
                  int vocab, int dim, int context,
                  const int *ids, size_t n_ids, int epochs, float lr,
                  double *out_last_loss, uint64_t *out_steps)
{
    AbrVkBuf b_emb, b_w, b_bias, b_ids, b_h, b_probs, b_dh, b_loss;
    AbrVkBuf *set_hidden[3], *set_logits[4], *set_softmax[3];
    AbrVkBuf *set_dh[4], *set_update[5], *set_emb[3];
    size_t mat = (size_t)vocab * (size_t)dim;
    size_t steps_per_epoch, total_steps = 0;
    double last_loss = -1.0;
    float wsum;
    int e, debug, ok = 0;
    struct timespec t0, t1;
    AbrVkPush push;

    if (!gpu_init() || vocab < 1 || dim < 1 || context < 1 ||
        n_ids < 2 || epochs < 1)
        return -1;
    steps_per_epoch = n_ids - 1;
    wsum = (float)(context * (context + 1)) / 2.0f;
    debug = getenv("ABR_GPU_DEBUG") != NULL;
    if (debug)
        clock_gettime(CLOCK_MONOTONIC, &t0);

    memset(&b_emb, 0, sizeof(b_emb));
    memset(&b_w, 0, sizeof(b_w));
    memset(&b_bias, 0, sizeof(b_bias));
    memset(&b_ids, 0, sizeof(b_ids));
    memset(&b_h, 0, sizeof(b_h));
    memset(&b_probs, 0, sizeof(b_probs));
    memset(&b_dh, 0, sizeof(b_dh));
    memset(&b_loss, 0, sizeof(b_loss));
    if (!buf_create(&b_emb, mat * sizeof(float))) goto fim;
    if (!buf_create(&b_w, mat * sizeof(float))) goto fim;
    if (!buf_create(&b_bias, (size_t)vocab * sizeof(float))) goto fim;
    if (!buf_create(&b_ids, n_ids * sizeof(int32_t))) goto fim;
    if (!buf_create(&b_h, (size_t)dim * sizeof(float))) goto fim;
    if (!buf_create(&b_probs, (size_t)vocab * sizeof(float))) goto fim;
    if (!buf_create(&b_dh, (size_t)dim * sizeof(float))) goto fim;
    if (!buf_create(&b_loss, sizeof(float))) goto fim;

    memcpy(b_emb.mapped, emb, mat * sizeof(float));
    memcpy(b_w.mapped, w, mat * sizeof(float));
    memcpy(b_bias.mapped, bias, (size_t)vocab * sizeof(float));
    memcpy(b_ids.mapped, ids, n_ids * sizeof(int32_t));

    set_hidden[0] = &b_emb;  set_hidden[1] = &b_ids;  set_hidden[2] = &b_h;
    set_logits[0] = &b_w;    set_logits[1] = &b_bias;
    set_logits[2] = &b_h;    set_logits[3] = &b_probs;
    set_softmax[0] = &b_probs; set_softmax[1] = &b_ids;
    set_softmax[2] = &b_loss;
    set_dh[0] = &b_w;    set_dh[1] = &b_probs;
    set_dh[2] = &b_ids;  set_dh[3] = &b_dh;
    set_update[0] = &b_w;    set_update[1] = &b_bias;
    set_update[2] = &b_probs; set_update[3] = &b_h;
    set_update[4] = &b_ids;
    set_emb[0] = &b_emb; set_emb[1] = &b_ids; set_emb[2] = &b_dh;
    write_set(K_HIDDEN, set_hidden);
    write_set(K_LOGITS, set_logits);
    write_set(K_SOFTMAX, set_softmax);
    write_set(K_DH, set_dh);
    write_set(K_UPDATE, set_update);
    write_set(K_EMB, set_emb);

    memset(&push, 0, sizeof(push));
    push.dim = dim;
    push.context = context;
    push.vocab = vocab;
    push.wsum = wsum;
    push.lr = lr;

    for (e = 0; e < epochs; e++) {
        size_t done = 0;
        /* GPU ociosa neste ponto (fence da época anterior): zerar
         * o acumulador de perda pelo hospedeiro é seguro. */
        *(float *)b_loss.mapped = 0.0f;
        while (done < steps_per_epoch) {
            size_t chunk = steps_per_epoch - done, s;
            VkCommandBufferBeginInfo begin;
            VkSubmitInfo submit;
            if (chunk > ABR_VK_CHUNK)
                chunk = ABR_VK_CHUNK;
            memset(&begin, 0, sizeof(begin));
            begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            if (vkBeginCommandBuffer(g_cmd, &begin) != VK_SUCCESS)
                goto fim;
            for (s = 0; s < chunk; s++) {
                push.pos = (int32_t)(done + s + 1);
                dispatch(K_HIDDEN, &push, 1);
                dispatch(K_LOGITS, &push, groups_for((uint32_t)vocab));
                dispatch(K_SOFTMAX, &push, 1);
                dispatch(K_DH, &push, groups_for((uint32_t)dim));
                dispatch(K_UPDATE, &push,
                         groups_for((uint32_t)mat));
                dispatch(K_EMB, &push, 1);
            }
            if (vkEndCommandBuffer(g_cmd) != VK_SUCCESS)
                goto fim;
            memset(&submit, 0, sizeof(submit));
            submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submit.commandBufferCount = 1;
            submit.pCommandBuffers = &g_cmd;
            if (vkQueueSubmit(g_queue, 1, &submit, g_fence) !=
                VK_SUCCESS)
                goto fim;
            if (vkWaitForFences(g_dev, 1, &g_fence, VK_TRUE,
                                UINT64_MAX) != VK_SUCCESS)
                goto fim;
            if (vkResetFences(g_dev, 1, &g_fence) != VK_SUCCESS)
                goto fim;
            if (vkResetCommandBuffer(g_cmd, 0) != VK_SUCCESS)
                goto fim;
            done += chunk;
            total_steps += chunk;
        }
        last_loss = (double)(*(float *)b_loss.mapped) /
                    (double)steps_per_epoch;
    }

    /* Sucesso: devolve as matrizes atualizadas. */
    memcpy(emb, b_emb.mapped, mat * sizeof(float));
    memcpy(w, b_w.mapped, mat * sizeof(float));
    memcpy(bias, b_bias.mapped, (size_t)vocab * sizeof(float));
    ok = 1;

    if (debug) {
        double ms;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        ms = (double)(t1.tv_sec - t0.tv_sec) * 1000.0 +
             (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
        fprintf(stderr,
                "[gpu] %s: %llu passos em %.1f ms (%.1f us/passo)\n",
                g_devname, (unsigned long long)total_steps, ms,
                total_steps ? ms * 1000.0 / (double)total_steps : 0.0);
    }
    if (out_last_loss)
        *out_last_loss = last_loss;
    if (out_steps)
        *out_steps = total_steps;

fim:
    buf_free(&b_emb);
    buf_free(&b_w);
    buf_free(&b_bias);
    buf_free(&b_ids);
    buf_free(&b_h);
    buf_free(&b_probs);
    buf_free(&b_dh);
    buf_free(&b_loss);
    return ok ? 0 : -1;
}

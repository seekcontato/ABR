/* ABR — Artificial Brain Runtime
 * network/gpu_opencl.c — Aceleração OpenCL do treino (ver GPU.md).
 *
 * Só é compilado no build `make gpu` (-DABR_HAVE_OPENCL -lOpenCL).
 *
 * Por que lote de kernels por passo, e não um kernel por época:
 * o SGD do ABR é estritamente sequencial — o passo i+1 usa os pesos
 * que o passo i acabou de atualizar. "Batch de verdade" (gradientes
 * médios de N passos) mudaria a matemática. O que dá para fazer sem
 * mudar a semântica é: (1) manter TODOS os dados residentes no
 * dispositivo durante a chamada inteira (nada de ida-e-volta por
 * passo) e (2) paralelizar DENTRO de cada passo (a projeção
 * vocab×dim é um matvec perfeitamente paralelo). O custo que resta
 * é o lançamento de 6 kernels por passo — medido em GPU.md.
 */
#define _POSIX_C_SOURCE 199309L /* clock_gettime com -std=c11 */
#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gpu_opencl.h"

/* Kernels (OpenCL C 1.2 — o denominador comum de Mali/POCL/desktop).
 * Espelham ar_forward + ar_step_bufs de network/autoregressive.c.
 * O contexto do passo `pos` é ids[pos-context .. pos-1], com <bos>
 * (id 0) à esquerda quando a posição não tem passado suficiente —
 * igual a ar_make_context. */
static const char *KERNEL_SRC =
"__kernel void k_hidden(__global const float *emb,\n"
"                       __global const int *ids,\n"
"                       __global float *h,\n"
"                       int dim, int context, int pos, float wsum)\n"
"{\n"
"    int d, i;\n"
"    for (d = 0; d < dim; d++) {\n"
"        float s = 0.0f;\n"
"        for (i = 0; i < context; i++) {\n"
"            int src = pos - context + i;\n"
"            int id = src >= 0 ? ids[src] : 0;\n"
"            float wi = (float)(i + 1) / wsum;\n"
"            s += wi * emb[id * dim + d];\n"
"        }\n"
"        h[d] = s;\n"
"    }\n"
"}\n"
"__kernel void k_logits(__global const float *w,\n"
"                       __global const float *bias,\n"
"                       __global const float *h,\n"
"                       __global float *logits, int dim)\n"
"{\n"
"    int j = get_global_id(0);\n"
"    int d;\n"
"    float z = bias[j];\n"
"    for (d = 0; d < dim; d++)\n"
"        z += w[j * dim + d] * h[d];\n"
"    logits[j] = z;\n"
"}\n"
"__kernel void k_softmax(__global float *probs,\n"
"                        __global const int *ids,\n"
"                        int vocab, int pos, __global float *loss_acc)\n"
"{\n"
"    int j;\n"
"    float mx = -1e30f, sum = 0.0f, p;\n"
"    for (j = 0; j < vocab; j++)\n"
"        if (probs[j] > mx) mx = probs[j];\n"
"    for (j = 0; j < vocab; j++) {\n"
"        probs[j] = exp(probs[j] - mx);\n"
"        sum += probs[j];\n"
"    }\n"
"    for (j = 0; j < vocab; j++)\n"
"        probs[j] /= sum;\n"
"    p = probs[ids[pos]];\n"
"    *loss_acc += -log(p > 0.0f ? p : 1e-12f);\n"
"}\n"
"__kernel void k_dh(__global const float *w,\n"
"                   __global const float *probs,\n"
"                   __global const int *ids,\n"
"                   __global float *dh, int vocab, int dim, int pos)\n"
"{\n"
"    int d = get_global_id(0);\n"
"    int target = ids[pos];\n"
"    int j;\n"
"    float s = 0.0f;\n"
"    for (j = 0; j < vocab; j++) {\n"
"        float g = probs[j] - (j == target ? 1.0f : 0.0f);\n"
"        s += g * w[j * dim + d];\n"
"    }\n"
"    dh[d] = s;\n"
"}\n"
"__kernel void k_update(__global float *w, __global float *bias,\n"
"                       __global const float *probs,\n"
"                       __global const float *h,\n"
"                       __global const int *ids,\n"
"                       int dim, int pos, float lr)\n"
"{\n"
"    int idx = get_global_id(0);\n"
"    int j = idx / dim;\n"
"    int d = idx - j * dim;\n"
"    int target = ids[pos];\n"
"    float g = probs[j] - (j == target ? 1.0f : 0.0f);\n"
"    if (g != 0.0f) {\n"
"        w[idx] -= lr * g * h[d];\n"
"        if (d == 0)\n"
"            bias[j] -= lr * g;\n"
"    }\n"
"}\n"
"__kernel void k_emb(__global float *emb, __global const int *ids,\n"
"                    __global const float *dh,\n"
"                    int dim, int context, int pos, float wsum, float lr)\n"
"{\n"
"    int i, d;\n"
"    for (i = 0; i < context; i++) {\n"
"        int src = pos - context + i;\n"
"        int id = src >= 0 ? ids[src] : 0;\n"
"        float wi = (float)(i + 1) / wsum;\n"
"        for (d = 0; d < dim; d++)\n"
"            emb[id * dim + d] -= lr * wi * dh[d];\n"
"    }\n"
"}\n";

/* ---- Estado global (inicialização preguiçosa, uma vez) ---- */
static int g_state = 0; /* 0 = não tentou, 1 = ok, -1 = indisponível */
static cl_context g_ctx = NULL;
static cl_command_queue g_queue = NULL;
static cl_program g_prog = NULL;
static cl_kernel g_k_hidden, g_k_logits, g_k_softmax;
static cl_kernel g_k_dh, g_k_update, g_k_emb;
static char g_devname[256] = "";

static int gpu_init(void)
{
    cl_platform_id platforms[8];
    cl_uint nplat = 0, p;
    cl_device_id dev = NULL;
    cl_int err;
    int pass;

    if (g_state != 0)
        return g_state > 0;

    err = clGetPlatformIDs(8, platforms, &nplat);
    if (err != CL_SUCCESS || nplat == 0) {
        g_state = -1;
        return 0;
    }
    /* Passada 1: procura GPU em qualquer plataforma. Passada 2:
     * qualquer dispositivo (POCL expõe a CPU — serve para validar
     * os kernels e é o único "GPU" de muita máquina de CI). */
    for (pass = 0; pass < 2 && !dev; pass++) {
        cl_device_type want = pass == 0 ? CL_DEVICE_TYPE_GPU
                                        : CL_DEVICE_TYPE_ALL;
        for (p = 0; p < nplat && !dev; p++) {
            cl_device_id cand[4];
            cl_uint ndev = 0;
            if (clGetDeviceIDs(platforms[p], want, 4, cand, &ndev) ==
                    CL_SUCCESS &&
                ndev > 0)
                dev = cand[0];
        }
    }
    if (!dev) {
        g_state = -1;
        return 0;
    }
    clGetDeviceInfo(dev, CL_DEVICE_NAME, sizeof(g_devname), g_devname,
                    NULL);

    g_ctx = clCreateContext(NULL, 1, &dev, NULL, NULL, &err);
    if (err != CL_SUCCESS)
        goto fail;
    g_queue = clCreateCommandQueue(g_ctx, dev, 0, &err);
    if (err != CL_SUCCESS)
        goto fail;
    g_prog = clCreateProgramWithSource(g_ctx, 1, &KERNEL_SRC, NULL, &err);
    if (err != CL_SUCCESS)
        goto fail;
    if (clBuildProgram(g_prog, 1, &dev, NULL, NULL, NULL) != CL_SUCCESS) {
        if (getenv("ABR_GPU_DEBUG")) {
            char log[2048];
            size_t n = 0;
            clGetProgramBuildInfo(g_prog, dev, CL_PROGRAM_BUILD_LOG,
                                  sizeof(log), log, &n);
            fprintf(stderr, "[gpu] build dos kernels falhou:\n%s\n", log);
        }
        goto fail;
    }
    g_k_hidden = clCreateKernel(g_prog, "k_hidden", &err);
    if (err != CL_SUCCESS) goto fail;
    g_k_logits = clCreateKernel(g_prog, "k_logits", &err);
    if (err != CL_SUCCESS) goto fail;
    g_k_softmax = clCreateKernel(g_prog, "k_softmax", &err);
    if (err != CL_SUCCESS) goto fail;
    g_k_dh = clCreateKernel(g_prog, "k_dh", &err);
    if (err != CL_SUCCESS) goto fail;
    g_k_update = clCreateKernel(g_prog, "k_update", &err);
    if (err != CL_SUCCESS) goto fail;
    g_k_emb = clCreateKernel(g_prog, "k_emb", &err);
    if (err != CL_SUCCESS) goto fail;

    g_state = 1;
    if (getenv("ABR_GPU_DEBUG"))
        fprintf(stderr, "[gpu] dispositivo: %s\n", g_devname);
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

/* Atalhos com checagem: qualquer erro aborta a chamada (o chamador
 * refaz na CPU com as matrizes intactas). */
#define CK(x) do { if ((x) != CL_SUCCESS) goto erro; } while (0)
#define CKA(k, i, ptr) CK(clSetKernelArg((k), (i), sizeof(*(ptr)), (ptr)))

int abr_gpu_train(float *emb, float *w, float *bias,
                  int vocab, int dim, int context,
                  const int *ids, size_t n_ids, int epochs, float lr,
                  double *out_last_loss, uint64_t *out_steps)
{
    cl_int err;
    cl_mem d_emb = NULL, d_w = NULL, d_bias = NULL, d_ids = NULL;
    cl_mem d_h = NULL, d_probs = NULL, d_dh = NULL, d_loss = NULL;
    size_t mat = (size_t)vocab * (size_t)dim;
    size_t steps_per_epoch, total_steps = 0;
    double last_loss = -1.0;
    float wsum, zero = 0.0f, loss_acc = 0.0f;
    int e, debug;
    struct timespec t0, t1;

    if (!gpu_init() || vocab < 1 || dim < 1 || context < 1 ||
        n_ids < 2 || epochs < 1)
        return -1;
    steps_per_epoch = n_ids - 1;
    wsum = (float)(context * (context + 1)) / 2.0f;
    debug = getenv("ABR_GPU_DEBUG") != NULL;
    if (debug)
        clock_gettime(CLOCK_MONOTONIC, &t0);

    d_emb = clCreateBuffer(g_ctx, CL_MEM_READ_WRITE,
                           mat * sizeof(float), NULL, &err);
    if (err != CL_SUCCESS) goto erro;
    d_w = clCreateBuffer(g_ctx, CL_MEM_READ_WRITE,
                         mat * sizeof(float), NULL, &err);
    if (err != CL_SUCCESS) goto erro;
    d_bias = clCreateBuffer(g_ctx, CL_MEM_READ_WRITE,
                            (size_t)vocab * sizeof(float), NULL, &err);
    if (err != CL_SUCCESS) goto erro;
    d_ids = clCreateBuffer(g_ctx, CL_MEM_READ_ONLY,
                           n_ids * sizeof(int), NULL, &err);
    if (err != CL_SUCCESS) goto erro;
    d_h = clCreateBuffer(g_ctx, CL_MEM_READ_WRITE,
                         (size_t)dim * sizeof(float), NULL, &err);
    if (err != CL_SUCCESS) goto erro;
    d_probs = clCreateBuffer(g_ctx, CL_MEM_READ_WRITE,
                             (size_t)vocab * sizeof(float), NULL, &err);
    if (err != CL_SUCCESS) goto erro;
    d_dh = clCreateBuffer(g_ctx, CL_MEM_READ_WRITE,
                          (size_t)dim * sizeof(float), NULL, &err);
    if (err != CL_SUCCESS) goto erro;
    d_loss = clCreateBuffer(g_ctx, CL_MEM_READ_WRITE,
                            sizeof(float), NULL, &err);
    if (err != CL_SUCCESS) goto erro;

    CK(clEnqueueWriteBuffer(g_queue, d_emb, CL_TRUE, 0,
                            mat * sizeof(float), emb, 0, NULL, NULL));
    CK(clEnqueueWriteBuffer(g_queue, d_w, CL_TRUE, 0,
                            mat * sizeof(float), w, 0, NULL, NULL));
    CK(clEnqueueWriteBuffer(g_queue, d_bias, CL_TRUE, 0,
                            (size_t)vocab * sizeof(float), bias,
                            0, NULL, NULL));
    CK(clEnqueueWriteBuffer(g_queue, d_ids, CL_TRUE, 0,
                            n_ids * sizeof(int), ids, 0, NULL, NULL));

    /* Argumentos que não mudam entre passos. */
    CKA(g_k_hidden, 0, &d_emb); CKA(g_k_hidden, 1, &d_ids);
    CKA(g_k_hidden, 2, &d_h);   CKA(g_k_hidden, 3, &dim);
    CKA(g_k_hidden, 4, &context); CKA(g_k_hidden, 6, &wsum);
    CKA(g_k_logits, 0, &d_w);   CKA(g_k_logits, 1, &d_bias);
    CKA(g_k_logits, 2, &d_h);   CKA(g_k_logits, 3, &d_probs);
    CKA(g_k_logits, 4, &dim);
    CKA(g_k_softmax, 0, &d_probs); CKA(g_k_softmax, 1, &d_ids);
    CKA(g_k_softmax, 2, &vocab);   CKA(g_k_softmax, 4, &d_loss);
    CKA(g_k_dh, 0, &d_w);       CKA(g_k_dh, 1, &d_probs);
    CKA(g_k_dh, 2, &d_ids);     CKA(g_k_dh, 3, &d_dh);
    CKA(g_k_dh, 4, &vocab);     CKA(g_k_dh, 5, &dim);
    CKA(g_k_update, 0, &d_w);   CKA(g_k_update, 1, &d_bias);
    CKA(g_k_update, 2, &d_probs); CKA(g_k_update, 3, &d_h);
    CKA(g_k_update, 4, &d_ids); CKA(g_k_update, 5, &dim);
    CKA(g_k_update, 7, &lr);
    CKA(g_k_emb, 0, &d_emb);    CKA(g_k_emb, 1, &d_ids);
    CKA(g_k_emb, 2, &d_dh);     CKA(g_k_emb, 3, &dim);
    CKA(g_k_emb, 4, &context);  CKA(g_k_emb, 6, &wsum);
    CKA(g_k_emb, 7, &lr);

    for (e = 0; e < epochs; e++) {
        size_t pos;
        CK(clEnqueueWriteBuffer(g_queue, d_loss, CL_TRUE, 0,
                                sizeof(float), &zero, 0, NULL, NULL));
        for (pos = 1; pos < n_ids; pos++) {
            int p = (int)pos;
            size_t one = 1, g_vocab = (size_t)vocab;
            size_t g_dim = (size_t)dim, g_mat = mat;
            CKA(g_k_hidden, 5, &p);
            CKA(g_k_softmax, 3, &p);
            CKA(g_k_dh, 6, &p);
            CKA(g_k_update, 6, &p);
            CKA(g_k_emb, 5, &p);
            CK(clEnqueueNDRangeKernel(g_queue, g_k_hidden, 1, NULL,
                                      &one, NULL, 0, NULL, NULL));
            CK(clEnqueueNDRangeKernel(g_queue, g_k_logits, 1, NULL,
                                      &g_vocab, NULL, 0, NULL, NULL));
            CK(clEnqueueNDRangeKernel(g_queue, g_k_softmax, 1, NULL,
                                      &one, NULL, 0, NULL, NULL));
            CK(clEnqueueNDRangeKernel(g_queue, g_k_dh, 1, NULL,
                                      &g_dim, NULL, 0, NULL, NULL));
            CK(clEnqueueNDRangeKernel(g_queue, g_k_update, 1, NULL,
                                      &g_mat, NULL, 0, NULL, NULL));
            CK(clEnqueueNDRangeKernel(g_queue, g_k_emb, 1, NULL,
                                      &one, NULL, 0, NULL, NULL));
            total_steps++;
        }
        CK(clEnqueueReadBuffer(g_queue, d_loss, CL_TRUE, 0,
                               sizeof(float), &loss_acc, 0, NULL, NULL));
        last_loss = (double)loss_acc / (double)steps_per_epoch;
    }

    /* Sucesso: devolve as matrizes atualizadas. */
    CK(clEnqueueReadBuffer(g_queue, d_emb, CL_TRUE, 0,
                           mat * sizeof(float), emb, 0, NULL, NULL));
    CK(clEnqueueReadBuffer(g_queue, d_w, CL_TRUE, 0,
                           mat * sizeof(float), w, 0, NULL, NULL));
    CK(clEnqueueReadBuffer(g_queue, d_bias, CL_TRUE, 0,
                           (size_t)vocab * sizeof(float), bias,
                           0, NULL, NULL));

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
    err = CL_SUCCESS;
    goto libera;

erro:
    err = -1;
libera:
    if (d_emb) clReleaseMemObject(d_emb);
    if (d_w) clReleaseMemObject(d_w);
    if (d_bias) clReleaseMemObject(d_bias);
    if (d_ids) clReleaseMemObject(d_ids);
    if (d_h) clReleaseMemObject(d_h);
    if (d_probs) clReleaseMemObject(d_probs);
    if (d_dh) clReleaseMemObject(d_dh);
    if (d_loss) clReleaseMemObject(d_loss);
    return err == CL_SUCCESS ? 0 : -1;
}

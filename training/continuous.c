/* ABR — Artificial Brain Runtime
 * training/continuous.c — Treinamento contínuo (PLANO.md §7.2, etapa 7)
 *
 * Ver MODELO.md §13: lr reduzida no contínuo, replay de texto antigo,
 * registro de hashes dos textos treinados e checkpoints a cada 10 épocas.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "training/continuous.h"
#include "language/tokenizer.h"

uint64_t cont_hash(const char *data, size_t len)
{
    /* FNV-1a 64 bits: base 14695981039346656037, primo 1099511628211. */
    uint64_t h = 14695981039346656037ull;
    size_t i;

    if (!data)
        return 0;
    for (i = 0; i < len; i++) {
        h ^= (uint64_t)(unsigned char)data[i];
        h *= 1099511628211ull;
    }
    return h;
}

int *cont_encode_text(AutoregressiveNet *net, Vocabulary *v,
                      const char *text, size_t *out_n)
{
    int *ids;
    size_t cap, n = 0;
    int r;

    if (!net || !v || !text || !*text || !out_n)
        return NULL;
    /* Reserva os tokens especiais primeiro: ids fixos 0 e 1. No
     * modo caracteres, semeia o vocabulário fixo de 129 (que já
     * inclui <bos>/<fim>); no modo palavra, adiciona os dois. */
    if (net->char_mode) {
        if (tokenizer_vocab_init_char(v) != 0)
            return NULL;
    } else {
        if (vocab_add(v, AR_BOS) != AR_BOS_ID)
            return NULL;
        if (vocab_add(v, AR_FIM) != AR_FIM_ID)
            return NULL;
    }
    /* O texto pode ter, no pior caso, 1 token por byte. */
    cap = strlen(text) + 3;
    ids = (int *)malloc(cap * sizeof(int));
    if (!ids)
        return NULL;
    ids[n++] = AR_BOS_ID;
    r = net->char_mode
            ? tokenizer_encode_char(text, ids + 1, cap - 2)
            : tokenizer_encode(v, text, ids + 1, cap - 2);
    if (r < 0) {
        free(ids);
        return NULL;
    }
    n += (size_t)r;
    if (n >= cap) {
        free(ids);
        return NULL;
    }
    ids[n++] = AR_FIM_ID;
    if (ar_ensure_vocab(net, vocab_size(v)) != 0) {
        free(ids);
        return NULL;
    }
    *out_n = n;
    return ids;
}

double cont_train_ids_chunked(AutoregressiveNet *net, Vocabulary *v,
                              const int *ids, size_t n_ids, int epochs,
                              const char *ckpt_path)
{
    double loss = -1.0;
    int restam = epochs;

    if (!net || !v || !ids || n_ids < 2 || epochs < 1)
        return -1.0;
    while (restam > 0) {
        int bloco = restam > CONT_CHECKPOINT_EVERY ? CONT_CHECKPOINT_EVERY : restam;
        loss = ar_train_ids(net, v, ids, n_ids, bloco);
        if (loss < 0.0)
            return -1.0;
        restam -= bloco;
        if (ckpt_path && cont_save_atomic(net, v, ckpt_path) != 0)
            return -1.0;
    }
    return loss;
}

double cont_avaliar_texto(AutoregressiveNet *net, Vocabulary *v,
                          const char *text)
{
    int *ids = NULL;
    float *probs = NULL;
    size_t n_ids = 0, i, vs;
    double soma = 0.0;
    int contados = 0;
    if (!net || !v || !text || !*text)
        return -1.0;
    ids = cont_encode_text(net, v, text, &n_ids);
    if (!ids || n_ids < 2) {
        free(ids);
        return -1.0;
    }
    if (net->attn) {
        /* Atenção: perda em janelas, sem prever posição a posição
         * com forward completo (seria O(n·contexto)). */
        double perda = atn_perda(net->attn, ids, n_ids);
        free(ids);
        return perda;
    }
    vs = vocab_size(v);
    probs = (float *)malloc((vs > 0 ? vs : 1) * sizeof(float));
    if (!probs) {
        free(ids);
        return -1.0;
    }
    for (i = 1; i < n_ids; i++) {
        size_t ini = i > (size_t)net->context
                         ? i - (size_t)net->context : 0;
        double p;
        if (ar_predict(net, v, ids + ini, i - ini, probs) != 0)
            continue;
        p = (double)probs[ids[i]];
        if (p < 1e-12)
            p = 1e-12;
        soma += -log(p);
        contados++;
    }
    free(probs);
    free(ids);
    return contados > 0 ? soma / contados : -1.0;
}

int cont_save_atomic(AutoregressiveNet *net, Vocabulary *v,
                     const char *path)
{
    char tmp[1024];
    if (!net || !v || !path || !*path)
        return -1;
    if (strlen(path) + 5 >= sizeof(tmp))
        return -1;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (ar_save(net, v, tmp) != 0) {
        remove(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

/* Junta replay + texto novo numa só sequência por época (o replay vem
 * primeiro: o conhecimento antigo é reforçado antes do novo). Retorna
 * o texto combinado alocado ou NULL. */
static char *cont_juntar_textos(const char *replay, const char *text)
{
    size_t lr, lt;
    char *junto;

    if (!replay || !*replay)
        return NULL;
    lr = strlen(replay);
    lt = strlen(text);
    junto = (char *)malloc(lr + lt + 2);
    if (!junto)
        return NULL;
    memcpy(junto, replay, lr);
    junto[lr] = '\n';
    memcpy(junto + lr + 1, text, lt + 1);
    return junto;
}

double cont_train_new_text(AutoregressiveNet *net, Vocabulary *v,
                           const char *text, const char *replay_text,
                           int epochs, const char *ckpt_path)
{
    uint64_t hash;
    char *junto = NULL;
    const char *treinar = text;
    int *ids = NULL;
    size_t n_ids = 0;
    float lr_original;
    double loss;

    if (!net || !v || !text || !*text || epochs < 1)
        return -1.0;
    /* Texto já treinado neste modelo: recusa, para não treinar duas
     * vezes a mesma coisa sem necessidade. */
    hash = cont_hash(text, strlen(text));
    if (ar_hash_has(net, hash))
        return CONT_DUPLICADO;
    if (replay_text && *replay_text) {
        junto = cont_juntar_textos(replay_text, text);
        if (!junto)
            return -1.0;
        treinar = junto;
    }
    ids = cont_encode_text(net, v, treinar, &n_ids);
    free(junto);
    if (!ids)
        return -1.0;
    /* Registra o hash ANTES de treinar: se o treino for interrompido,
     * o texto já está marcado e `retomar` continua de onde parou. */
    if (ar_hash_add(net, hash) < 0) {
        free(ids);
        return -1.0;
    }
    /* Taxa menor no contínuo: os pesos antigos se movem pouco e o
     * conhecimento anterior é preservado. Restaura depois. */
    lr_original = net->lr;
    net->lr = lr_original * CONT_LR_FACTOR;
    loss = cont_train_ids_chunked(net, v, ids, n_ids, epochs, ckpt_path);
    net->lr = lr_original;
    free(ids);
    return loss;
}

double cont_resume_text(AutoregressiveNet *net, Vocabulary *v,
                        const char *text, int epochs,
                        const char *ckpt_path)
{
    uint64_t hash;
    int *ids = NULL;
    size_t n_ids = 0;
    double loss;

    if (!net || !v || !text || !*text || epochs < 1)
        return -1.0;
    ids = cont_encode_text(net, v, text, &n_ids);
    if (!ids)
        return -1.0;
    /* A retomada é o MESMO treino continuando: não recusa texto já
     * registrado e não reduz a lr (é a taxa do treino original). */
    hash = cont_hash(text, strlen(text));
    if (ar_hash_add(net, hash) < 0) {
        free(ids);
        return -1.0;
    }
    loss = cont_train_ids_chunked(net, v, ids, n_ids, epochs, ckpt_path);
    free(ids);
    return loss;
}

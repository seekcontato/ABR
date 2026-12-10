/* ABR — Artificial Brain Runtime
 * core/reconstrucao.c — Mecanismo de reconstrução (v1.0.0, modo único)
 *
 * O neurônio de cada palavra é escolhido por hash determinístico
 * (FNV-1a sobre o id): a mesma palavra sempre acorda o mesmo
 * neurônio na sessão, então falar duas vezes da mesma coisa
 * reativa o mesmo lugar — e o rótulo dele é reescrito pela palavra
 * que o ativou por último. A classificação dos "melhores
 * neurônios" usa os disparos DESTA reconstrução (diferença de
 * fired_count antes e depois dos passos), não o histórico da
 * sessão inteira: o que vale é quem trabalhou agora, não quem
 * trabalhou ontem.
 */
#include <stdlib.h>
#include <string.h>
#include "reconstrucao.h"

/* Neurônio de uma palavra: hash FNV-1a do id, dentro da população.
 * Determinístico: a mesma palavra, o mesmo neurônio. */
static int neuronio_da_palavra(const Brain *b, int word_id)
{
    uint32_t h = 2166136261u;
    size_t n = b->web.n_neurons;
    if (n == 0)
        return -1;
    h ^= (uint32_t)(word_id + 0x9e3779b9u);
    h *= 16777619u;
    h ^= h >> 13;
    return (int)(h % (uint32_t)n);
}

void rec_reconstruir(Brain *b, const int *word_ids, size_t n_ids,
                     int n_passos, RecResultado *out)
{
    size_t i, j;
    uint64_t disparos_antes = 0;
    int *candidatos = NULL;
    uint64_t *disparos_antes_por = NULL;
    size_t n_cand = 0;

    memset(out, 0, sizeof(*out));
    if (!b || !word_ids || n_ids == 0 || b->web.n_neurons == 0)
        return;
    if (n_passos < 1)
        n_passos = 1;
    if (n_passos > 16)
        n_passos = 16;

    /* 1. Estimular: cada palavra acorda e rotula o seu neurônio.
     * Palavra repetida na fala estimula o mesmo neurônio duas
     * vezes (o segundo estímulo só soma potencial). */
    for (i = 0; i < n_ids; i++) {
        int id = neuronio_da_palavra(b, word_ids[i]);
        int ja = 0;
        size_t k;
        if (id < 0)
            continue;
        for (k = 0; k < n_cand; k++) {
            if (candidatos[k] == id) {
                ja = 1;
                break;
            }
        }
        if (!ja) {
            /* Guarda o neurônio estimulado para medir os disparos
             * desta reconstrução. */
            int *nc = (int *)realloc(candidatos,
                                     (n_cand + 1) * sizeof(int));
            uint64_t *nd = (uint64_t *)realloc(disparos_antes_por,
                                              (n_cand + 1) *
                                              sizeof(uint64_t));
            if (!nc || !nd) {
                free(nc);
                free(nd);
                break;
            }
            candidatos = nc;
            disparos_antes_por = nd;
            candidatos[n_cand] = id;
            disparos_antes_por[n_cand] =
                b->web.neurons[id].fired_count;
            n_cand++;
        }
        brain_inject(b, id, REC_VALOR_ESTIMULO);
        brain_set_word_label(b, id, word_ids[i]);
    }
    out->estimulados = n_cand;
    if (n_cand == 0) {
        free(candidatos);
        free(disparos_antes_por);
        return;
    }

    /* 2. Processar: a fileira roda os passos — integração,
     * disparos, Hebb e regulação, tudo O(ativos). */
    disparos_antes = b->total_firings;
    for (i = 0; i < (size_t)n_passos; i++)
        brain_step(b);
    out->disparos = b->total_firings - disparos_antes;
    out->ativos = brain_active_count(b);

    /* 3. Reconstruir: as palavras dos neurônios que mais
     * dispararam NESTA reconstrução. Ordenação simples por
     * inserção (o conjunto é pequeno: os estimulados mais os
     * vizinhos que dispararam). Neurônio sem disparo nesta
     * reconstrução não entra — só quem trabalhou agora. */
    {
        /* Candidatos: os estimulados + os da fileira que
         * dispararam agora e têm rótulo. */
        int *todos = NULL;
        uint64_t *delta = NULL;
        size_t n_todos = 0;
        size_t cap = 0;

        for (i = 0; i < b->n_active; i++) {
            int id = b->active_list[i];
            Neuron *n = &b->web.neurons[id];
            uint64_t d = 0;
            size_t k;
            int w;
            /* Disparos DESTA reconstrução: para os estimulados, a
             * diferença guardada antes dos passos (o disparo
             * acontece no meio da reconstrução — a ativação do
             * último passo já voltou a zero, e não pode ser o
             * critério). Para um vizinho que disparou no último
             * passo sem ter sido estimulado agora, vale 1. */
            for (k = 0; k < n_cand; k++) {
                if (candidatos[k] == id) {
                    d = n->fired_count - disparos_antes_por[k];
                    break;
                }
            }
            if (d == 0 && n->activation > 0.0)
                d = 1;
            if (d == 0)
                continue;
            w = brain_word_label(b, id);
            if (w < 0)
                continue;
            if (n_todos >= cap) {
                size_t ncap = cap ? cap * 2 : 8;
                int *nt = (int *)realloc(todos, ncap * sizeof(int));
                uint64_t *nd = (uint64_t *)realloc(delta,
                                                   ncap * sizeof(uint64_t));
                if (!nt || !nd) {
                    free(nt);
                    free(nd);
                    break;
                }
                todos = nt;
                delta = nd;
                cap = ncap;
            }
            todos[n_todos] = w;
            delta[n_todos] = d;
            n_todos++;
        }

        /* Ordena por disparos (decrescente) e tira duplicatas de
         * palavra (fica a de maior delta). */
        for (i = 1; i < n_todos; i++) {
            int w = todos[i];
            uint64_t d = delta[i];
            j = i;
            while (j > 0 && delta[j - 1] < d) {
                todos[j] = todos[j - 1];
                delta[j] = delta[j - 1];
                j--;
            }
            todos[j] = w;
            delta[j] = d;
        }
        for (i = 0; i < n_todos && out->n_palavras < REC_MAX_PALAVRAS; i++) {
            size_t k;
            int dup = 0;
            for (k = 0; k < out->n_palavras; k++) {
                if (out->palavras[k] == todos[i]) {
                    dup = 1;
                    break;
                }
            }
            if (!dup)
                out->palavras[out->n_palavras++] = todos[i];
        }
        free(todos);
        free(delta);
    }
    free(candidatos);
    free(disparos_antes_por);
}

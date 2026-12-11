/* ABR — Artificial Brain Runtime
 * network/autoregressive.h — Rede autorregressiva (PLANO.md §5, etapa 6)
 *
 * Rede pequena de pesos treináveis que prevê o próximo token sobre o
 * vocabulário da v0.2.0. Modelo log-linear (ver MODELO.md §12):
 *
 *   h = média ponderada por recência dos embeddings dos últimos K tokens
 *   logits = W * h + b
 *   p = softmax(logits)
 *
 * Treino por SGD com entropia cruzada (um passo por posição do texto).
 * Geração gulosa (argmax), com parada no token <fim>.
 *
 * Tokens especiais (reservados pelo treino, ids fixos):
 *   <bos> = 0   início da sequência (também preenche o contexto curto)
 *   <fim> = 1   fim da sequência (a geração para quando o prevê)
 *
 * Eles nunca saem do tokenizador (o "<" e o ">" virariam pontuação),
 * então os ids 0 e 1 são estáveis entre treino, salvamento e carga.
 *
 * Limite desta versão: sem atenção e sem transformer (ficam para
 * versões futuras); o contexto é só os últimos K tokens, sem memória
 * de longo alcance. Geração gulosa pode repetir trechos.
 */
#ifndef ABR_AUTOREGRESSIVE_H
#define ABR_AUTOREGRESSIVE_H

#include <stddef.h>
#include <stdint.h>
#include "language/vocabulary.h"

#define AR_CONTEXT 4          /* quantos tokens de contexto (K) */
#define AR_DIM 16             /* dimensão dos embeddings (D) */
#define AR_CHAR_CONTEXT 16    /* contexto do modo caracteres (K): medido em 2026-12-11 — K=16 teve a menor perda (2,01/2,32) contra K=32 (2,20/2,49) e K=48 (2,29/2,57); a média ponderada por recência dilui os caracteres recentes quando K cresce; dim=128 não mudou nada (capacidade não é o gargalo) */
#define AR_CHAR_DIM 64
#define AR_LR_DEFAULT 0.1f    /* taxa de aprendizagem padrão */
#define AR_BOS "<bos>"
#define AR_FIM "<fim>"
#define AR_BOS_ID 0
#define AR_FIM_ID 1
#define AR_FORMAT_VERSION 4   /* versão do arquivo de pesos (v4: + pesos posicionais aprendidos; v3: + modo palavra/caracteres; v2: + registro de textos treinados) */
#define AR_FORMAT_VERSION_MIN 1  /* versão mais antiga legível (v1: sem o registro) */

typedef struct {
    int context;      /* K: tokens de contexto */
    int dim;          /* D: dimensão dos embeddings */
    float lr;         /* taxa de aprendizagem (SGD) */
    int char_mode;    /* 0 = modo palavras (padrão), 1 = modo caracteres (vocabulário fixo de 64, ver tokenizer.h) */
    int vocab_cap;    /* capacidade alocada das matrizes (nº de tokens) */
    float *emb;       /* [vocab_cap][dim]: embeddings de entrada */
    float *w;         /* [vocab_cap][dim]: pesos de saída */
    float *bias;      /* [vocab_cap]: viés de saída */
    /* Peso posicional aprendido (v4, frente 1(a)): um peso por
     * posição da janela, substituindo a recência fixa linear.
     * h = soma_p pos_w[p] * emb[ctx[p]]; soma dos pesos = 1,
     * todos >= 0 (projeção após cada passo SGD). Inicia linear
     * ((p+1)/soma(1..K)); arquivos v<=3 carregam com o linear.
     * O cérebro realiza pos_w pela escala por posição na
     * importação (r_p = pos_w[p]/B_p, ver cerebro_geracao.c). */
    float *pos_w;     /* [context]: peso treinável por posição */
    uint64_t trained_tokens;  /* tokens de treino processados */
    uint64_t epochs;          /* épocas completas de treino */
    uint64_t *text_hashes;    /* hashes (FNV-1a) dos textos já treinados (v0.4.0) */
    size_t n_text_hashes;     /* quantos hashes estão registrados */
    size_t cap_text_hashes;   /* capacidade alocada do registro */
} AutoregressiveNet;

/* Inicializa a rede (contexto/dim/lr; 0 = padrão). Aloca as matrizes
 * vazias; elas crescem com o vocabulário (ar_ensure_vocab). */
int ar_init(AutoregressiveNet *net, int context, int dim, float lr);

/* Libera a memória da rede. */
void ar_free(AutoregressiveNet *net);

/* Garante espaço nas matrizes para `vocab_size` tokens (cresce e
 * inicializa as linhas novas com valores pequenos). Retorna 0 ou -1. */
int ar_ensure_vocab(AutoregressiveNet *net, size_t vocab_size);

/* Probabilidades do próximo token: preenche probs[0..vocab_size(v))
 * (soma 1). Usa os últimos K ids de context_ids (menos que K: o
 * começo é preenchido com <bos>). Retorna 0 ou -1. */
int ar_predict(const AutoregressiveNet *net, const Vocabulary *v,
               const int *context_ids, size_t n_ctx, float *probs);

/* Um passo de treino (SGD): contexto + token alvo. Retorna a perda
 * (-log p(alvo)) ou -1.0 em erro. */
double ar_train_step(AutoregressiveNet *net, Vocabulary *v,
                     const int *context_ids, size_t n_ctx, int target);

/* Treina uma sequência de ids, n_epochs vezes. A sequência é usada
 * como está (o chamador põe <bos> no começo e <fim> no fim).
 * Retorna a perda média da última época ou -1.0 em erro. */
double ar_train_ids(AutoregressiveNet *net, Vocabulary *v,
                    const int *ids, size_t n_ids, int epochs);

/* Treina um texto: reserva <bos>/<fim>, codifica o texto e treina a
 * sequência. Retorna a perda média da última época ou -1.0 em erro
 * (texto vazio, vocabulário cheio, ...). */
double ar_train_text(AutoregressiveNet *net, Vocabulary *v,
                     const char *text, int epochs);

/* Geração gulosa a partir do prompt (ids): gera até max_tokens,
 * parando em <fim> (que não entra na saída). Retorna o número de
 * tokens gerados ou -1 em erro. */
int ar_generate(const AutoregressiveNet *net, const Vocabulary *v,
                const int *prompt_ids, size_t n_prompt,
                int max_tokens, int *out_ids);

/* Registro de textos treinados (v0.4.0, ver MODELO.md §13.3): os
 * hashes (FNV-1a) dos textos já treinados vivem no modelo e são
 * salvos no arquivo (weights.bin v2). ar_hash_add retorna 0 (hash
 * novo, registrado), 1 (já estava registrado) ou -1 (erro);
 * ar_hash_has retorna 1 (registrado) ou 0 (não registrado). */
int ar_hash_add(AutoregressiveNet *net, uint64_t hash);
int ar_hash_has(const AutoregressiveNet *net, uint64_t hash);

/* Peso posicional da posição p (0 = mais antiga, context-1 = mais
 * recente): pos_w[p] quando alocado, senão o linear (p+1)/soma(1..K).
 * É o que a importação do cérebro usa para realizar o perfil. */
float ar_pos_peso(const AutoregressiveNet *net, int p);

/* Salva rede + vocabulário em arquivo (formato weights.bin v4, ver
 * MODELO.md §12.5 e §13.3: v4 + pesos posicionais; v3 + modo
 * palavra/caracteres, para um modelo de caracteres nunca ser
 * carregado como palavra e vice-versa). Retorna 0 ou -1. */
int ar_save(const AutoregressiveNet *net, const Vocabulary *v,
            const char *path);

/* Carrega rede + vocabulário de um arquivo (o vocabulário é
 * reconstruído do arquivo; a rede é reinicializada com os pesos
 * salvos). Aceita v1, v2, v3 e v4. v1/v2 são sempre modo palavras;
 * v3 traz o modo no cabeçalho; v4 traz também os pesos posicionais
 * (v<=3 carregam com o linear). Retorna 0 ou -1. */
int ar_load(AutoregressiveNet *net, Vocabulary *v, const char *path);

#endif /* ABR_AUTOREGRESSIVE_H */

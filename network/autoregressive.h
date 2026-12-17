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
 * Camada escondida opcional (MLP, formato v5, frente (b) de
 * 2026-12-11): com mlp_h > 0, os logits vêm de uma camada escondida
 * sobre a média de contexto em vez da projeção linear:
 *
 *   a = tanh(V * h + c)        (V: [H][dim], c: [H])
 *   logits = U * a + b         (U: [vocab][H])
 *
 * Com mlp_h = 0 é o log-linear de sempre (logits = W * h + b). O
 * cérebro realiza as duas arquiteturas (core/cerebro_geracao.c): no
 * MLP, cada unidade escondida vira um grupo de neurônios com
 * limiares diferentes (escada que aproxima o tanh) e o modelo
 * continua morando inteiro dentro do núcleo.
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
#include "network/atencao.h"

#define AR_CONTEXT 4          /* quantos tokens de contexto (K) */
#define AR_DIM 16             /* dimensão dos embeddings (D) */
#define AR_CHAR_CONTEXT 16    /* contexto do modo caracteres (K): medido em 2026-12-11 — K=16 teve a menor perda (2,01/2,32) contra K=32 (2,20/2,49) e K=48 (2,29/2,57); a média ponderada por recência dilui os caracteres recentes quando K cresce; dim=128 não mudou nada (capacidade não é o gargalo) */
#define AR_CHAR_DIM 64
#define AR_LR_DEFAULT 0.1f    /* taxa de aprendizagem padrão */
#define AR_BOS "<bos>"
#define AR_FIM "<fim>"
#define AR_BOS_ID 0
#define AR_FIM_ID 1
#define AR_FORMAT_VERSION 4   /* versão do arquivo de pesos sem MLP (v4: + pesos posicionais aprendidos; v3: + modo palavra/caracteres; v2: + registro de textos treinados) */
#define AR_FORMAT_VERSION_MLP 5  /* versão com camada escondida MLP (v5: v4 + bloco MLP antes do registro de hashes; ar_save só escreve v5 quando mlp_h > 0, para o binário publicado continuar lendo modelos lineares) */
#define AR_FORMAT_VERSION_ATN 6  /* versão com atenção causal (v6: v4 + bloco de atenção antes do registro de hashes; ar_save só escreve v6 quando há atenção, para o binário publicado continuar lendo os modelos antigos) */
#define AR_FORMAT_VERSION_MIN 1  /* versão mais antiga legível (v1: sem o registro) */
#define AR_MLP_MAX_H 1024     /* teto de unidades escondidas aceito no arquivo/CLI */
#define AR_MLP_LR_FACTOR 0.1f /* lr dos parâmetros MLP (V, c, U) = lr * fator: medido em 2026-12-11 — com lr cheio (0,10) o treino diverge (viés escondido explode, tanh satura, perda 5,28 > uniforme); com o fator, lr efetivo 0,01 e a perda de diálogos cai a 1,76 em 3 épocas (linear: 3,55) */

typedef struct {
    int context;      /* K: tokens de contexto */
    int dim;          /* D: dimensão dos embeddings */
    float lr;         /* taxa de aprendizagem (SGD) */
    int char_mode;    /* 0 = modo palavras (padrão), 1 = modo caracteres (vocabulário fixo de 129, ver tokenizer.h) */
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
    /* Camada escondida MLP (v5): mlp_h = 0 é o log-linear de
     * sempre (ponteiros NULL). Com mlp_h > 0 o forward usa
     * a = tanh(V h + c), logits = U a + bias; w continua guardado
     * no arquivo (é a origem da inicialização identidade e permite
     * voltar ao linear), mas não entra no forward. */
    int mlp_h;        /* H: unidades escondidas (0 = sem MLP) */
    float *mlp_v;     /* [mlp_h][dim]: contexto -> escondida */
    float *mlp_c;     /* [mlp_h]: viés da escondida */
    float *mlp_u;     /* [vocab_cap][mlp_h]: escondida -> saída */
    /* Atenção causal (v6, 2026-12-13): quando attn != NULL, a
     * geração/treino/previsão são do transformer pequeno
     * (network/atencao.h) e emb/w/mlp ficam de enfeite para o
     * formato. Só modo caracteres (vocabulário fixo de 129). */
    AtencaoNet *attn;
    /* Formato com tags: 0 = sem tags; 1 = tags antigas
     * (<|PROMPT|>/<|THINK|>...); 2 = tags próprias do ABR
     * (<|FALA|>/<|PENSAMENTO|>/<|ABR|>/<|FIM|>, ver
     * network/tags_abr.h). Gravado no campo modo do arquivo:
     * 1 = caracteres, 2 = caracteres + tags antigas,
     * 3 = caracteres + tags próprias. Binário antigo recusa modo
     * desconhecido com clareza; modelo antigo carrega igual. */
    int formato_tags;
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

/* Ativa a camada escondida MLP com h unidades (1..AR_MLP_MAX_H).
 * Inicialização: se os pesos de saída já existem (vocab_cap > 0),
 * identidade escalada (parcial quando h != dim) — V = 0,5 [I|0],
 * c = 0, U = 2 [W|0] — de modo que com h = dim os logits partem
 * de ≈ W h: o modelo parte (quase) da função que já tinha e o
 * treino refina a partir daí, em vez de destruir o que o
 * log-linear aprendeu. Sem pesos ainda, V e U pequenos
 * aleatórios (escala 1/sqrt(dim) e 1/sqrt(h)), c = 0. Se o MLP
 * já está ativo com o mesmo h, não faz nada; com h diferente,
 * retorna -1 (não troca a arquitetura de um modelo já treinado
 * em silêncio). Retorna 0 ou -1. */
int ar_mlp_ativar(AutoregressiveNet *net, int h);

/* Ativa a atenção causal (configuração padrão de atencao.h) numa
 * rede de caracteres ainda não treinada: troca contexto/dim para
 * os da atenção e zera o MLP. Recusa converter modelo já treinado
 * em silêncio (arquitetura nova = treino novo). Se já há atenção,
 * não faz nada. Retorna 0 ou -1. */
int ar_atencao_ativar(AutoregressiveNet *net);

/* Igual, com configuração explícita (0 num campo = padrão
 * resolvido por atn_init; contexto fica limitado a 512, o teto do
 * cabeçalho do checkpoint). A configuração vai gravada no bloco
 * v6 e volta igual na carga. */
int ar_atencao_ativar_config(AutoregressiveNet *net, int contexto,
                             int dim, int cabecas, int camadas,
                             int ff);

/* Expande a janela de contexto de um modelo de atenção já
 * treinado (migração honesta: pesos preservados, posicionais
 * interpolados — ver atn_expandir_contexto). O envelope acompanha
 * (context/pos_w). Teto 512 do cabeçalho do checkpoint. */
int ar_atencao_expandir_contexto(AutoregressiveNet *net,
                                 int novo_contexto);

/* Cresce camadas/FF da atenção preservando a função (migração
 * de checkpoint, ver atn_expandir_camadas_ff). */
int ar_atencao_expandir_camadas_ff(AutoregressiveNet *net,
                                   int novas_camadas, int novo_ff);

/* Peso posicional da posição p (0 = mais antiga, context-1 = mais
 * recente): pos_w[p] quando alocado, senão o linear (p+1)/soma(1..K).
 * É o que a importação do cérebro usa para realizar o perfil. */
float ar_pos_peso(const AutoregressiveNet *net, int p);

/* Salva rede + vocabulário em arquivo (formato weights.bin v4, ou
 * v5 quando há camada MLP — ver MODELO.md §12.5, §13.3 e §13.5d:
 * v4 + pesos posicionais; v3 + modo palavra/caracteres, para um
 * modelo de caracteres nunca ser carregado como palavra e
 * vice-versa; v5 + bloco MLP). Retorna 0 ou -1. */
int ar_save(const AutoregressiveNet *net, const Vocabulary *v,
            const char *path);

/* Carrega rede + vocabulário de um arquivo (o vocabulário é
 * reconstruído do arquivo; a rede é reinicializada com os pesos
 * salvos). Aceita v1 a v6. v1/v2 são sempre modo palavras; v3 traz
 * o modo no cabeçalho; v4 traz também os pesos posicionais (v<=3
 * carregam com o linear); v5 traz também a camada MLP. Retorna 0
 * ou -1. */
int ar_load(AutoregressiveNet *net, Vocabulary *v, const char *path);

#endif /* ABR_AUTOREGRESSIVE_H */

/* ABR — Artificial Brain Runtime
 * network/atencao.h — Atenção causal (transformer decoder pequeno)
 *
 * O gargalo medido em 2026-12-13: a geração por média de contexto
 * (saco de caracteres + MLP) estacionou com perda 1,8944 no
 * dataset do Sergio e gera sopa de letras — falta ORDEM no
 * contexto. Este módulo é a resposta: auto-atenção causal
 * multi-cabeça de verdade, do zero, C11 só com stdlib+libm (regra
 * do Sergio: não misturar modelos — a atenção é código dele, e o
 * próprio ABR é o modelo).
 *
 * Arquitetura (decoder-only, pré-norma):
 *
 *   x = emb[token] + pos[posição]
 *   por camada:
 *     x += Wo · concat_cabeças(softmax(QKᵀ/√d + máscara causal) V)
 *     x += W2 · gelu(W1 · LN(x) + b1) + b2        (com LN antes)
 *   logits = LN_final(x) · embᵀ + viés_saída     (cabeça amarrada)
 *
 * Configuração padrão (calibrada para o dataset de ~300 KB e para
 * o telefone): vocabulário 129, contexto 224, dim 96, 4 cabeças,
 * 3 camadas, FF 384 — ~360 mil parâmetros (~1,4 MB em float32).
 * A geração usa cache KV: cada caractere novo custa ~1 passada
 * pelas matrizes (~360 mil MACs), não a janela inteira.
 *
 * Limite honesto: estes neurônios são unidades de ativação em
 * código (float), não sinapses INT8 do Nucleo5 — a atenção é uma
 * multiplicação dinâmica (QKᵀ), que sinapse estática não realiza.
 * O que o Sergio pediu — resposta gerada pelos neurônios
 * treinados, com ordem — é o que este caminho faz; o mapeamento
 * para o núcleo compacto continua sendo o do modelo MLP/linear.
 */
#ifndef ABR_ATENCAO_H
#define ABR_ATENCAO_H

#include <stddef.h>
#include <stdint.h>

#define ATN_VOCAB_PADRAO 129
#define ATN_CONTEXTO_PADRAO 224
#define ATN_DIM_PADRAO 96
#define ATN_CABECAS_PADRAO 4
#define ATN_CAMADAS_PADRAO 3
#define ATN_FF_PADRAO 384
/* Teto de segurança: suporta o perfil local de ~124M (473 MiB em
 * float32), mas impede configurações acidentais ainda maiores. */
#define ATN_MAX_PARAMETROS 125000000u

typedef struct {
    int vocab;
    int contexto;   /* janela máxima (posições) */
    int dim;
    int cabecas;
    int camadas;
    int ff;
    float *params;  /* todos os pesos, num vetor só (ver atencao.c) */
    size_t n_params;
    /* AdamW (alocado sob demanda no treino; não vai para o arquivo:
     * retomar treino recomeça o otimizador, os pesos é que valem) */
    float *adam_m;
    float *adam_v;
    uint64_t adam_t;
    uint32_t rng;   /* PRNG determinístico (init + janelas de treino) */
} AtencaoNet;

/* Um passo de geração com atenção (análogo ao GenStep, sem depender
 * de language/generation.h para não fechar ciclo de includes). */
typedef struct {
    int token;          /* token escolhido */
    int cand[3];        /* 3 maiores probabilidades */
    float cand_prob[3];
    float prob_escolhido;
    int n_cand;
} AtencaoPasso;

/* Inicializa com a configuração dada (0 em qualquer campo = padrão
 * daquele campo, exceto vocab que precisa ser > 2). Pesos com
 * inicialização gaussiana escalada por fan-in, PRNG determinístico.
 * Retorna 0 ou -1. */
int atn_init(AtencaoNet *net, int vocab, int contexto, int dim,
             int cabecas, int camadas, int ff);
/* Conta os parâmetros de uma configuração válida sem alocar pesos.
 * Mesmas regras/defaults de atn_init; retorna 0 se inválida ou acima
 * de ATN_MAX_PARAMETROS. */
size_t atn_contar_parametros(int vocab, int contexto, int dim,
                             int cabecas, int camadas, int ff);
void atn_free(AtencaoNet *net);

/* Nº de parâmetros e acesso ao vetor de pesos (testes, arquivo). */
size_t atn_n_params(const AtencaoNet *net);
float *atn_params(AtencaoNet *net);

/* RAM dos pesos em bytes (float32) e do cache KV de geração. */
size_t atn_bytes_pesos(const AtencaoNet *net);
size_t atn_bytes_cache_kv(const AtencaoNet *net);

/* Logits da próxima posição dado o contexto (últimos `contexto`
 * ids de `ids`): preenche logits[vocab]. Retorna 0 ou -1. */
int atn_logits(const AtencaoNet *net, const int *ids, size_t n_ids,
               float *logits);

/* Logits de TODAS as posições (ids[0..n-1], n <= contexto):
 * out[t*vocab + j]. É o que o teste de causalidade usa: mudar o
 * último token não pode mudar os logits das posições anteriores. */
int atn_logits_todos(const AtencaoNet *net, const int *ids, size_t n_ids,
                     float *out);

/* Pesos de atenção de uma camada/cabeça para a sequência dada:
 * out[i*n + j] = quanto a posição i atende à posição j (j > i é
 * exatamente 0 — máscara causal; cada linha soma 1). */
int atn_pesos(const AtencaoNet *net, const int *ids, size_t n_ids,
              int camada, int cabeca, float *out);

/* Perda média (entropia cruzada) de prever ids[1..] a partir de
 * ids[..n-2], em janelas não sobrepostas de `contexto`. Não treina.
 * Retorna a perda ou -1.0 em erro. */
double atn_perda(const AtencaoNet *net, const int *ids, size_t n_ids);

/* Gradiente médio de um lote: `janelas` tem B sequências de
 * (T+1) ids cada (entrada = primeiros T, alvo = últimos T).
 * Zera e preenche grad[n_params]; *perda_out recebe a perda média
 * do lote. Não atualiza os pesos (quem atualiza é atn_adam_passo).
 * Separar gradiente de atualização permite conferir o gradiente
 * numericamente e somar lotes parciais. Retorna 0 ou -1. */
int atn_gradiente_lote(AtencaoNet *net, const int *janelas, int B, int T,
                       float *grad, double *perda_out);

/* Um passo AdamW com o gradiente dado: recorta a norma global em
 * 1,0, aplica decaimento de peso só nas matrizes (não em vieses,
 * normas nem embeddings) e atualiza os pesos. */
int atn_adam_passo(AtencaoNet *net, const float *grad, double lr,
                   double weight_decay);

/* Treina no fluxo de ids por `epocas` passagens: janelas aleatórias
 * (PRNG determinístico) de contexto+1, lote de 24, AdamW com
 * aquecimento curto e decaimento cossenoidal da lr até 10%.
 * Retorna a perda média da última época ou -1.0 em erro. */
double atn_treinar_fluxo(AtencaoNet *net, const int *ids, size_t n_ids,
                         int epocas, double lr);

/* Igual, com faixa de lr explícita (aquecimento linear nos
 * primeiros `aquecimento` passos, depois cosseno lr_ini -> lr_fim):
 * permite treinar em blocos medindo a prova entre eles sem
 * reiniciar o cronograma a cada bloco. */
double atn_treinar_fluxo_faixa(AtencaoNet *net, const int *ids,
                               size_t n_ids, int epocas,
                               double lr_ini, double lr_fim,
                               int aquecimento);

/* Geração com cache KV a partir do prompt: até max_tokens, parando
 * em <fim> (id 1, que não entra na saída). Amostragem com
 * temperatura/top-k determinística (semente fixa derivada do
 * prompt): temp <= 0 é guloso. Penalidade de repetição: token que
 * já saiu nos últimos 32 gerados tem o logit dividido por 1,15
 * (positivo) ou multiplicado (negativo) — quebra loop sem proibir
 * repetir letra comum. `passos` pode ser NULL. `parar_nova_linha`:
 * 0 = gera até max_tokens/<fim>; 1 = para na quebra de linha;
 * 2 = para ao completar a tag <|fim|> do formato com tags (a tag
 * entra na saída; quem chama corta no parse) — sem isso o modelo
 * inventa a próxima pergunta até o teto de passos. Retorna quantos
 * tokens gerou ou -1 em erro. */
int atn_gerar(AtencaoNet *net, const int *prompt_ids, size_t n_prompt,
              int max_tokens, int *out_ids,
              AtencaoPasso *passos, size_t max_passos,
              size_t *out_n_passos, double temperatura, int top_k,
              int parar_nova_linha);

/* Mecanismo de cópia (etapa 7): igual a atn_gerar, mas os tokens
 * de `copia_ids` (caracteres do sinal/rascunho) recebem `vies`
 * somado ao logit a cada passo — ponteiro de cópia simples sobre
 * a atenção, sem forçar sequência: quem escolhe continuam sendo
 * os neurônios + amostragem, e o gate valida depois. vies=0 ou
 * n_copia=0 reproduz atn_gerar exatamente. */
/* Callback da cabeça de cópia treinada: preenche dist[vocab]
 * (p_copy) e *gate a partir dos tokens já gerados da resposta.
 * Retorna 0 ou -1 (sem mistura). */
typedef int (*AtnCopiaDistFn)(void *ctx, const int *gerados,
                              size_t n_gerados, float *dist,
                              int vocab, float *gate);
int atn_gerar_copia_cabeca(AtencaoNet *net, const int *prompt_ids,
                    size_t n_prompt, int max_tokens, int *out_ids,
                    AtencaoPasso *passos, size_t max_passos,
                    size_t *out_n_passos, double temperatura,
                    int top_k, int parar_nova_linha,
                    const int *copia_ids, size_t n_copia,
                    float vies, AtnCopiaDistFn copia_fn,
                    void *copia_ctx, float gate_escala);
int atn_gerar_copia(AtencaoNet *net, const int *prompt_ids,
                    size_t n_prompt, int max_tokens, int *out_ids,
                    AtencaoPasso *passos, size_t max_passos,
                    size_t *out_n_passos, double temperatura,
                    int top_k, int parar_nova_linha,
                    const int *copia_ids, size_t n_copia,
                    float vies);

#endif /* ABR_ATENCAO_H */

/* Expande a janela de contexto preservando os pesos treinados:
 * embeddings de token e camadas copiados intactos; embeddings
 * posicionais interpolados linearmente da janela antiga para a
 * nova (posição relativa preservada). Adam é descartado (retomar
 * treino recomeça o otimizador, como na carga). Novo contexto tem
 * que ser maior que o atual. Retorna 0 ou -1. */
int atn_expandir_contexto(AtencaoNet *net, int novo_contexto);

/* Cresce camadas e/ou FF preservando a função (migração de
 * checkpoint: pesos antigos intactos, partes novas com saída
 * zerada). 0 num campo = mantém. Retorna 0 ou -1. */
int atn_expandir_camadas_ff(AtencaoNet *net, int novas_camadas,
                            int novo_ff);

/* ABR — Artificial Brain Runtime
 * core/cerebro_geracao.h — O modelo inteiro dentro do cérebro
 * (v1.0.0, modo único — decisão do Sergio, 2026-12-11)
 *
 * Hoje a geração é híbrida: a tabela (rede autorregressiva) gera e
 * o núcleo só reforça/reordena. Aqui o modelo de caracteres mora
 * INTEIRO dentro do núcleo compacto e a geração nasce da ativação
 * se espalhando pelos neurônios — sem consultar a tabela.
 *
 * A intuição do Sergio que este módulo testa: a tabela faz a média
 * ponderada do contexto e perde a ordem; o cérebro guarda a
 * sequência na cadeia de disparos. Por isso a geração do cérebro
 * pode ser melhor.
 *
 * MAPEAMENTO (determinístico, documentado — ver CEREBRO-GERACAO.md):
 * o modelo de caracteres tem 129 tokens (K=16, dim=64, ~8 mil
 * pesos) e vive na região de Ativação, bloco 0, do Nucleo5 do
 * `conversar`, a partir do local 200 (acima dos espelhos da
 * reconstrução, que usam os locais 0..99 — sem colisão). É UM
 * NEURÔNIO POR POSIÇÃO DA JANELA (não por caractere): cada
 * ocorrência pesa de verdade — a repetição conta e o <bos> deixa
 * de inflar. Para contexto K:
 *
 *   contexto: (posição p, token c, fatia f) -> 5*129*K neurônios
 *             (5 por (posição, token): cada fatia cobre 32
 *             saídas, a última cobre só a 128)
 *   saídas:   token j (0..128) -> 129 neurônios
 *   viés:     2 neurônios
 *
 * Total: 5*129*K + 134 neurônios (K=16: 10.454).
 * O import estende o bloco 0 da Ativação sozinho até o tamanho
 * necessário (ver n5_estender_bloco0) — os 1.000 semeados não
 * bastam; os neurônios novos nascem com sinapses zeradas e só
 * passam a existir quando a importação escreve neles.
 *
 * Cada par (contexto (p,c), saída j) tem EXATAMENTE UMA sinapse,
 * com o peso aprendido: a sinapse de ctx(p,c,0) vai para as
 * saídas 0..31 e a de ctx(p,c,1) para as saídas 32..63. O peso é
 * o produto interno W_j . emb[c] (a contribuição do caractere c
 * para o logit da saída j) — o MESMO para todas as posições: a
 * recência vem do momento do disparo (temporal) e não do peso.
 * Quantizado para int8 na escala da pontuação:
 *
 *   uniforme:  w = q(4 * (S/K) * (W_j . emb[c])),
 *              viés w = q(4 * S * bias_j)
 *   temporal:  w = q(4 * (S/soma_dec) * (W_j . emb[c])),
 *              viés w = q(4 * (S/0.85) * bias_j),
 *              soma_dec = soma_{k=1..K} 0,85^k
 *
 * com q(x) = round(x) grampeado em [-127, 127] e S = CG_ESCALA
 * (padrão 4,0 — medido: 93% de concordância do argmax com a
 * tabela uniforme em simulação; maior |total| 40, longe do
 * limiar 64 e da saturação 127).
 *
 * PONTUAÇÃO (um próximo caractere): os neurônios do modelo são
 * zerados (potencial, energia, limiar das saídas em +32) e os
 * caracteres do contexto são injetados; a propagação soma w/4 de
 * cada sinapse no potencial da saída; a saída de MAIOR potencial
 * é o próximo caractere. Dois modos de injeção:
 *
 *   uniforme: os K caracteres do contexto entram juntos (2
 *             passos de núcleo por caractere gerado);
 *   temporal: os caracteres entram um por passo, do mais antigo
 *             ao mais recente (K+1 passos por caractere gerado)
 *             — o decaimento 0,85 por passo vira o peso de
 *             recência: o mais antigo chega com 0,85^K e o mais
 *             recente com 0,85, como a média ponderada da tabela.
 *
 * As saídas têm energia zerada a cada pontuação (não disparam —
 * o potencial é a leitura, não o disparo) e o limiar em +32
 * (máximo). Os neurônios do modelo são reenergizados a cada
 * pontuação: o experimento isola a questão da ordem/cadeia, não
 * a da fadiga. A tabela NUNCA é consultada na geração: a rede só
 * é lida na importação (ver o teste de geração sem a tabela).
 *
 * O import é idempotente (os mesmos pesos, os mesmos valores) e
 * os pesos persistem em `nucleo.bin` como as demais sinapses do
 * núcleo. O treino continua manual e na tabela; o cérebro é
 * reconstruído por importação (em `conversar`, reimportado após
 * cada treino autônomo, para não ficar defasado).
 *
 * CAMADA ESCONDIDA MLP (frente (b), 2026-12-11): quando o modelo
 * tem camada escondida (mlp_h > 0, formato v5), cada unidade
 * escondida vira um GRUPO de neurônios com limiares diferentes —
 * uma escada que aproxima o tanh:
 *
 *   a_m = tanh(z_m) ≈ c0 + soma_g Δ_g * 1[z_m >= t_g]
 *
 * com G = CG_MLP_G níveis (limiares t_g concentrados perto de 0,
 * onde o tanh é íngreme; Δ_g é o salto do tanh entre os centros
 * das células vizinhas; c0 é o valor da célula mais baixa e dobra
 * no viés de saída). O layout (Ativação, bloco 0, local 200):
 *
 *   contexto: (posição p, token c, fatia) — fatias =
 *             teto(H*G*2/32), para alcançar todos os neurônios
 *             escondidos (densidade 32); a sinapse para o grupo
 *             (m,g,f) tem peso q(4 * S_h * alfa_p * (V_m . emb[c])
 *             / decaimento), o mesmo para todo g,f da unidade m
 *   escondida: (unidade m, nível g, fatia de saída f) — H*G*2
 *             neurônios; o potencial na decisão vale
 *             ~S_h * (z_m + O) e o limiar do nível é
 *             round(S_h * (t_g + O)) - 32, de modo que o neurônio
 *             dispara sse z_m >= t_g; as sinapses para as saídas
 *             têm peso q(4 * S * U[j][m] * Δ_g / 0,85)
 *   viés escondido: fatias * CG_MLP_R_VIES neurônios replicados
 *             (o peso q(4 * S_h * (c_m + O) / 0,85) estouraria o
 *             int8 sozinho; cada réplica carrega 1/R dele)
 *   viés de saída: 2 neurônios, peso
 *             q(4 * S * (bias_j + soma_m U[j][m] * c0) / 0,85)
 *   saídas: 64 neurônios, como no linear
 *
 * Pontuação MLP: uniforme em 3 passos (contexto+viés escondido
 * disparam; escondidas decidem e viés de saída dispara; saídas
 * acumulam), temporal em K+2 (caracteres um por passo acumulando
 * nas escondidas; passo K+1 decide os níveis; K+2 lê as saídas).
 * Durante a acumulação temporal as escondidas ficam em repouso
 * refratário (relógio de fases, como as pontes desligadas e o
 * estado zerado): elas só podem disparar no passo de decisão,
 * quando os limiares de nível são escritos. Sem isso, uma unidade
 * forte dispararia no meio da janela e a escada perderia o
 * sentido. Os disparos escondidos variam com o prompt (quantos
 * níveis cada unidade acende), então disparos_esperados conta só
 * a parte determinística (contexto + vieses). Se o layout não
 * couber no bloco de 65.536 (ex.: H grande com G=12), o import
 * recusa com erro em vez de escrever fora do bloco.
 */
#ifndef ABR_CEREBRO_GERACAO_H
#define ABR_CEREBRO_GERACAO_H

#include <stddef.h>
#include <stdint.h>
#include "core/nucleo5.h"
#include "language/generation.h"
#include "network/autoregressive.h"

/* Escala da pontuação: o total de um logit ~ S x logit. Padrão 4,0
 * (medido — ver o cabeçalho). */
#define CG_ESCALA_PADRAO 4.0

/* Temperatura padrão do softmax sobre os potenciais: os potenciais
 * valem ~S x logit, então softmax(v/S) aproxima o softmax da
 * tabela (temperatura 1). Medido na frente 2 (ver
 * CEREBRO-GERACAO.md): o T que mais aproxima a distribuição da
 * tabela é o padrão; ABR_CEREBRO_SOFTMAX_T sobrescreve. */
#define CG_SOFTMAX_T_PADRAO 4.0

/* Temperatura padrão da amostragem (ABR_CEREBRO_TEMP): 1,0 =
 * argmax (comportamento de sempre); > 1,0 sorteia entre as 3
 * maiores com peso p^(1/temp) — como no conversar, mas sobre as
 * probs softmax do cérebro. */

/* Layout do modelo dentro da Ativação (bloco 0, locais). */
#define CG_BASE_ATIVACAO 200   /* primeiro local do modelo */
#define CG_OUT_NEURONIOS 129   /* 1 por token (= TOKENIZER_CHAR_VOCAB) */
#define CG_FATIAS_SAIDA 5      /* fatias de 32 saídas: teto(129/32) */
#define CG_BIAS_NEURONIOS CG_FATIAS_SAIDA /* 1 viés por fatia de saída */

/* Escada do tanh (MLP): G níveis por unidade escondida, escala do
 * potencial escondido S_h, offset O (o potencial vale
 * S_h*(z+O), para caber nos limiares [16,64]) e réplicas dos
 * vieses. Valores medidos em 2026-12-11 (simulação da aritmética
 * do núcleo em 600 contextos reais + sonda de 16 prompts; ver
 * CEREBRO-GERACAO.md): escada estreita (limiares até ±1,50) com
 * S_h=16 realiza z com resolução 1/16; a escala de saída do MLP
 * é maior que a do linear porque os logits do MLP são maiores e
 * a resolução do potencial (1 unidade) precisa ser fina frente
 * às centenas de termos somados. */
#define CG_MLP_G 12
#define CG_MLP_S_H 16.0
#define CG_MLP_O 2.5
#define CG_MLP_R_VIES 4
#define CG_MLP_R_VIES_SAIDA 4  /* réplicas do viés de saída (idem: bias + soma U*c0 estoura o int8 sozinho) */
#define CG_MLP_ESCALA_PADRAO 3.5  /* S padrão do MLP, medido na sonda (linear: CG_ESCALA_PADRAO) */

/* Quantos neurônios de contexto há para contexto K (5 por
 * (posição, token)): 5*129*K. */
int cg_ctx_neuronios(int k);

/* Quantos neurônios o modelo inteiro ocupa para contexto K:
 * contexto + saídas + viés (5*129*K + 134). */
int cg_n_modelo_neuronios(int k);

/* Fatias de contexto do layout MLP: quantos neurônios por
 * (posição, token) para alcançar os H*G*2 escondidos com
 * densidade 32. -1 se h inválido. */
int cg_mlp_fatias(int h);

/* Quantos neurônios o modelo MLP inteiro ocupa (contexto K,
 * escondidas H): contexto + escondidas + viés escondido + viés
 * de saída + saídas. -1 se inválido. */
int cg_n_modelo_neuronios_mlp(int k, int h);

/* Estímulo de um caractere de contexto (2,0, como N5_ESTIMULO) e
 * limiar das saídas (+32 = limiar 64, o máximo). */
#define CG_ESTIMULO 64
#define CG_LIMIAR_SAIDA 32

/* Um passo da geração no cérebro (o análogo do GenStep da tabela):
 * o caractere escolhido e as 3 saídas de maior potencial. A
 * "probabilidade" é o **softmax sobre os potenciais** à temperatura
 * `temp_softmax` (ver cg_set_temp_softmax): antes era o potencial
 * normalizado mín-máx (1,00/0,86/0,78 — achatado, quase uniforme
 * entre as 3, por isso a amostragem falhava). O softmax é
 * monótono no potencial, então o argmax e o top-3 não mudam — só
 * a forma da distribuição. */
typedef struct {
    char chosen[8];             /* caractere escolhido (UTF-8) */
    int token_escolhido;        /* id do token (0..128) */
    int v_escolhido;            /* potencial da saída escolhida */
    char cand_ch[3][8];         /* 3 maiores potenciais */
    int cand_token[3];
    int cand_v[3];
    float cand_prob[3];         /* softmax(v / temp_softmax) */
    float prob_chosen;
    int n_cand;                 /* 1 a 3 */
} CGPasso;

/* O gerador do cérebro. Não é dono do núcleo nem da rede: a rede
 * só é lida na importação. */
typedef struct CerebroGen {
    Nucleo5 *n;                 /* o núcleo (não é dono) */
    int importado;              /* 1 = pesos importados */
    int modo_temporal;          /* 0 = uniforme, 1 = temporal */
    double escala;              /* S */
    int contexto;               /* K do modelo importado */
    int mlp_h;                  /* H do modelo importado (0 = linear) */
    int mlp_fatias;             /* fatias de contexto (MLP; 2 no linear) */
    /* --- diagnóstico da última pontuação/geração --- */
    uint64_t passos;            /* passos de núcleo executados */
    uint64_t disparos;          /* disparos durante a pontuação */
    uint64_t disparos_esperados; /* disparos determinísticos por
                                 * caractere: linear 2*K+2; MLP
                                 * fatias*K + fatias*R + 2 (os
                                 * disparos escondidos variam com o
                                 * prompt e somam por cima) */
    int maior_v;                /* maior potencial lido */
    int menor_v;                /* menor potencial lido */
    size_t n_saturados;         /* saídas com |v| == 127 */
    /* --- calibração (frente 2, 2026-12-11) --- */
    double temp_softmax;        /* T do softmax sobre os potenciais
                                 * (padrão CG_SOFTMAX_T_PADRAO;
                                 * ABR_CEREBRO_SOFTMAX_T sobrescreve) */
    double temp_amostragem;     /* T da amostragem em cg_gerar
                                 * (1,0 = argmax; ABR_CEREBRO_TEMP
                                 * sobrescreve) */
} CerebroGen;

/* Local (Ativação, bloco 0) do neurônio de contexto do token c
 * (0..128), fatia k (0..4, cada uma cobre 32 saídas), na
 * posição pos (0..31, 0 = mais antigo da janela). */
int cg_neuronio_contexto(int token, int fatia, int pos);

/* Local (Ativação, bloco 0) do neurônio de saída do token j,
 * para contexto k. */
int cg_neuronio_saida(int token, int k);

/* Local (Ativação, bloco 0) do neurônio de viés f (0/1), para
 * contexto k. */
int cg_neuronio_vies(int fatia, int k);

/* Importa os pesos do modelo de caracteres para dentro do núcleo:
 * escreve as sinapses (linear: produto interno W.emb + viés;
 * MLP: grupos de neurônios por unidade escondida — ver o
 * cabeçalho), zera os traços e ajusta os limiares das saídas.
 * Exige modelo de caracteres (char_mode=1, vocab 129; o antigo
 * de 64 é migrado na carga) e Ativação
 * que alcance o local CG_BASE_ATIVACAO; o bloco 0 é estendido
 * sozinho até o tamanho do modelo (ver n5_estender_bloco0).
 * Idempotente. `escala` <= 0 usa CG_ESCALA_PADRAO. Retorna 0 ou
 * -1 (inclusive quando o layout MLP não cabe no bloco). */
int cg_importar(CerebroGen *cg, Nucleo5 *n,
                const AutoregressiveNet *net, const Vocabulary *v,
                double escala, int modo_temporal);

/* Lê de volta o peso da sinapse do par (contexto c, saída j)
 * (-127..127) ou -1000 em erro. É o teste de ida e volta do
 * mapeamento: o que foi importado é o que está no núcleo. Só no
 * modelo linear; com MLP devolve -1000 (use cg_ler_peso_mlp). */
int cg_ler_peso(const CerebroGen *cg, int token_ctx, int token_out);

/* Ida e volta do MLP: peso da sinapse contexto c (posição 0) ->
 * neurônio escondido (unidade m, nível 0, fatia 0), e peso da
 * sinapse escondida (m, nível g, fatia da saída j) -> saída j.
 * -1000 em erro ou modelo linear. */
int cg_ler_peso_mlp_ctx(const CerebroGen *cg, int token_ctx, int m);
int cg_ler_peso_mlp_saida(const CerebroGen *cg, int m, int g, int token_out);

/* Softmax sobre os potenciais das saídas (tokens 1..63):
 * p_j = exp((v_j - max_v)/temp) / soma. `v` tem 63 entradas
 * (token 1 na posição 0); `out_p` recebe as 63 probs (somam 1).
 * temp <= 0 usa CG_SOFTMAX_T_PADRAO. Monótono no potencial: o
 * argmax e o top-3 não mudam, só a forma da distribuição.
 * Retorna 0 ou -1. */
int cg_softmax_potenciais(const int *v, double temp, float *out_p);

/* Temperatura do softmax (<= 0 volta ao padrão). Afeta só as
 * probs exibidas e a amostragem; o argmax não muda. */
void cg_set_temp_softmax(CerebroGen *cg, double temp);

/* Lê os potenciais das 63 saídas (tokens 1..63) após uma
 * pontuação, para diagnóstico e sondas. Retorna 0 ou -1. */
int cg_ler_potenciais(const CerebroGen *cg, int *out_v);

/* Pontua UM próximo caractere: injeta os últimos `n_ctx` ids
 * (com <bos> à esquerda quando há menos que K), propaga e lê as
 * saídas. Preenche `passo` (top-3 por potencial) e devolve o
 * token escolhido (1..63, nunca <bos>) ou -1 (sem sinal: todos
 * os potenciais zerados). A tabela não é consultada. */
int cg_pontuar(CerebroGen *cg, const int *ctx_ids, size_t n_ctx,
               CGPasso *passo);

/* Gera até `max_tokens` caracteres a partir do prompt (janela
 * deslizante dos últimos K ids), parando em <fim>. Preenche
 * `out_ids` e `steps` (GenStep, para a tela — a probabilidade é
 * o potencial normalizado). Retorna os tokens gerados ou -1 em
 * erro. A tabela não é consultada: só o núcleo gera. */
int cg_gerar(CerebroGen *cg, const int *prompt_ids, size_t n_prompt,
             int max_tokens, int *out_ids,
             GenStep *steps, size_t max_steps, size_t *out_n_steps);

#endif /* ABR_CEREBRO_GERACAO_H */

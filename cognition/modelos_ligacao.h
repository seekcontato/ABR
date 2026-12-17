/* ABR — ligação dos quatro modelos pequenos nos hosts.
 *
 * Quem hospeda a conversa (conversar, servir, harness) carrega
 * as peças pensamento/calculo/imaginacao dos .bin que moram ao
 * lado do modelo de linguagem (pasta do conversa.bin) ou, se lá
 * não estiverem, do diretório atual — no telefone é ~/ABR, onde
 * os quatro .bin ficam juntos. Peça ausente = desligada honesta
 * (ponteiro NULL no motor); corrompida = aviso + desligada,
 * nunca derruba o host nem finge que ligou.
 *
 * ABR_MODELOS=0 (ou off/sem/nao) desliga as três peças mesmo com
 * os .bin presentes — é a chave da ablação com/sem modelos.
 * Sem a variável, ou =1/on/com/sim, carrega o que existir.
 */
#ifndef ABR_MODELOS_LIGACAO_H
#define ABR_MODELOS_LIGACAO_H

#include <stddef.h>
#include <stdint.h>
#include "cognition/modelo_calculo.h"
#include "cognition/modelo_imaginacao.h"
#include "cognition/modelo_pensamento.h"
#include "cognition/thinking.h"

typedef struct {
    ModeloPensamento pensamento;
    int pensamento_ligado;
    char pensamento_path[512];   /* de onde carregou ("" = desligada) */
    ModeloCalculo *calculo;      /* NULL = desligada */
    char calculo_path[512];
    ModeloImaginacao imaginacao;
    int imaginacao_ligado;
    char imaginacao_path[512];
    int desligado_por_env;       /* 1 = ABR_MODELOS mandou desligar */
} ModelosPecas;

/* 1 = carregar as peças; 0 = ABR_MODELOS mandou desligar. */
int modelos_env_ligado(void);

/* Carrega as três peças procurando, nesta ordem: pasta do
 * `model_path` (pode ser NULL), diretório atual e `pasta_extra`
 * (pode ser NULL; o harness passa ~/workspace, onde os .bin
 * entregues moram). Imprime quais peças ligaram/desligaram,
 * salvo `silencioso`. Retorna quantas peças ligaram (0..3). */
int modelos_carregar_ex(ModelosPecas *p, const char *model_path,
                        const char *pasta_extra, int silencioso);
/* Igual, mas ignora ABR_MODELOS (flag explícita do harness
 * vence a env). */
int modelos_carregar_forcado_ex(ModelosPecas *p,
                                const char *model_path,
                                const char *pasta_extra,
                                int silencioso);
int modelos_carregar(ModelosPecas *p, const char *model_path,
                     int silencioso);

/* Liga no motor o que carregou (NULL no que não carregou). */
void modelos_ligar(ModelosPecas *p, CogEngine *eng);

/* Libera as peças e desliga os ponteiros (seguro repetir). */
void modelos_liberar(ModelosPecas *p);

/* Grade 24x24 como texto ASCII (mesma legenda de
 * imaginacao.txt), para o host exibir. 0 ok, -1 não cabe. */
int modelos_grade_ascii(const uint8_t grade[IMAG_CELULAS],
                        char *out, size_t out_size);

#endif /* ABR_MODELOS_LIGACAO_H */

/* ABR — Assistente Bioinspirado Reativo
 * cognition/aprendizado.h — Hipocampo que retreina: funil de
 * compreensão medida (abr-modelos-pequenos.md, seção "Hipocampo
 * que retreina"; 2026-12-16).
 *
 * Função única: decidir, com número, se um conteúdo pequeno foi
 * ENTENDIDO antes de virar treino — e guardar o que não foi
 * entendido como pendência com a lacuna NOMEADA, pra concluir
 * depois (quando o conceito faltante for aprendido, ou no sono
 * revisitando). Não é decorar cego: conteúdo sem prova de
 * compreensão não entra no lote.
 *
 * As três medidas do desenho, juntas (uma só engana):
 *   1. loss do lote no modelo (callback; sem callback, proxy
 *      declarado a partir das desconhecidas — nunca fingido
 *      como loss real);
 *   2. palavras desconhecidas + conceitos faltantes nomeados;
 *   3. prova de conclusão: esconde a última palavra de cada
 *      frase e tenta completar pelo que já sabe (bigramas do
 *      que já foi absorvido/semeado, ou callback do modelo).
 * O limiar pende pra pendência: errar pra "ainda não entendi" é
 * seguro, errar pra "entendi" é o perigo.
 *
 * Entendeu -> lote de retreino em CÓPIA, com matriz medida
 * antes/depois; regrediu -> restaura a cópia e descarta o lote
 * (checkpoint anterior continua, conversa.bin preservado —
 * este módulo nunca escreve em arquivo de modelo).
 * Não entendeu -> pendência; perguntado, responde honesto
 * nomeando a lacuna (aprendizado_resposta_honesta).
 *
 * Memória por pessoa, sem misturar: fatos e episódios vivem na
 * gaveta da pessoa; consulta de outra pessoa NÃO confirma nem
 * nega o que há na gaveta alheia (retorna "não sei"), porque
 * confirmar a existência já vazaria privacidade. O gate
 * certo/errado só julga contra a gaveta de quem pergunta e
 * contra conceitos globais.
 *
 * Peça desplugável (quebra-cabeça): sem este módulo, nada muda
 * na conversa; com ele, só entra treino o que passou no funil.
 * Estado próprio em memória (aprendizado_criar/liberar);
 * persistência fica pra integração (formato versionado próprio,
 * como emocao.bin/preferencias.bin).
 */
#ifndef ABR_COG_APRENDIZADO_H
#define ABR_COG_APRENDIZADO_H

#include <stddef.h>
#include <stdint.h>
#include "network/atencao.h"

#define APREND_MAX_PALAVRA 48
#define APREND_MAX_LACUNAS 16
#define APREND_MAX_TEXTO 1024
#define APREND_MAX_PESSOA 48

typedef struct Aprendizado Aprendizado;

/* Resultado de passar um conteúdo pelo funil. */
typedef enum {
    APREND_ABSORVIDO = 0,        /* entendeu e entrou (lote) */
    APREND_PENDENCIA,            /* não entendeu: lacuna nomeada */
    APREND_DESCARTADO_REGRESSAO, /* entendeu, mas o lote regrediu
                                    a matriz: cópia restaurada */
    APREND_ERRO
} AprendizadoResultado;

/* Medição de compreensão de um conteúdo (antes de gravar). */
typedef struct {
    double loss;            /* loss do lote (callback) ou proxy */
    int loss_e_proxy;       /* 1 = proxy de desconhecidas, não
                               loss real do modelo */
    size_t n_palavras;      /* palavras de conteúdo avaliadas */
    size_t n_desconhecidas; /* fora do vocabulário/conceitos */
    double taxa_desconhecidas; /* [0,1] */
    /* Conceitos faltantes: desconhecidas longas (>=5 letras
     * dobradas), nomeadas como apareceram no texto. */
    char lacunas[APREND_MAX_LACUNAS][APREND_MAX_PALAVRA];
    size_t n_lacunas;
    /* Prova de conclusão (esconder o fim da frase). */
    size_t conclusao_provas;  /* frases testáveis (com base) */
    size_t conclusao_acertos;
    double conclusao;         /* [0,1]; -1 = não medida (sem
                                 base pra completar) */
    double compreensao;       /* [0,1] combinação declarada */
    int entendeu;             /* veredito do funil */
    char motivo[192];         /* por que entendeu / não */
} AprendizadoAvaliacao;

/* Callbacks opcionais do modelo real (pensamento/linguagem).
 * Qualquer um pode ser NULL: loss vira proxy declarado e a
 * conclusão usa os bigramas internos. */
typedef struct {
    void *ctx;
    /* Loss média do texto no modelo (menor = mais familiar).
     * Retorna <0 se não conseguiu medir. */
    double (*loss)(void *ctx, const char *texto);
    /* Tenta completar: dado o prefixo (frase sem a última
     * palavra), escreve a palavra prevista em `out`.
     * Retorna 0 ok, -1 sem previsão. */
    int (*completar)(void *ctx, const char *prefixo,
                     char *out, size_t out_cap);
    double loss_max; /* teto de loss pra "entendeu" (0 = 2.5) */
} AprendizadoModelo;

/* Retreino em cópia com matriz antes/depois. O chamador é dono
 * do modelo; este módulo só orquestra: copia, mede, treina,
 * mede, e restaura se regredir além da tolerância. */
typedef struct {
    void *ctx;
    double (*matriz)(void *ctx);        /* maior = melhor */
    int (*treinar_lote)(void *ctx, const char *texto);
    void *(*copiar)(void *ctx);         /* snapshot restaurável */
    void (*restaurar)(void *ctx, void *copia);
    void (*liberar_copia)(void *ctx, void *copia);
    double tolerancia; /* regressão aceita (0 = nenhuma) */
} AprendizadoRetreino;

Aprendizado *aprendizado_criar(void);
void aprendizado_liberar(Aprendizado *a);

/* ---- O que ele já sabe (semente do funil) ---- */
/* Palavra conhecida (vocabulário). 0 ok, -1 erro/cheio. */
int aprendizado_ensinar_palavra(Aprendizado *a, const char *palavra);
/* Conceito global: nome + definição (as palavras da definição
 * também viram vocabulário). É assim que uma lacuna se fecha:
 * registrar o conceito faltante e revisitar a pendência. */
int aprendizado_registrar_conceito(Aprendizado *a, const char *nome,
                                   const char *definicao);
int aprendizado_conhece_conceito(const Aprendizado *a,
                                 const char *nome);
/* Frase já sabida: semeia vocabulário + bigramas da prova de
 * conclusão (o que ele já leu e entendeu antes). */
int aprendizado_semear_frase(Aprendizado *a, const char *frase);

/* ---- O funil ---- */
/* Só mede, não grava nada. `modelo` pode ser NULL. */
int aprendizado_avaliar(const Aprendizado *a, const char *texto,
                        const AprendizadoModelo *modelo,
                        AprendizadoAvaliacao *out);
/* Mede e grava conforme entendeu: absorve (vocabulário,
 * bigramas, lote registrado) ou vira pendência nomeada.
 * `pessoa` marca a origem (NULL = conteúdo global/sem dono);
 * pendência de uma pessoa não aparece pra outra. */
AprendizadoResultado aprendizado_receber(
    Aprendizado *a, const char *pessoa, const char *texto,
    const AprendizadoModelo *modelo, AprendizadoAvaliacao *out);
/* Igual, mas o lote absorvido passa pelo retreino em cópia:
 * matriz antes/depois, descarte+restauração se regredir.
 * `matriz_antes/depois` podem ser NULL. Sem retreino (NULL),
 * equivale a aprendizado_receber. */
AprendizadoResultado aprendizado_receber_retreinando(
    Aprendizado *a, const char *pessoa, const char *texto,
    const AprendizadoModelo *modelo,
    const AprendizadoRetreino *retreino,
    AprendizadoAvaliacao *out,
    double *matriz_antes, double *matriz_depois);
/* Sono: revisita as pendências e conclui as que agora passam
 * no funil (conceito aprendido no meio-tempo). Retorna quantas
 * concluiu; as demais ficam, com lacuna atualizada e visita
 * contada — pendência antiga é revisitada, não esquecida. */
size_t aprendizado_revisitar_pendencias(Aprendizado *a,
                                        const AprendizadoModelo *modelo);
size_t aprendizado_n_pendencias(const Aprendizado *a,
                                const char *pessoa);
size_t aprendizado_n_absorvidos(const Aprendizado *a);
size_t aprendizado_n_descartados(const Aprendizado *a);
/* Resposta honesta sobre a pendência mais antiga da pessoa
 * (ou global se pessoa NULL): "li, mas ainda não entendi a
 * parte de X". Retorna 0 se há pendência, -1 se não há. */
int aprendizado_resposta_honesta(const Aprendizado *a,
                                 const char *pessoa,
                                 char *out, size_t out_cap);

/* ---- Memória por pessoa + privacidade + gate certo/errado ---- */
/* Fato na gaveta da pessoa (chave=valor; mesma chave atualiza). */
int aprendizado_registrar_fato(Aprendizado *a, const char *pessoa,
                               const char *chave, const char *valor);
/* Episódio na gaveta da pessoa. */
int aprendizado_registrar_episodio(Aprendizado *a, const char *pessoa,
                                   const char *texto);
/* Consulta SÓ a gaveta de quem pergunta. 0 achou (valor em
 * out), -1 não achou — inclusive quando o fato existe só na
 * gaveta de outra pessoa (nem confirma nem nega). */
int aprendizado_consultar_fato(const Aprendizado *a,
                               const char *pessoa,
                               const char *chave,
                               char *out, size_t out_cap);
/* Busca termo nos episódios/fatos da própria pessoa. Retorna
 * quantos itens dela batem (0 se só outra pessoa tem). */
size_t aprendizado_buscar_memoria(const Aprendizado *a,
                                  const char *pessoa,
                                  const char *termo);

typedef enum {
    APREND_GATE_CERTO = 0, /* bate com a gaveta de quem pergunta */
    APREND_GATE_ERRADO,    /* contradiz a gaveta de quem pergunta */
    APREND_GATE_NAO_SEI    /* sem base própria (ou só alheia):
                              honesto, sem vazar privacidade */
} AprendizadoGate;
/* Gate certo/errado de uma afirmação chave=valor feita a
 * `pessoa`. Nunca julga usando a gaveta de outra pessoa. */
AprendizadoGate aprendizado_gate(const Aprendizado *a,
                                const char *pessoa,
                                const char *chave,
                                const char *valor_proposto);

/* ---- Adaptador real: retreino na rede de atenção ----
 * Monta o AprendizadoRetreino sobre uma AtencaoNet JÁ carregada
 * (cópia de trabalho — nunca o conversa.bin preservado direto;
 * quem chama carrega/copia e decide salvar). Matriz = -loss
 * num texto-prova fixo (maior = melhor); treino =
 * atn_treinar_fluxo no lote codificado em caracteres; cópia =
 * memcpy dos parâmetros; restauração devolve os parâmetros e
 * descarta o Adam do lote. `prova` NULL = matriz neutra
 * (0 antes e depois): sem texto-prova não há descarte por
 * regressão — quem integra passa uma prova de verdade
 * (sondas/matriz do harness). */
typedef struct {
    AtencaoNet *net;
    const char *prova; /* texto-prova da matriz (ou NULL) */
    int epocas;        /* épocas do lote (0 = 3) */
    double lr;         /* taxa (0 = 0.001) */
} AprendizadoAtencao;
int aprendizado_retreino_atencao(AprendizadoAtencao *cfg,
                                 AprendizadoRetreino *out);

#endif /* ABR_COG_APRENDIZADO_H */

/* ABR — Assistente Bioinspirado Reativo
 * cognition/cerebro_humano.h — Sistemas do cérebro humano
 * (grande atualização 2026-12-11, pedido do Sergio)
 *
 * O cérebro humano não é uma rede homogênea: são sistemas
 * especializados em escalas de tempo diferentes. Este módulo traz
 * esses sistemas para o ABR, simples e diretos:
 *
 *   1. NEUROMODULADORES + AMÍGDALA (saliência): quatro escalares
 *      globais — dopamina (correção/erro de previsão),
 *      acetilcolina (novidade), noradrenalina (surpresa/alerta),
 *      serotonina (calma). A saliência da troca modula a força do
 *      treino autônomo (aprendizagem de três fatores: pré × pós ×
 *      modulador) — troca rotineira treina fraco, troca importante
 *      treina forte. É o remédio para a deriva sem desligar o
 *      treino autônomo.
 *   2. HIPOCAMPO: índice episódico rápido — cada troca vira um
 *      padrão esparso endereçável por conteúdo (separação:
 *      episódios parecidos têm assinaturas distintas; completação:
 *      uma pista parcial recupera o episódio inteiro), gravado em
 *      uma exposição. Os neurônios do padrão são estimulados na
 *      região de Memória do núcleo compacto. Persiste em
 *      hipocampo.bin, junto do nucleo.bin.
 *   3. SONO/CONSOLIDAÇÃO: replay offline dos episódios mais
 *      salientes treinando a rede lenta, consolidação da memória
 *      e poda de sinapses fracas do núcleo (n5_reciclar).
 *   4. GÂNGLIOS DA BASE: valor aprendido por erro de previsão
 *      para pares (fala, resposta); a seleção de hipóteses soma o
 *      valor à nota, e resposta repetida e bem-sucedida vira
 *      hábito (caminho rápido, visível na árvore).
 *   5. TÁLAMO + HOMEOSTASE: porta de atenção (poucos sinais de
 *      reforço por vez, ganho por saliência) e variáveis internas
 *      (energia, necessidade de sono) que modulam o portão e
 *      sugerem dormir.
 *
 * Ver CEREBRO-HUMANO.md para o mapa completo e as medições.
 */
#ifndef ABR_COG_CEREBRO_HUMANO_H
#define ABR_COG_CEREBRO_HUMANO_H

#include <stddef.h>
#include <stdint.h>
#include "core/nucleo5.h"
#include "memory/memory.h"
#include "network/autoregressive.h"
#include "language/vocabulary.h"

#define CH_MAX_EPISODIOS 512   /* episódios no hipocampo (anel; 256->512 em 2026-12-14, formato v2 com migração do v1) */
#define CH_MAX_VALORES 256     /* pares (fala,resposta) nos gânglios */
#define CH_EP_PALAVRAS 24      /* hashes de palavras por episódio */
#define CH_HIPOCAMPO_PATH "hipocampo.bin"
#define CH_ENERGIA_SONO_AUTO 0.10 /* piso garantido do sono automático (contido no gatilho) */

/* --- 1. Neuromoduladores + amígdala --- */
typedef struct {
    double dopamina;      /* correção / erro de previsão */
    double acetilcolina;  /* novidade / atenção */
    double noradrenalina; /* surpresa / alerta */
    double serotonina;    /* calma / paciência */
    double saliencia;     /* amígdala: quanto esta troca importa */
} Neuromoduladores;

/* --- 2. Hipocampo episódico --- */
typedef struct {
    char fala[256];
    char resposta[512];
    uint32_t palavras[CH_EP_PALAVRAS]; /* hashes das palavras */
    size_t n_palavras;
    uint64_t assinatura;  /* padrão esparso (separação) */
    double saliencia;
    uint64_t tick;
} ChEpisodio;

typedef struct {
    ChEpisodio eps[CH_MAX_EPISODIOS];
    size_t n;             /* episódios guardados */
    size_t proximo;       /* posição do anel (substitui o mais velho) */
    uint64_t tick;        /* relógio de episódios */
} Hipocampo;

/* --- 4. Gânglios da base --- */
typedef struct {
    uint64_t chave_fala;
    uint64_t chave_resposta;
    char resposta[512];
    double valor;         /* valor aprendido (erro de previsão) */
    int usos;
    int sucessos;
} ChValor;

typedef struct {
    ChValor valores[CH_MAX_VALORES];
    size_t n;
} GangliosBase;

/* --- 5. Homeostase --- */
typedef struct {
    double energia;             /* 1 = descansado, cai a cada turno */
    double necessidade_sono;    /* cresce com episódios salientes */
    uint64_t turnos;
    uint64_t episodios_desde_sono;
} Homeostase;

/* O conjunto dos sistemas. Vive dentro do CogEngine. */
typedef struct {
    Neuromoduladores mod;
    Hipocampo hip;
    GangliosBase gan;
    Homeostase hom;
} CerebroHumano;

/* Resultado de um ciclo de sono. */
typedef struct {
    int episodios_replay;   /* episódios revividos no replay */
    int consolidados;       /* itens promovidos ao longo prazo */
    int reciclados;         /* neurônios reciclados na poda */
    double perda_media;     /* perda média do replay (-1 sem rede) */
    double perda_antes;     /* perda média ANTES de treinar no
                             * replay (-1 sem rede): a consolidação
                             * é medida, não só afirmada */
} ChSonoResultado;

/* Inicializa todos os sistemas no estado basal. */
void ch_init(CerebroHumano *ch);

/* Observa uma troca e atualiza os moduladores (com decaimento
 * para o basal): novidade e surpresa em [0,1]; corrigido != 0
 * quando o Sergio corrigiu a resposta anterior; rejeitado != 0
 * quando a hipótese foi rejeitada na simulação. Devolve a
 * saliência da troca (também fica em ch->mod.saliencia). */
double ch_observar_turno(CerebroHumano *ch, double novidade,
                         double surpresa, int corrigido,
                         int rejeitado);

/* Força do treino autônomo desta troca: multiplicador em
 * [0,35, 2,2]. Rotina (saliência baixa, serotonina alta) treina
 * fraco; correção/novidade treina forte. Nunca zero: o treino
 * autônomo continua ligado (decisão do Sergio). */
double ch_forca_treino(const CerebroHumano *ch);

/* Épocas do treino autônomo para a força atual (base = épocas de
 * sempre; resultado em [1, 2*base]). */
int ch_epocas_treino(const CerebroHumano *ch, int base);

/* Registra a troca no hipocampo (uma exposição). Se `n5` não é
 * NULL, estimula os neurônios do padrão na região de Memória do
 * núcleo compacto. Retorna 0 ou -1 (fala/resposta vazias). */
int ch_hip_registrar(CerebroHumano *ch, Nucleo5 *n5,
                     const char *fala, const char *resposta,
                     double saliencia);

/* Completação de padrão: recupera o episódio mais parecido com a
 * pista `fala` (sobreposição de palavras). Retorna 1 e preenche
 * `out`/`similaridade` quando a semelhança passa do limiar;
 * senão 0. */
int ch_hip_recuperar(const CerebroHumano *ch, const char *fala,
                     ChEpisodio *out, double *similaridade);

/* Valor aprendido do par (fala, resposta); 0 se nunca visto. */
double ch_gan_valor(const CerebroHumano *ch, const char *fala,
                    const char *resposta);

/* Atualiza o valor por erro de previsão: recompensa em [-1,1]
 * (aceita/sem correção = +, correção/rejeição = -).
 * valor += 0,3 * (recompensa - valor). */
void ch_gan_atualizar(CerebroHumano *ch, const char *fala,
                      const char *resposta, double recompensa);

/* Define o valor exato do par (restauração de persistência;
 * não conta como uso nem sucesso). Valor clampado em [-1,1]. */
void ch_gan_definir(CerebroHumano *ch, const char *fala,
                    const char *resposta, double valor);

/* Hábito: resposta repetida e bem-sucedida para esta fala
 * (usos >= 3 e valor > 0,65). Retorna 1 e copia a resposta. */
int ch_gan_habito(const CerebroHumano *ch, const char *fala,
                  char *out, size_t out_size);

/* Portão do tálamo: quantos sinais de reforço passam para a
 * geração neste turno. Acetilcolina/saliência abrem; energia
 * baixa fecha. Em [8, 64]. */
int ch_talamo_limite(const CerebroHumano *ch);

/* Homeostase por turno: gasta energia proporcional ao custo
 * (passos de geração) e acumula necessidade de sono. */
void ch_homeostase_turno(CerebroHumano *ch, double custo);

/* 1 quando a necessidade de sono pede consolidação. */
int ch_precisa_dormir(const CerebroHumano *ch);

/* Sono automático (órgão do HOST, nunca de chat_reply/ment_reply).
 * GATILHO ÚNICO (pré-declarado 2026-12-17, auditoria v2 §3): o do
 * próprio órgão, ch_precisa_dormir — necessidade_sono > 0,7 OU
 * energia < 0,25. O piso energia < 0,10 está contido (0,10 < 0,25),
 * então nunca passa disso acordado. Energia<0,10 sozinho disparava
 * 15-30 turnos DEPOIS de a necessidade saturar (sono>0,7 em 6-9
 * turnos; energia 1,0->0,10 em ~26 típicos): rejeitado por medição.
 * Quem chama (cmd_conversar/atender_cliente) dispara ch_dormir
 * ANTES de responder ao turno e salva o modelo na hora; se a fala
 * atual corrige a troca pendente, o host ADIA o sono um turno
 * (não dorme com correção pendente). ABR_SONO_AUTO=0 desliga. */
int ch_sono_automatico_devido(const CerebroHumano *ch);

/* Sono: replay dos episódios mais salientes (até max_replay)
 * treinando a rede, consolidação da memória, poda do núcleo e
 * restauração da homeostase. Qualquer ponteiro pode ser NULL
 * (pula aquela parte). Retorna 0 ou -1. */
int ch_dormir(CerebroHumano *ch, AutoregressiveNet *net,
              Vocabulary *vocab, Memory *mem, Nucleo5 *n5,
              int max_replay, ChSonoResultado *res);

/* Persistência (hipocampo + gânglios + homeostase) em arquivo
 * próprio, ao lado do nucleo.bin — o formato do nucleo.bin não
 * muda. ch_carregar retorna 0 (ok), 1 (sem arquivo) ou -1
 * (corrompido/incompatível; estado fica basal). */
int ch_salvar(const CerebroHumano *ch, const char *path);
int ch_carregar(CerebroHumano *ch, const char *path);

#endif /* ABR_COG_CEREBRO_HUMANO_H */

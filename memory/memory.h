/* ABR — Artificial Brain Runtime
 * memory/memory.h — Sistema de memória (PLANO.md §10, etapa 9)
 *
 * Seis tipos de memória, sobre a base de conhecimento da v0.5.0:
 *
 *   Sensorial   — últimos estímulos, com expiração rápida (TTL em ticks).
 *   Curto prazo — informações temporárias da atividade atual; quando
 *                 um item é usado bastante, ele é consolidado no
 *                 longo prazo.
 *   Longo prazo — conhecimentos consolidados (fatos que sobreviveram
 *                 ao uso repetido + conceitos importados da base).
 *   Associativa — ligações "A lembra B" com força (o que lembra o quê).
 *   Episódica   — experiências registradas em ordem (o que aconteceu,
 *                 quando, em que ordem).
 *   Contextual  — o contexto da atividade atual (o que está
 *                 acontecendo agora).
 *
 * O tempo aqui é um contador de ticks (mem_tick), não o relógio do
 * sistema: cada estímulo, episódio e expiração usa o tick atual.
 * Isso deixa o comportamento determinístico e testável.
 *
 * A busca por palavra não diferencia maiúsculas/minúsculas (nem os
 * acentos latinos, mesma regra do tokenizador, MODELO.md §11.2).
 * Registrar um texto igual (mesma dobra) não duplica: conta como
 * mais um uso do item que já existe.
 *
 * Só o longo prazo, os episódios e as associações são persistidos
 * (mem_save/mem_load); sensorial, curto prazo e contexto são
 * transitórios por desenho — trocar de atividade (mem_new_activity)
 * esvazia os transitórios e mantém os duráveis. Ver MODELO.md §15.
 */
#ifndef ABR_MEMORY_H
#define ABR_MEMORY_H

#include <stddef.h>
#include <stdint.h>
#include "knowledge/concept.h"

#define MEM_SENSORIAL_MAX 8    /* últimos estímulos guardados */
#define MEM_SENSORIAL_TTL 5    /* estímulo expira após 5 ticks */
#define MEM_SHORT_MAX 16       /* itens no curto prazo */
#define MEM_LONG_MAX 256       /* itens no longo prazo */
#define MEM_ASSOC_MAX 128      /* associações guardadas */
#define MEM_EPISODE_MAX 64     /* episódios guardados */
#define MEM_CONSOLIDATE_USES 3 /* usos para consolidar no longo prazo */
#define MEM_TEXT_MAX 512       /* maior texto de item, em bytes */
#define MEM_FILE_MAX_BYTES (1024 * 1024) /* arquivo de memória: até 1 MB */

typedef enum {
    MEM_SENSORIAL = 0,
    MEM_CURTO_PRAZO,
    MEM_LONGO_PRAZO,
    MEM_ASSOCIATIVA,
    MEM_EPISODICA,
    MEM_CONTEXTUAL
} MemKind;

/* Um item de memória: texto, quando foi registrado e quantas vezes
 * foi usado (registrar ou lembrar de novo conta como uso). */
typedef struct {
    char *text;
    uint64_t tick;   /* tick do registro */
    uint64_t uses;   /* quantas vezes foi usado */
} MemItem;

/* Uma associação dirigida "de lembra para", com força. */
typedef struct {
    char *from;
    char *to;
    double strength; /* 1.0 na criação, +1.0 a cada reforço */
} MemAssoc;

/* Um episódio: o que aconteceu, em que tick, em ordem. */
typedef struct {
    uint64_t tick;
    char *text;
} MemEpisode;

typedef struct {
    MemItem sensorial[MEM_SENSORIAL_MAX];
    size_t n_sensorial;
    MemItem short_term[MEM_SHORT_MAX];
    size_t n_short;
    MemItem long_term[MEM_LONG_MAX];
    size_t n_long;
    MemAssoc assocs[MEM_ASSOC_MAX];
    size_t n_assocs;
    MemEpisode episodes[MEM_EPISODE_MAX];
    size_t n_episodes;
    char *context;   /* contexto da atividade atual (NULL = nenhum) */
    uint64_t tick;   /* relógio interno */
} Memory;

/* Inicializa uma memória vazia. */
int mem_init(Memory *m);

/* Libera a memória (inclui todos os textos). */
void mem_free(Memory *m);

/* Avança o relógio em 1 tick e expira os estímulos sensoriais com
 * mais de MEM_SENSORIAL_TTL ticks. */
void mem_tick(Memory *m);

/* Registra um estímulo no sensorial (0 ou -1 em erro: texto
 * NULL/vazio). Quando cheio, o estímulo mais antigo sai. */
int mem_stimulus(Memory *m, const char *text);

/* Registra uma informação no curto prazo (0 ou -1 em erro). Texto
 * igual ao de um item que já existe conta como mais um uso dele, em
 * vez de duplicar. Quando cheio, o item mais antigo sai. */
int mem_remember(Memory *m, const char *text);

/* Recupera itens por palavra (substring, sem diferenciar
 * maiúsculas/minúsculas): procura no curto prazo e depois no longo
 * prazo (em `out`, até max_out). Cada item devolvido ganha +1 uso
 * (relembrar fortalece). Retorna quantos encontrou. */
size_t mem_recall(Memory *m, const char *word,
                  const MemItem **out, size_t max_out);

/* Cria ou reforça uma associação dirigida "de lembra para": 0 se é
 * nova, 1 se já existia (força +1.0), -1 em erro (texto vazio ou
 * sem espaço). A associação é dirigida: associar A->B não cria B->A. */
int mem_associate(Memory *m, const char *from, const char *to);

/* O que `key` lembra, por força (maior primeiro, em `out`, até
 * max_out). Retorna quantos encontrou. */
size_t mem_recall_assoc(Memory *m, const char *key,
                        const MemAssoc **out, size_t max_out);

/* Registra um episódio (o que aconteceu agora, em ordem). Quando
 * cheio, o episódio mais antigo sai. Retorna 0 ou -1. */
int mem_episode(Memory *m, const char *text);

/* Define o contexto da atividade atual (0 ou -1). NULL limpa. */
int mem_set_context(Memory *m, const char *text);

/* O contexto atual (NULL se nenhum). */
const char *mem_context(const Memory *m);

/* Consolida no longo prazo os itens do curto prazo com usos >=
 * MEM_CONSOLIDATE_USES (cópia; o item continua no curto prazo).
 * Retorna quantos foram consolidados agora. */
int mem_consolidate(Memory *m);

/* Troca de atividade: esvazia o sensorial, o curto prazo e o
 * contexto. Longo prazo, associações e episódios são mantidos. */
void mem_new_activity(Memory *m);

/* Importa uma base de conhecimento para o longo prazo: cada
 * conceito vira um fato ("Nome: definição") e cada relação vira
 * uma associação (nome -> relação). Retorna quantos conceitos
 * foram importados, ou -1 em erro. */
int mem_import_kb(Memory *m, const KnowledgeBase *kb);

/* Quantos itens há de um tipo (contextual: 0 ou 1). */
size_t mem_count(const Memory *m, MemKind kind);

/* Item por índice de um tipo (NULL se inválido). Para associações
 * e episódios, use os acessores abaixo. */
const MemItem *mem_get(const Memory *m, MemKind kind, size_t idx);

/* Associação por índice (NULL se inválida). */
const MemAssoc *mem_assoc_get(const Memory *m, size_t idx);

/* Episódio por índice (NULL se inválido). */
const MemEpisode *mem_episode_get(const Memory *m, size_t idx);

/* Salva o longo prazo, os episódios e as associações em arquivo
 * (formato de texto versionado, ver MODELO.md §15.6). Retorna 0
 * ou -1. Salvar duas vezes seguidas produz o mesmo texto, byte
 * a byte. */
int mem_save(const Memory *m, const char *path);

/* Carrega o que mem_save salvou (soma ao que já existe, sem
 * duplicar). Retorna 0 ou -1 (arquivo inexistente, muito grande
 * ou com cabeçalho inválido). */
int mem_load(Memory *m, const char *path);

#endif /* ABR_MEMORY_H */

/* ABR — Artificial Brain Runtime
 * knowledge/concept.h — Sistema de conhecimento (PLANO.md §6, etapa 8)
 *
 * Aprendizagem por textos explicativos estruturados no formato
 * [CONCEITO]:
 *
 *   [CONCEITO]
 *   Nome: Terra
 *   Categoria: Planeta
 *   Definição: A Terra é um planeta do Sistema Solar.
 *   Propriedades: Água, atmosfera e solo.
 *   Relações: Sol, Lua, vida e água.
 *   [/CONCEITO]
 *
 * Um conceito tem nome (obrigatório), categoria, definição,
 * propriedades e relações (os dois últimos são listas separadas por
 * vírgula). A base guarda os conceitos em ordem de chegada. Reler um
 * conceito com o mesmo nome ATUALIZA o que já existe, em vez de
 * duplicar. A busca é por nome e por palavra (na definição e nas
 * propriedades). A persistência usa o mesmo formato [CONCEITO]
 * (ida e volta exata). Os conceitos alimentam a rede autorregressiva
 * com frases de treino geradas a partir deles (ver MODELO.md §14).
 *
 * A comparação de nomes não diferencia maiúsculas de minúsculas
 * (nem os acentos latinos, mesma regra do tokenizador, MODELO.md
 * §11.2): "Terra", "terra" e "TERRA" são o mesmo conceito.
 */
#ifndef ABR_CONCEPT_H
#define ABR_CONCEPT_H

#include <stddef.h>

#define CONCEPT_MAX_FIELD 1024  /* maior valor de campo aceito, em bytes */
#define CONCEPT_MAX_ITEMS 64    /* no máximo de propriedades/relações por conceito */

typedef struct {
    char *name;             /* nome (obrigatório) */
    char *category;         /* categoria (opcional, NULL se ausente) */
    char *definition;       /* definição (opcional, NULL se ausente) */
    char **properties;      /* lista de propriedades */
    size_t n_properties;
    size_t cap_properties;
    char **relations;       /* lista de nomes relacionados */
    size_t n_relations;
    size_t cap_relations;
} Concept;

typedef struct {
    Concept *concepts;      /* conceitos em ordem de chegada */
    size_t n_concepts;
    size_t cap_concepts;
} KnowledgeBase;

/* Inicializa uma base vazia. */
int kb_init(KnowledgeBase *kb);

/* Libera a memória da base (inclui todos os conceitos). */
void kb_free(KnowledgeBase *kb);

/* Inicializa um conceito vazio (todos os campos NULL/0). */
void concept_init(Concept *c);

/* Libera a memória de um conceito (não libera o próprio struct). */
void concept_free(Concept *c);

/* Quantos conceitos a base tem. */
size_t kb_count(const KnowledgeBase *kb);

/* Conceito por índice (NULL se inválido). */
const Concept *kb_get(const KnowledgeBase *kb, size_t idx);

/* Busca um conceito pelo nome (sem diferenciar maiúsculas/minúsculas
 * e acentos). Retorna o conceito ou NULL. */
Concept *kb_find(KnowledgeBase *kb, const char *name);

/* Adiciona um conceito à base (cópia profunda): 0 se é novo, 1 se
 * atualizou um conceito com o mesmo nome, -1 em erro (nome vazio
 * ou NULL, sem memória). Atualizar é mesclar: os campos presentes
 * no novo conceito substituem os antigos; os ausentes são mantidos
 * (reler um bloco só com Nome e Definição não apaga a categoria,
 * as propriedades nem as relações que já estavam lá). */
int kb_add(KnowledgeBase *kb, const Concept *c);

/* Extrai os conceitos de um texto no formato [CONCEITO] e os
 * adiciona/atualiza na base. Retorna quantos blocos foram
 * aproveitados (com Nome), ou -1 em erro (texto NULL). Blocos sem
 * Nome são ignorados; texto fora dos blocos é ignorado. */
int kb_parse(KnowledgeBase *kb, const char *text);

/* Carrega conceitos de um arquivo (lê o arquivo inteiro, até 1 MB).
 * Retorna quantos blocos foram aproveitados, ou -1 em erro
 * (arquivo inexistente, muito grande). */
int kb_load(KnowledgeBase *kb, const char *path);

/* Salva a base em arquivo no formato [CONCEITO] (ordem canônica
 * dos campos: Nome, Categoria, Definição, Propriedades, Relações;
 * campos vazios são omitidos). Retorna 0 ou -1. Salvar duas vezes
 * seguidas produz o mesmo texto, byte a byte. */
int kb_save(const KnowledgeBase *kb, const char *path);

/* Adiciona uma relação "de -> para" (pelo nome): 0 se é nova, 1 se
 * já existia, -1 em erro (conceito de origem inexistente, nome
 * vazio). O destino não precisa existir na base (é só um nome). */
int kb_add_relation(KnowledgeBase *kb, const char *from, const char *to);

/* Conceitos que `name` relaciona e que existem na base (em `out`,
 * até max_out). Retorna quantos encontrou. */
size_t kb_related(const KnowledgeBase *kb, const char *name,
                  const Concept **out, size_t max_out);

/* Conceitos que relacionam `name` (relação reversa: associação entre
 * conhecimentos). Retorna quantos encontrou (em `out`, até
 * max_out). */
size_t kb_related_to(const KnowledgeBase *kb, const char *name,
                     const Concept **out, size_t max_out);

/* Busca por palavra (sem diferenciar maiúsculas/minúsculas e
 * acentos): procura no nome, na definição e nas propriedades.
 * Retorna quantos conceitos bateram (em `out`, até max_out). */
size_t kb_search(const KnowledgeBase *kb, const char *word,
                 const Concept **out, size_t max_out);

/* Gera o texto de treino da base: uma frase por linha (ver
 * MODELO.md §14.5). Retorna o texto alocado (o chamador libera com
 * free) ou NULL em erro/sem conceitos. */
char *kb_training_text(const KnowledgeBase *kb);

/* Quantas frases o texto de treino teria (sem gerar o texto). */
size_t kb_training_sentence_count(const KnowledgeBase *kb);

#endif /* ABR_CONCEPT_H */

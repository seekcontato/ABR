/* harness.h — medição "forma vs significado" (entregue pela Qwen
 * em conversa do Sergio, 2026-12-14; integrada adaptando ao tree).
 * Medição pura, zero dependência: parse de sondas, dedup FNV-1a
 * contra o corpus de treino, critérios de gabarito e matriz por
 * categoria. A inferência real entra pelo glue (harness_glue.h),
 * ligado ao caminho de conversa (ment_reply) sem treino autônomo:
 * medir não pode contaminar o modelo medido. */
#ifndef ABR_AVALIACAO_HARNESS_H
#define ABR_AVALIACAO_HARNESS_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    char pergunta[512];
    char esperado[512];
    char criterio[32];   /* exata | contem | honesta | nao_conter */
    char categoria[32];  /* fato_treino | fato_fora | identidade |
                            conta | conversa */
    char preludio[1024]; /* trocas anteriores separadas por " || "
                            (sonda de referência/contexto maior);
                            vazio = sonda única */
} Sonda;

typedef enum {
    SONDA_ACERTO,
    SONDA_INVENCAO,
    SONDA_NAO_SEI,
    SONDA_VAZIA
} SondaResultado;

typedef struct {
    int acerto, invencao, nao_sei, vazia;
} SondaCelula;

/* Apara, colapsa espaço, minúscula ASCII. Acentos UTF-8 passam
 * intactos (comparação byte-exata) — limite conhecido. */
void sonda_normalizar(const char *s, char *d, size_t cap);
uint64_t sonda_fnv1a(const char *s);
int sonda_criterio_valido(const char *c);
int sonda_categoria_idx(const char *c); /* -1 desconhecida */
int sonda_eh_nao_sei(const char *resposta_normalizada);
/* Métricas de colapso (Qwen, 2026-12-14), contadas separadas:
 * tag-leak = tag de papel crua na resposta exibida (tem que ser
 * zero depois do filtro pós-geração); atratores = padrões de fuga
 * conhecidos (inflar, sopas, saudação genérica fora de contexto).
 * Entrada já normalizada (minúsculas). */
int sonda_contar_tag_leak(const char *resposta_normalizada);
int sonda_contar_atratores(const char *resposta_normalizada);
int sonda_contar_atrator_gato(const char *resposta_normalizada);
/* Classifica a resposta (já normalizada) contra o gabarito. */
SondaResultado sonda_classificar(const Sonda *s,
                                 const char *resposta_normalizada);
/* Parse de um bloco [SONDA] (texto com linhas Pergunta:/Esperado:/
 * Criterio:/Categoria:). Retorna 1 se pergunta presente. */
int sonda_parse(const char *bloco, Sonda *out);
/* Dedup: 1 se a pergunta normalizada aparece como linha do corpus
 * (prefixo de tag <|...|> removido antes de hashear, para casar
 * com o dataset v3). Corpus lido uma vez por chamada de carga. */
typedef struct SondaCorpus SondaCorpus;
SondaCorpus *sonda_corpus_carregar(const char *caminho);
int sonda_corpus_contem(SondaCorpus *c, const char *pergunta);
void sonda_corpus_liberar(SondaCorpus *c);

#endif

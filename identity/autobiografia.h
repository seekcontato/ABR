/* ABR — Artificial Brain Runtime
 * identity/autobiografia.h — Memória autobiográfica sobre o
 * hipocampo real (portado da v1.0.0 local em 2026-12-13,
 * adaptado: CEREBRO-COMPLETO.md §15)
 *
 * Na v1.0.0 local o resumo lia os episódios da memória antiga
 * ("pergunta: ...", "abr disse: ..."). Na base sincronizada a
 * fonte é o hipocampo episódico de verdade
 * (cognition/cerebro_humano.h): anel de 256 episódios
 * (fala + resposta + saliência + tick), persistido em
 * hipocampo.bin — incluindo os episódios sensoriais que a VM
 * grava ("vi vermelho" / "episodio de VISAO via plugin ...").
 * O log de conversas (data/conversas.txt) continua contando as
 * falas do Senhor, e as associações aprendidas pela VM
 * (vm-plugins.txt) podem entrar no resumo quando quem chama as
 * informa (bio_definir_vm) — o módulo não lê a VM sozinho.
 *
 * Simples e honesto: é contagem e recuperação de episódios
 * registrados, sem inventar lembranças — não é lembrança vivida.
 * O anel guarda só os 256 episódios mais recentes: o resumo diz
 * isso, em vez de fingir uma história completa.
 */
#ifndef ABR_AUTOBIOGRAFIA_H
#define ABR_AUTOBIOGRAFIA_H

#include <stddef.h>
#include "cognition/cerebro_humano.h"

#define BIO_TOP_MAX 8           /* temas mais frequentes no resumo */
#define BIO_WORD_MAX 64         /* maior palavra de tema, em bytes */
#define BIO_EP_MAX 512          /* maior episódio copiado, em bytes */
#define BIO_TEMA_MAX 64         /* maior tema perguntado, em bytes */
#define BIO_TEXTO_MAX 4096      /* maior resumo/lembrança, em bytes */
#define BIO_LEMBRA_MAX 5        /* episódios listados no "lembra de" */

/* Um tema recorrente: a palavra e quantas vezes apareceu nos
 * episódios do hipocampo. */
typedef struct {
    char word[BIO_WORD_MAX];
    size_t count;
} BioTema;

/* O resumo da história do ABR: contagens do hipocampo, primeiro
 * e último episódios (por tick, do mais antigo ao mais novo),
 * temas recorrentes, log de conversas e associações da VM. */
typedef struct {
    size_t n_episodios;         /* episódios no anel do hipocampo */
    size_t n_conversas;         /* episódios de conversa */
    size_t n_sensoriais;        /* episódios sensoriais da VM */
    double saliencia_media;     /* saliência média dos episódios */
    size_t n_turnos_log;        /* linhas "Senhor:" no log */
    int log_lido;               /* 1 = o log foi lido */
    char primeiro[BIO_EP_MAX];  /* primeiro episódio (ou vazio) */
    char ultimo[BIO_EP_MAX];    /* último episódio (ou vazio) */
    BioTema temas[BIO_TOP_MAX];
    size_t n_temas;
    size_t n_associacoes_vm;    /* associações da VM (0 = sem dado) */
    char assoc_forte_de[64];    /* associação mais forte: de */
    char assoc_forte_para[64];  /* associação mais forte: para */
    double assoc_forte_peso;    /* peso dela (0..1) */
} BioResumo;

/* Conta as falas do usuário no log de conversas (linhas que
 * começam com "Senhor:"). Retorna a contagem ou -1 (sem log ou
 * não conseguiu ler). */
int bio_contar_log(const char *log_path);

/* Resume a história a partir dos episódios REAIS do hipocampo
 * (`ch->hip`, anel de CH_MAX_EPISODIOS) e do log de conversas
 * (`log_path` pode ser NULL). Preenche `out` e retorna quantos
 * episódios há no anel. */
size_t bio_resumo(const CerebroHumano *ch, const char *log_path,
                  BioResumo *out);

/* Acrescenta ao resumo as associações aprendidas pela VM (quem
 * chama lê a VM ou o registro vm-plugins.txt): quantas são e
 * qual a mais forte (de -> para, peso). `de`/`para` podem ser
 * NULL quando não há associação. */
void bio_definir_vm(BioResumo *r, size_t n_associacoes,
                    const char *de, const char *para, double peso);

/* Escreve o resumo em português, só com contagens e episódios
 * registrados ("No meu hipocampo há N episódios...").
 * Retorna 0 ou -1 (não cabe). */
int bio_texto(const BioResumo *r, char *out, size_t out_size);

/* O que o ABR lembra sobre um tema: os episódios do hipocampo
 * cuja fala ou resposta menciona `tema` (até BIO_LEMBRA_MAX,
 * do mais antigo ao mais novo). Escreve em `out` e retorna
 * quantos episódios achou (0 = nenhum — e o texto diz isso,
 * honestamente). Retorna -1 em erro. */
int bio_lembra(const CerebroHumano *ch, const char *tema,
               char *out, size_t out_size);

/* 1 se a fala é uma pergunta sobre a própria história do ABR.
 * Retorna 2 (resumo: "o que você lembra de mim?" / "o que a
 * gente já conversou?"), 1 (tema: "o que você lembra do gato?",
 * com o tema em `tema`, até tema_size-1 bytes) ou 0 (não é).
 * A comparação não diferencia maiúsculas/minúsculas. */
int bio_eh_pergunta(const char *fala, char *tema, size_t tema_size);

#endif /* ABR_AUTOBIOGRAFIA_H */

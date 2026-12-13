/* ABR — Artificial Brain Runtime
 * identity/identity.h — Identidade persistente (PLANO.md §18.4,
 * portado da v1.0.0 local em 2026-12-13; CEREBRO-COMPLETO.md §§15 e 16)
 *
 * A identidade do ABR — nome, propósito, princípios e história
 * própria — como DADOS, não como experiência subjetiva: um
 * registro guardado em arquivo de texto simples e versionado
 * (como a memória, MODELO.md §15.9), carregado na inicialização.
 * Implementar este mecanismo não comprova consciência subjetiva
 * (a distinção do documento vale aqui, e o arquivo de identidade
 * carrega o mesmo aviso). Antes desta etapa, "quem é você?" era
 * respondido pelo corpus de conversa; agora a fonte é a
 * identidade formalizada. Ver MODELO.md §24.4.
 */
#ifndef ABR_IDENTITY_H
#define ABR_IDENTITY_H

#include <stddef.h>

/* Arquivo de identidade padrão (no diretório de trabalho). */
#define ID_PATH "identidade.txt"
/* Cabeçalho do arquivo de identidade (versionado). O formato é o
 * mesmo da v1.0.0 local ([IDENTIDADE ABR 1]): arquivo antigo
 * carrega sem migração. */
#define ID_FILE_HEADER "[IDENTIDADE ABR 1]"
/* Maior arquivo de identidade aceito, em bytes. */
#define ID_FILE_MAX_BYTES (64 * 1024)

#define ID_NAME_MAX 64          /* maior nome / criador, em bytes */
#define ID_PURPOSE_MAX 512      /* maior propósito, em bytes */
#define ID_PRINCIPLE_MAX 64     /* maior princípio, em bytes */
#define ID_MAX_PRINCIPLES 10    /* princípios do documento §16 */
#define ID_HISTORY_MAX 1024     /* maior história própria, em bytes */
#define ID_ANSWER_MAX 1024      /* maior resposta "quem é você?", em bytes */
#define ID_DESCRIBE_MAX 2048    /* maior descrição, em bytes */

/* A identidade: nome, propósito, princípios, história e quem
 * criou. Tudo texto — dados, não experiência. */
typedef struct {
    char name[ID_NAME_MAX];
    char purpose[ID_PURPOSE_MAX];
    char principles[ID_MAX_PRINCIPLES][ID_PRINCIPLE_MAX];
    size_t n_principles;
    char history[ID_HISTORY_MAX];
    char created_by[ID_NAME_MAX];
} Identity;

/* Preenche com a identidade padrão (a do documento §16: nome ABR,
 * propósito central, os 10 princípios, criado pelo Sergio). */
void id_init_default(Identity *id);

/* Salva a identidade em arquivo (formato de texto versionado, ver
 * MODELO.md §24.4). Retorna 0 ou -1. Salvar duas vezes seguidas
 * produz o mesmo texto, byte a byte. */
int id_save(const Identity *id, const char *path);

/* Carrega o que `id_save` salvou. Retorna 0 ou -1 (arquivo
 * inexistente, grande demais ou com cabeçalho inválido). Campos
 * ausentes ficam vazios (só Nome e Propósito são obrigatórios). */
int id_load(Identity *id, const char *path);

/* Carrega do arquivo quando existe e é válido; senão, usa a
 * identidade padrão. Retorna 1 (carregou do arquivo) ou 0 (usou
 * o padrão — sem arquivo ou inválido). Nunca falha. */
int id_load_or_default(Identity *id, const char *path);

/* A resposta a "quem é você?": "Eu sou o ABR, um cérebro
 * artificial criado pelo Sergio. Meu propósito é ...". Escreve
 * em `out` e retorna 0 ou -1 (não cabe). */
int id_answer(const Identity *id, char *out, size_t out_size);

/* Descreve a identidade em várias linhas (nome, criador,
 * propósito, princípios e história). Retorna 0 ou -1 (não cabe). */
int id_describe(const Identity *id, char *out, size_t out_size);

#endif /* ABR_IDENTITY_H */

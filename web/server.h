/* ABR — Artificial Brain Runtime
 * web/server.h — Interface de chat web (etapa v0.9.2)
 *
 * Um servidor HTTP mínimo em C11 (só stdlib + sockets POSIX),
 * ouvindo só em 127.0.0.1 — nunca exposto na rede. Serve a página
 * de chat (HTML/CSS/JS embutida) e o endpoint de chat
 * (POST /api/chat), que roda o mesmo caminho do `conversar`
 * (motor cognitivo + ambiente mental + geração) e devolve JSON
 * com a resposta, a confiança, o estado interno e os pensamentos.
 *
 * A lógica testável (parse da requisição, escape JSON, extração
 * da mensagem e montagem da resposta) não usa socket: ela vive
 * aqui e é testada em `tests/teste_unidade.c`. Só o `srv_servir`
 * abre socket — e é sequencial (um cliente por vez, sem threads),
 * sem HTTPS e sem autenticação: só rede local, como o `luna serve`.
 */
#ifndef ABR_WEB_SERVER_H
#define ABR_WEB_SERVER_H

#include <stddef.h>
#include "cognition/conversa.h"
#include "mental/simulation.h"

#define SRV_MAX_REQUEST 65536   /* maior requisição aceita, em bytes */
#define SRV_MAX_JSON 65536      /* maior corpo JSON da resposta, em bytes */
#define SRV_MAX_MENSAGEM 2048   /* maior mensagem do usuário, em bytes */

/* Uma requisição HTTP parseada. `body` aponta para dentro do
 * buffer original (não é cópia) e só é válido enquanto ele viver. */
typedef struct {
    char method[16];        /* "GET" ou "POST" */
    char path[256];         /* "/ " ou "/api/chat" (sem query) */
    size_t content_length;  /* 0 quando o cabeçalho não traz o tamanho */
    const char *body;       /* NULL quando não há corpo */
    size_t body_len;
} SrvRequest;

/* Faz o parse de uma requisição HTTP crua (cabeçalhos + corpo).
 * Aceita fim de linha CRLF ou LF. Retorna 0 ou -1 (vazia, sem
 * linha em branco depois dos cabeçalhos, método desconhecido,
 * caminho vazio ou Content-Length inválido). */
int srv_parse_request(const char *data, size_t len, SrvRequest *out);

/* Escapa `in` para dentro de uma string JSON: `"` -> `\"`,
 * `\` -> `\\`, quebra de linha/tab/retorno -> `\n`/`\t`/`\r`,
 * outros controles (< 0x20) -> `\u00XX`. Bytes >= 0x20 passam
 * como estão (o UTF-8 do português não é escapado). Escreve em
 * `out` (até out_size-1 bytes) e retorna 0, ou -1 se não couber. */
int srv_json_escape(const char *in, char *out, size_t out_size);

/* Extrai o valor da chave "mensagem" de um corpo JSON
 * ({"mensagem": "..."}): desfaz os escapes da string (`\"`,
 * `\\`, `\n`, `\t`, `\uXXXX`). Escreve em `out` (até
 * out_size-1 bytes) e retorna 0, ou -1 (sem a chave, string
 * malformada ou não cabe). */
int srv_extract_mensagem(const char *body, size_t len, char *out,
                         size_t out_size);

/* Monta o JSON da resposta do chat a partir do resultado do
 * `ment_reply`: a resposta final (`sim->answer`), a confiança, o
 * estado interno e os pensamentos do motor cognitivo
 * (`chat->cog.thoughts`, com tipo e confiança). Escreve em `out`
 * (até out_size-1 bytes) e retorna 0, ou -1 se não couber.
 * Formato:
 *   {"resposta":"...","confianca":0.92,"estado":"curioso",
 *    "pensamentos":[{"tipo":"fato","confianca":1.00,
 *    "texto":"..."}, ...]} */
int srv_build_chat_json(const ChatReply *chat, const MentResult *sim,
                        char *out, size_t out_size);

/* A página de chat (HTML + CSS + JS, em pt-BR). O JavaScript
 * posta em /api/chat e mostra a resposta com os pensamentos
 * recolhíveis por mensagem. Retorna um ponteiro para a string
 * estática (não liberar). */
const char *srv_chat_page(void);

/* Sobe o servidor: carrega a memória (`mem_path`), a base
 * (`kb_path`, NULL = sem base) e o modelo (`model_path`, NULL =
 * usa `conversa.bin` quando existe — igual ao `conversar`) e
 * atende em 127.0.0.1:`porta`, para sempre (sequencial, um
 * cliente por vez). Cada mensagem do chat usa e alimenta a mesma
 * memória do `conversar` (salva depois de cada resposta).
 * Retorna 0 só em erro de inicialização (socket/bind/listen ou
 * motor sem base). */
int srv_servir(int porta, const char *mem_path, const char *kb_path,
               const char *model_path);

#endif /* ABR_WEB_SERVER_H */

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
 * aqui e é testada em `tests/teste_unidade.c`.
 *
 * Fase 3 da VM: o mesmo processo hospeda a máquina virtual do
 * cérebro. Além do HTTP, ele abre o transporte de plugins
 * (vm/transporte.c) em 127.0.0.1:(porta+1) e intercala, sem
 * threads, passo do transporte + tick da VM + um cliente HTTP
 * por vez. Rotas novas: GET /cirurgia (página da cirurgia, com
 * polling) e GET /api/vm (JSON: plugins, orçamento, quarentena,
 * sinais recentes, associações, ações e estado interno). O chat
 * continua igual. Sequencial, sem streaming, sem HTTPS e sem
 * autenticação: só rede local, como o `luna serve`.
 */
#ifndef ABR_WEB_SERVER_H
#define ABR_WEB_SERVER_H

#include <stddef.h>
#include "cognition/conversa.h"
#include "mental/simulation.h"
#include "vm/transporte.h"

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

/* JSON da cirurgia (GET /api/vm): estado interno, transporte,
 * plugins (nome/porta/estado/orçamento usado e limite/
 * quarentena), sinais recentes, associações mais fortes, ações
 * (candidatos, última, histórico) — tudo escapado. `transporte`
 * pode ser NULL (VM sem socket). Retorna 0 ou -1 se não couber. */
int srv_build_vm_json(const Vm *vm, const VmTransporte *transporte,
                      int porta_plugins, char *out,
                      size_t out_size);

/* A página da cirurgia (HTML + CSS + JS, em pt-BR): busca
 * /api/vm por polling (1 s) e mostra plugins, sinais,
 * associações, ações e estado interno. String estática. */
const char *srv_cirurgia_page(void);

/* Hospedeiro do `servir` (opaco): chat + VM no mesmo processo.
 * Existe para o demo/testes rodarem o servidor de verdade em
 * portas efêmeras, um passo por vez, sem travar para sempre. */
typedef struct SrvHost SrvHost;

typedef struct {
    int porta_http;           /* 0 = efêmera */
    int porta_vm;             /* 0 = efêmera; -1 = sem socket VM */
    const char *mem_path;     /* NULL = memória só em RAM */
    const char *kb_path;      /* NULL = sem base */
    const char *model_path;   /* NULL = conversa.bin se existir */
    const char *registro_path;/* NULL = não persiste registro VM */
    const char *hipocampo_path;/* NULL = não persiste hipocampo */
    const char *nucleo_path;  /* NULL = semeia 2.000, não salva */
    const char *identidade_path; /* NULL = identidade padrão em RAM;
                                  * senão carrega identidade.txt
                                  * (formato [IDENTIDADE ABR 1]) */
    int varrer_novos;         /* 1 = varre data/novos/ ao subir */
    int silencioso;           /* 1 = sem printf de inicialização */
    int sem_modelos;          /* 1 = não carrega pensamento/cálculo/
                               * imaginação (testes determinísticos;
                               * ABR_MODELOS=0 também desliga) */
} SrvHostOpcoes;

/* Cria o hospedeiro: carrega memória/base/modelo/hipocampo/
 * registro/núcleo (quando os caminhos são dados), semeia o
 * núcleo compacto se preciso, pluga o plugin interno de
 * linguagem (ensino por co-ocorrência dos sinais sensoriais) e
 * abre HTTP + transporte VM em 127.0.0.1. NULL em erro fatal
 * (HTTP não abriu); se só o socket VM falhar, o chat sobe e a
 * página mostra a VM inativa. */
SrvHost *srv_host_criar(const SrvHostOpcoes *opcoes);
/* Um passo sequencial: coleta plugins (timeout curto), ensina
 * palavras do sinal sensorial, roda o tick da VM se houver
 * cirurgia/sinal/candidato pendente e atende no máximo um
 * cliente HTTP. Retorna 1 se atendeu HTTP, 0 se só VM/idle,
 * -1 em erro. */
int srv_host_passo(SrvHost *host, int timeout_ms);
int srv_host_porta_http(const SrvHost *host);
int srv_host_porta_vm(const SrvHost *host); /* -1 = VM sem socket */
Vm *srv_host_vm(SrvHost *host);
VmTransporte *srv_host_transporte(SrvHost *host);
/* Salva registro/hipocampo/núcleo (quando configurados), fecha
 * sockets e libera tudo. */
void srv_host_destruir(SrvHost *host);

/* A página de chat (HTML + CSS + JS, em pt-BR). O JavaScript
 * posta em /api/chat e mostra a resposta com os pensamentos
 * recolhíveis por mensagem. Retorna um ponteiro para a string
 * estática (não liberar). */
const char *srv_chat_page(void);

/* Sobe o servidor: carrega a memória (`mem_path`), a base
 * (`kb_path`, NULL = sem base) e o modelo (`model_path`, NULL =
 * usa `conversa.bin` quando existe — igual ao `conversar`) e
 * atende em 127.0.0.1:`porta`, para sempre (sequencial, um
 * cliente por vez), hospedando também a VM: plugins em
 * 127.0.0.1:(porta+1), página em /cirurgia, JSON em /api/vm.
 * Cada mensagem do chat usa e alimenta a mesma
 * memória do `conversar` (salva depois de cada resposta).
 * Retorna 0 só em erro de inicialização (socket/bind/listen ou
 * motor sem base). */
int srv_servir(int porta, const char *mem_path, const char *kb_path,
               const char *model_path);

#endif /* ABR_WEB_SERVER_H */

/* ABR — Artificial Brain Runtime
 * web/server.c — Interface de chat web (etapa v0.9.2)
 *
 * Servidor HTTP mínimo, sequencial, só em 127.0.0.1. A lógica
 * testável (parse, JSON) não usa socket; o `srv_servir` é o
 * único que abre socket — e carrega memória, base e modelo
 * igual ao `conversar` (main.c).
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include <arpa/inet.h>
#include <ctype.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "web/server.h"
#include "cognition/thinking.h"
#include "knowledge/concept.h"
#include "memory/memory.h"
#include "network/autoregressive.h"
#include "training/autonomo.h"

/* ---------------- parse da requisição ---------------- */

/* Acha o fim dos cabeçalhos ("linha em branco"): retorna o
 * deslocamento do corpo, ou -1. Aceita CRLF ou LF. */
static long fim_cabecalhos(const char *data, size_t len)
{
    size_t i;
    for (i = 0; i + 3 < len; i++) {
        if (data[i] == '\r' && data[i + 1] == '\n' &&
            data[i + 2] == '\r' && data[i + 3] == '\n')
            return (long)(i + 4);
    }
    for (i = 0; i + 1 < len; i++) {
        if (data[i] == '\n' && data[i + 1] == '\n')
            return (long)(i + 2);
    }
    return -1;
}

/* Compara sem diferenciar maiúsculas/minúsculas (só ASCII). */
static int igual_ci(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (tolower((unsigned char)a[i]) !=
            tolower((unsigned char)b[i]))
            return 0;
    }
    return 1;
}

/* Lê o Content-Length dos cabeçalhos (0 quando ausente, -1
 * quando inválido). `hdr_len` é o tamanho só dos cabeçalhos. */
static long ler_content_length(const char *data, size_t hdr_len)
{
    static const char chave[] = "content-length:";
    size_t i;
    for (i = 0; i + sizeof(chave) - 1 <= hdr_len; i++) {
        if (igual_ci(data + i, chave, sizeof(chave) - 1)) {
            const char *p = data + i + sizeof(chave) - 1;
            const char *fim = data + hdr_len;
            long v = 0;
            while (p < fim && (*p == ' ' || *p == '\t'))
                p++;
            if (p >= fim || *p < '0' || *p > '9')
                return -1;
            while (p < fim && *p >= '0' && *p <= '9') {
                v = v * 10 + (*p - '0');
                if (v > SRV_MAX_REQUEST)
                    return -1;
                p++;
            }
            return v;
        }
        /* pula para a próxima linha */
        while (i < hdr_len && data[i] != '\n')
            i++;
    }
    return 0;
}

int srv_parse_request(const char *data, size_t len, SrvRequest *out)
{
    long corpo;
    const char *linha_fim, *p, *q;
    size_t metodo_len, caminho_len;
    long cl;

    if (!data || len == 0 || !out)
        return -1;
    corpo = fim_cabecalhos(data, len);
    if (corpo < 0)
        return -1;

    /* Linha da requisição: MÉTODO ESPAÇO CAMINHO ESPAÇO VERSÃO. */
    p = data;
    q = p;
    while (q < data + len && *q != ' ' && *q != '\r' && *q != '\n')
        q++;
    metodo_len = (size_t)(q - p);
    if (metodo_len == 0 || metodo_len >= sizeof(out->method))
        return -1;
    memcpy(out->method, p, metodo_len);
    out->method[metodo_len] = '\0';
    if (strcmp(out->method, "GET") != 0 &&
        strcmp(out->method, "POST") != 0)
        return -1;
    if (q >= data + len || *q != ' ')
        return -1;
    p = q + 1;
    q = p;
    while (q < data + len && *q != ' ' && *q != '\r' && *q != '\n')
        q++;
    caminho_len = (size_t)(q - p);
    if (caminho_len == 0 || caminho_len >= sizeof(out->path))
        return -1;
    memcpy(out->path, p, caminho_len);
    out->path[caminho_len] = '\0';
    /* Tira a query (?a=b) do caminho. */
    q = strchr(out->path, '?');
    if (q)
        * (char *)q = '\0';
    if (out->path[0] != '/')
        return -1;

    /* Fim da linha da requisição. */
    linha_fim = data;
    while (linha_fim < data + len && *linha_fim != '\n')
        linha_fim++;
    if (linha_fim >= data + len)
        return -1;

    cl = ler_content_length(data, (size_t)corpo);
    if (cl < 0)
        return -1;
    out->content_length = (size_t)cl;
    out->body = data + corpo;
    out->body_len = len - (size_t)corpo;
    return 0;
}

/* ---------------- JSON: escape e string ---------------- */

int srv_json_escape(const char *in, char *out, size_t out_size)
{
    size_t o = 0;
    const unsigned char *p;
    if (!in || !out || out_size == 0)
        return -1;
    for (p = (const unsigned char *)in; *p; p++) {
        const char *esc = NULL;
        char tmp[8];
        if (*p == '"')
            esc = "\\\"";
        else if (*p == '\\')
            esc = "\\\\";
        else if (*p == '\n')
            esc = "\\n";
        else if (*p == '\r')
            esc = "\\r";
        else if (*p == '\t')
            esc = "\\t";
        else if (*p < 0x20) {
            snprintf(tmp, sizeof(tmp), "\\u%04x", *p);
            esc = tmp;
        }
        if (esc) {
            size_t n = strlen(esc);
            if (o + n + 1 > out_size)
                return -1;
            memcpy(out + o, esc, n);
            o += n;
        } else {
            if (o + 2 > out_size)
                return -1;
            out[o++] = (char)*p;
        }
    }
    out[o] = '\0';
    return 0;
}

/* Pula espaços em branco de JSON. */
static void pula_espaco(const char **pp, const char *fim)
{
    while (*pp < fim && (**pp == ' ' || **pp == '\t' ||
                        **pp == '\n' || **pp == '\r'))
        (*pp)++;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* Lê uma string JSON começando em *pp (na aspa de abertura),
 * desfaz os escapes e escreve em `out`. Avança *pp para depois
 * da aspa de fechamento. Retorna 0 ou -1. */
static int ler_string_json(const char **pp, const char *fim,
                           char *out, size_t out_size)
{
    const char *p = *pp;
    size_t o = 0;
    if (p >= fim || *p != '"')
        return -1;
    p++;
    while (p < fim && *p != '"') {
        unsigned char c = (unsigned char)*p;
        if (c == '\\') {
            p++;
            if (p >= fim)
                return -1;
            if (*p == 'n') {
                if (o + 2 > out_size) return -1;
                out[o++] = '\n'; p++;
            } else if (*p == 'r') {
                if (o + 2 > out_size) return -1;
                out[o++] = '\r'; p++;
            } else if (*p == 't') {
                if (o + 2 > out_size) return -1;
                out[o++] = '\t'; p++;
            } else if (*p == 'b') {
                if (o + 2 > out_size) return -1;
                out[o++] = '\b'; p++;
            } else if (*p == 'f') {
                if (o + 2 > out_size) return -1;
                out[o++] = '\f'; p++;
            } else if (*p == '/') {
                if (o + 2 > out_size) return -1;
                out[o++] = '/'; p++;
            } else if (*p == '\\') {
                if (o + 2 > out_size) return -1;
                out[o++] = '\\'; p++;
            } else if (*p == '"') {
                if (o + 2 > out_size) return -1;
                out[o++] = '"'; p++;
            } else if (*p == 'u') {
                unsigned cp = 0;
                int k;
                if (p + 4 >= fim)
                    return -1;
                for (k = 0; k < 4; k++) {
                    int h = hex_val(p[1 + k]);
                    if (h < 0)
                        return -1;
                    cp = cp * 16u + (unsigned)h;
                }
                if (cp >= 0xD800 && cp <= 0xDFFF)
                    return -1; /* par substituto: sem suporte */
                if (cp < 0x80) {
                    if (o + 2 > out_size) return -1;
                    out[o++] = (char)cp;
                } else if (cp < 0x800) {
                    if (o + 3 > out_size) return -1;
                    out[o++] = (char)(0xC0 | (cp >> 6));
                    out[o++] = (char)(0x80 | (cp & 0x3F));
                } else {
                    if (o + 4 > out_size) return -1;
                    out[o++] = (char)(0xE0 | (cp >> 12));
                    out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    out[o++] = (char)(0x80 | (cp & 0x3F));
                }
                p += 5;
            } else {
                return -1;
            }
        } else if (c < 0x20) {
            return -1; /* controle cru dentro da string */
        } else {
            if (o + 2 > out_size)
                return -1;
            out[o++] = (char)c;
            p++;
        }
    }
    if (p >= fim)
        return -1; /* sem aspa de fechamento */
    out[o] = '\0';
    *pp = p + 1;
    return 0;
}

int srv_extract_mensagem(const char *body, size_t len, char *out,
                         size_t out_size)
{
    const char *p, *fim;
    char chave[64];
    if (!body || len == 0 || !out || out_size == 0)
        return -1;
    p = body;
    fim = body + len;
    pula_espaco(&p, fim);
    if (p >= fim || *p != '{')
        return -1;
    p++;
    pula_espaco(&p, fim);
    if (ler_string_json(&p, fim, chave, sizeof(chave)) != 0)
        return -1;
    if (strcmp(chave, "mensagem") != 0)
        return -1;
    pula_espaco(&p, fim);
    if (p >= fim || *p != ':')
        return -1;
    p++;
    pula_espaco(&p, fim);
    return ler_string_json(&p, fim, out, out_size);
}

/* ---------------- JSON da resposta ---------------- */

/* Anexa `s` em `out` na posição *o (com limite); -1 se não couber. */
static int buf_add(char *out, size_t out_size, size_t *o, const char *s)
{
    size_t n = strlen(s);
    if (*o + n + 1 > out_size)
        return -1;
    memcpy(out + *o, s, n);
    *o += n;
    out[*o] = '\0';
    return 0;
}

/* Anexa `s` escapado para JSON. */
static int buf_add_esc(char *out, size_t out_size, size_t *o,
                       const char *s)
{
    /* Um pensamento tem no máximo 512 bytes; escapado, no pior
     * caso 6 bytes por byte (controle -> \u00XX). */
    char tmp[4096];
    if (srv_json_escape(s, tmp, sizeof(tmp)) != 0)
        return -1;
    return buf_add(out, out_size, o, tmp);
}

int srv_build_chat_json(const ChatReply *chat, const MentResult *sim,
                        char *out, size_t out_size)
{
    size_t o = 0;
    size_t i;
    char num[64];
    if (!chat || !sim || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    if (buf_add(out, out_size, &o, "{\"resposta\":\"") != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o, sim->answer) != 0)
        return -1;
    snprintf(num, sizeof(num), "\",\"confianca\":%.2f,\"estado\":\"%s\",\"pensamentos\":[",
             sim->confidence, ment_state_name(sim->state));
    if (buf_add(out, out_size, &o, num) != 0)
        return -1;
    for (i = 0; i < chat->cog.n_thoughts; i++) {
        const CogThought *t = &chat->cog.thoughts[i];
        if (i > 0 && buf_add(out, out_size, &o, ",") != 0)
            return -1;
        if (buf_add(out, out_size, &o, "{\"tipo\":\"") != 0)
            return -1;
        if (buf_add(out, out_size, &o, cog_thought_kind_name(t->kind)) != 0)
            return -1;
        snprintf(num, sizeof(num), "\",\"confianca\":%.2f,\"texto\":\"",
                 t->confidence);
        if (buf_add(out, out_size, &o, num) != 0)
            return -1;
        if (buf_add_esc(out, out_size, &o, t->text) != 0)
            return -1;
        if (buf_add(out, out_size, &o, "\"}") != 0)
            return -1;
    }
    if (buf_add(out, out_size, &o, "]}") != 0)
        return -1;
    return 0;
}

/* ---------------- página de chat ---------------- */

const char *srv_chat_page(void)
{
    /* Aspas simples nos atributos e no JS: a string C não precisa
     * de escape de aspas duplas. O JS usa textContent (nunca
     * innerHTML com texto do usuário) e os pensamentos vão num
     * <details> por mensagem. */
    return "<!DOCTYPE html>\n"
        "<html lang='pt-BR'>\n"
        "<head>\n"
        "<meta charset='utf-8'>\n"
        "<meta name='viewport' content='width=device-width, initial-scale=1'>\n"
        "<title>ABR — conversar com o Senhor</title>\n"
        "<style>\n"
        "body{font-family:sans-serif;margin:0 auto;max-width:640px;padding:12px;background:#f7f5ef;color:#222}\n"
        "h1{font-size:20px;margin-bottom:4px}\n"
        "p{color:#555;font-size:14px}\n"
        "#log{border:1px solid #ccc;background:#fff;border-radius:8px;padding:10px;min-height:200px;margin-bottom:10px}\n"
        ".msg{margin:8px 0}\n"
        ".voce{color:#555}\n"
        ".abr{font-weight:bold}\n"
        "details{font-size:13px;color:#555;margin-top:4px;font-weight:normal}\n"
        ".pensamento{margin:2px 0}\n"
        "form{display:flex;gap:8px}\n"
        "input{flex:1;font-size:16px;padding:8px;border:1px solid #ccc;border-radius:8px}\n"
        "button{font-size:16px;padding:8px 14px;border-radius:8px;border:1px solid #888;background:#e8e2d4}\n"
        "</style>\n"
        "</head>\n"
        "<body>\n"
        "<h1>ABR — conversar com o Senhor</h1>\n"
        "<p>Rodando localmente neste aparelho. Toque em 'pensamentos' para ver o que o ABR pensou antes de responder.</p>\n"
        "<div id='log'></div>\n"
        "<form id='f'><input id='m' autocomplete='off' placeholder='Digite aqui, Senhor...' autofocus><button>Enviar</button></form>\n"
        "<script>\n"
        "var log=document.getElementById('log');\n"
        "function addMsg(cls,txt){var d=document.createElement('div');d.className='msg '+cls;var b=document.createElement('div');b.textContent=txt;d.appendChild(b);log.appendChild(d);log.scrollTop=log.scrollHeight;return d;}\n"
        "document.getElementById('f').addEventListener('submit',function(e){\n"
        " e.preventDefault();\n"
        " var inp=document.getElementById('m');var txt=inp.value.trim();if(!txt)return;inp.value='';\n"
        " addMsg('voce','Senhor: '+txt);\n"
        " var esp=addMsg('abr','ABR: pensando...');\n"
        " fetch('/api/chat',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({mensagem:txt})})\n"
        " .then(function(r){return r.json();})\n"
        " .then(function(j){\n"
        "  esp.textContent='ABR: '+j.resposta;\n"
        "  var det=document.createElement('details');var sum=document.createElement('summary');\n"
        "  sum.textContent='pensamentos — estado '+j.estado+', confiança '+j.confianca.toFixed(2);\n"
        "  det.appendChild(sum);\n"
        "  j.pensamentos.forEach(function(p){var d=document.createElement('div');d.className='pensamento';d.textContent='['+p.tipo+' '+p.confianca.toFixed(2)+'] '+p.texto;det.appendChild(d);});\n"
        "  esp.appendChild(det);log.scrollTop=log.scrollHeight;\n"
        " })\n"
        " .catch(function(){esp.textContent='ABR: não consegui responder, Senhor.';});\n"
        "});\n"
        "</script>\n"
        "</body>\n"
        "</html>\n";
}

/* ---------------- socket ---------------- */

static int send_all(int fd, const char *buf, size_t len)
{
    size_t enviado = 0;
    while (enviado < len) {
        ssize_t n = send(fd, buf + enviado, len - enviado, MSG_NOSIGNAL);
        if (n <= 0)
            return -1;
        enviado += (size_t)n;
    }
    return 0;
}

static int send_resposta(int fd, int status, const char *status_texto,
                         const char *tipo, const char *corpo,
                         size_t corpo_len)
{
    char cab[512];
    int n = snprintf(cab, sizeof(cab),
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: %s\r\n"
                     "Content-Length: %zu\r\n"
                     "Connection: close\r\n\r\n",
                     status, status_texto, tipo, corpo_len);
    if (n < 0 || (size_t)n >= sizeof(cab))
        return -1;
    if (send_all(fd, cab, (size_t)n) != 0)
        return -1;
    if (corpo_len > 0 && send_all(fd, corpo, corpo_len) != 0)
        return -1;
    return 0;
}

static int send_json_erro(int fd, int status, const char *status_texto,
                          const char *erro)
{
    char corpo[512];
    snprintf(corpo, sizeof(corpo), "{\"erro\":\"%s\"}", erro);
    return send_resposta(fd, status, status_texto,
                         "application/json; charset=utf-8",
                         corpo, strlen(corpo));
}

/* Lê a requisição inteira: até o fim dos cabeçalhos e, se houver
 * Content-Length, até completar o corpo. Retorna os bytes lidos
 * ou -1 (erro, cliente fechou antes ou requisição maior que o
 * limite). */
static long ler_requisicao(int fd, char *buf, size_t cap)
{
    size_t n = 0;
    while (n < cap) {
        ssize_t r = recv(fd, buf + n, cap - n, 0);
        long fim, cl;
        if (r < 0)
            return -1;
        if (r == 0)
            break; /* cliente fechou */
        n += (size_t)r;
        fim = fim_cabecalhos(buf, n);
        if (fim < 0)
            continue; /* cabeçalhos ainda incompletos */
        cl = ler_content_length(buf, (size_t)fim);
        if (cl < 0)
            return -1;
        if (n >= (size_t)fim + (size_t)cl)
            break; /* corpo completo */
    }
    return (long)n;
}

/* Corta espaços em branco nas pontas (no lugar). */
static void aparar(char *s)
{
    size_t n = strlen(s);
    size_t ini = 0, fim = n;
    while (ini < n && isspace((unsigned char)s[ini]))
        ini++;
    while (fim > ini && isspace((unsigned char)s[fim - 1]))
        fim--;
    if (ini > 0)
        memmove(s, s + ini, fim - ini);
    s[fim - ini] = '\0';
}

static void atender_cliente(int fd, CogEngine *eng, Memory *mem,
                            const char *mem_path, AutoAprendiz *ap,
                            AutoregressiveNet *net, Vocabulary *v,
                            const char *model_path)
{
    char *buf = malloc(SRV_MAX_REQUEST);
    char *json = malloc(SRV_MAX_JSON);
    SrvRequest req;
    long n;
    if (!buf || !json) {
        free(buf);
        free(json);
        close(fd);
        return;
    }
    n = ler_requisicao(fd, buf, SRV_MAX_REQUEST);
    if (n <= 0) {
        free(buf);
        free(json);
        close(fd);
        return;
    }
    if (srv_parse_request(buf, (size_t)n, &req) != 0) {
        send_json_erro(fd, 400, "Bad Request", "requisição inválida");
        free(buf);
        free(json);
        close(fd);
        return;
    }
    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/") == 0) {
        const char *pagina = srv_chat_page();
        send_resposta(fd, 200, "OK", "text/html; charset=utf-8",
                      pagina, strlen(pagina));
    } else if (strcmp(req.method, "POST") == 0 &&
               strcmp(req.path, "/api/chat") == 0) {
        char msg[SRV_MAX_MENSAGEM];
        ChatReply chat;
        MentResult sim;
        if (!req.body ||
            srv_extract_mensagem(req.body, req.body_len, msg,
                                 sizeof(msg)) != 0) {
            send_json_erro(fd, 400, "Bad Request", "mensagem inválida");
        } else {
            aparar(msg);
            if (msg[0] == '\0') {
                send_json_erro(fd, 400, "Bad Request",
                               "mensagem vazia");
            } else if (ment_reply(eng, msg, &chat, &sim) != 0) {
                send_json_erro(fd, 500, "Internal Server Error",
                               "não consegui responder");
            } else if (srv_build_chat_json(&chat, &sim, json,
                                           SRV_MAX_JSON) != 0) {
                send_json_erro(fd, 500, "Internal Server Error",
                               "resposta grande demais");
            } else {
                send_resposta(fd, 200, "OK",
                              "application/json; charset=utf-8",
                              json, strlen(json));
                /* A conversa pelo navegador usa e alimenta a
                 * mesma memória do `conversar`: salva a cada
                 * resposta, para não perder nada se o servidor
                 * parar. */
                if (mem_path && mem_save(mem, mem_path) != 0)
                    printf("aviso: nao consegui salvar a memória em '%s'\n",
                           mem_path);
                /* Treino autônomo (v0.9.3): depois de responder —
                 * a resposta já foi enviada, o treino não a atrasa.
                 * A troca pendente só é treinada se esta mensagem
                 * não a corrige. */
                if (ap)
                    auto_troca(ap, net, v, "data/conversas.txt",
                               model_path, msg, sim.answer);
            }
        }
    } else {
        send_json_erro(fd, 404, "Not Found", "não encontrado");
    }
    free(buf);
    free(json);
    close(fd);
}

int srv_servir(int porta, const char *mem_path, const char *kb_path,
               const char *model_path)
{
    Memory m;
    KnowledgeBase kb;
    CogEngine eng;
    Vocabulary v;
    AutoregressiveNet net;
    AutoAprendiz ap;
    int has_net = 0;
    int srv, opt = 1;
    struct sockaddr_in addr;

    mem_init(&m);
    if (mem_path && mem_load(&m, mem_path) == 0)
        printf("memória carregada de '%s' (longo prazo: %d, episódios: %d).\n",
               mem_path, (int)mem_count(&m, MEM_LONGO_PRAZO),
               (int)mem_count(&m, MEM_EPISODICA));
    kb_init(&kb);
    if (kb_path && kb_load(&kb, kb_path) >= 0) {
        int n_imp = mem_import_kb(&m, &kb);
        if (n_imp > 0)
            printf("%d conceito(s) de '%s' no longo prazo.\n",
                   n_imp, kb_path);
    }
    /* Sem modelo passado, usa conversa.bin quando existe — igual
     * ao `conversar`. */
    if (!model_path) {
        FILE *f = fopen("conversa.bin", "rb");
        if (f) {
            fclose(f);
            model_path = "conversa.bin";
        }
    }
    if (model_path) {
        int ok = 0;
        if (vocab_init(&v, 0) == 0) {
            if (ar_init(&net, 0, 0, 0) == 0) {
                if (ar_load(&net, &v, model_path) == 0)
                    ok = 1;
                else
                    ar_free(&net);
            }
            if (!ok)
                vocab_free(&v);
        }
        if (ok) {
            has_net = 1;
            printf("modelo de conversa: '%s' (vocabulário: %d palavra(s)).\n",
                   model_path, (int)vocab_size(&v));
        } else {
            printf("aviso: nao consegui carregar o modelo '%s' — respostas só com fatos.\n",
                   model_path);
        }
    } else {
        printf("sem modelo de conversa — respostas só com fatos (treine um: abr treinar data/conversa-treino.txt 500 conversa.bin).\n");
    }
    /* Treino autônomo (v0.9.3): ao iniciar, varre data/novos/ por
     * .txt novos e treina cada um (os processados vão para
     * data/novos/treinados/). Sem pasta ou sem arquivo, nada
     * acontece. */
    auto_init(&ap);
    if (has_net) {
        AutoObsResultado obs;
        int n_obs = auto_observar_pasta("data/novos", &net, &v,
                                        model_path,
                                        AUTO_OBSERVAR_EPOCAS, &obs);
        if (n_obs > 0)
            printf("observar: 'data/novos': %d arquivo(s) — %d treinado(s), %d já treinado(s), %d erro(s), %d ignorado(s).\n",
                   obs.total, obs.treinados, obs.duplicados,
                   obs.erros, obs.ignorados);
    }
    if (cog_init(&eng, &kb, &m,
                 has_net ? &net : NULL,
                 has_net ? &v : NULL) != 0) {
        printf("erro: nao consegui criar o motor cognitivo\n");
        if (has_net) {
            ar_free(&net);
            vocab_free(&v);
        }
        mem_free(&m);
        kb_free(&kb);
        return 1;
    }
    mem_set_context(&m, "conversa com o usuário");

    srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        printf("erro: nao consegui criar o socket\n");
        goto falha;
    }
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)porta);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* só local */
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        printf("erro: nao consegui ouvir na porta %d (já em uso?)\n",
               porta);
        close(srv);
        goto falha;
    }
    if (listen(srv, 8) != 0) {
        printf("erro: nao consegui escutar na porta %d\n", porta);
        close(srv);
        goto falha;
    }
    printf("ABR — servir em http://127.0.0.1:%d (só local; Ctrl+C para parar)\n",
           porta);
    fflush(stdout);
    for (;;) {
        int fd = accept(srv, NULL, NULL);
        if (fd < 0)
            continue;
        atender_cliente(fd, &eng, &m, mem_path, &ap,
                        has_net ? &net : NULL,
                        has_net ? &v : NULL,
                        has_net ? model_path : NULL);
    }
    /* Nunca chega aqui (só com Ctrl+C); o SO fecha o socket. */
    return 0;

falha:
    if (has_net) {
        ar_free(&net);
        vocab_free(&v);
    }
    mem_free(&m);
    kb_free(&kb);
    return 1;
}

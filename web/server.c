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
#include <errno.h>
#include <limits.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "web/server.h"
#include "cognition/modelos_ligacao.h"
#include "cognition/thinking.h"
#include "knowledge/concept.h"
#include "memory/memory.h"
#include "network/autoregressive.h"
#include "training/autonomo.h"
#include "training/continuous.h"
#include "core/nucleo_memoria.h"
#include "core/cerebro_geracao.h"
#include "identity/identity.h"
#include "identity/autobiografia.h"

#define SRV_REQUEST_TIMEOUT_MS 2000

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
    char num[192];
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
    if (buf_add(out, out_size, &o, "],\"pensamento\":\"") != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o, chat->pensamento) != 0)
        return -1;
    /* Quatro modelos pequenos no turno: sinal do pensamento
     * (ou fallback honesto), veredito do cálculo e a grade da
     * imaginação quando a rota disparou. */
    snprintf(num, sizeof(num),
             "\",\"pensamento_modelo\":{\"disponivel\":%s,\"rota\":\"",
             chat->pensamento_disponivel ? "true" : "false");
    if (buf_add(out, out_size, &o, num) != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o,
                    chat->pensamento_rota[0]
                        ? chat->pensamento_rota : "desconhecida") != 0)
        return -1;
    if (buf_add(out, out_size, &o, "\",\"estilo\":\"") != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o,
                    chat->pensamento_estilo[0]
                        ? chat->pensamento_estilo : "normal") != 0)
        return -1;
    if (buf_add(out, out_size, &o, "\",\"plano\":\"") != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o, chat->pensamento_plano) != 0)
        return -1;
    {
        const char *veredito = "sem_conferencia";
        if (chat->calculo_conferiu) {
            switch ((McVeredito)chat->calculo_veredito) {
            case MC_VEREDITO_CONFERE: veredito = "confere"; break;
            case MC_VEREDITO_CORRIGE: veredito = "corrige"; break;
            case MC_VEREDITO_NAO_SEI: veredito = "nao_sei"; break;
            case MC_VEREDITO_SEM_CONTA: veredito = "sem_conta"; break;
            }
        }
        snprintf(num, sizeof(num),
                 "\"},\"calculo\":{\"conferiu\":%s,\"veredito\":\"%s\","
                 "\"corrigiu\":%s,\"rejeitou\":%s,\"explicacao\":\"",
                 chat->calculo_conferiu ? "true" : "false", veredito,
                 chat->calculo_corrigiu ? "true" : "false",
                 chat->calculo_rejeitou ? "true" : "false");
    }
    if (buf_add(out, out_size, &o, num) != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o,
                    chat->calculo_explicacao) != 0)
        return -1;
    snprintf(num, sizeof(num),
             "\"},\"imaginacao\":{\"gerou\":%s,\"desconhecido\":%s,"
             "\"conceitos\":\"",
             chat->imaginacao_gerou ? "true" : "false",
             chat->imaginacao_desconhecido ? "true" : "false");
    if (buf_add(out, out_size, &o, num) != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o,
                    chat->imaginacao_conceitos) != 0)
        return -1;
    if (buf_add(out, out_size, &o, "\",\"aviso\":\"") != 0)
        return -1;
    if (buf_add_esc(out, out_size, &o, chat->imaginacao_aviso) != 0)
        return -1;
    if (buf_add(out, out_size, &o, "\",\"grade\":\"") != 0)
        return -1;
    if (chat->imaginacao_gerou) {
        char grade[IMAG_GRADE * (IMAG_GRADE + 1) + 1];
        if (modelos_grade_ascii(chat->imaginacao_grade, grade,
                                sizeof(grade)) == 0 &&
            buf_add_esc(out, out_size, &o, grade) != 0)
            return -1;
    }
    /* Sono automático do host neste turno + energia atual:
     * visível no JSON (a página mostra), nunca texto da
     * resposta. */
    snprintf(num, sizeof(num),
             "\"},\"sono_automatico\":{\"dormiu\":%s,"
             "\"energia_antes\":%.3f,\"necessidade_antes\":%.3f,"
             "\"replay\":%d},\"energia\":%.3f}",
             chat->sono_automatico ? "true" : "false",
             chat->sono_energia_antes,
             chat->sono_necessidade_antes, chat->sono_replay,
             chat->energia);
    if (buf_add(out, out_size, &o, num) != 0)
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
        "<p>Rodando localmente neste aparelho. Toque em 'pensamentos' para ver o que o ABR pensou antes de responder. <a href='/cirurgia'>Ver a cirurgia da VM</a></p>\n"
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
        "  if(j.pensamento_modelo){var d2=document.createElement('div');d2.className='pensamento';d2.textContent=j.pensamento_modelo.disponivel?('pensamento (modelo): rota '+j.pensamento_modelo.rota+' · estilo '+j.pensamento_modelo.estilo+' · plano: '+j.pensamento_modelo.plano):('pensamento (modelo): desligado — '+j.pensamento_modelo.plano);det.appendChild(d2);}\n"
        "  if(j.calculo&&((j.calculo.conferiu&&j.calculo.veredito!=='sem_conta')||j.calculo.corrigiu||j.calculo.rejeitou)){var d3=document.createElement('div');d3.className='pensamento';d3.textContent='cálculo: '+j.calculo.explicacao;det.appendChild(d3);}\n"
        "  if(j.sono_automatico&&j.sono_automatico.dormiu){var d6=document.createElement('div');d6.className='pensamento';d6.textContent='sono automático: energia '+j.sono_automatico.energia_antes.toFixed(2)+', necessidade '+j.sono_automatico.necessidade_antes.toFixed(2)+' — dormiu antes de responder (replay de '+j.sono_automatico.replay+' episódio(s)), energia agora '+j.energia.toFixed(2);det.appendChild(d6);}\n"
        "  if(j.imaginacao&&j.imaginacao.gerou){var d4=document.createElement('div');d4.className='pensamento';d4.textContent='imaginação: '+j.imaginacao.conceitos+' (grade salva em imaginacao.txt)';det.appendChild(d4);var pre=document.createElement('pre');pre.textContent=j.imaginacao.grade;det.appendChild(pre);}else if(j.imaginacao&&j.imaginacao.aviso){var d5=document.createElement('div');d5.className='pensamento';d5.textContent='imaginação: '+j.imaginacao.aviso;det.appendChild(d5);}\n"
        "  esp.appendChild(det);log.scrollTop=log.scrollHeight;\n"
        " })\n"
        " .catch(function(){esp.textContent='ABR: não consegui responder, Senhor.';});\n"
        "});\n"
        "</script>\n"
        "</body>\n"
        "</html>\n";
}

/* ---------------- JSON da cirurgia (GET /api/vm) ---------------- */

static int buf_add_num(char *out, size_t out_size, size_t *o,
                       const char *fmt, double v)
{
    char num[96];
    snprintf(num, sizeof(num), fmt, v);
    return buf_add(out, out_size, o, num);
}

int srv_build_vm_json(const Vm *vm, const VmTransporte *transporte,
                      int porta_plugins, char *out,
                      size_t out_size)
{
    size_t o = 0;
    char num[256];
    VmEstado e;
    int i, primeiro;

    if (!vm || !out || out_size == 0)
        return -1;
    out[0] = '\0';
    vm_estado_geral(vm, &e);
    snprintf(num, sizeof(num),
             "{\"tick\":%llu,\"plugins_ativos\":%d,"
             "\"estado\":{\"dopamina\":%.3f,\"acetilcolina\":%.3f,"
             "\"noradrenalina\":%.3f,\"serotonina\":%.3f,"
             "\"saliencia\":%.3f,\"energia\":%.3f,\"sono\":%.3f,"
             "\"talamo_limite\":%d,\"ram_bytes\":%zu,"
             "\"ram_max_bytes\":%zu},",
             (unsigned long long)e.tick, e.plugins_ativos,
             e.dopamina, e.acetilcolina, e.noradrenalina,
             e.serotonina, e.saliencia, e.energia,
             e.necessidade_sono, e.talamo_limite,
             e.ram_bytes, e.ram_max_bytes);
    if (buf_add(out, out_size, &o, num) != 0)
        return -1;

    /* Transporte de plugins. */
    if (transporte && transporte->listen_fd >= 0)
        snprintf(num, sizeof(num),
                 "\"transporte\":{\"ativo\":true,"
                 "\"porta_plugins\":%d,\"conexoes\":%d,"
                 "\"conexoes_total\":%llu,\"plugins_plugados\":%llu,"
                 "\"sinais_aceitos\":%llu,\"sinais_recusados\":%llu,"
                 "\"candidatos_aceitos\":%llu,"
                 "\"candidatos_recusados\":%llu,\"recompensas\":%llu,"
                 "\"linhas_malformadas\":%llu,"
                 "\"desplugues_automaticos\":%llu},",
                 porta_plugins,
                 vmt_conexoes_ativas(transporte),
                 (unsigned long long)transporte->conexoes_total,
                 (unsigned long long)transporte->plugins_plugados,
                 (unsigned long long)transporte->sinais_aceitos,
                 (unsigned long long)transporte->sinais_recusados,
                 (unsigned long long)transporte->candidatos_aceitos,
                 (unsigned long long)
                     transporte->candidatos_recusados,
                 (unsigned long long)transporte->recompensas,
                 (unsigned long long)transporte->linhas_malformadas,
                 (unsigned long long)
                     transporte->desplugues_automaticos);
    else
        snprintf(num, sizeof(num),
                 "\"transporte\":{\"ativo\":false,"
                 "\"porta_plugins\":%d},", porta_plugins);
    if (buf_add(out, out_size, &o, num) != 0)
        return -1;

    /* Plugins registrados (inclusive desplugados/quarentena). */
    if (buf_add(out, out_size, &o, "\"plugins\":[") != 0)
        return -1;
    primeiro = 1;
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        const VmPlugin *pl = &vm->plugins[i];
        if (!pl->usado)
            continue;
        if (!primeiro && buf_add(out, out_size, &o, ",") != 0)
            return -1;
        primeiro = 0;
        snprintf(num, sizeof(num), "{\"id\":%d,\"nome\":\"", pl->id);
        if (buf_add(out, out_size, &o, num) != 0 ||
            buf_add_esc(out, out_size, &o, pl->nome) != 0 ||
            buf_add(out, out_size, &o, "\",\"versao\":\"") != 0 ||
            buf_add_esc(out, out_size, &o, pl->versao) != 0)
            return -1;
        snprintf(num, sizeof(num),
                 "\",\"porta\":\"%s\",\"estado\":\"%s\","
                 "\"quarentena\":%s,"
                 "\"orcamento\":{\"sinais_usados_ultimo_tick\":%d,"
                 "\"sinais_limite\":%d,\"features_limite\":%d,"
                 "\"ms_limite\":%d},\"sinais_aceitos\":%llu,"
                 "\"sinais_descartados\":%llu,"
                 "\"candidatos_aceitos\":%llu,\"violacoes\":%llu}",
                 vm_porta_nome(pl->porta),
                 vm_plugin_estado_nome(pl->estado),
                 pl->estado == VM_PLUGIN_QUARENTENA
                     ? "true" : "false",
                 pl->sinais_ultimo_tick,
                 pl->orcamento.sinais_por_tick,
                 pl->orcamento.features_por_sinal,
                 pl->orcamento.ms_por_tick,
                 (unsigned long long)pl->sinais_aceitos,
                 (unsigned long long)pl->sinais_descartados,
                 (unsigned long long)pl->candidatos_aceitos,
                 (unsigned long long)pl->violacoes);
        if (buf_add(out, out_size, &o, num) != 0)
            return -1;
    }
    if (buf_add(out, out_size, &o, "],\"sinais_recentes\":[") != 0)
        return -1;

    /* Sinais recentes, do mais novo para o mais velho. */
    {
        size_t k;
        int mostrados = 0;
        for (k = 0; k < vm->n_recentes && mostrados < 16; k++) {
            size_t idx = (vm->proximo_recente +
                          VM_MAX_SINAIS_RECENTES - 1 - k) %
                         VM_MAX_SINAIS_RECENTES;
            const VmSinalRecente *rec = &vm->recentes[idx];
            int f;
            if (mostrados > 0 &&
                buf_add(out, out_size, &o, ",") != 0)
                return -1;
            mostrados++;
            if (buf_add(out, out_size, &o,
                        "{\"plugin\":\"") != 0 ||
                buf_add_esc(out, out_size, &o, rec->plugin) != 0)
                return -1;
            snprintf(num, sizeof(num),
                     "\",\"porta\":\"%s\",\"tick\":%llu,"
                     "\"saliencia\":%.3f,\"caracteristicas\":[",
                     vm_porta_nome(rec->porta),
                     (unsigned long long)rec->tick,
                     rec->saliencia);
            if (buf_add(out, out_size, &o, num) != 0)
                return -1;
            for (f = 0; f < rec->n_features; f++) {
                if (f > 0 && buf_add(out, out_size, &o, ",") != 0)
                    return -1;
                if (buf_add(out, out_size, &o,
                            "{\"nome\":\"") != 0 ||
                    buf_add_esc(out, out_size, &o,
                                rec->features[f].nome) != 0 ||
                    buf_add_num(out, out_size, &o,
                                "\",\"intensidade\":%.3f}",
                                rec->features[f].intensidade) != 0)
                    return -1;
            }
            if (buf_add(out, out_size, &o, "]}") != 0)
                return -1;
        }
    }
    if (buf_add(out, out_size, &o, "],\"associacoes\":[") != 0)
        return -1;

    /* Associações mais fortes (top 64; total vai ao lado). */
    {
        int idx[VM_MAX_ASSOC];
        int n = 0, j, mostradas;
        for (i = 0; i < VM_MAX_ASSOC; i++)
            if (vm->assoc[i].usado)
                idx[n++] = i;
        for (i = 0; i < n; i++) {
            int melhor = i;
            for (j = i + 1; j < n; j++)
                if (vm->assoc[idx[j]].peso >
                    vm->assoc[idx[melhor]].peso)
                    melhor = j;
            if (melhor != i) {
                int t = idx[i];
                idx[i] = idx[melhor];
                idx[melhor] = t;
            }
        }
        mostradas = n > 64 ? 64 : n;
        for (i = 0; i < mostradas; i++) {
            const VmAssociacao *a = &vm->assoc[idx[i]];
            if (i > 0 && buf_add(out, out_size, &o, ",") != 0)
                return -1;
            if (buf_add(out, out_size, &o, "{\"de\":\"") != 0 ||
                buf_add_esc(out, out_size, &o,
                            vm->mapa[a->de].nome) != 0 ||
                buf_add(out, out_size, &o, "\",\"para\":\"") != 0 ||
                buf_add_esc(out, out_size, &o,
                            vm->mapa[a->para].nome) != 0)
                return -1;
            snprintf(num, sizeof(num),
                     "\",\"peso\":%.3f,\"usos\":%llu}",
                     a->peso, (unsigned long long)a->usos);
            if (buf_add(out, out_size, &o, num) != 0)
                return -1;
        }
        snprintf(num, sizeof(num),
                 "],\"associacoes_total\":%d,\"acoes\":{"
                 "\"candidatos_total\":%llu,\"selecoes_total\":%llu,"
                 "\"recompensas_total\":%llu,\"fila\":%zu,"
                 "\"candidatos\":[",
                 n,
                 (unsigned long long)vm->candidatos_total,
                 (unsigned long long)vm->selecoes_total,
                 (unsigned long long)vm->recompensas_total,
                 vm->n_acoes);
        if (buf_add(out, out_size, &o, num) != 0)
            return -1;
    }
    primeiro = 1;
    for (i = 0; i < VM_MAX_CANDIDATOS_ACAO; i++) {
        const VmAcaoCandidata *c = &vm->candidatos[i];
        if (!c->usado)
            continue;
        if (!primeiro && buf_add(out, out_size, &o, ",") != 0)
            return -1;
        primeiro = 0;
        if (buf_add(out, out_size, &o, "{\"contexto\":\"") != 0 ||
            buf_add_esc(out, out_size, &o, c->contexto) != 0 ||
            buf_add(out, out_size, &o, "\",\"acao\":\"") != 0 ||
            buf_add_esc(out, out_size, &o, c->acao) != 0)
            return -1;
        snprintf(num, sizeof(num),
                 "\",\"impulso\":%.3f,\"valor_ganglios\":%.3f,"
                 "\"origem\":%d}",
                 c->impulso,
                 vm_valor_acao(vm, c->contexto, c->acao),
                 c->origem);
        if (buf_add(out, out_size, &o, num) != 0)
            return -1;
    }
    if (buf_add(out, out_size, &o, "],\"ultima\":") != 0)
        return -1;
    if (vm->tem_ultima_acao) {
        const VmAcaoSelecionada *u = &vm->ultima_acao;
        if (buf_add(out, out_size, &o, "{\"contexto\":\"") != 0 ||
            buf_add_esc(out, out_size, &o, u->contexto) != 0 ||
            buf_add(out, out_size, &o, "\",\"acao\":\"") != 0 ||
            buf_add_esc(out, out_size, &o, u->acao) != 0)
            return -1;
        snprintf(num, sizeof(num),
                 "\",\"impulso\":%.3f,\"valor_ganglios\":%.3f,"
                 "\"bonus_associacao\":%.3f,\"nota\":%.3f,"
                 "\"tick\":%llu,\"recompensada\":%s,"
                 "\"recompensa\":%.3f}",
                 u->impulso, u->valor_ganglios,
                 u->bonus_associacao, u->nota,
                 (unsigned long long)u->tick,
                 u->recompensada ? "true" : "false",
                 u->recompensa);
        if (buf_add(out, out_size, &o, num) != 0)
            return -1;
    } else if (buf_add(out, out_size, &o, "null") != 0) {
        return -1;
    }
    if (buf_add(out, out_size, &o, ",\"historico\":[") != 0)
        return -1;
    {
        size_t k;
        int mostrados = 0;
        for (k = 0; k < vm->n_historico_acoes &&
                    mostrados < 16; k++) {
            size_t idx = (vm->proximo_historico_acao +
                          VM_MAX_HISTORICO_ACOES - 1 - k) %
                         VM_MAX_HISTORICO_ACOES;
            const VmAcaoSelecionada *h =
                &vm->historico_acoes[idx];
            if (mostrados > 0 &&
                buf_add(out, out_size, &o, ",") != 0)
                return -1;
            mostrados++;
            if (buf_add(out, out_size, &o,
                        "{\"contexto\":\"") != 0 ||
                buf_add_esc(out, out_size, &o, h->contexto) != 0 ||
                buf_add(out, out_size, &o, "\",\"acao\":\"") != 0 ||
                buf_add_esc(out, out_size, &o, h->acao) != 0)
                return -1;
            snprintf(num, sizeof(num),
                     "\",\"nota\":%.3f,\"valor_ganglios\":%.3f,"
                     "\"tick\":%llu,\"recompensada\":%s,"
                     "\"recompensa\":%.3f}",
                     h->nota, h->valor_ganglios,
                     (unsigned long long)h->tick,
                     h->recompensada ? "true" : "false",
                     h->recompensa);
            if (buf_add(out, out_size, &o, num) != 0)
                return -1;
        }
    }
    if (buf_add(out, out_size, &o, "]}}") != 0)
        return -1;
    return 0;
}

/* ---------------- página da cirurgia ---------------- */

const char *srv_cirurgia_page(void)
{
    /* Polling simples (1 s): o servidor é sequencial, sem
     * streaming. Tudo via textContent — nome de plugin e
     * característica são texto, nunca HTML. */
    return "<!DOCTYPE html>\n"
        "<html lang='pt-BR'>\n"
        "<head>\n"
        "<meta charset='utf-8'>\n"
        "<meta name='viewport' content='width=device-width, initial-scale=1'>\n"
        "<title>ABR — cirurgia da VM</title>\n"
        "<style>\n"
        "body{font-family:sans-serif;margin:0 auto;max-width:760px;padding:12px;background:#f7f5ef;color:#222}\n"
        "h1{font-size:20px;margin-bottom:4px}h2{font-size:16px;margin:16px 0 6px}\n"
        "p{color:#555;font-size:14px}.cartao{border:1px solid #ccc;background:#fff;border-radius:8px;padding:10px;margin-bottom:10px}\n"
        ".linha{margin:4px 0;font-size:14px}.fraco{color:#555}.alerta{color:#a00;font-weight:bold}\n"
        "code{background:#eee;padding:1px 4px;border-radius:4px}\n"
        "</style>\n"
        "</head>\n"
        "<body>\n"
        "<h1>ABR — cirurgia da VM</h1>\n"
        "<p>Plugins plugados no cérebro, sinais recentes, associações, ações dos gânglios da base e estado interno. Atualiza sozinho a cada segundo (polling; servidor sequencial, sem streaming). <a href='/'>Voltar ao chat</a></p>\n"
        "<div class='cartao'><h2>Estado interno</h2><div id='estado'>carregando...</div></div>\n"
        "<div class='cartao'><h2>Plugins</h2><div id='plugins'></div></div>\n"
        "<div class='cartao'><h2>Sinais recentes</h2><div id='sinais'></div></div>\n"
        "<div class='cartao'><h2>Associações aprendidas</h2><div id='assoc'></div></div>\n"
        "<div class='cartao'><h2>Ações (gânglios da base)</h2><div id='acoes'></div></div>\n"
        "<script>\n"
        "function linha(pai,txt,cls){var d=document.createElement('div');d.className='linha '+(cls||'');d.textContent=txt;pai.appendChild(d);}\n"
        "function limpar(id){var e=document.getElementById(id);e.textContent='';return e;}\n"
        "function fmt(x){return Number(x).toFixed(2).replace('.',',');}\n"
        "function atualizar(){\n"
        " fetch('/api/vm').then(function(r){return r.json();}).then(function(j){\n"
        "  var e=limpar('estado');\n"
        "  linha(e,'tick '+j.tick+' · plugins ativos '+j.plugins_ativos+' · transporte '+(j.transporte.ativo?('ouvindo plugins em 127.0.0.1:'+j.transporte.porta_plugins):'inativo'));\n"
        "  linha(e,'dopamina '+fmt(j.estado.dopamina)+' · acetilcolina '+fmt(j.estado.acetilcolina)+' · noradrenalina '+fmt(j.estado.noradrenalina)+' · serotonina '+fmt(j.estado.serotonina));\n"
        "  linha(e,'saliência '+fmt(j.estado.saliencia)+' · energia '+fmt(j.estado.energia)+' · necessidade de sono '+fmt(j.estado.sono)+' · portão do tálamo '+j.estado.talamo_limite);\n"
        "  var pl=limpar('plugins');\n"
        "  if(!j.plugins.length)linha(pl,'nenhum plugin registrado ainda, Senhor.','fraco');\n"
        "  j.plugins.forEach(function(p){linha(pl,p.nome+' ('+p.versao+') · porta '+p.porta+' · '+p.estado+' · orçamento '+p.orcamento.sinais_usados_ultimo_tick+'/'+p.orcamento.sinais_limite+' sinais · aceitos '+p.sinais_aceitos+' · descartados '+p.sinais_descartados+' · violações '+p.violacoes,p.quarentena?'alerta':'');});\n"
        "  var si=limpar('sinais');\n"
        "  if(!j.sinais_recentes.length)linha(si,'nenhum sinal ainda.','fraco');\n"
        "  j.sinais_recentes.forEach(function(s){var f=s.caracteristicas.map(function(c){return c.nome+':'+fmt(c.intensidade);}).join(', ');linha(si,'tick '+s.tick+' · '+s.plugin+' ('+s.porta+', saliência '+fmt(s.saliencia)+') {'+f+'}');});\n"
        "  var as=limpar('assoc');\n"
        "  if(!j.associacoes.length)linha(as,'nenhuma associação ainda.','fraco');\n"
        "  j.associacoes.forEach(function(a){linha(as,a.de+' -> '+a.para+' · peso '+fmt(a.peso)+' · usos '+a.usos);});\n"
        "  var ac=limpar('acoes');\n"
        "  linha(ac,'candidatos propostos '+j.acoes.candidatos_total+' · seleções '+j.acoes.selecoes_total+' · recompensas '+j.acoes.recompensas_total+' · fila '+j.acoes.fila);\n"
        "  j.acoes.candidatos.forEach(function(c){linha(ac,'candidato: '+c.contexto+' -> '+c.acao+' · impulso '+fmt(c.impulso)+' · valor '+fmt(c.valor_ganglios));});\n"
        "  if(j.acoes.ultima)linha(ac,'última ação: '+j.acoes.ultima.contexto+' -> '+j.acoes.ultima.acao+' · nota '+fmt(j.acoes.ultima.nota)+(j.acoes.ultima.recompensada?(' · recompensa '+fmt(j.acoes.ultima.recompensa)):' · aguardando recompensa'));\n"
        "  j.acoes.historico.forEach(function(h){linha(ac,'tick '+h.tick+' · '+h.contexto+' -> '+h.acao+' · nota '+fmt(h.nota)+(h.recompensada?(' · recompensa '+fmt(h.recompensa)):''),'fraco');});\n"
        " }).catch(function(){var e=document.getElementById('estado');e.textContent='não consegui ler /api/vm, Senhor.';});\n"
        "}\n"
        "atualizar();setInterval(atualizar,1000);\n"
        "</script>\n"
        "</body>\n"
        "</html>\n";
}

/* ---------------- socket + hospedeiro (chat + VM) ---------------- */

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

/* Espera dados até o deadline absoluto da requisição. O prazo não
 * reinicia quando o cliente envia bytes aos poucos (slowloris). */
static int esperar_dados_requisicao(int fd,
                                    const struct timespec *deadline)
{
    for (;;) {
        struct timespec agora;
        struct pollfd pfd;
        long long segundos, nanos, restante_ms;
        int r;

        if (clock_gettime(CLOCK_MONOTONIC, &agora) != 0)
            return -1;
        segundos = (long long)deadline->tv_sec -
                   (long long)agora.tv_sec;
        nanos = (long long)deadline->tv_nsec -
                (long long)agora.tv_nsec;
        if (nanos < 0) {
            segundos--;
            nanos += 1000000000LL;
        }
        if (segundos < 0 || (segundos == 0 && nanos == 0))
            return 0;
        restante_ms = segundos * 1000LL +
                      (nanos + 999999LL) / 1000000LL;
        if (restante_ms <= 0)
            return 0;
        if (restante_ms > INT_MAX)
            restante_ms = INT_MAX;

        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        r = poll(&pfd, 1, (int)restante_ms);
        if (r > 0) {
            if (pfd.revents & (POLLIN | POLLHUP))
                return 1;
            if (pfd.revents & (POLLERR | POLLNVAL))
                return -1;
            continue;
        }
        if (r == 0)
            return 0;
        if (errno != EINTR)
            return -1;
    }
}

/* Lê a requisição inteira: até o fim dos cabeçalhos e, se houver
 * Content-Length, até completar o corpo. Retorna os bytes lidos,
 * -1 (erro, cliente fechou antes ou requisição maior que o limite)
 * ou -2 (prazo total excedido; responder 408). */
static long ler_requisicao(int fd, char *buf, size_t cap)
{
    struct timespec deadline;

    if (clock_gettime(CLOCK_MONOTONIC, &deadline) != 0)
        return -1;
    deadline.tv_sec += SRV_REQUEST_TIMEOUT_MS / 1000;
    deadline.tv_nsec +=
        (SRV_REQUEST_TIMEOUT_MS % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000L;
    }

    size_t n = 0;
    while (n < cap) {
        int pronto = esperar_dados_requisicao(fd, &deadline);
        ssize_t r;
        long fim, cl;
        if (pronto < 0)
            return -1;
        if (pronto == 0)
            return -2; /* prazo total excedido */
        r = recv(fd, buf + n, cap - n, 0);
        if (r < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                continue;
            return -1;
        }
        if (r == 0)
            return -1; /* cliente fechou antes de completar */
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

struct SrvHost {
    Memory m;
    KnowledgeBase kb;
    CogEngine eng;
    Identity identidade;
    Vocabulary v;
    AutoregressiveNet net;
    AutoAprendiz ap;
    int has_net;
    Brain brain;
    Life vida;
    Nucleo5 n5;
    CerebroGen cg;
    ModelosPecas modelos;     /* pensamento/cálculo/imaginação */
    int tem_brain;
    int tem_n5;
    int tem_cerebro;
    Vm vm;
    VmTransporte transporte;
    int vm_ativa;
    int lingua_id;            /* plugin interno de linguagem */
    int http_fd;
    int porta_http;
    int silencioso;
    char *mem_path;
    char *model_path;         /* resolvido (pode ser conversa.bin) */
    char *registro_path;
    char *hipocampo_path;
    char *nucleo_path;
};

static char *copiar_path(const char *path)
{
    size_t n;
    char *copia;
    if (!path)
        return NULL;
    n = strlen(path) + 1;
    copia = malloc(n);
    if (copia)
        memcpy(copia, path, n);
    return copia;
}

/* Persiste o que a VM aprendeu (registro + hipocampo/gânglios).
 * O núcleo compacto só salva ao destruir: salvar a cada tick
 * seria pesado num cérebro grande (limite honesto). */
static void host_salvar_vm(SrvHost *host)
{
    if (host->registro_path)
        vm_salvar_registro(&host->vm, host->registro_path);
    if (host->hipocampo_path) {
        ch_salvar(&host->eng.ch, host->hipocampo_path);
        /* Peça da opinião persiste junto (arquivo próprio). */
        if (host->eng.preferencias.n > 0)
            pref_salvar(&host->eng.preferencias, PREF_PATH);
    }
}

/* Atualiza no motor as associações da VM para o resumo
 * autobiográfico ("o que você lembra de mim?" no chat web conta
 * também o que a VM aprendeu). */
static void host_atualizar_bio_vm(SrvHost *host)
{
    size_t n = 0;
    const char *de = NULL, *para = NULL;
    double peso = 0.0;
    int i;
    for (i = 0; i < VM_MAX_ASSOC; i++) {
        const VmAssociacao *a = &host->vm.assoc[i];
        if (!a->usado)
            continue;
        n++;
        if (a->peso > peso) {
            peso = a->peso;
            de = host->vm.mapa[a->de].nome;
            para = host->vm.mapa[a->para].nome;
        }
    }
    cog_definir_bio_vm(&host->eng, n, de, para, peso);
}

static void atender_cliente(SrvHost *host, int fd)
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
        if (n == -2)
            send_json_erro(fd, 408, "Request Timeout",
                           "requisição incompleta");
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
    } else if (strcmp(req.method, "GET") == 0 &&
               strcmp(req.path, "/cirurgia") == 0) {
        const char *pagina = srv_cirurgia_page();
        send_resposta(fd, 200, "OK", "text/html; charset=utf-8",
                      pagina, strlen(pagina));
    } else if (strcmp(req.method, "GET") == 0 &&
               strcmp(req.path, "/api/vm") == 0) {
        if (srv_build_vm_json(&host->vm,
                              host->vm_ativa
                                  ? &host->transporte : NULL,
                              host->vm_ativa
                                  ? vmt_porta(&host->transporte)
                                  : -1,
                              json, SRV_MAX_JSON) != 0)
            send_json_erro(fd, 500, "Internal Server Error",
                           "estado da VM grande demais");
        else
            send_resposta(fd, 200, "OK",
                          "application/json; charset=utf-8",
                          json, strlen(json));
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
            host_atualizar_bio_vm(host);
            if (msg[0] == '\0') {
                send_json_erro(fd, 400, "Bad Request",
                               "mensagem vazia");
            } else if (strcmp(msg, "/identidade") == 0 ||
                       strcmp(msg, "/autobiografia") == 0) {
                /* Comandos do conversar, também no chat web. */
                memset(&chat, 0, sizeof(chat));
                memset(&sim, 0, sizeof(sim));
                if (msg[1] == 'i') {
                    char desc[ID_DESCRIBE_MAX];
                    chat.from_identity = 1;
                    if (id_describe(&host->identidade, desc,
                                    sizeof(desc)) == 0) {
                        size_t dl = strlen(desc);
                        if (dl >= sizeof(sim.answer))
                            dl = sizeof(sim.answer) - 1;
                        memcpy(sim.answer, desc, dl);
                        sim.answer[dl] = '\0';
                    }
                } else {
                    BioResumo bio_r;
                    char texto[BIO_TEXTO_MAX];
                    chat.bio = 1;
                    bio_resumo(&host->eng.ch, "data/conversas.txt",
                               &bio_r);
                    if (host->eng.bio_vm_associacoes > 0) {
                        char de[64] = "", para[64] = "";
                        if (sscanf(host->eng.bio_vm_forte,
                                   "%63s -> %63s", de, para) == 2)
                            bio_definir_vm(&bio_r,
                                           host->eng.bio_vm_associacoes,
                                           de, para,
                                           host->eng.bio_vm_peso);
                    }
                    if (bio_texto(&bio_r, texto, sizeof(texto)) == 0) {
                        size_t tl = strlen(texto);
                        if (tl >= sizeof(sim.answer))
                            tl = sizeof(sim.answer) - 1;
                        memcpy(sim.answer, texto, tl);
                        sim.answer[tl] = '\0';
                    }
                }
                sim.confidence = 1.0;
                sim.state = MENT_CALMO;
                snprintf(sim.motivo, sizeof(sim.motivo), "%s",
                         chat.from_identity
                             ? "identidade formalizada"
                             : "memória autobiográfica (hipocampo)");
                if (srv_build_chat_json(&chat, &sim, json,
                                        SRV_MAX_JSON) != 0)
                    send_json_erro(fd, 500, "Internal Server Error",
                                   "resposta grande demais");
                else
                    send_resposta(fd, 200, "OK",
                                  "application/json; charset=utf-8",
                                  json, strlen(json));
            } else {
                /* Sono automático (órgão do HOST, igual ao
                 * cmd_conversar; nunca dentro de
                 * chat_reply/ment_reply): gatilho único
                 * ch_precisa_dormir (necessidade > 0,7 ou
                 * energia < 0,25, piso 0,10 contido) dorme
                 * ANTES de responder, salvamento imediato do
                 * modelo. ABR_SONO_AUTO=0 desliga. Se esta
                 * mensagem corrige a troca pendente, adia o
                 * sono um turno: não dorme com correção
                 * pendente, a correção registra acordado no
                 * auto_troca e o sono dispara no próximo turno
                 * sem correção. */
                int sono_auto = 0;
                double sono_energia_antes = 0.0;
                double sono_necessidade_antes = 0.0;
                int sono_replay = 0;
                if (ch_sono_automatico_devido(&host->eng.ch) &&
                    !(host->ap.tem_pendente &&
                      auto_eh_correcao(msg))) {
                    ChSonoResultado sono;
                    sono_energia_antes = host->eng.ch.hom.energia;
                    sono_necessidade_antes =
                        host->eng.ch.hom.necessidade_sono;
                    ch_dormir(&host->eng.ch,
                              host->has_net ? &host->net : NULL,
                              host->has_net ? &host->v : NULL,
                              &host->m,
                              host->tem_n5 ? &host->n5 : NULL,
                              16, &sono);
                    sono_auto = 1;
                    sono_replay = sono.episodios_replay;
                    if (host->has_net && host->model_path)
                        cont_save_atomic(&host->net, &host->v,
                                         host->model_path);
                    if (host->hipocampo_path)
                        ch_salvar(&host->eng.ch,
                                  host->hipocampo_path);
                    if (host->tem_cerebro)
                        cg_importar(&host->cg, &host->n5,
                                    &host->net, &host->v, 0.0, 1);
                    if (!host->silencioso)
                        printf("sono automático: necessidade %.2f, energia %.2f — dormi antes de responder (replay de %d episódio(s), modelo salvo); energia %.2f, necessidade %.2f\n",
                               sono_necessidade_antes,
                               sono_energia_antes,
                               sono.episodios_replay,
                               host->eng.ch.hom.energia,
                               host->eng.ch.hom.necessidade_sono);
                }
                if (ment_reply(&host->eng, msg, &chat, &sim) != 0) {
                    send_json_erro(fd, 500, "Internal Server Error",
                                   "não consegui responder");
                } else {
                    chat.sono_automatico = sono_auto;
                    chat.sono_energia_antes = sono_energia_antes;
                    chat.sono_necessidade_antes =
                        sono_necessidade_antes;
                    chat.sono_replay = sono_replay;
                    if (srv_build_chat_json(&chat, &sim, json,
                                            SRV_MAX_JSON) != 0) {
                        send_json_erro(fd, 500,
                                       "Internal Server Error",
                                       "resposta grande demais");
                    } else {
                send_resposta(fd, 200, "OK",
                              "application/json; charset=utf-8",
                              json, strlen(json));
                /* A conversa pelo navegador usa e alimenta a
                 * mesma memória do `conversar`: salva a cada
                 * resposta, para não perder nada se o servidor
                 * parar. */
                if (host->mem_path &&
                    mem_save(&host->m, host->mem_path) != 0 &&
                    !host->silencioso)
                    printf("aviso: nao consegui salvar a memória em '%s'\n",
                           host->mem_path);
                /* Grade imaginada neste turno: salva ao lado,
                 * igual ao conversar (a página já exibiu). */
                if (chat.imaginacao_gerou)
                    imaginacao_escrever_ascii("imaginacao.txt",
                                              chat.imaginacao_grade);
                /* Treino autônomo (v0.9.3): depois de responder —
                 * a resposta já foi enviada, o treino não a atrasa.
                 * A troca pendente só é treinada se esta mensagem
                 * não a corrige. */
                if (auto_troca(&host->ap,
                               host->has_net ? &host->net : NULL,
                               host->has_net ? &host->v : NULL,
                               "data/conversas.txt",
                               host->model_path,
                               msg, sim.answer) != 0 &&
                    !host->silencioso)
                    printf("aviso: falha no treino autônomo; a troca ficou na fila de recuperação.\n");
                /* Treino autônomo mudou a tabela: reimporta para
                 * o cérebro gerar com os pesos novos. */
                if (host->tem_cerebro)
                    cg_importar(&host->cg, &host->n5, &host->net,
                                &host->v, 0.0, 1);
                        host_salvar_vm(host);
                    }
                }
            }
        }
    } else {
        send_json_erro(fd, 404, "Not Found", "não encontrado");
    }
    free(buf);
    free(json);
    close(fd);
}

SrvHost *srv_host_criar(const SrvHostOpcoes *opcoes)
{
    SrvHost *host;
    const char *model_path;
    struct sockaddr_in addr;
    int opt = 1, i;

    if (!opcoes || opcoes->porta_http < 0 ||
        opcoes->porta_http > 65535 || opcoes->porta_vm < -1 ||
        opcoes->porta_vm > 65535)
        return NULL;
    host = calloc(1, sizeof(*host));
    if (!host)
        return NULL;
    host->http_fd = -1;
    host->transporte.listen_fd = -1;
    host->silencioso = opcoes->silencioso;
    host->mem_path = copiar_path(opcoes->mem_path);
    host->registro_path = copiar_path(opcoes->registro_path);
    host->hipocampo_path = copiar_path(opcoes->hipocampo_path);
    host->nucleo_path = copiar_path(opcoes->nucleo_path);

    mem_init(&host->m);
    if (opcoes->mem_path && mem_load(&host->m, opcoes->mem_path) == 0 &&
        !host->silencioso)
        printf("memória carregada de '%s' (longo prazo: %d, episódios: %d).\n",
               opcoes->mem_path,
               (int)mem_count(&host->m, MEM_LONGO_PRAZO),
               (int)mem_count(&host->m, MEM_EPISODICA));
    kb_init(&host->kb);
    if (opcoes->kb_path && kb_load(&host->kb, opcoes->kb_path) >= 0) {
        int n_imp = mem_import_kb(&host->m, &host->kb);
        if (n_imp > 0 && !host->silencioso)
            printf("%d conceito(s) de '%s' no longo prazo.\n",
                   n_imp, opcoes->kb_path);
    }
    /* Sem modelo passado, usa conversa.bin quando existe — igual
     * ao `conversar`. */
    model_path = opcoes->model_path;
    if (!model_path) {
        FILE *f = fopen("conversa.bin", "rb");
        if (f) {
            fclose(f);
            model_path = "conversa.bin";
        }
    }
    host->model_path = copiar_path(model_path);
    if (model_path) {
        int ok = 0;
        if (vocab_init(&host->v, 0) == 0) {
            if (ar_init(&host->net, 0, 0, 0) == 0) {
                if (ar_load(&host->net, &host->v, model_path) == 0)
                    ok = 1;
                else
                    ar_free(&host->net);
            }
            if (!ok)
                vocab_free(&host->v);
        }
        if (ok) {
            host->has_net = 1;
            if (!host->silencioso)
                printf("modelo de conversa: '%s' (vocabulário: %d %s).\n",
                       model_path, (int)vocab_size(&host->v),
                       host->net.char_mode ? "caractere(s) (fixo)"
                                           : "palavra(s)");
        } else if (!host->silencioso) {
            printf("aviso: nao consegui carregar o modelo '%s' — respostas só com fatos.\n",
                   model_path);
        }
    } else if (!host->silencioso) {
        printf("sem modelo de conversa — respostas só com fatos (treine um: abr treinar data/dataset-v1-treino.txt 250 conversa.bin --char --mlp=16).\n");
    }
    /* Treino autônomo (v0.9.3): ao iniciar, varre data/novos/ por
     * .txt novos e treina cada um (os processados vão para
     * data/novos/treinados/). Sem pasta ou sem arquivo, nada
     * acontece. */
    auto_init(&host->ap);
    {
        int rc_auto = auto_carregar_estado(&host->ap,
                                           "data/conversas.txt",
                                           host->model_path);
        if (!host->silencioso &&
            rc_auto == AUTO_ESTADO_MODELO_DIFERENTE)
            printf("aviso: o sidecar pendente pertence ao modelo '%s'; foi preservado e não será aplicado. Retome usando esse caminho de checkpoint.\n",
                   host->ap.modelo_path[0] ? host->ap.modelo_path : "(sem caminho)");
        else if (!host->silencioso &&
                 rc_auto == AUTO_ESTADO_MODELO_SEM_VINCULO)
            printf("aviso: sidecar antigo sem vínculo de modelo; foi preservado e não aplicado. Revise data/conversas.txt.pendentes para recuperar manualmente as trocas.\n");
        else if (!host->silencioso && rc_auto != 0)
            printf("aviso: o estado pendente do treino autônomo está inválido; o arquivo foi preservado para inspeção.\n");
        else if (!host->silencioso &&
                 (host->ap.tem_pendente || host->ap.n_recuperacao > 0))
            printf("treino autônomo: sessão anterior recuperada (%d troca(s) pendente(s), %d para retentar).\n",
                   host->ap.tem_pendente, (int)host->ap.n_recuperacao);
    }
    if (opcoes->varrer_novos && host->has_net) {
        AutoObsResultado obs;
        int n_obs = auto_observar_pasta("data/novos", &host->net,
                                        &host->v, model_path,
                                        AUTO_OBSERVAR_EPOCAS, &obs);
        if (n_obs > 0 && !host->silencioso)
            printf("observar: 'data/novos': %d arquivo(s) — %d treinado(s), %d já treinado(s), %d erro(s), %d ignorado(s).\n",
                   obs.total, obs.treinados, obs.duplicados,
                   obs.erros, obs.ignorados);
    }
    if (cog_init(&host->eng, &host->kb, &host->m,
                 host->has_net ? &host->net : NULL,
                 host->has_net ? &host->v : NULL) != 0) {
        if (!host->silencioso)
            printf("erro: nao consegui criar o motor cognitivo\n");
        srv_host_destruir(host);
        return NULL;
    }
    /* Quatro modelos pequenos no turno, igual ao conversar:
     * .bin da pasta do modelo ou do cwd; ausente/corrompido =
     * desligado honesto (imprime quais ligaram). */
    if (!opcoes->sem_modelos) {
        modelos_carregar(&host->modelos, model_path,
                         host->silencioso);
        modelos_ligar(&host->modelos, &host->eng);
    }
    mem_set_context(&host->m, "conversa com o usuário");

    /* Identidade formalizada (portada da v1.0.0 local): do
     * arquivo quando configurado, senão a padrão em RAM — "quem
     * é você?" no chat web responde com a identidade, igual ao
     * conversar. O log alimenta a autobiografia. */
    if (opcoes->identidade_path) {
        if (id_load_or_default(&host->identidade,
                               opcoes->identidade_path) &&
            !host->silencioso)
            printf("identidade carregada de '%s'.\n",
                   opcoes->identidade_path);
        else if (!host->silencioso)
            printf("identidade padrão (sem '%s').\n",
                   opcoes->identidade_path);
    } else {
        id_init_default(&host->identidade);
    }
    cog_attach_identity(&host->eng, &host->identidade);
    cog_set_log_path(&host->eng, "data/conversas.txt");

    /* Hipocampo + gânglios + homeostase: o cérebro do servir é o
     * mesmo do conversar (mesmo arquivo, quando configurado). */
    if (host->hipocampo_path) {
        int rc = ch_carregar(&host->eng.ch, host->hipocampo_path);
        if (rc == 0 && !host->silencioso)
            printf("hipocampo restaurado de '%s' (%zu episódio(s), %zu valor(es) nos gânglios).\n",
                   host->hipocampo_path, host->eng.ch.hip.n,
                   host->eng.ch.gan.n);
        else if (rc < 0 && !host->silencioso)
            printf("aviso: '%s' corrompido ou incompatível — hipocampo novo.\n",
                   host->hipocampo_path);
    }

    /* Núcleo da VM: restaura nucleo.bin quando configurado e
     * íntegro (mesmo cérebro do conversar); senão semeia 2.000
     * no compacto. Sem nucleo_path (demo/testes), só o compacto
     * semeado, sem tocar em arquivo nenhum. */
    brain_init(&host->brain);
    life_init(&host->vida);
    n5_init(&host->n5);
    if (host->nucleo_path) {
        int tem_n5 = 0;
        int rc = nucleo_carregar(host->nucleo_path, &host->brain,
                                 &host->vida, &host->n5, &tem_n5);
        if (rc == 0) {
            host->tem_brain = 1;
            host->tem_n5 = tem_n5;
            cog_usar_nucleo(&host->eng, &host->brain);
            if (tem_n5)
                cog_usar_nucleo5(&host->eng, &host->n5);
            if (!host->silencioso)
                printf("núcleo restaurado de '%s' (compacto %zu neurônios).\n",
                       host->nucleo_path,
                       n5_n_neuronios(&host->n5));
        } else {
            if (rc < 0 && !host->silencioso)
                printf("aviso: '%s' corrompido ou incompatível — semeando um núcleo novo.\n",
                       host->nucleo_path);
            brain_add_region(&host->brain, "entrada");
            brain_add_region(&host->brain, "processamento");
            brain_add_region(&host->brain, "saida");
            brain_add_region(&host->brain, "memoria");
            life_seed(&host->vida, &host->brain,
                      LIFE_DEFAULT_NEURONS);
            cog_usar_nucleo(&host->eng, &host->brain);
            host->tem_brain = 1;
        }
    }
    if (!host->tem_n5) {
        if (n5_semear(&host->n5, LIFE_DEFAULT_NEURONS) == 0) {
            host->tem_n5 = 1;
            if (host->nucleo_path)
                cog_usar_nucleo5(&host->eng, &host->n5);
        }
    }

    /* Geração pelos neurônios é o padrão: modelo de caracteres
     * é importado para o núcleo e o chat web gera por ativação,
     * igual ao conversar (requisito do Sergio). */
    host->tem_cerebro = 0;
    if (host->has_net && host->net.attn) {
        if (!host->silencioso)
            printf("atenção causal: modelo com %d cabeça(s), %d camada(s) — a geração do chat nasce dos neurônios com ordem (sem importar para o núcleo INT8).\n",
                   host->net.attn->cabecas, host->net.attn->camadas);
    } else if (host->has_net && host->net.char_mode && host->tem_n5 &&
        cg_importar(&host->cg, &host->n5, &host->net, &host->v, 0.0,
                    1) == 0) {
        cog_usar_cerebro(&host->eng, &host->cg);
        host->tem_cerebro = 1;
        if (!host->silencioso)
            printf("cérebro: modelo de caracteres importado para o núcleo — a geração do chat nasce da ativação.\n");
    }

    /* VM sobre o mesmo cérebro: núcleo compacto + sistemas
     * humanos do motor cognitivo. */
    if (host->hipocampo_path)
        pref_carregar(&host->eng.preferencias, PREF_PATH);
    vm_init(&host->vm, host->tem_n5 ? &host->n5 : NULL,
            &host->eng.ch);
    vm_ligar_preferencias(&host->vm, &host->eng.preferencias);
    if (host->registro_path)
        vm_carregar_registro(&host->vm, host->registro_path);
    /* Plugin interno de linguagem: ensina as palavras das
     * características sensoriais no mesmo tick (co-ocorrência),
     * como no demo-vm2. Repluga o do registro se já existir. */
    host->lingua_id = 0;
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        VmPlugin *pl = &host->vm.plugins[i];
        if (pl->usado && pl->porta == VM_LINGUAGEM &&
            strcmp(pl->nome, "linguagem-servir") == 0 &&
            pl->estado == VM_PLUGIN_DESPLUGADO) {
            if (vm_replugar(&host->vm, pl->id) == 0)
                host->lingua_id = pl->id;
            break;
        }
    }
    if (host->lingua_id == 0) {
        VmManifesto m;
        memset(&m, 0, sizeof(m));
        m.nome = "linguagem-servir";
        m.versao = "0.1";
        m.porta = VM_LINGUAGEM;
        m.esquema = VM_ESQUEMA;
        m.orcamento.sinais_por_tick = 8;
        m.orcamento.features_por_sinal = 16;
        host->lingua_id = vm_plugar(&host->vm, &m);
        if (host->lingua_id < 0)
            host->lingua_id = 0;
    }
    vm_tick(&host->vm, NULL); /* cirurgia do plugin interno vale */

    /* Transporte de plugins (falha aqui não derruba o chat). */
    host->vm_ativa = 0;
    if (opcoes->porta_vm >= 0) {
        if (vmt_abrir(&host->transporte, opcoes->porta_vm) == 0)
            host->vm_ativa = 1;
        else if (!host->silencioso)
            printf("aviso: nao consegui abrir o socket da VM na porta %d — chat sem plugins.\n",
                   opcoes->porta_vm);
    }

    /* HTTP só em 127.0.0.1, escuta não-bloqueante para intercalar
     * com o transporte da VM sem threads. */
    host->http_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (host->http_fd < 0) {
        srv_host_destruir(host);
        return NULL;
    }
    setsockopt(host->http_fd, SOL_SOCKET, SO_REUSEADDR, &opt,
               sizeof(opt));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)opcoes->porta_http);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* só local */
    if (bind(host->http_fd, (struct sockaddr *)&addr,
             sizeof(addr)) != 0 ||
        listen(host->http_fd, 8) != 0) {
        if (!host->silencioso)
            printf("erro: nao consegui ouvir na porta %d (já em uso?)\n",
                   opcoes->porta_http);
        srv_host_destruir(host);
        return NULL;
    }
    {
        socklen_t addr_len = sizeof(addr);
        if (getsockname(host->http_fd, (struct sockaddr *)&addr,
                        &addr_len) == 0)
            host->porta_http = ntohs(addr.sin_port);
        else
            host->porta_http = opcoes->porta_http;
    }
    return host;
}

int srv_host_porta_http(const SrvHost *host)
{
    return host ? host->porta_http : -1;
}

int srv_host_porta_vm(const SrvHost *host)
{
    return (host && host->vm_ativa)
               ? vmt_porta(&host->transporte) : -1;
}

Vm *srv_host_vm(SrvHost *host)
{
    return host ? &host->vm : NULL;
}

VmTransporte *srv_host_transporte(SrvHost *host)
{
    return (host && host->vm_ativa) ? &host->transporte : NULL;
}

int srv_host_passo(SrvHost *host, int timeout_ms)
{
    uint64_t sinais_antes, cand_antes, rec_antes, desp_antes;
    int aceitos = 0, i, precisa_tick = 0;
    struct pollfd pfd;
    int r;

    if (!host || host->http_fd < 0)
        return -1;
    sinais_antes = host->transporte.sinais_aceitos;
    cand_antes = host->transporte.candidatos_aceitos;
    rec_antes = host->transporte.recompensas;
    desp_antes = host->transporte.desplugues_automaticos;

    /* 1. Plugins: coleta sinais/candidatos/recompensas. */
    if (host->vm_ativa)
        aceitos = vmt_passo(&host->transporte, &host->vm,
                            timeout_ms);
    /* Ensino por co-ocorrência: as palavras das características
     * sensoriais mais fortes entram no mesmo tick. */
    if (aceitos > 0 && host->lingua_id > 0 &&
        host->transporte.tem_ultimo_sinal &&
        (host->transporte.ultimo_sinal.porta == VM_VISAO ||
         host->transporte.ultimo_sinal.porta == VM_AUDICAO)) {
        VmFeature palavras[5];
        int n = host->transporte.ultimo_sinal.n_features, k;
        if (n > 5)
            n = 5;
        for (k = 0; k < n; k++) {
            memset(&palavras[k], 0, sizeof(palavras[k]));
            snprintf(palavras[k].nome, VM_NOME_MAX, "%s",
                     host->transporte.ultimo_sinal
                         .features[k].nome);
            palavras[k].intensidade = 1.0;
        }
        vm_enviar(&host->vm, host->lingua_id, palavras,
                  (size_t)n, 0.5);
    }
    /* 2. Tick da VM se há cirurgia, sinal ou candidato pendente
     * (a seleção dos gânglios roda dentro do tick). */
    if (host->vm.n_fila > 0 || host->vm.n_candidatos > 0)
        precisa_tick = 1;
    for (i = 0; i < VM_MAX_PLUGINS && !precisa_tick; i++) {
        int estado = host->vm.plugins[i].estado;
        if (host->vm.plugins[i].usado &&
            (estado == VM_PLUGIN_PENDENTE_PLUGAR ||
             estado == VM_PLUGIN_PENDENTE_DESPLUGAR))
            precisa_tick = 1;
    }
    if (precisa_tick)
        vm_tick(&host->vm, NULL);
    if (host->transporte.sinais_aceitos != sinais_antes ||
        host->transporte.candidatos_aceitos != cand_antes ||
        host->transporte.recompensas != rec_antes ||
        host->transporte.desplugues_automaticos != desp_antes)
        host_salvar_vm(host);

    /* 3. HTTP: no máximo um cliente por passo. Sem VM, o timeout
     * vale para o HTTP; com VM, ele já foi gasto no transporte. */
    pfd.fd = host->http_fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    r = poll(&pfd, 1, host->vm_ativa ? 0 : timeout_ms);
    if (r > 0 && (pfd.revents & POLLIN)) {
        int fd = accept(host->http_fd, NULL, NULL);
        if (fd >= 0) {
            atender_cliente(host, fd);
            return 1;
        }
    }
    return 0;
}

void srv_host_destruir(SrvHost *host)
{
    if (!host)
        return;
    if (host->vm_ativa)
        vmt_fechar(&host->transporte, &host->vm);
    host_salvar_vm(host);
    if (host->nucleo_path && (host->tem_brain || host->tem_n5))
        nucleo_salvar(host->nucleo_path,
                      host->tem_brain ? &host->brain : NULL,
                      &host->vida,
                      host->tem_n5 ? &host->n5 : NULL);
    if (host->http_fd >= 0)
        close(host->http_fd);
    if (auto_fechar_sessao(&host->ap,
                           host->has_net ? &host->net : NULL,
                           host->has_net ? &host->v : NULL,
                           "data/conversas.txt",
                           host->model_path) != 0 &&
        !host->silencioso)
        printf("aviso: treino autônomo incompleto ao fechar o servidor; confira data/conversas.txt.\n");
    if (host->tem_cerebro && host->has_net)
        cg_importar(&host->cg, &host->n5, &host->net,
                    &host->v, 0.0, 1);
    modelos_liberar(&host->modelos);
    if (host->has_net) {
        ar_free(&host->net);
        vocab_free(&host->v);
    }
    if (host->tem_brain)
        brain_free(&host->brain);
    if (host->tem_n5)
        n5_free(&host->n5);
    mem_free(&host->m);
    kb_free(&host->kb);
    free(host->mem_path);
    free(host->model_path);
    free(host->registro_path);
    free(host->hipocampo_path);
    free(host->nucleo_path);
    free(host);
}

int srv_servir(int porta, const char *mem_path, const char *kb_path,
               const char *model_path)
{
    SrvHostOpcoes opcoes;
    SrvHost *host;

    memset(&opcoes, 0, sizeof(opcoes));
    opcoes.porta_http = porta;
    opcoes.porta_vm = porta < 65535 ? porta + 1 : porta - 1;
    opcoes.mem_path = mem_path;
    opcoes.kb_path = kb_path;
    opcoes.model_path = model_path;
    opcoes.registro_path = VM_REGISTRO_PATH;
    opcoes.hipocampo_path = CH_HIPOCAMPO_PATH;
    opcoes.nucleo_path = NUCLEO_MEMORIA_PATH;
    opcoes.identidade_path = ID_PATH;
    opcoes.varrer_novos = 1;
    host = srv_host_criar(&opcoes);
    if (!host)
        return 1;
    printf("ABR — servir em http://127.0.0.1:%d (só local; Ctrl+C para parar)\n",
           srv_host_porta_http(host));
    printf("chat: http://127.0.0.1:%d/ | cirurgia da VM: http://127.0.0.1:%d/cirurgia\n",
           srv_host_porta_http(host), srv_host_porta_http(host));
    if (srv_host_porta_vm(host) > 0)
        printf("plugins da VM em 127.0.0.1:%d (protocolo de linhas: PLUGAR/SINAL/CANDIDATO/ACAO/RECOMPENSA)\n",
               srv_host_porta_vm(host));
    fflush(stdout);
    for (;;)
        srv_host_passo(host, 25);
    /* Nunca chega aqui (só com Ctrl+C); o SO fecha os sockets. */
    return 0;
}

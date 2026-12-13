/* ABR — Assistente Bioinspirado Reativo
 * vm/cliente.c — Cliente do transporte da VM (ver vm/cliente.h)
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "vm/cliente.h"
#include "vm/transporte.h" /* VMT_ERRO_MALFORMADO */

int vmc_conectar(VmCliente *cli, const char *host, int porta)
{
    struct sockaddr_in addr;
    if (!cli || porta < 1 || porta > 65535)
        return VMC_ERRO_CONEXAO;
    memset(cli, 0, sizeof(*cli));
    cli->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (cli->fd < 0)
        return VMC_ERRO_CONEXAO;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)porta);
    if (!host || strcmp(host, "localhost") == 0)
        host = "127.0.0.1";
    if (inet_pton(AF_INET, host, &addr.sin_addr) != 1 ||
        connect(cli->fd, (struct sockaddr *)&addr,
                sizeof(addr)) != 0) {
        close(cli->fd);
        cli->fd = -1;
        return VMC_ERRO_CONEXAO;
    }
    return 0;
}

void vmc_fechar(VmCliente *cli)
{
    if (!cli)
        return;
    if (cli->fd >= 0)
        close(cli->fd);
    cli->fd = -1;
    cli->plugin_id = 0;
    cli->n_buf = 0;
}

int vmc_enviar_linha(VmCliente *cli, const char *linha)
{
    size_t len, feito = 0;
    if (!cli || cli->fd < 0 || !linha)
        return VMC_ERRO_CONEXAO;
    len = strlen(linha);
    while (feito < len) {
        ssize_t n = send(cli->fd, linha + feito, len - feito,
                         MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return VMC_ERRO_CONEXAO;
        }
        if (n == 0)
            return VMC_ERRO_CONEXAO;
        feito += (size_t)n;
    }
    return 0;
}

int vmc_receber_linha(VmCliente *cli, char *out, size_t out_size,
                      int timeout_ms)
{
    if (!cli || cli->fd < 0 || !out || out_size < 2)
        return VMC_ERRO_CONEXAO;
    for (;;) {
        char *nl = memchr(cli->buf, '\n', cli->n_buf);
        struct pollfd pfd;
        ssize_t n;
        int r;
        if (nl) {
            size_t len = (size_t)(nl - cli->buf);
            if (len >= out_size)
                len = out_size - 1;
            memcpy(out, cli->buf, len);
            out[len] = '\0';
            if (len > 0 && out[len - 1] == '\r')
                out[len - 1] = '\0';
            memmove(cli->buf, nl + 1,
                    cli->n_buf - (size_t)(nl - cli->buf) - 1);
            cli->n_buf -= (size_t)(nl - cli->buf) + 1;
            return 0;
        }
        if (cli->n_buf >= sizeof(cli->buf))
            return VMC_ERRO_CONEXAO;
        pfd.fd = cli->fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        r = poll(&pfd, 1, timeout_ms);
        if (r == 0)
            return VMC_ERRO_CONEXAO; /* timeout */
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return VMC_ERRO_CONEXAO;
        }
        n = recv(cli->fd, cli->buf + cli->n_buf,
                 sizeof(cli->buf) - cli->n_buf, 0);
        if (n <= 0)
            return VMC_ERRO_CONEXAO; /* EOF/erro */
        cli->n_buf += (size_t)n;
    }
}

/* Manda a linha e lê a resposta. Retorna 0 ou VMC_ERRO_CONEXAO. */
static int trocar(VmCliente *cli, const char *linha, char *resp,
                  size_t resp_size)
{
    if (vmc_enviar_linha(cli, linha) != 0)
        return VMC_ERRO_CONEXAO;
    return vmc_receber_linha(cli, resp, resp_size, VMC_TIMEOUT_MS);
}

/* "OK" -> 0; "OK <id>" -> id em *id_out; "ERRO <cod>" -> cod. */
static int parse_ok_erro(const char *resp, int *id_out)
{
    if (strncmp(resp, "OK", 2) == 0 &&
        (resp[2] == '\0' || resp[2] == ' ')) {
        if (id_out)
            *id_out = resp[2] == ' ' ? atoi(resp + 3) : 0;
        return 0;
    }
    if (strncmp(resp, "ERRO ", 5) == 0)
        return atoi(resp + 5);
    return VMT_ERRO_MALFORMADO;
}

int vmc_plugar(VmCliente *cli, const VmManifesto *m)
{
    char linha[VMC_LINHA_MAX], resp[128];
    int pos, id = 0, r;
    size_t i;

    if (!cli || !m || !m->nome || !m->versao)
        return -1;
    pos = snprintf(linha, sizeof(linha),
                   "PLUGAR %s %s %s %d %d %d %d ",
                   m->nome, m->versao, vm_porta_nome(m->porta),
                   m->esquema, m->orcamento.sinais_por_tick,
                   m->orcamento.features_por_sinal,
                   m->orcamento.ms_por_tick);
    if (pos < 0 || pos >= (int)sizeof(linha))
        return -1;
    if (m->n_caracteristicas == 0) {
        if (pos + 2 >= (int)sizeof(linha))
            return -1;
        linha[pos++] = '-';
        linha[pos] = '\0';
    } else {
        for (i = 0; i < m->n_caracteristicas; i++) {
            int w = snprintf(linha + pos, sizeof(linha) - (size_t)pos,
                             "%s%s", i ? "," : "",
                             m->caracteristicas[i]);
            if (w < 0 || pos + w >= (int)sizeof(linha))
                return -1;
            pos += w;
        }
    }
    if (pos + 2 >= (int)sizeof(linha))
        return -1;
    linha[pos++] = '\n';
    linha[pos] = '\0';
    if (trocar(cli, linha, resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    r = parse_ok_erro(resp, &id);
    if (r != 0)
        return r;
    cli->plugin_id = id;
    return id;
}

int vmc_sinal(VmCliente *cli, const VmFeature *features,
              size_t n_features, double saliencia)
{
    char linha[VMC_LINHA_MAX], resp[128];
    int pos;
    size_t i;

    if (!cli || !features || n_features == 0)
        return -1;
    pos = snprintf(linha, sizeof(linha), "SINAL %.3f", saliencia);
    if (pos < 0 || pos >= (int)sizeof(linha))
        return -1;
    for (i = 0; i < n_features; i++) {
        int w = snprintf(linha + pos, sizeof(linha) - (size_t)pos,
                         " %s=%.3f", features[i].nome,
                         features[i].intensidade);
        if (w < 0 || pos + w >= (int)sizeof(linha))
            return -1;
        pos += w;
    }
    if (pos + 2 >= (int)sizeof(linha))
        return -1;
    linha[pos++] = '\n';
    linha[pos] = '\0';
    if (trocar(cli, linha, resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    return parse_ok_erro(resp, NULL);
}

static int comando_simples(VmCliente *cli, const char *comando)
{
    char linha[64], resp[128];
    snprintf(linha, sizeof(linha), "%s\n", comando);
    if (trocar(cli, linha, resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    return parse_ok_erro(resp, NULL);
}

int vmc_desplugar(VmCliente *cli)
{
    return comando_simples(cli, "DESPLUGAR");
}

int vmc_replugar(VmCliente *cli)
{
    return comando_simples(cli, "REPLUGAR");
}

int vmc_ping(VmCliente *cli, uint64_t *tick_out)
{
    char resp[128];
    unsigned long long tick = 0;
    if (trocar(cli, "PING\n", resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    if (sscanf(resp, "PONG tick=%llu", &tick) != 1)
        return VMT_ERRO_MALFORMADO;
    if (tick_out)
        *tick_out = (uint64_t)tick;
    return 0;
}

/* Lê "chave=valor" (double) da linha ESTADO. */
static int estado_campo(const char *linha, const char *chave,
                        double *out)
{
    char padrao[64];
    const char *p;
    snprintf(padrao, sizeof(padrao), "%s=", chave);
    p = strstr(linha, padrao);
    if (!p)
        return -1;
    *out = strtod(p + strlen(padrao), NULL);
    return 0;
}

int vmc_estado(VmCliente *cli, VmEstado *out)
{
    char resp[512];
    double v;
    unsigned long long tick = 0;
    long plugins = 0, talamo = 0;
    unsigned long long ram = 0, ram_max = 0;

    if (!out)
        return -1;
    if (trocar(cli, "ESTADO\n", resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    if (strncmp(resp, "ESTADO ", 7) != 0)
        return parse_ok_erro(resp, NULL);
    memset(out, 0, sizeof(*out));
    if (sscanf(resp, "ESTADO tick=%llu plugins=%ld", &tick,
               &plugins) == 2) {
        out->tick = (uint64_t)tick;
        out->plugins_ativos = (int)plugins;
    }
    if (estado_campo(resp, "dopamina", &v) == 0)
        out->dopamina = v;
    if (estado_campo(resp, "acetilcolina", &v) == 0)
        out->acetilcolina = v;
    if (estado_campo(resp, "noradrenalina", &v) == 0)
        out->noradrenalina = v;
    if (estado_campo(resp, "serotonina", &v) == 0)
        out->serotonina = v;
    if (estado_campo(resp, "saliencia", &v) == 0)
        out->saliencia = v;
    if (estado_campo(resp, "energia", &v) == 0)
        out->energia = v;
    if (estado_campo(resp, "sono", &v) == 0)
        out->necessidade_sono = v;
    if (estado_campo(resp, "talamo", &v) == 0) {
        talamo = (long)v;
        out->talamo_limite = (int)talamo;
    }
    if (estado_campo(resp, "ram", &v) == 0) {
        ram = (unsigned long long)v;
        out->ram_bytes = (size_t)ram;
    }
    if (estado_campo(resp, "ram_max", &v) == 0) {
        ram_max = (unsigned long long)v;
        out->ram_max_bytes = (size_t)ram_max;
    }
    return 0;
}

int vmc_acao(VmCliente *cli, char *out, size_t out_size)
{
    char resp[256];
    if (!out || out_size == 0)
        return -1;
    if (trocar(cli, "ACAO\n", resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    if (strncmp(resp, "ACAO ", 5) != 0)
        return parse_ok_erro(resp, NULL);
    if (strcmp(resp + 5, "-") == 0)
        return 0;
    snprintf(out, out_size, "%s", resp + 5);
    return 1;
}

int vmc_propor_acao(VmCliente *cli, const char *contexto,
                    const char *acao, double impulso)
{
    char linha[256], resp[128];
    if (!cli || !contexto || !acao)
        return -1;
    snprintf(linha, sizeof(linha), "CANDIDATO %s %s %.3f\n",
             contexto, acao, impulso);
    if (trocar(cli, linha, resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    return parse_ok_erro(resp, NULL);
}

int vmc_recompensar(VmCliente *cli, double recompensa)
{
    char linha[128], resp[128];
    if (!cli)
        return -1;
    snprintf(linha, sizeof(linha), "RECOMPENSA %.3f\n",
             recompensa);
    if (trocar(cli, linha, resp, sizeof(resp)) != 0)
        return VMC_ERRO_CONEXAO;
    return parse_ok_erro(resp, NULL);
}

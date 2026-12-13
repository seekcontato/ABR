/* ABR — Assistente Bioinspirado Reativo
 * vm/transporte.c — Transporte por socket da VM, fase 2
 * (ver vm/transporte.h e VM-CEREBRO.md §4).
 *
 * Só traduz linha de texto -> chamadas da fase 1 (vm_plugar,
 * vm_enviar, vm_desplugar, ...). Toda a validação, orçamento,
 * quarentena, portão do tálamo e guarda de RAM continuam sendo
 * da VM; aqui mora só o isolamento do transporte: poll() com
 * timeout, leitura não-bloqueante, teto de linhas por passo,
 * linha malformada descartada e contada, conexão morta =
 * desplugue automático.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "vm/transporte.h"

/* ---------------- utilidades ---------------- */

static int nao_bloqueante(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0)
        return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/* Envia tudo ou desiste: resposta é curta; plugin que não lê a
 * resposta está quebrado e a conexão cai (isolamento). */
static int enviar_tudo(int fd, const char *buf, size_t len)
{
    size_t feito = 0;
    while (feito < len) {
        ssize_t n = send(fd, buf + feito, len - feito,
                         MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1; /* EAGAIN inclusive: não espera plugin */
        }
        if (n == 0)
            return -1;
        feito += (size_t)n;
    }
    return 0;
}

static int responder(VmtConexao *c, const char *linha)
{
    return enviar_tudo(c->fd, linha, strlen(linha));
}

/* Número com ponto ou vírgula decimal, consumindo o token
 * inteiro. Retorna 0 ou -1. */
static int parse_numero(const char *tok, double *out)
{
    char copia[64];
    char *fim;
    size_t i, n = strlen(tok);
    if (n == 0 || n >= sizeof(copia))
        return -1;
    for (i = 0; i < n; i++)
        copia[i] = tok[i] == ',' ? '.' : tok[i];
    copia[n] = '\0';
    errno = 0;
    *out = strtod(copia, &fim);
    if (errno != 0 || fim == copia || *fim != '\0')
        return -1;
    return 0;
}

static int parse_inteiro(const char *tok, long *out)
{
    char *fim;
    errno = 0;
    *out = strtol(tok, &fim, 10);
    if (errno != 0 || fim == tok || *fim != '\0')
        return -1;
    return 0;
}

static int porta_por_nome(const char *nome)
{
    int p;
    for (p = 0; p < VM_N_PORTAS; p++)
        if (strcmp(vm_porta_nome(p), nome) == 0)
            return p;
    return -1;
}

/* ---------------- abertura/fechamento ---------------- */

int vmt_abrir(VmTransporte *t, int porta)
{
    struct sockaddr_in addr;
    socklen_t addr_len;
    int opt = 1, i;

    if (!t || porta < 0 || porta > 65535)
        return -1;
    memset(t, 0, sizeof(*t));
    t->listen_fd = -1;
    for (i = 0; i < VMT_MAX_CONEXOES; i++)
        t->conexoes[i].fd = -1;

    t->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (t->listen_fd < 0)
        return -1;
    setsockopt(t->listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt,
               sizeof(opt));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)porta);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* só local */
    if (bind(t->listen_fd, (struct sockaddr *)&addr,
             sizeof(addr)) != 0 ||
        listen(t->listen_fd, 8) != 0 ||
        nao_bloqueante(t->listen_fd) != 0) {
        close(t->listen_fd);
        t->listen_fd = -1;
        return -1;
    }
    addr_len = sizeof(addr);
    if (getsockname(t->listen_fd, (struct sockaddr *)&addr,
                    &addr_len) == 0)
        t->porta = ntohs(addr.sin_port);
    else
        t->porta = porta;
    return 0;
}

int vmt_porta(const VmTransporte *t)
{
    return (t && t->listen_fd >= 0) ? t->porta : -1;
}

int vmt_conexoes_ativas(const VmTransporte *t)
{
    int i, n = 0;
    if (!t)
        return 0;
    for (i = 0; i < VMT_MAX_CONEXOES; i++)
        if (t->conexoes[i].fd >= 0)
            n++;
    return n;
}

/* Fecha uma conexão: se havia plugin plugado, desplugue
 * automático (o aprendido fica; vale na fronteira do tick). */
static void fechar_conexao(VmTransporte *t, Vm *vm, VmtConexao *c,
                           int automatico)
{
    if (c->fd < 0)
        return;
    if (vm && c->plugin_id > 0) {
        int estado = vm_plugin_estado(vm, c->plugin_id);
        if (estado != VM_PLUGIN_DESPLUGADO &&
            estado != VM_PLUGIN_PENDENTE_DESPLUGAR &&
            estado >= 0) {
            vm_desplugar(vm, c->plugin_id);
            if (automatico)
                t->desplugues_automaticos++;
        }
    }
    close(c->fd);
    c->fd = -1;
    c->plugin_id = 0;
    c->n_buf = 0;
}

void vmt_fechar(VmTransporte *t, Vm *vm)
{
    int i;
    if (!t)
        return;
    for (i = 0; i < VMT_MAX_CONEXOES; i++)
        fechar_conexao(t, vm, &t->conexoes[i], 0);
    if (t->listen_fd >= 0)
        close(t->listen_fd);
    t->listen_fd = -1;
}

/* ---------------- protocolo (uma linha) ---------------- */

/* Conta a linha malformada e responde o erro. Retorna 0 para
 * seguir na conexão ou -1 para fechar (excesso de lixo). */
static int malformada(VmTransporte *t, VmtConexao *c)
{
    char resp[64];
    t->linhas_malformadas++;
    c->malformados++;
    snprintf(resp, sizeof(resp), "ERRO %d malformado\n",
             VMT_ERRO_MALFORMADO);
    if (responder(c, resp) != 0)
        return -1;
    return c->malformados >= VMT_MALFORMADOS_MAX ? -1 : 0;
}

static int erro_codigo(VmtConexao *c, int codigo)
{
    char resp[64];
    snprintf(resp, sizeof(resp), "ERRO %d\n", codigo);
    return responder(c, resp);
}

/* PLUGAR nome versao PORTA esquema sinais features ms lista
 * A lista é "f1,f2,..." ou "-" (qualquer nome válido). */
static int cmd_plugar(VmTransporte *t, Vm *vm, VmtConexao *c,
                      char **tok, int n_tok)
{
    VmManifesto m;
    const char *lista[VM_MAX_FEATURES_SINAL];
    char nomes[VM_MAX_FEATURES_SINAL][VM_NOME_MAX];
    size_t n_lista = 0;
    long esquema, sinais, features, ms;
    int porta, id;
    char resp[64];

    if (n_tok != 9 || c->plugin_id > 0)
        return malformada(t, c);
    porta = porta_por_nome(tok[3]);
    if (porta < 0 ||
        parse_inteiro(tok[4], &esquema) != 0 ||
        parse_inteiro(tok[5], &sinais) != 0 ||
        parse_inteiro(tok[6], &features) != 0 ||
        parse_inteiro(tok[7], &ms) != 0)
        return malformada(t, c);
    if (strcmp(tok[8], "-") != 0) {
        char *p = tok[8], *virgula;
        while (p) {
            size_t len;
            virgula = strchr(p, ',');
            len = virgula ? (size_t)(virgula - p) : strlen(p);
            if (len == 0 || len >= VM_NOME_MAX ||
                n_lista >= VM_MAX_FEATURES_SINAL)
                return malformada(t, c);
            memcpy(nomes[n_lista], p, len);
            nomes[n_lista][len] = '\0';
            lista[n_lista] = nomes[n_lista];
            n_lista++;
            p = virgula ? virgula + 1 : NULL;
        }
    }
    memset(&m, 0, sizeof(m));
    m.nome = tok[1];
    m.versao = tok[2];
    m.porta = porta;
    m.esquema = (int)esquema;
    m.orcamento.sinais_por_tick = (int)sinais;
    m.orcamento.features_por_sinal = (int)features;
    m.orcamento.ms_por_tick = (int)ms;
    m.caracteristicas = n_lista ? lista : NULL;
    m.n_caracteristicas = n_lista;
    id = vm_plugar(vm, &m);
    if (id < 0)
        return erro_codigo(c, -1);
    c->plugin_id = id;
    c->porta = porta;
    t->plugins_plugados++;
    snprintf(resp, sizeof(resp), "OK %d\n", id);
    return responder(c, resp);
}

/* SINAL saliencia nome=intensidade [...] */
static int cmd_sinal(VmTransporte *t, Vm *vm, VmtConexao *c,
                     char **tok, int n_tok, int *aceitos)
{
    VmFeature feats[VM_MAX_FEATURES_SINAL];
    double saliencia;
    int i, r;

    if (c->plugin_id <= 0 || n_tok < 3 ||
        n_tok - 2 > VM_MAX_FEATURES_SINAL ||
        parse_numero(tok[1], &saliencia) != 0)
        return malformada(t, c);
    for (i = 2; i < n_tok; i++) {
        char *igual = strchr(tok[i], '=');
        size_t len;
        double intensidade;
        if (!igual)
            return malformada(t, c);
        len = (size_t)(igual - tok[i]);
        if (len == 0 || len >= VM_NOME_MAX ||
            parse_numero(igual + 1, &intensidade) != 0)
            return malformada(t, c);
        memset(&feats[i - 2], 0, sizeof(feats[i - 2]));
        memcpy(feats[i - 2].nome, tok[i], len);
        feats[i - 2].nome[len] = '\0';
        feats[i - 2].intensidade = intensidade;
    }
    r = vm_enviar(vm, c->plugin_id, feats, (size_t)(n_tok - 2),
                  saliencia);
    if (r != 0) {
        t->sinais_recusados++;
        return erro_codigo(c, r);
    }
    t->sinais_aceitos++;
    (*aceitos)++;
    /* Cópia para o hospedeiro (ensinar no mesmo tick, demo). */
    memset(&t->ultimo_sinal, 0, sizeof(t->ultimo_sinal));
    t->ultimo_sinal.plugin_id = c->plugin_id;
    t->ultimo_sinal.porta = c->porta;
    t->ultimo_sinal.tick = vm->tick;
    t->ultimo_sinal.saliencia = saliencia;
    t->ultimo_sinal.n_features = n_tok - 2;
    for (i = 2; i < n_tok; i++)
        t->ultimo_sinal.features[i - 2] = feats[i - 2];
    t->tem_ultimo_sinal = 1;
    return responder(c, "OK\n");
}

static int cmd_estado(VmTransporte *t, Vm *vm, VmtConexao *c,
                      int n_tok)
{
    VmEstado e;
    char resp[512];
    if (c->plugin_id <= 0 || n_tok != 1)
        return malformada(t, c);
    vm_estado_geral(vm, &e);
    snprintf(resp, sizeof(resp),
             "ESTADO tick=%llu plugins=%d dopamina=%.3f "
             "acetilcolina=%.3f noradrenalina=%.3f serotonina=%.3f "
             "saliencia=%.3f energia=%.3f sono=%.3f talamo=%d "
             "ram=%zu ram_max=%zu\n",
             (unsigned long long)e.tick, e.plugins_ativos,
             e.dopamina, e.acetilcolina, e.noradrenalina,
             e.serotonina, e.saliencia, e.energia,
             e.necessidade_sono, e.talamo_limite,
             e.ram_bytes, e.ram_max_bytes);
    return responder(c, resp);
}

static int cmd_acao(VmTransporte *t, Vm *vm, VmtConexao *c,
                    int n_tok)
{
    char comando[64], resp[128];
    if (c->plugin_id <= 0 || n_tok != 1)
        return malformada(t, c);
    if (vm_ler_acao(vm, c->plugin_id, comando,
                    sizeof(comando)) != 0)
        return responder(c, "ACAO -\n");
    snprintf(resp, sizeof(resp), "ACAO %s\n", comando);
    return responder(c, resp);
}

/* CANDIDATO contexto acao impulso (fase 3). */
static int cmd_candidato(VmTransporte *t, Vm *vm, VmtConexao *c,
                         char **tok, int n_tok)
{
    double impulso;
    int r;
    if (c->plugin_id <= 0 || n_tok != 4 ||
        parse_numero(tok[3], &impulso) != 0)
        return malformada(t, c);
    r = vm_propor_acao(vm, c->plugin_id, tok[1], tok[2], impulso);
    if (r != 0) {
        t->candidatos_recusados++;
        return erro_codigo(c, r);
    }
    t->candidatos_aceitos++;
    return responder(c, "OK\n");
}

/* RECOMPENSA valor [contexto acao] (fase 3, só porta ACAO). */
static int cmd_recompensa(VmTransporte *t, Vm *vm, VmtConexao *c,
                          char **tok, int n_tok)
{
    double valor;
    int r;
    if (c->plugin_id <= 0 || (n_tok != 2 && n_tok != 4) ||
        parse_numero(tok[1], &valor) != 0)
        return malformada(t, c);
    r = vm_recompensar_acao(vm, c->plugin_id,
                            n_tok == 4 ? tok[2] : NULL,
                            n_tok == 4 ? tok[3] : NULL, valor);
    if (r != 0)
        return erro_codigo(c, r);
    t->recompensas++;
    return responder(c, "OK\n");
}

/* Processa uma linha completa (sem o '\n'). Retorna 0 para
 * seguir na conexão ou -1 para fechar. */
static int processar_linha(VmTransporte *t, Vm *vm, VmtConexao *c,
                           char *linha, int *aceitos)
{
    char *tok[VM_MAX_FEATURES_SINAL + 10];
    int n_tok = 0;
    char *p = linha, *save = NULL;

    for (p = strtok_r(linha, " \t", &save); p &&
         n_tok < (int)(sizeof(tok) / sizeof(tok[0]));
         p = strtok_r(NULL, " \t", &save))
        tok[n_tok++] = p;
    if (p) /* tokens demais: lixo ou sinal gigante */
        return malformada(t, c);
    if (n_tok == 0)
        return 0; /* linha vazia: ignora */

    if (strcmp(tok[0], "PLUGAR") == 0)
        return cmd_plugar(t, vm, c, tok, n_tok);
    if (strcmp(tok[0], "SINAL") == 0)
        return cmd_sinal(t, vm, c, tok, n_tok, aceitos);
    if (strcmp(tok[0], "DESPLUGAR") == 0) {
        if (c->plugin_id <= 0 || n_tok != 1)
            return malformada(t, c);
        if (vm_desplugar(vm, c->plugin_id) != 0)
            return erro_codigo(c, -1);
        return responder(c, "OK\n");
    }
    if (strcmp(tok[0], "REPLUGAR") == 0) {
        if (c->plugin_id <= 0 || n_tok != 1)
            return malformada(t, c);
        if (vm_replugar(vm, c->plugin_id) != 0)
            return erro_codigo(c, -1);
        return responder(c, "OK\n");
    }
    if (strcmp(tok[0], "ESTADO") == 0)
        return cmd_estado(t, vm, c, n_tok);
    if (strcmp(tok[0], "ACAO") == 0)
        return cmd_acao(t, vm, c, n_tok);
    if (strcmp(tok[0], "CANDIDATO") == 0)
        return cmd_candidato(t, vm, c, tok, n_tok);
    if (strcmp(tok[0], "RECOMPENSA") == 0)
        return cmd_recompensa(t, vm, c, tok, n_tok);
    if (strcmp(tok[0], "PING") == 0) {
        char resp[64];
        if (n_tok != 1)
            return malformada(t, c);
        snprintf(resp, sizeof(resp), "PONG tick=%llu\n",
                 (unsigned long long)vm->tick);
        return responder(c, resp);
    }
    return malformada(t, c);
}

/* ---------------- passo do transporte ---------------- */

/* Lê o que houver da conexão e processa as linhas completas.
 * Retorna 0 ou -1 (conexão morta/quebrada: fechar). */
static int atender_conexao(VmTransporte *t, Vm *vm, VmtConexao *c,
                           int *aceitos, int *linhas_restantes)
{
    for (;;) {
        char *nl;
        /* Linhas completas já no buffer primeiro. */
        while ((nl = memchr(c->buf, '\n', c->n_buf)) != NULL) {
            size_t len = (size_t)(nl - c->buf);
            char linha[VMT_LINHA_MAX];
            if (*linhas_restantes <= 0)
                return 0; /* teto do passo: resto no próximo */
            (*linhas_restantes)--;
            if (len >= sizeof(linha))
                return -1;
            memcpy(linha, c->buf, len);
            linha[len] = '\0';
            if (len > 0 && linha[len - 1] == '\r')
                linha[len - 1] = '\0';
            memmove(c->buf, nl + 1, c->n_buf - len - 1);
            c->n_buf -= len + 1;
            if (processar_linha(t, vm, c, linha, aceitos) != 0)
                return -1;
        }
        if (c->n_buf >= sizeof(c->buf)) {
            /* Linha gigante sem '\n': lixo — conta e fecha. */
            t->linhas_malformadas++;
            return -1;
        }
        {
            ssize_t n = recv(c->fd, c->buf + c->n_buf,
                             sizeof(c->buf) - c->n_buf, 0);
            if (n == 0)
                return -1; /* EOF: plugin caiu/saiu */
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    return 0; /* nada mais agora */
                return -1;
            }
            c->n_buf += (size_t)n;
        }
    }
}

int vmt_passo(VmTransporte *t, Vm *vm, int timeout_ms)
{
    struct pollfd pfds[VMT_MAX_CONEXOES + 1];
    int mapa[VMT_MAX_CONEXOES + 1]; /* pfds[i] -> índice ou -1 */
    int n_pfds = 0, i, r, aceitos = 0;
    int linhas = VMT_MAX_LINHAS_PASSO;

    if (!t || !vm || t->listen_fd < 0)
        return -1;
    pfds[n_pfds].fd = t->listen_fd;
    pfds[n_pfds].events = POLLIN;
    pfds[n_pfds].revents = 0;
    mapa[n_pfds++] = -1;
    for (i = 0; i < VMT_MAX_CONEXOES; i++) {
        if (t->conexoes[i].fd < 0)
            continue;
        pfds[n_pfds].fd = t->conexoes[i].fd;
        pfds[n_pfds].events = POLLIN;
        pfds[n_pfds].revents = 0;
        mapa[n_pfds++] = i;
    }
    r = poll(pfds, (nfds_t)n_pfds, timeout_ms < 0 ? 0 : timeout_ms);
    if (r < 0)
        return errno == EINTR ? 0 : -1;
    if (r == 0)
        return 0;

    /* Conexões novas (teto: VMT_MAX_CONEXOES; excedente fecha). */
    if (pfds[0].revents & POLLIN) {
        for (;;) {
            int fd = accept(t->listen_fd, NULL, NULL);
            VmtConexao *livre = NULL;
            if (fd < 0)
                break; /* EAGAIN: acabou */
            for (i = 0; i < VMT_MAX_CONEXOES; i++)
                if (t->conexoes[i].fd < 0) {
                    livre = &t->conexoes[i];
                    break;
                }
            if (!livre || nao_bloqueante(fd) != 0) {
                close(fd);
                continue;
            }
            memset(livre, 0, sizeof(*livre));
            livre->fd = fd;
            t->conexoes_total++;
        }
    }

    /* Dados das conexões (inclusive as recém-aceitas com dados já
     * no buffer do kernel: o próximo passo as atende; aqui só as
     * que o poll marcou). */
    for (i = 1; i < n_pfds; i++) {
        VmtConexao *c;
        if (mapa[i] < 0 || pfds[i].revents == 0)
            continue;
        c = &t->conexoes[mapa[i]];
        if (c->fd != pfds[i].fd)
            continue; /* fechada neste passo */
        if (atender_conexao(t, vm, c, &aceitos, &linhas) != 0)
            fechar_conexao(t, vm, c, 1);
    }
    return aceitos;
}

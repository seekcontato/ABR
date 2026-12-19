/* ABR — Artificial Brain Runtime
 * main.c — CLI da v0.8.0
 *
 *   abr --version   mostra a versão
 *   abr demo        demonstra o Núcleo Neural
 *   abr demo-vivo   demonstra o Sistema Neural Vivo (ciclos de
 *                   atividade/repouso, recuperação e poda por desuso)
 *   abr tokens "texto"  codifica o texto em ids e decodifica de volta
 *   make test       roda a suíte de testes
 *   abr treinar <arq> [epocas] [saida]  treino inicial (com checkpoints)
 *   abr continuar <modelo> <novo.txt> [epocas] [saida] [replay.txt]
 *                   treino contínuo sobre um modelo salvo
 *   abr retomar <checkpoint> <texto.txt> [epocas] [saida]
 *                   continua um treino interrompido
 *   abr info <modelo>  mostra os dados do modelo salvo
 *   abr aprender <arq.txt> [base]  aprende conceitos [CONCEITO]
 *                   (padrão: base conceitos.txt)
 *   abr conceito <nome> [base]  mostra um conceito e suas relações
 *   abr conceitos [base]  lista os conceitos da base
 *   abr frases <base> [saida]  gera frases de treino dos conceitos
 *   abr ensinar <base> [modelo] [epocas]  treina a rede com as
 *                   frases dos conceitos (cria o modelo se não existe)
 *   abr demo-memoria  demonstra o sistema de memória (registrar,
 *                   lembrar, consolidar, associar, persistir)
 *   abr conversar [memoria.txt] [conceitos.txt] [modelo.bin]
 *                   conversa gerativa: pensa (mostra os pensamentos
 *                   do motor cognitivo) e responde — com o fato da
 *                   base, quando acha o conceito, ou gerando palavra
 *                   por palavra com a rede, mostrando as 3
 *                   candidatas de cada passo (usa conversa.bin
 *                   quando existe e nenhum modelo foi passado;
 *                   salva a memória ao sair com /sair)
 *   abr memoria [memoria.txt]  mostra o estado da memória salva
 *   abr perguntar "pergunta" [base] [memoria.txt] [modelo.bin]
 *                   pensa sobre a pergunta e responde (mostra os
 *                   pensamentos intermediários)
 *   abr pensar [base] [memoria.txt] [modelo.bin]  modo interativo
 *                   do motor cognitivo (/sair salva a memória)
 *   abr demo-cognicao  demonstra o motor cognitivo com perguntas
 *                   sobre os conceitos de data/conceitos.txt
 *   abr demo-mental  demonstra o ambiente mental (v0.9.0)
 *   abr servir [porta] [memoria.txt] [conceitos.txt] [modelo.bin]
 *                   interface de chat web (v0.9.2)
 *   abr demo-integracao  demonstra a integração (portada da
 *                   v1.0.0 local): duas vias da linguagem, SGC
 *                   multi-frase, identidade e autobiografia
 *   abr identidade [identidade.txt]  mostra a identidade do ABR
 *   abr autobiografia [hipocampo.bin] [log] [vm-plugins.txt]
 *                   resume a história a partir do hipocampo real
 *   abr observar <pasta> [modelo] [epocas]  treino autônomo (v0.9.3):
 *                   treina cada .txt novo da pasta e move para
 *                   <pasta>/treinados/ (padrão: conversa.bin, 50 épocas)
 *                   — o `conversar` e o `servir` também aprendem
 *                   sozinhos com as conversas (log em data/conversas.txt)
 */
#define _POSIX_C_SOURCE 200809L /* clock_gettime, getrusage com -std=c11 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>

/* ---------- interface do terminal ----------
 * Cores ANSI só quando a saída é um terminal de verdade (TTY);
 * em pipe/arquivo, tudo sai texto puro. O raciocínio continua
 * sempre visível — só que organizado. */
static const char *UI_RESET = "";
static const char *UI_DIM = "";
static const char *UI_ABR = "";
static const char *UI_VOCE = "";
static const char *UI_OK = "";
static const char *UI_NAO = "";
static int UI_TTY = 0;          /* 1 = saída num terminal (interativo) */

static void ui_init(void)
{
    if (isatty(1)) {
        UI_TTY = 1;
        UI_RESET = "\033[0m";
        UI_DIM = "\033[2m";
        UI_ABR = "\033[1;32m";
        UI_VOCE = "\033[1;36m";
        UI_OK = "\033[32m";
        UI_NAO = "\033[31m";
    }
}
#include "core/brain.h"
#include "core/life.h"
#include "core/nucleo5.h"
#include "core/cerebro_geracao.h"
#include "core/nucleo_memoria.h"
#include "runtime/scheduler.h"
#include "language/tokenizer.h"
#include "network/autoregressive.h"
#include "network/tags_abr.h"
#include "training/continuous.h"
#include "training/autonomo.h"
#include "knowledge/concept.h"
#include "memory/memory.h"
#include "cognition/thinking.h"
#include "cognition/conversa.h"
#include "cognition/emocao.h"
#include "cognition/preferencia.h"
#include "cognition/modelo_pensamento.h"
#include "cognition/modelo_calculo.h"
#include "cognition/modelo_imaginacao.h"
#include "cognition/modelos_ligacao.h"
#include "cognition/aprendizado.h"
#include "cognition/emocao_dashboard.h"
#include "language/generation.h"
#include "mental/simulation.h"
#include "web/server.h"
#include "vm/vm.h"
#include "vm/visao_falsa.h"
#include "vm/transporte.h"
#include "vm/cliente.h"
#include "visao/visao.h"
#include "visao/tags.h"
#include "language/structural.h"
#include "language/semantic.h"
#include "language/sgc.h"
#include "identity/identity.h"
#include "identity/autobiografia.h"

#define ABR_VERSION "0.9.3"
#define AR_TREINAR_MAX_BYTES (8 * 1024 * 1024)  /* arquivo de treino: até 8 MB (dataset v6 passa de 2 MB) */

/* Extrai a flag --char / --caracteres de argv (a partir de argv[2]):
 * devolve 1 se estava presente (e a remove, compactando argv) ou 0.
 * Só vale para os comandos de treino/geração/conversa; nos demais,
 * a flag nem é procurada. */
static int extrair_flag_char(int *argc, char **argv)
{
    int a, achou = 0;
    for (a = 2; a < *argc; a++) {
        if (strcmp(argv[a], "--char") == 0 ||
            strcmp(argv[a], "--caracteres") == 0) {
            int b;
            achou = 1;
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        }
    }
    return achou;
}

/* Extrai a flag --cerebro de argv (a partir de argv[2]): devolve 1
 * se estava presente (e a remove) ou 0. Só vale para gerar e
 * conversar, junto com --char: a geração nasce do núcleo, não da
 * tabela. */
static int extrair_flag_cerebro(int *argc, char **argv)
{
    int a, achou = 0;
    for (a = 2; a < *argc; a++) {
        if (strcmp(argv[a], "--sem-cerebro") == 0) {
            int b;
            achou = -1;
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        } else if (strcmp(argv[a], "--cerebro") == 0) {
            int b;
            achou = 1;
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        }
    }
    return achou;
}

/* Extrai a flag --mlp / --mlp=H de argv (a partir de argv[2]):
 * devolve H (unidades escondidas) ou 0 se ausente; --mlp sem
 * número devolve -1 (H = dimensão do modelo, resolvido depois de
 * carregar/criar a rede). Só vale para treinar/continuar/retomar:
 * ativa a camada escondida (formato v5); num modelo que já tem
 * MLP, a flag só valida o tamanho. */
static int extrair_flag_mlp(int *argc, char **argv)
{
    int a, achou = 0;
    for (a = 2; a < *argc; a++) {
        int h = 0;
        if (strcmp(argv[a], "--mlp") == 0)
            h = -1;
        else if (strncmp(argv[a], "--mlp=", 6) == 0)
            h = atoi(argv[a] + 6);
        if (h != 0) {
            int b;
            achou = h;
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        }
    }
    return achou;
}

/* Extrai a flag --dim=N de argv (a partir de argv[2]): devolve N
 * ou 0 se ausente. Só vale para treinar (cria o modelo com outra
 * dimensão; nos demais comandos a dimensão vem do arquivo). */
static int extrair_flag_dim(int *argc, char **argv)
{
    int a, achou = 0;
    for (a = 2; a < *argc; a++) {
        if (strncmp(argv[a], "--dim=", 6) == 0) {
            int b;
            achou = atoi(argv[a] + 6);
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        }
    }
    return achou;
}

/* Extrai a flag --lr=X de argv (a partir de argv[2]): devolve X
 * ou 0 se ausente; -1 se o valor for inválido. Só vale para
 * continuar/retomar: troca a taxa de aprendizado do treino (o
 * ajuste fino de um modelo já afiado pede lr bem menor que a do
 * treino original — com a lr cheia, uma época de dataset pequeno
 * apaga a ortografia aprendida). A lr nova fica salva no modelo. */
static double extrair_flag_lr(int *argc, char **argv)
{
    int a;
    double achou = 0.0;
    for (a = 2; a < *argc; a++) {
        if (strncmp(argv[a], "--lr=", 5) == 0) {
            int b;
            char *fim = NULL;
            achou = strtod(argv[a] + 5, &fim);
            if (!fim || *fim != '\0' || achou <= 0.0 || achou > 1.0)
                achou = -1.0;
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        }
    }
    return achou;
}

/* Aplica o pedido --mlp numa rede já criada/carregada: ativa a
 * camada escondida (H = dimensão quando mlp_req == -1, com a
 * inicialização identidade que preserva a função atual) ou valida
 * o tamanho de um MLP já existente. Devolve 1 e imprime o erro em
 * divergência, 0 caso contrário. mlp_req 0 = flag não passada. */
static int aplicar_mlp(AutoregressiveNet *net, int mlp_req,
                       const char *modelo)
{
    int h;
    if (mlp_req == 0)
        return 0;
    if (net->attn) {
        printf("erro: modelo com atenção não usa --mlp (arquiteturas diferentes)\n");
        return 1;
    }
    h = mlp_req < 0 ? net->dim : mlp_req;
    if (h < 1 || h > AR_MLP_MAX_H) {
        printf("erro: --mlp=%d fora do intervalo 1..%d\n", mlp_req,
               AR_MLP_MAX_H);
        return 1;
    }
    if (net->mlp_h == h)
        return 0;
    if (net->mlp_h != 0) {
        printf("erro: o modelo '%s' já tem camada MLP de %d unidades; "
               "--mlp=%d diverge\n", modelo, net->mlp_h, h);
        return 1;
    }
    if (ar_mlp_ativar(net, h) != 0) {
        printf("erro: nao consegui ativar a camada MLP de %d unidades\n",
               h);
        return 1;
    }
    printf("camada MLP ativada: %d unidades escondidas (tanh)%s\n", h,
           h == net->dim ? " — inicialização identidade (parte da "
                           "função atual)"
                         : "");
    return 0;
}

/* Pedido de atenção da CLI: --atencao e/ou qualquer flag de
 * configuração (--cabecas=N, --camadas=N, --contexto=N, --ff=N;
 * --dim=N entra pelo dim_req de sempre). Campo 0 = não pedido:
 * na criação resolve o padrão, num modelo que já tem atenção só
 * valida o que foi pedido. */
typedef struct {
    int ativa;
    int tags;   /* --tags=2 próprias, --tags-antigas=1 */
    int contexto;
    int dim;
    int cabecas;
    int camadas;
    int ff;
} PedidoAtencao;

/* Extrai uma flag --nome=N de argv: devolve N, 0 se ausente ou
 * -1 se o valor não for um inteiro positivo limpo. */
static int extrair_flag_config(int *argc, char **argv, const char *nome)
{
    int a, achou = 0;
    size_t len = strlen(nome);
    for (a = 2; a < *argc; a++) {
        if (strncmp(argv[a], nome, len) == 0 && argv[a][len] == '=') {
            int b;
            char *fim = NULL;
            long valor = strtol(argv[a] + len + 1, &fim, 10);
            achou = (fim && *fim == '\0' && valor > 0 &&
                     valor <= 100000) ? (int)valor : -1;
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        }
    }
    return achou;
}

static PedidoAtencao extrair_pedido_atencao(int *argc, char **argv)
{
    PedidoAtencao pedido;
    int a;
    memset(&pedido, 0, sizeof(pedido));
    for (a = 2; a < *argc; a++) {
        if (strcmp(argv[a], "--atencao") == 0 ||
            strcmp(argv[a], "--tags") == 0 ||
            strcmp(argv[a], "--tags-antigas") == 0) {
            if (strcmp(argv[a], "--tags") == 0)
                pedido.tags = ABR_TAGS_PROPRIAS;
            if (strcmp(argv[a], "--tags-antigas") == 0)
                pedido.tags = ABR_TAGS_ANTIGAS;
            int b;
            pedido.ativa = 1;
            for (b = a; b + 1 < *argc; b++)
                argv[b] = argv[b + 1];
            (*argc)--;
            a--;
        }
    }
    pedido.cabecas = extrair_flag_config(argc, argv, "--cabecas");
    pedido.camadas = extrair_flag_config(argc, argv, "--camadas");
    pedido.contexto = extrair_flag_config(argc, argv, "--contexto");
    pedido.ff = extrair_flag_config(argc, argv, "--ff");
    if (pedido.cabecas || pedido.camadas || pedido.contexto ||
        pedido.ff)
        pedido.ativa = 1; /* configurar implica --atencao */
    return pedido;
}

/* Aplica o pedido de atenção: valida a configuração pedida,
 * ativa numa rede nova ou confere num modelo que já a tem.
 * Modelo já treinado sem atenção NÃO é convertido em silêncio
 * (arquitetura nova = treino novo). */
static int aplicar_atencao(AutoregressiveNet *net,
                           const PedidoAtencao *pedido,
                           const char *modelo)
{
    if (!pedido->ativa)
        return 0;
    if (pedido->contexto < 0 || pedido->contexto > 512 ||
        pedido->dim < 0 || pedido->dim > 1024 ||
        pedido->cabecas < 0 || pedido->cabecas > 128 ||
        pedido->camadas < 0 || pedido->camadas > 32 ||
        pedido->ff < 0 || pedido->ff > 8192) {
        printf("erro: configuração de atenção fora do intervalo "
               "(contexto 4..512, dim 4..1024, cabecas 1..128, "
               "camadas 1..32, ff 4..8192)\n");
        return 1;
    }
    if (pedido->dim > 0 && pedido->cabecas > 0 &&
        pedido->dim % pedido->cabecas != 0) {
        printf("erro: --dim=%d não é divisível por --cabecas=%d\n",
               pedido->dim, pedido->cabecas);
        return 1;
    }
    if (net->attn) {
        AtencaoNet *a = net->attn;
        /* Contexto maior que o do modelo = migração de janela
         * (pesos preservados, posicionais interpolados), não
         * arquitetura nova. Contexto menor continua divergência. */
        if (pedido->contexto > a->contexto &&
            !pedido->dim && !pedido->cabecas && !pedido->camadas &&
            !pedido->ff) {
            int velho = a->contexto;
            if (ar_atencao_expandir_contexto(net, pedido->contexto) != 0) {
                printf("erro: não consegui expandir o contexto de '%s'\n",
                       modelo);
                return 1;
            }
            printf("contexto expandido: %d -> %d caracteres (pesos preservados, posicionais interpolados; %zu parâmetros, cache KV %.2f MiB)\n",
                   velho, a->contexto, atn_n_params(a),
                   (double)atn_bytes_cache_kv(a) / 1048576.0);
            if (pedido->tags)
                net->formato_tags = pedido->tags;
            return 0;
        }
        /* Camadas/FF maiores = migração de arquitetura com
         * função preservada (pesos antigos intactos, partes
         * novas com saída zerada), não treino novo. */
        if (!pedido->dim && !pedido->cabecas &&
            (!pedido->contexto || pedido->contexto == a->contexto) &&
            ((pedido->camadas && pedido->camadas > a->camadas) ||
             (pedido->ff && pedido->ff > a->ff)) &&
            (!pedido->camadas || pedido->camadas >= a->camadas) &&
            (!pedido->ff || pedido->ff >= a->ff)) {
            int velhas = a->camadas, velho_ff = a->ff;
            if (ar_atencao_expandir_camadas_ff(
                    net, pedido->camadas, pedido->ff) != 0) {
                printf("erro: não consegui expandir a arquitetura de '%s'\n",
                       modelo);
                return 1;
            }
            printf("arquitetura expandida: %d -> %d camadas, ff %d -> %d (função preservada, pesos antigos intactos; %zu parâmetros, %.2f MiB de pesos, cache KV %.2f MiB)\n",
                   velhas, a->camadas, velho_ff, a->ff,
                   atn_n_params(a),
                   (double)atn_bytes_pesos(a) / 1048576.0,
                   (double)atn_bytes_cache_kv(a) / 1048576.0);
            if (pedido->tags)
                net->formato_tags = pedido->tags;
            return 0;
        }
        if ((pedido->contexto && pedido->contexto != a->contexto) ||
            (pedido->dim && pedido->dim != a->dim) ||
            (pedido->cabecas && pedido->cabecas != a->cabecas) ||
            (pedido->camadas && pedido->camadas != a->camadas) ||
            (pedido->ff && pedido->ff != a->ff)) {
            printf("erro: o modelo '%s' já tem atenção %d cabeças, "
                   "dim %d, %d camadas, contexto %d, ff %d; a "
                   "configuração pedida diverge (arquitetura nova "
                   "= treino novo)\n",
                   modelo, a->cabecas, a->dim, a->camadas,
                   a->contexto, a->ff);
            return 1;
        }
        if (pedido->tags)
            net->formato_tags = pedido->tags;
        return 0;
    }
    if (ar_atencao_ativar_config(net, pedido->contexto, pedido->dim,
                                 pedido->cabecas, pedido->camadas,
                                 pedido->ff) != 0) {
        printf("erro: --atencao só cria atenção em modelo de caracteres novo; '%s' já foi treinado sem atenção — treine um modelo novo com --atencao --char\n",
               modelo);
        return 1;
    }
    if (pedido->tags)
        net->formato_tags = pedido->tags;
    printf("atenção causal ativada: %d cabeças, dim %d, %d camadas, contexto %d, ff %d, %zu parâmetros (%.2f MiB de pesos, cache KV %.2f MiB) — formato v6\n",
           net->attn->cabecas, net->attn->dim, net->attn->camadas,
           net->attn->contexto, net->attn->ff,
           atn_n_params(net->attn),
           (double)atn_bytes_pesos(net->attn) / 1048576.0,
           (double)atn_bytes_cache_kv(net->attn) / 1048576.0);
    return 0;
}

/* Modo do cérebro: temporal por padrão (a cadeia de disparos
 * preserva a ordem); ABR_CEREBRO_MODO=uniforme alterna para o
 * modo uniforme (todos os caracteres do contexto juntos). */
static int cerebro_modo_temporal(void)
{
    const char *m = getenv("ABR_CEREBRO_MODO");
    return !(m && strcmp(m, "uniforme") == 0);
}

/* Erro de modo: a flag --char (ou a falta dela) diverge do modo do
 * modelo carregado. O modo do arquivo manda; a flag só valida.
 * Devolve 1 e imprime o erro quando há divergência, 0 caso contrário.
 * char_req: -1 = flag não passada, 0 = palavra, 1 = caracteres. */
static int erro_modo(const char *modelo, int char_req, int char_mode)
{
    if (char_req < 0 || char_req == char_mode)
        return 0;
    printf("erro: o modelo '%s' é de %s; rode %s --char\n", modelo,
           char_mode ? "caracteres" : "palavras",
           char_req ? "com" : "sem");
    return 1;
}

static void usage(const char *prog)
{
    printf("ABR %s — Artificial Brain Runtime\n", ABR_VERSION);
    printf("Uso:\n");
    printf("  %s --version        mostra a versão\n", prog);
    printf("  %s demo             demonstra o Núcleo Neural\n", prog);
    printf("  %s demo-vivo        demonstra o Sistema Neural Vivo\n", prog);
    printf("  %s nucleo           semeia 2.000 neurônios (teto: 5 milhões) e mede a ativação esparsa\n", prog);
    printf("  %s nucleo cheio     materializa o núcleo compacto de 5M (INT8, 4 B/sinapse) e mede a RAM\n", prog);
    printf("  %s tokens \"texto\"   codifica e decodifica um texto\n", prog);
    printf("  %s treinar <arq.txt> [epocas] [saida] [--char] [--mlp[=H]] [--atencao] [--cabecas=N] [--camadas=N] [--dim=N] [--contexto=N] [--ff=N]  treina a rede e salva o modelo (padrão: 100 épocas, abr.bin)\n", prog);
    printf("  %s continuar <modelo> <novo.txt> [epocas] [saida] [replay.txt] [--char] [--mlp[=H]] [--lr=X]  continua o treino com texto novo (padrão: 50 épocas, atualiza o modelo)\n", prog);
    printf("  %s retomar <checkpoint> <texto.txt> [epocas] [saida] [--char] [--mlp[=H]] [--lr=X]  continua um treino interrompido (padrão: 50 épocas)\n", prog);
    printf("  %s info <modelo>  mostra os dados do modelo salvo\n", prog);
    printf("  %s gerar \"texto\" [n] [modelo] [-v] [--char] [--cerebro]  gera texto a partir do prompt (padrão: 20 tokens, abr.bin; -v mostra as 3 candidatas de cada palavra gerada)\n", prog);
    printf("  %s aprender <arquivo.txt> [base]  aprende conceitos [CONCEITO] (padrão: conceitos.txt)\n", prog);
    printf("  %s conceito <nome> [base]  mostra um conceito e suas relações\n", prog);
    printf("  %s conceitos [base]  lista os conceitos da base\n", prog);
    printf("  %s frases <base> [saida]  gera frases de treino dos conceitos (padrão: conceitos-treino.txt)\n", prog);
    printf("  %s ensinar <base> [modelo] [epocas]  treina a rede com as frases dos conceitos (padrão: abr.bin, 50 épocas)\n", prog);
    printf("  %s demo-memoria   demonstra o sistema de memória\n", prog);
    printf("  %s conversar [memoria.txt] [conceitos.txt] [modelo.bin] [--char] [--cerebro]  conversa gerativa com o ambiente mental (testa a resposta antes de dizer; comandos: /memoria /consolidar /episodios /associar A B /identidade /autobiografia /preferencias /dormir /sair; aprende com as conversas; com identidade formalizada; pensamento/cálculo/imaginação ligados se os .bin estiverem ao lado do modelo, ABR_MODELOS=0 desliga)\n", prog);
    printf("  %s memoria [memoria.txt]  mostra o estado da memória salva (padrão: memoria.txt)\n", prog);
    printf("  %s perguntar \"pergunta\" [base] [memoria.txt] [modelo.bin]  pensa e simula antes de responder (mostra os pensamentos, as hipóteses testadas e o estado interno)\n", prog);
    printf("  %s pensar [base] [memoria.txt] [modelo.bin]  modo interativo com o ambiente mental (/sair salva a memória)\n", prog);
    printf("  %s demo-cognicao  demonstra o motor cognitivo com perguntas sobre os conceitos\n", prog);
    printf("  %s demo-mental  demonstra o ambiente mental: hipóteses, avaliação, encadeamento e rejeição honesta\n", prog);
    printf("  %s demo-vm      demonstra a máquina virtual do cérebro: cirurgia de plugins (plugar visão falsa, associar, episódio, desplugar sem parar o núcleo)\n", prog);
    printf("  %s demo-vm2     demonstra a VM fase 2: plugin de visão de verdade em outro processo, por socket (características de imagem, associação, episódio, matar o plugin sem derrubar o cérebro)\n", prog);
    printf("  %s demo-vm3     demonstra a VM fase 3: página da cirurgia no servir (/cirurgia, /api/vm) + porta ACAO com gânglios da base (candidatos, seleção, recompensa, convergência)\n", prog);
    printf("  %s demo-vm4     demonstra a VM fase 4: visão clássica em fluxo (pasta de quadros, movimento/direção, limiar anti-inundação, associação e episódio) — sem modelo externo (regra: não misturar modelos)\n", prog);
    printf("  %s visao [host] <porta> [--nome N] [--saliencia X] [--segurar] <imagem.ppm|pgm> [...]  plugin de visão clássica (código próprio): características + movimento para a porta VISAO (padrão host 127.0.0.1)\n", prog);
    printf("  %s visao [host] <porta> --fluxo <pasta> [--intervalo-ms N] [--limiar X] [--max-quadros N] [--uma-vez]  visão em fluxo: observa quadros PPM/PGM novos da pasta (câmera do telefone alimenta a pasta; ver CAMERA.md)\n", prog);
    printf("  %s demo-tags [pasta]  ciclo de acerto de tags: dataset em arquivos .tags.txt (padrão data/tags, gera o inicial se não houver), ensino adaptativo por erro e medição de precisão/revocação/top-1 em treino e teste\n", prog);
    printf("  %s tags-treinar [pasta] [rodadas] [registro]  incorpora manifesto .tags.txt novo/editado da pasta (dedup por hash, sem retreinar o já incorporado) e salva as associações no registro da VM (padrão: data/tags, 15, vm-plugins.txt)\n", prog);
    printf("  %s tags-provar [pasta] [registro]  prova as tags do conjunto de teste com as associações salvas no registro (visão sozinha, sem ensinar)\n", prog);
    printf("  %s demo-integracao  demonstra a integração (portada da v1.0.0 local): duas vias da linguagem, SGC multi-frase com coerência e anti-repetição (tabela, caracteres e cérebro), identidade persistente e autobiografia sobre o hipocampo real\n", prog);
    printf("  %s identidade [identidade.txt]  mostra a identidade do ABR (carrega do arquivo quando existe; senão, a padrão — e salva para editar)\n", prog);
    printf("  %s autobiografia [hipocampo.bin] [log] [vm-plugins.txt]  resume a história do ABR a partir dos episódios reais do hipocampo, do log e das associações da VM (padrão: hipocampo.bin, data/conversas.txt, vm-plugins.txt)\n", prog);
    printf("  %s servir [porta] [memoria.txt] [conceitos.txt] [modelo.bin]  interface de chat web em http://127.0.0.1:PORTA (só local; padrão: 8080, memoria.txt, data/conceitos.txt, conversa.bin)\n", prog);
    printf("  %s observar <pasta> [modelo] [epocas]  treino autônomo: treina cada .txt novo da pasta e move para <pasta>/treinados/ (padrão: conversa.bin, 50 épocas; o `servir` varre data/novos/ ao iniciar)\n", prog);
    printf("  %s preferencias [preferencias.bin]  lista o gosto aprendido por tema (valência, confiança, experiências; padrão: preferencias.bin)\n", prog);
    printf("  %s dormir [memoria.txt] [conceitos.txt] [modelo.bin]  sono: replay dos episódios salientes do hipocampo, consolidação e poda do núcleo (ver CEREBRO-HUMANO.md)\n", prog);
    printf("  make test         roda a suíte de testes (alvo do Makefile)\n");
    printf("  --char  modo caracteres: gera letra por letra com alfabeto fixo de 127 caracteres (acentos, símbolos, matemática, emojis) (ver MODO-CARACTERES.md); em treinar, cria o modelo; nos demais, só valida o modo do arquivo\n");
    printf("  --mlp[=H]  camada escondida MLP (tanh) sobre a média de contexto, formato v5 (ver MODELO.md §13.5d e CEREBRO-GERACAO.md); sem número, H = dimensão do modelo e a inicialização é identidade (parte da função atual); num modelo que já tem MLP, só valida o tamanho; o cérebro realiza a camada como grupos de neurônios com limiares diferentes\n");
    printf("  --atencao  atenção causal de verdade (transformer pequeno do zero, formato v6, implica --char): a ordem do contexto entra no cálculo, em vez da média que apaga a ordem; só cria em modelo novo — modelo já treinado sem atenção não é convertido em silêncio (ver ATENCAO.md)\n");
    printf("  --tags  tags próprias do ABR (<|FALA|>/<|PENSAMENTO|>/<|ABR|>/<|FIM|>, <|VISAO|>, <|TEXTO|>/<|CONTINUA|>, dataset v8; implica --atencao --char); --tags-antigas usa o sistema antigo (<|PROMPT|>/<|THINK|>...) só para compatibilidade\n");
    printf("  %s visao-nomear <imagem.ppm|pgm> [modelo.bin]  o órgão de visão extrai as características e o cérebro de linguagem (modelo com tags) nomeia o que vê\n", prog);
    printf("  --cabecas=N --camadas=N --contexto=N --ff=N  configuração da atenção ao criar o modelo (padrão: 4 cabeças, 3 camadas, contexto 224, ff = 4*dim; sem --dim, a dim sobe para cabecas*8 quando 96 não divide — 20 cabeças -> dim 160); num modelo que já tem atenção, só valida\n");
    printf("  --dim=N  dimensão dos embeddings ao criar o modelo em treinar (padrão: 16 palavras, 64 caracteres); nos demais comandos a dimensão vem do arquivo\n");
    printf("  --cerebro  geração no cérebro (só com --char): o modelo é importado para dentro do núcleo e a geração nasce da ativação dos neurônios, sem consultar a tabela (ver CEREBRO-GERACAO.md); modo temporal por padrão, ABR_CEREBRO_MODO=uniforme alterna para o uniforme; ABR_CEREBRO_SOFTMAX_T=<T> calibra as probs (padrão 4,0, medido); ABR_CEREBRO_TEMP=<T> amostra entre as 3 maiores (padrão 1,0 = argmax)\n");
}

static int demo(void)
{
    Brain b;
    brain_init(&b);

    /* Regiões: entrada (2 neurônios), processamento (2), saída (1). */
    int r_in = brain_add_region(&b, "entrada");
    int r_proc = brain_add_region(&b, "processamento");
    int r_out = brain_add_region(&b, "saida");
    int n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n2 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n3 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n4 = brain_add_neuron(&b, r_out, NEURON_SPEC_SAIDA);

    /* Cadeia: entrada -> processamento -> saída. */
    int s02 = brain_connect(&b, n0, n2, 0.7);
    int s12 = brain_connect(&b, n1, n2, 0.6);
    int s23 = brain_connect(&b, n2, n3, 0.7);
    int s34 = brain_connect(&b, n3, n4, 0.7);

    printf("ABR %s — demo do Núcleo Neural\n", ABR_VERSION);
    printf("rede: %d regioes, %d neuronios, %d sinapses\n",
           3, 5, 4);
    printf("  entrada: n0 n1 | processamento: n2 n3 | saida: n4\n");
    printf("  sinapses: n0->n2 (0.70) n1->n2 (0.60) n2->n3 (0.70) n3->n4 (0.70)\n");
    printf("estimulo: 2.0 em n0 e n1 a cada passo, 12 passos\n\n");

    Synapse *s = web_synapse(&b.web, (size_t)s02);
    printf("peso n0->n2 antes: %.4f\n\n", s ? s->weight : -1.0);

    int step;
    for (step = 1; step <= 12; step++) {
        brain_inject(&b, n0, 2.0);
        brain_inject(&b, n1, 2.0);
        brain_step(&b);
        printf("passo %d: n0=%d n1=%d n2=%d n3=%d n4=%d | disparos: %llu | atividade: %.0f%%\n",
               step,
               (int)web_neuron(&b.web, n0)->activation,
               (int)web_neuron(&b.web, n1)->activation,
               (int)web_neuron(&b.web, n2)->activation,
               (int)web_neuron(&b.web, n3)->activation,
               (int)web_neuron(&b.web, n4)->activation,
               (unsigned long long)b.total_firings,
               brain_activity(&b) * 100.0);
    }

    s = web_synapse(&b.web, (size_t)s02);
    printf("\npeso n0->n2 depois: %.4f (Hebb fortaleceu a conexão usada)\n",
           s ? s->weight : -1.0);
    s = web_synapse(&b.web, (size_t)s12);
    printf("peso n1->n2 depois: %.4f\n", s ? s->weight : -1.0);
    s = web_synapse(&b.web, (size_t)s23);
    printf("peso n2->n3 depois: %.4f\n", s ? s->weight : -1.0);
    s = web_synapse(&b.web, (size_t)s34);
    printf("peso n3->n4 depois: %.4f\n", s ? s->weight : -1.0);
    printf("\nenergia n0: %.2f | fadiga n0: %.2f | disparos de n0: %llu\n",
           web_neuron(&b.web, n0)->energy,
           web_neuron(&b.web, n0)->fatigue,
           (unsigned long long)web_neuron(&b.web, n0)->fired_count);

    brain_free(&b);
    return 0;
}

/* Demo do Sistema Neural Vivo: mesma rede da demo, mais um neurônio
 * de memória (n5) com uma sinapse que nunca é usada (n5->n2, 0.40).
 * Estímulo nos ciclos 1-6; depois a rede descansa. Mostra a
 * recuperação de energia/fadiga no repouso e a sinapse sem uso
 * enfraquecendo até ser desativada. */
static int demo_vivo(void)
{
    Brain b;
    Scheduler s;
    brain_init(&b);

    int r_in = brain_add_region(&b, "entrada");
    int r_proc = brain_add_region(&b, "processamento");
    int r_out = brain_add_region(&b, "saida");
    int r_mem = brain_add_region(&b, "memoria");
    int n0 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n1 = brain_add_neuron(&b, r_in, NEURON_SPEC_ENTRADA);
    int n2 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n3 = brain_add_neuron(&b, r_proc, NEURON_SPEC_GERAL);
    int n4 = brain_add_neuron(&b, r_out, NEURON_SPEC_SAIDA);
    int n5 = brain_add_neuron(&b, r_mem, NEURON_SPEC_MEMORIA);

    brain_connect(&b, n0, n2, 0.7);
    brain_connect(&b, n1, n2, 0.6);
    brain_connect(&b, n2, n3, 0.7);
    brain_connect(&b, n3, n4, 0.7);
    int s_unused = brain_connect(&b, n5, n2, 0.4);

    scheduler_init(&s, &b);

    printf("ABR %s — demo do Sistema Neural Vivo\n", ABR_VERSION);
    printf("rede: 4 regioes, 6 neuronios, 5 sinapses (n5->n2 nunca e usada)\n");
    printf("estimulo: 2.0 em n0 e n1 nos ciclos 1-6; depois a rede descansa\n");
    printf("sinapse sem uso enfraquece 10%% por ciclo apos 5 passos e cai abaixo de 0.10\n\n");

    int cycle;
    for (cycle = 1; cycle <= 20; cycle++) {
        if (cycle <= 6) {
            scheduler_inject(&s, n0, 2.0);
            scheduler_inject(&s, n1, 2.0);
        }
        scheduler_cycle(&s);
        Synapse *u = web_synapse(&b.web, (size_t)s_unused);
        printf("ciclo %2d: %s | atividade: %.0f%% | energia n0: %.2f | fadiga n0: %.2f | n5->n2: %.4f (%s)\n",
               cycle,
               s.rest_mode ? "repouso" : "ativo  ",
               brain_activity(&b) * 100.0,
               web_neuron(&b.web, n0)->energy,
               web_neuron(&b.web, n0)->fatigue,
               u ? u->weight : -1.0,
               u && u->active ? "ativa" : "podada");
    }

    printf("\nciclos: %llu | ciclos de repouso: %llu | sinapses enfraquecidas: %llu | podadas: %llu\n",
           (unsigned long long)s.cycles,
           (unsigned long long)s.rest_cycles,
           (unsigned long long)s.life.decayed,
           (unsigned long long)s.life.pruned);
    printf("energia n0: %.2f | fadiga n0: %.2f | disparos de n0: %llu\n",
           web_neuron(&b.web, n0)->energy,
           web_neuron(&b.web, n0)->fatigue,
           (unsigned long long)web_neuron(&b.web, n0)->fired_count);

    /* População padrão do núcleo: semear até LIFE_DEFAULT_NEURONS —
     * cada neurônio novo já nasce com sinapses. */
    life_seed(&s.life, &b, LIFE_DEFAULT_NEURONS);
    printf("\npopulacao padrao: %d neuronios | rede agora: %zu neuronios, %zu sinapses | nascidos no total: %llu\n",
           LIFE_DEFAULT_NEURONS, b.web.n_neurons, b.web.n_synapses,
           (unsigned long long)s.life.born);

    brain_free(&b);
    return 0;
}

/* Núcleo em escala: o teto é de 5 milhões de neurônios, mas a
 * semeadura é só a padrão (2.000) — crescer até o teto é gradual,
 * em lotes, pelo desenvolvimento (life_develop), nunca de uma vez:
 * semear 5M custaria ~1,2 GB de RAM e travaria o celular. O comando
 * semeia os 2.000 (cada um já nasce com 3 sinapses, ligadas a
 * neurônios anteriores por escolha determinística, no espírito de
 * life_birth), injeta um estímulo espalhado por eles e roda 100
 * passos medindo o custo da ativação esparsa. */
static double nucleo_agora(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int cmd_nucleo(void)
{
    Brain b;
    int regs[4];
    const char *nomes[4] = {"entrada", "processamento", "saida", "memoria"};
    const int specs[4] = {NEURON_SPEC_ENTRADA, NEURON_SPEC_GERAL,
                          NEURON_SPEC_SAIDA, NEURON_SPEC_MEMORIA};
    const int teto = LIFE_MAX_NEURONS;       /* 5.000.000 (capacidade) */
    const int semeados = LIFE_DEFAULT_NEURONS; /* 2.000 (semeadura padrão) */
    const int lote = 100000;
    double t0, t_seed, t1, maior_fileira = 0;
    int id, ciclo;
    struct rusage ru;

    brain_init(&b);
    for (id = 0; id < 4; id++)
        regs[id] = brain_add_region(&b, nomes[id]);

    printf("ABR %s — núcleo em escala (teto: %d neurônios; semeadura padrão: %d)\n",
           ABR_VERSION, teto, semeados);
    printf("semeando %d neurônios (o crescimento até o teto é gradual, nunca gigante de uma vez)...\n",
           semeados);

    t0 = nucleo_agora();
    for (id = 0; id < semeados; id++) {
        int r = id % 4;
        int novo = brain_add_neuron(&b, regs[r], specs[r]);
        int link;
        if (novo < 0) {
            printf("erro: sem memória na semeadura (id %d)\n", id);
            brain_free(&b);
            return 1;
        }
        for (link = 0; link < 3 && novo > 0; link++) {
            uint64_t h = (uint64_t)novo * 31u + (uint64_t)link * 17u + 7u;
            int outro = (int)(h % (uint64_t)novo);
            if (link % 2 == 0)
                brain_connect(&b, outro, novo, LIFE_BIRTH_WEIGHT);
            else
                brain_connect(&b, novo, outro, LIFE_BIRTH_WEIGHT);
        }
        if ((id + 1) % lote == 0)
            printf("  %7d neurônios | %7zu sinapses | %.1fs\n",
                   id + 1, b.web.n_synapses, nucleo_agora() - t0);
    }
    printf("  %7d neurônios | %7zu sinapses | %.1fs\n",
           semeados, b.web.n_synapses, nucleo_agora() - t0);
    t_seed = nucleo_agora() - t0;

    /* Estímulo espalhado: 1024 neurônios distribuídos pela população
     * semeada (um a cada ~2), para que a fileira encha de verdade.
     * Com peso 0,1, uma única sinapse nunca dispara o vizinho (o
     * potencial satura em 0,1/(1-0,85) = 0,67 < limiar 1,0), então
     * o tamanho da fileira é dado pela largura do estímulo — e não
     * pela janela. Cada estimulado toca ~1 alvo, e a janela de 500
     * passos segura todos na fileira durante a medição. */
    for (id = 0; id < 1024; id++)
        brain_inject(&b, (id * semeados) / 1024, 2.0);

    t1 = nucleo_agora();
    for (ciclo = 0; ciclo < 100; ciclo++) {
        brain_step(&b);
        if ((double)brain_active_count(&b) > maior_fileira)
            maior_fileira = (double)brain_active_count(&b);
    }

    getrusage(RUSAGE_SELF, &ru);
    printf("\nresultado:\n");
    printf("  teto do núcleo: %d neurônios | semeados: %zu | sinapses: %zu\n",
           teto, b.web.n_neurons, b.web.n_synapses);
    printf("  tempo de semeadura: %.2f s\n", t_seed);
    printf("  fileira ativa: %zu agora | pico de %d nos 100 passos (de %zu neurônios)\n",
           brain_active_count(&b), (int)maior_fileira, b.web.n_neurons);
    printf("  disparos totais: %llu | tempo médio por passo: %.3f ms\n",
           (unsigned long long)b.total_firings,
           (nucleo_agora() - t1) / 100.0 * 1000.0);
    printf("  memória do processo (ru_maxrss): %ld KB (%.0f MB)\n",
           ru.ru_maxrss, (double)ru.ru_maxrss / 1024.0);

    /* A divisão do núcleo compacto (5M, INT8): o plano de escala
     * do modo único — Ativação processa, Memória guarda o contexto
     * dos livros, Tokens é a porta das palavras. */
    {
        int r;
        printf("\n  divisão do núcleo compacto (5M, INT8, 4 B/sinapse):\n");
        for (r = 0; r < N5_N_REGIOES; r++) {
            size_t nn = n5_base_neuronios(r);
            printf("    %-10s %7zu neurônios (%zu%%) | %9zu sinapses (%d/neurônio)\n",
                   n5_regiao_nome(r), nn, n5_regiao_fracao(r),
                   nn * (size_t)n5_densidade(r), n5_densidade(r));
        }
        printf("    total: 5.000.000 neurônios | 100.000.000 sinapses\n");
        printf("    RAM estimada (base 5M): %.2f MiB | teto (6.310.720, 4 degraus): %.2f MiB (guarda: %d MiB)\n",
               (double)n5_bytes_estimados(N5_BASE_NEURONIOS) / 1048576.0,
               (double)n5_bytes_estimados(6310720) / 1048576.0,
               N5_RAM_MAX_MB);
    }

    /* Memória persistida: se um `conversar` já salvou o núcleo, o
     * próximo acorda de onde parou em vez de nascer zerado. */
    {
        size_t nf, sf, nn5, sn5;
        long bytes_nucleo;
        if (nucleo_info(NUCLEO_MEMORIA_PATH, &nf, &sf, &nn5, &sn5,
                         &bytes_nucleo) == 0)
            printf("\n  memória persistida: '%s' (%zu neurônios, %zu sinapses; compacto %zu neurônios, %zu sinapses; %ld bytes) — o próximo `conversar` restaura este núcleo.\n",
                   NUCLEO_MEMORIA_PATH, nf, sf, nn5, sn5, bytes_nucleo);
        else
            printf("\n  memória persistida: nenhuma (sem '%s' — o próximo `conversar` semeia um núcleo novo e o salva ao sair).\n",
                   NUCLEO_MEMORIA_PATH);
    }

    brain_free(&b);
    return 0;
}

/* Núcleo compacto em escala cheia: materializa os 5M de neurônios
 * com 100M de sinapses INT8, mostra a divisão por região e a RAM
 * medida, mede o passo esparso e demonstra o ciclo de vida
 * completo — crescimento por livros (sqrt), trava no teto e
 * reciclagem/poda. */
static int cmd_nucleo_cheio(void)
{
    Nucleo5 n;
    double t0, t1, t2;
    struct rusage ru;
    int r, ciclo, aplicados;
    double maior_fileira = 0;
    int w;

    n5_init(&n);
    printf("ABR %s — núcleo compacto em escala cheia (5M, INT8, 4 B/sinapse)\n",
           ABR_VERSION);
    t0 = nucleo_agora();
    if (n5_semear(&n, N5_BASE_NEURONIOS) != 0) {
        printf("erro: sem memória para semear 5M\n");
        n5_free(&n);
        return 1;
    }
    t1 = nucleo_agora();
    printf("semeados %zu neurônios em %.1fs\n",
           n5_n_neuronios(&n), t1 - t0);
    printf("\n  %-10s %10s %10s %12s\n", "região", "neurônios",
           "sinapses", "RAM (MiB)");
    for (r = 0; r < N5_N_REGIOES; r++) {
        size_t nn = n5_n_neuronios_regiao(&n, r);
        size_t ns = n5_n_sinapses_regiao(&n, r);
        double mib = (nn * 4.0 + ns * 4.0 +
                      (r == N5_TOKENS ? nn * 4.0 : 0.0)) / 1048576.0;
        printf("  %-10s %10zu %10zu %12.2f\n", n5_regiao_nome(r), nn,
               ns, mib);
    }
    printf("  %-10s %10zu %10zu %12.2f\n", "TOTAL",
           n5_n_neuronios(&n), n5_n_sinapses(&n),
           (double)n5_bytes(&n) / 1048576.0);
    printf("  RAM estimada: %.2f MiB | RAM alocada: %.2f MiB\n",
           (double)n5_bytes_estimados(N5_BASE_NEURONIOS) / 1048576.0,
           (double)n5_bytes(&n) / 1048576.0);

    /* Passo esparso: estimula 1024 neurônios de Tokens (palavras
     * 0..1023) e roda 100 passos medindo a fileira. */
    for (w = 0; w < 1024; w++)
        n5_estimular_palavra(&n, w);
    t2 = nucleo_agora();
    for (ciclo = 0; ciclo < 100; ciclo++) {
        n5_passo(&n);
        if ((double)n5_n_ativos(&n) > maior_fileira)
            maior_fileira = (double)n5_n_ativos(&n);
    }
    printf("\n  passo esparso (100 passos, 1024 estímulos): fileira pico %.0f | disparos %llu | %.3f ms/passo\n",
           maior_fileira, (unsigned long long)n5_disparos(&n),
           (nucleo_agora() - t2) / 100.0 * 1000.0);

    /* Crescimento: 16 livros -> floor(sqrt(16)) = 4 degraus (teto). */
    t2 = nucleo_agora();
    aplicados = n5_crescer_livros(&n, 16);
    printf("\n  crescimento (16 livros -> %d degraus, %.1fs): %zu neurônios | %zu sinapses | %.2f MiB\n",
           aplicados, nucleo_agora() - t2, n5_n_neuronios(&n),
           n5_n_sinapses(&n), (double)n5_bytes(&n) / 1048576.0);
    printf("  5º degrau: %s\n",
           n5_crescer_degrau(&n) == 1
               ? "TRAVADO (teto: 4 degraus / 512 MiB) — só reciclagem"
               : "cresceu (não devia!)");
    {
        int rec = n5_reciclar(&n);
        printf("  reciclagem no teto: %d neurônios fracos substituídos (herdando as conexões) | %llu sinapses podadas\n",
               rec, (unsigned long long)n.podadas);
    }
    getrusage(RUSAGE_SELF, &ru);
    printf("\n  memória do processo (ru_maxrss): %ld KB (%.0f MB)\n",
           ru.ru_maxrss, (double)ru.ru_maxrss / 1024.0);
    n5_free(&n);
    return 0;
}

/* Codifica um texto em ids de tokens e decodifica de volta. */
static int cmd_tokens(const char *text)
{
    Vocabulary v;
    int ids[256];
    char decoded[1024];
    int n, i;

    if (vocab_init(&v, 0) != 0) {
        printf("erro: nao consegui criar o vocabulario\n");
        return 1;
    }
    n = tokenizer_encode(&v, text, ids, 256);
    if (n < 0) {
        printf("erro: nao consegui codificar o texto\n");
        vocab_free(&v);
        return 1;
    }
    printf("ABR %s — tokenizador\n", ABR_VERSION);
    printf("texto: \"%s\"\n", text);
    printf("tokens: %d | vocabulario: %d palavra(s)\n", n, (int)vocab_size(&v));
    for (i = 0; i < n; i++)
        printf("  [%d] %s\n", ids[i], vocab_word(&v, ids[i]));
    if (tokenizer_decode(&v, ids, (size_t)n, decoded, sizeof(decoded)) != 0) {
        printf("erro: nao consegui decodificar os ids\n");
        vocab_free(&v);
        return 1;
    }
    printf("decodificado: \"%s\"\n", decoded);
    vocab_free(&v);
    return 0;
}

/* Lê um arquivo de texto inteiro (até AR_TREINAR_MAX_BYTES).
 * Retorna o buffer alocado (com '\0' no fim) ou NULL. */
static char *ler_arquivo(const char *path, long *out_len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long len;
    size_t lido;

    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len < 0 || len > AR_TREINAR_MAX_BYTES) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (char *)malloc((size_t)len + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    lido = fread(buf, 1, (size_t)len, f);
    fclose(f);
    if ((long)lido != len) {
        free(buf);
        return NULL;
    }
    buf[len] = '\0';
    if (out_len)
        *out_len = len;
    return buf;
}

/* Treina a rede autorregressiva com um texto em memória e salva o
 * modelo (rede + vocabulário) em arquivo. O treino é feito em blocos
 * de 10 épocas, com checkpoint salvo em "<saida>.ckpt" depois de cada
 * bloco; o hash do texto fica registrado no modelo (o treino contínuo
 * depois recusa treinar o mesmo texto de novo). `texto` tem `len`
 * bytes (não precisa terminar em '\0', mas o chamador garante). */
/* Treina com um texto em memória (mesma codificação do treino
 * inicial) e salva o modelo em out_path. `char_mode` 1 cria um
 * modelo de caracteres (contexto 32, dim 64, vocabulário fixo 64);
 * 0 é o modo palavra de sempre. `mlp_req` é o pedido --mlp
 * (0 = sem MLP, -1 = H = dim, >0 = H). `dim_req` > 0 sobrescreve
 * a dimensão padrão do modo (--dim=N). */
static int treinar_texto_mem(const char *texto, long len, int epochs,
                             const char *out_path, int char_mode,
                             int mlp_req, int dim_req,
                             const PedidoAtencao *atn_req)
{
    Vocabulary v;
    AutoregressiveNet net;
    int *ids = NULL;
    size_t n_ids = 0;
    char ckpt[512];
    double perda;
    int rc = 0;

    if (dim_req < 0 || dim_req > 1024) {
        printf("erro: --dim=%d fora do intervalo 1..1024\n", dim_req);
        return 1;
    }
    if (vocab_init(&v, 0) != 0 ||
        ar_init(&net, char_mode ? AR_CHAR_CONTEXT : 0,
                dim_req > 0 ? dim_req
                            : (char_mode ? AR_CHAR_DIM : 0), 0) != 0) {
        printf("erro: nao consegui criar a rede\n");
        return 1;
    }
    net.char_mode = char_mode ? 1 : 0;
    if (aplicar_atencao(&net, atn_req, out_path)) {
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    printf("ABR %s — treino da rede autorregressiva\n", ABR_VERSION);
    printf("modo: %s | epocas: %d | contexto: %d | dim: %d | lr: %.2f\n",
           char_mode ? "caracteres (vocabulario fixo 129)"
                     : "palavras",
           epochs, net.context, net.dim, (double)net.lr);
    snprintf(ckpt, sizeof(ckpt), "%s.ckpt", out_path);
    ids = cont_encode_text(&net, &v, texto, &n_ids);
    if (!ids) {
        printf("erro: nao consegui codificar o texto (vazio ou vocabulario cheio?)\n");
        rc = 1;
    } else if (aplicar_mlp(&net, mlp_req, out_path)) {
        /* erro já impresso */
        rc = 1;
    } else {
        if (ar_hash_add(&net, cont_hash(texto, (size_t)len)) < 0) {
            printf("erro: nao consegui registrar o texto treinado\n");
            rc = 1;
        } else {
            perda = cont_train_ids_chunked(&net, &v, ids, n_ids, epochs, ckpt);
            if (perda < 0.0) {
                printf("erro: o treino falhou\n");
                rc = 1;
            } else {
                printf("tokens treinados: %llu | vocabulario: %d %s\n",
                       (unsigned long long)net.trained_tokens,
                       (int)vocab_size(&v),
                       char_mode ? "caractere(s) (fixo)" : "palavra(s)");
                printf("perda media (ultima epoca): %.4f\n", perda);
                if (epochs >= CONT_CHECKPOINT_EVERY)
                    printf("checkpoint salvo em '%s'\n", ckpt);
                if (ar_save(&net, &v, out_path) != 0) {
                    printf("erro: nao consegui salvar o modelo em '%s'\n", out_path);
                    rc = 1;
                } else {
                    printf("modelo salvo em '%s'\n", out_path);
                }
            }
        }
        free(ids);
    }
    ar_free(&net);
    vocab_free(&v);
    return rc;
}

/* Treina a rede autorregressiva com um arquivo de texto e salva o
 * modelo (rede + vocabulário) em arquivo. */
static int cmd_treinar(const char *path, int epochs, const char *out_path,
                       int char_mode, int mlp_req, int dim_req,
                       const PedidoAtencao *atn_req)
{
    char *texto;
    long len = 0;
    int rc;

    texto = ler_arquivo(path, &len);
    if (!texto) {
        printf("erro: nao consegui ler '%s' (arquivo maior que 8 MB?)\n", path);
        return 1;
    }
    printf("arquivo: %s (%ld bytes)\n", path, len);
    rc = treinar_texto_mem(texto, len, epochs, out_path, char_mode, mlp_req,
                           dim_req, atn_req);
    free(texto);
    return rc;
}

/* Treino contínuo com um texto em memória: carrega um modelo salvo
 * e continua treinando com o texto novo, sem apagar o que já
 * aprendeu. `replay` (pode ser NULL) é o texto antigo misturado a
 * cada época. `char_req` valida o modo do modelo (-1 = sem checar);
 * `mlp_req` é o pedido --mlp (0 = nenhum). Retorna 0, 1 (erro) ou
 * 2 (texto já treinado). */
static int continuar_texto_mem(const char *model_path, const char *texto,
                               long len, const char *replay, int epochs,
                               const char *out_path, int char_req,
                               int mlp_req, double lr_req,
                               const PedidoAtencao *atn_req)
{
    Vocabulary v;
    AutoregressiveNet net;
    char ckpt[512];
    double perda;
    int rc = 0;

    if (vocab_init(&v, 0) != 0 || ar_init(&net, 0, 0, 0) != 0) {
        printf("erro: nao consegui criar a rede\n");
        return 1;
    }
    if (ar_load(&net, &v, model_path) != 0) {
        printf("erro: nao consegui carregar o modelo '%s' (treine primeiro: abr treinar <arquivo>)\n",
               model_path);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    if (erro_modo(model_path, char_req, net.char_mode)) {
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    if (aplicar_atencao(&net, atn_req, model_path) ||
        aplicar_mlp(&net, mlp_req, model_path)) {
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    if (lr_req > 0.0)
        net.lr = (float)lr_req;
    printf("ABR %s — treino contínuo\n", ABR_VERSION);
    printf("modelo: %s (modo: %s, vocabulario: %d %s, %llu epocas, %d texto(s) treinado(s))\n",
           model_path, net.char_mode ? "caracteres" : "palavras",
           (int)vocab_size(&v),
           net.char_mode ? "caractere(s)" : "palavra(s)",
           (unsigned long long)net.epochs, (int)net.n_text_hashes);
    printf("texto novo: %ld bytes | epocas: %d | lr: %.2f -> %.2f (reduzida)%s\n",
           len, epochs, (double)net.lr,
           (double)(net.lr * CONT_LR_FACTOR),
           replay ? " | replay: sim" : "");
    snprintf(ckpt, sizeof(ckpt), "%s.ckpt", out_path);
    perda = cont_train_new_text(&net, &v, texto, replay, epochs, ckpt);
    if (perda == CONT_DUPLICADO) {
        printf("texto já treinado neste modelo — nada feito.\n");
        printf("use 'abr retomar' para treinar mais épocas com ele, ou treine outro texto.\n");
        rc = 2;
    } else if (perda < 0.0) {
        printf("erro: o treino contínuo falhou\n");
        rc = 1;
    } else {
        printf("tokens treinados: %llu | vocabulario: %d %s\n",
               (unsigned long long)net.trained_tokens, (int)vocab_size(&v),
               net.char_mode ? "caractere(s)" : "palavra(s)");
        printf("perda media (ultima epoca): %.4f\n", perda);
        if (epochs >= CONT_CHECKPOINT_EVERY)
            printf("checkpoint salvo em '%s'\n", ckpt);
        if (ar_save(&net, &v, out_path) != 0) {
            printf("erro: nao consegui salvar o modelo em '%s'\n", out_path);
            rc = 1;
        } else {
            printf("modelo atualizado em '%s'\n", out_path);
        }
    }
    ar_free(&net);
    vocab_free(&v);
    return rc;
}

/* Treino contínuo: carrega um modelo salvo e continua treinando com
 * um texto novo, sem apagar o que já aprendeu. */
static int cmd_continuar(const char *model_path, const char *path,
                         int epochs, const char *out_path,
                         const char *replay_path, int char_req,
                         int mlp_req, double lr_req,
                               const PedidoAtencao *atn_req)
{
    char *texto, *replay = NULL;
    long len = 0, rlen = 0;
    int rc;

    texto = ler_arquivo(path, &len);
    if (!texto) {
        printf("erro: nao consegui ler '%s' (arquivo maior que 8 MB?)\n", path);
        return 1;
    }
    if (replay_path) {
        replay = ler_arquivo(replay_path, &rlen);
        if (!replay) {
            printf("erro: nao consegui ler o replay '%s'\n", replay_path);
            free(texto);
            return 1;
        }
    }
    printf("texto novo: %s (%ld bytes)\n", path, len);
    rc = continuar_texto_mem(model_path, texto, len, replay, epochs, out_path, char_req, mlp_req, lr_req, atn_req);
    free(texto);
    free(replay);
    return rc;
}

/* Retomada de um treino interrompido: carrega o checkpoint e treina
 * mais épocas com o mesmo texto. `char_req` valida o modo do modelo
 * (-1 = sem checar); `mlp_req` é o pedido --mlp (0 = nenhum). */
static int cmd_retomar(const char *ckpt_path, const char *path,
                       int epochs, const char *out_path, int char_req,
                       int mlp_req, double lr_req,
                               const PedidoAtencao *atn_req)
{
    char *texto;
    long len = 0;
    Vocabulary v;
    AutoregressiveNet net;
    char ckpt2[512];
    double perda;
    int rc = 0;

    texto = ler_arquivo(path, &len);
    if (!texto) {
        printf("erro: nao consegui ler '%s' (arquivo maior que 8 MB?)\n", path);
        return 1;
    }
    if (vocab_init(&v, 0) != 0 || ar_init(&net, 0, 0, 0) != 0) {
        printf("erro: nao consegui criar a rede\n");
        free(texto);
        return 1;
    }
    if (ar_load(&net, &v, ckpt_path) != 0) {
        printf("erro: nao consegui carregar o checkpoint '%s'\n", ckpt_path);
        free(texto);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    if (erro_modo(ckpt_path, char_req, net.char_mode)) {
        free(texto);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    if (aplicar_atencao(&net, atn_req, ckpt_path) ||
        aplicar_mlp(&net, mlp_req, ckpt_path)) {
        free(texto);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    if (lr_req > 0.0)
        net.lr = (float)lr_req;
    printf("ABR %s — retomada do treino\n", ABR_VERSION);
    printf("checkpoint: %s (modo: %s, vocabulario: %d %s, %llu epocas ja treinadas)\n",
           ckpt_path, net.char_mode ? "caracteres" : "palavras",
           (int)vocab_size(&v),
           net.char_mode ? "caractere(s)" : "palavra(s)",
           (unsigned long long)net.epochs);
    printf("texto: %s (%ld bytes) | mais %d epocas | lr: %.2f\n",
           path, len, epochs, (double)net.lr);
    snprintf(ckpt2, sizeof(ckpt2), "%s.ckpt", out_path);
    perda = cont_resume_text(&net, &v, texto, epochs, ckpt2);
    if (perda < 0.0) {
        printf("erro: a retomada falhou\n");
        rc = 1;
    } else {
        printf("tokens treinados: %llu | vocabulario: %d %s\n",
               (unsigned long long)net.trained_tokens, (int)vocab_size(&v),
               net.char_mode ? "caractere(s)" : "palavra(s)");
        printf("perda media (ultima epoca): %.4f\n", perda);
        if (ar_save(&net, &v, out_path) != 0) {
            printf("erro: nao consegui salvar o modelo em '%s'\n", out_path);
            rc = 1;
        } else {
            printf("modelo salvo em '%s'\n", out_path);
        }
    }
    free(texto);
    ar_free(&net);
    vocab_free(&v);
    return rc;
}

/* Treino autônomo com .txt novos numa pasta (v0.9.3, MODELO.md
 * §21.2): carrega o modelo, treina cada .txt novo da pasta com
 * `cont_train_new_text` e move o processado para
 * <pasta>/treinados/. Arquivo com erro ou vazio/grande demais
 * fica na pasta, para o usuário ver. */
static int cmd_observar(const char *pasta, const char *model_path,
                        int epochs)
{
    Vocabulary v;
    AutoregressiveNet net;
    AutoObsResultado res;
    int n, rc = 0;

    if (vocab_init(&v, 0) != 0 || ar_init(&net, 0, 0, 0) != 0) {
        printf("erro: nao consegui criar a rede\n");
        return 1;
    }
    if (ar_load(&net, &v, model_path) != 0) {
        printf("erro: nao consegui carregar o modelo '%s' (treine primeiro: abr treinar <arquivo>)\n",
               model_path);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    printf("ABR %s — observar pasta (treino autônomo)\n", ABR_VERSION);
    printf("pasta: %s | modelo: %s (vocabulário: %d palavra(s), %d texto(s) treinado(s)) | épocas por arquivo: %d\n",
           pasta, model_path, (int)vocab_size(&v),
           (int)net.n_text_hashes, epochs);
    n = auto_observar_pasta(pasta, &net, &v, model_path, epochs, &res);
    if (n < 0) {
        printf("erro: nao consegui ler a pasta '%s' (existe?)\n", pasta);
        rc = 1;
    } else if (n == 0) {
        printf("nenhum .txt novo em '%s' — nada para treinar.\n", pasta);
    } else {
        printf("encontrados: %d | treinados: %d | já treinados: %d | erros: %d | ignorados: %d\n",
               res.total, res.treinados, res.duplicados, res.erros,
               res.ignorados);
        printf("processados movidos para '%s/treinados/'.\n", pasta);
        printf("modelo '%s' atualizado (vocabulário: %d palavra(s), %d texto(s) treinado(s)).\n",
               model_path, (int)vocab_size(&v),
               (int)net.n_text_hashes);
    }
    ar_free(&net);
    vocab_free(&v);
    return rc;
}

/* Mostra os dados de um modelo salvo. */
static int cmd_info(const char *model_path)
{
    Vocabulary v;
    AutoregressiveNet net;

    if (vocab_init(&v, 0) != 0 || ar_init(&net, 0, 0, 0) != 0) {
        printf("erro: nao consegui criar a rede\n");
        return 1;
    }
    if (ar_load(&net, &v, model_path) != 0) {
        printf("erro: nao consegui carregar o modelo '%s'\n", model_path);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    printf("ABR %s — info do modelo\n", ABR_VERSION);
    printf("arquivo: %s\n", model_path);
    printf("modo: %s\n", net.char_mode ? "caracteres (vocabulario fixo de 129)"
                                       : "palavras");
    printf("contexto: %d | dimensão: %d | lr: %.2f\n",
           net.context, net.dim, (double)net.lr);
    printf("arquitetura: %s\n",
           net.attn ? "atenção causal (transformer pequeno, formato v6)"
           : net.mlp_h > 0 ? "MLP (camada escondida tanh)" : "log-linear");
    if (net.mlp_h > 0)
        printf("unidades escondidas: %d\n", net.mlp_h);
    if (net.attn)
        printf("atenção: %d cabeças, %d camadas, ff %d, contexto %d, %zu parâmetros, %.2f MiB de pesos, cache KV %.2f MiB\n",
               net.attn->cabecas, net.attn->camadas, net.attn->ff,
               net.attn->contexto, atn_n_params(net.attn),
               (double)atn_bytes_pesos(net.attn) / 1048576.0,
               (double)atn_bytes_cache_kv(net.attn) / 1048576.0);
    printf("formato: %s\n", net.formato_tags == 2
               ? "tags próprias do ABR (<|FALA|>/<|PENSAMENTO|>/<|ABR|>/<|FIM|>)"
               : net.formato_tags == 1
               ? "tags antigas (<|PROMPT|>/<|THINK|>/<|ABR|>/<|FIM|>)"
               : "sem tags (linhas alternadas)");
    printf("vocabulario: %d %s\n", (int)vocab_size(&v),
           net.char_mode ? "caractere(s) (fixo)" : "palavra(s)");
    printf("epocas treinadas: %llu | tokens treinados: %llu\n",
           (unsigned long long)net.epochs,
           (unsigned long long)net.trained_tokens);
    printf("textos treinados (registro): %d\n", (int)net.n_text_hashes);
    ar_free(&net);
    vocab_free(&v);
    return 0;
}

/* Imprime os passos de uma geração verbosa: a palavra escolhida
 * (sempre a de maior probabilidade) e as 3 candidatas de cada
 * passo. No terminal, cada palavra sai com ritmo (60 ms): o
 * pensamento acontece na tela, palavra por palavra, em vez de
 * aparecer pronto de uma vez. Em pipe/arquivo não há pausa — a
 * saída continua instantânea e sem travar. */
static void print_passos(const GenStep *steps, size_t n)
{
    size_t i;
    int k;
    for (i = 0; i < n; i++) {
        printf("  %s│%s %d. '%s' (%.2f)", UI_DIM, UI_RESET, (int)i + 1,
               steps[i].chosen, steps[i].prob_chosen);
        for (k = 1; k < steps[i].n_cand; k++)
            printf(" %s· %s %.2f%s", UI_DIM, steps[i].cand_word[k],
                   steps[i].cand_prob[k], UI_RESET);
        printf("\n");
        if (UI_TTY) {
            struct timespec ts;
            fflush(stdout);
            ts.tv_sec = 0;
            ts.tv_nsec = 60000000L; /* 60 ms por palavra */
            nanosleep(&ts, NULL);
        }
    }
}

/* Imprime uma palavra formada no modo caracteres: a palavra, a
 * probabilidade média dos caracteres dela e as candidatas do
 * último passo (os caracteres concorrentes). Com o mesmo ritmo de
 * 60 ms por palavra do modo palavra. */
static void print_uma_palavra_char(const char *palavra, double prob_media,
                                   int idx, const GenStep *ultimo)
{
    int k;
    printf("  %s│%s %d. '%s' (%.2f)", UI_DIM, UI_RESET, idx, palavra,
           prob_media);
    if (ultimo) {
        for (k = 1; k < ultimo->n_cand; k++)
            printf(" %s· %s %.2f%s", UI_DIM, ultimo->cand_word[k],
                   ultimo->cand_prob[k], UI_RESET);
    }
    printf("\n");
    if (UI_TTY) {
        struct timespec ts;
        fflush(stdout);
        ts.tv_sec = 0;
        ts.tv_nsec = 60000000L; /* 60 ms por palavra */
        nanosleep(&ts, NULL);
    }
}

/* Imprime os passos de uma geração no modo caracteres: os
 * caracteres escolhidos se acumulam em palavras — uma linha por
 * palavra, não um caractere por linha solta. Espaço e quebra de
 * linha fecham a palavra; pontuação cola na palavra e fecha
 * também ("oi," é uma palavra). */
static void print_passos_char(const GenStep *steps, size_t n)
{
    char palavra[512];
    size_t plen = 0;
    double soma = 0.0;
    size_t nch = 0;
    size_t i;
    int idx = 0;
    palavra[0] = '\0';
    for (i = 0; i < n; i++) {
        const char *ch = steps[i].chosen;
        if (strcmp(ch, " ") == 0 || strcmp(ch, "\n") == 0) {
            if (plen > 0) {
                print_uma_palavra_char(palavra, soma / (double)nch,
                                       ++idx, &steps[i - 1]);
                plen = 0;
                palavra[0] = '\0';
                soma = 0.0;
                nch = 0;
            }
            continue;
        }
        if (plen + strlen(ch) < sizeof(palavra)) {
            strcat(palavra, ch);
            plen += strlen(ch);
        }
        soma += (double)steps[i].prob_chosen;
        nch++;
        if (tokenizer_is_punct(ch)) {
            print_uma_palavra_char(palavra, soma / (double)nch,
                                   ++idx, &steps[i]);
            plen = 0;
            palavra[0] = '\0';
            soma = 0.0;
            nch = 0;
        }
    }
    if (plen > 0)
        print_uma_palavra_char(palavra, soma / (double)nch,
                               ++idx, &steps[n - 1]);
}

/* Gera texto a partir de um prompt, com um modelo salvo. Com
 * `verbose`, mostra as 3 candidatas de cada palavra gerada. */
static int cmd_gerar(const char *prompt, int n_tokens,
                     const char *model_path, int verbose, int char_req,
                     int usar_cerebro)
{
    Vocabulary v;
    AutoregressiveNet net;
    int *prompt_ids, *out_ids;
    char *texto;
    size_t cap;
    int n_prompt, n_gerados = -1, i, rc = 0;
    /* --cerebro: o modelo mora no núcleo (só modo caracteres). O
     * núcleo é semeado aqui, o modelo é importado e a geração
     * nasce dele; a tabela só é lida na importação. */
    Nucleo5 n5_cerebro;
    CerebroGen cg;
    int tem_cerebro = 0;
    GenStep passos_cerebro[GEN_MAX_STEPS];
    size_t n_passos_cerebro = 0;

    if (ar_init(&net, 0, 0, 0) != 0 || vocab_init(&v, 0) != 0) {
        printf("erro: nao consegui criar a rede\n");
        return 1;
    }
    if (ar_load(&net, &v, model_path) != 0) {
        printf("erro: nao consegui carregar o modelo '%s' (treine primeiro: abr treinar <arquivo>)\n",
               model_path);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    if (erro_modo(model_path, char_req, net.char_mode)) {
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    /* Modelo com tags: prompt cru ganha as tags de papel (quem
     * já passa o prompt com tags, começando com '<', usa como
     * está — ex.: "<|VISAO|> vermelho, claro"). */
    {
        static char prompt_tags[8192];
        if (net.formato_tags && prompt[0] != '<') {
            snprintf(prompt_tags, sizeof(prompt_tags),
                     "%s %s\n%s", abr_tag_fala(net.formato_tags),
                     prompt, abr_tag_pensamento(net.formato_tags));
            prompt = prompt_tags;
        }
    }
    /* O prompt pode ter, no pior caso, 1 token por byte. */
    cap = strlen(prompt) + 1;
    prompt_ids = (int *)malloc(cap * sizeof(int));
    out_ids = (int *)malloc((size_t)n_tokens * sizeof(int));
    if (!prompt_ids || !out_ids) {
        printf("erro: sem memoria para o prompt\n");
        free(prompt_ids);
        free(out_ids);
        ar_free(&net);
        vocab_free(&v);
        return 1;
    }
    n_prompt = net.char_mode
                   ? tokenizer_encode_char(prompt, prompt_ids, cap)
                   : tokenizer_encode(&v, prompt, prompt_ids, cap);
    /* Neurônios por padrão com modelo de caracteres. Modelo com
     * atenção já gera pelos neurônios com ordem: não importa
     * para o núcleo INT8 (sinapse estática não faz QK^T). */
    if (net.attn)
        usar_cerebro = -1;
    if (usar_cerebro == 0 && net.char_mode)
        usar_cerebro = 1;
    if (usar_cerebro < 0)
        usar_cerebro = 0;
    /* --cerebro: importa o modelo para dentro do núcleo e gera
     * por ele, antes de qualquer impressão (a tabela não é
     * consultada na geração). */
    if (usar_cerebro && n_prompt > 0) {
        if (!net.char_mode) {
            printf("erro: --cerebro só vale com modelo de caracteres (rode com --char)\n");
            rc = 1;
        } else {
            n5_init(&n5_cerebro);
            if (n5_semear(&n5_cerebro, LIFE_DEFAULT_NEURONS) != 0 ||
                cg_importar(&cg, &n5_cerebro, &net, &v, 0.0, cerebro_modo_temporal()) != 0) {
                printf("erro: nao consegui importar o modelo para o cérebro\n");
                rc = 1;
            } else {
                tem_cerebro = 1;
                n_gerados = cg_gerar(&cg, prompt_ids, (size_t)n_prompt,
                                     n_tokens, out_ids,
                                     passos_cerebro, GEN_MAX_STEPS,
                                     &n_passos_cerebro);
            }
        }
    }
    if (n_prompt <= 0) {
        printf("erro: nao consegui codificar o prompt\n");
        rc = 1;
    } else if (rc != 0) {
        /* --cerebro falhou: o erro já foi impresso acima. */
    } else if (verbose) {
        GenStep steps[GEN_MAX_STEPS];
        size_t n_steps = 0;
        if (tem_cerebro) {
            /* Já gerado no cérebro: os passos são os do núcleo. */
            n_steps = n_passos_cerebro;
            memcpy(steps, passos_cerebro,
                   n_steps * sizeof(GenStep));
        } else if (net.attn) {
            AtencaoPasso pa[GEN_MAX_STEPS];
            size_t pi;
            n_gerados = atn_gerar(net.attn, prompt_ids,
                                  (size_t)n_prompt, n_tokens, out_ids,
                                  pa, GEN_MAX_STEPS, &n_steps,
                                  0.8, 10, net.formato_tags ? 2 : 0);
            for (pi = 0; pi < n_steps; pi++) {
                int ci;
                const char *w = vocab_word(&v, pa[pi].token);
                memset(&steps[pi], 0, sizeof(GenStep));
                snprintf(steps[pi].chosen, GEN_WORD_MAX, "%s",
                         w ? w : "?");
                steps[pi].prob_chosen = pa[pi].prob_escolhido;
                steps[pi].n_cand = pa[pi].n_cand;
                for (ci = 0; ci < pa[pi].n_cand && ci < 3; ci++) {
                    const char *cw = vocab_word(&v, pa[pi].cand[ci]);
                    snprintf(steps[pi].cand_word[ci], GEN_WORD_MAX,
                             "%s", cw ? cw : "?");
                    steps[pi].cand_prob[ci] = pa[pi].cand_prob[ci];
                }
            }
        } else {
            n_gerados = gen_generate_top3(&net, &v, prompt_ids,
                                          (size_t)n_prompt, n_tokens,
                                          out_ids, steps, GEN_MAX_STEPS,
                                          &n_steps);
        }
        if (n_gerados < 0) {
            printf("erro: a geracao falhou\n");
            rc = 1;
        } else {
            int total = n_prompt + n_gerados;
            int *todos = (int *)malloc((size_t)total * sizeof(int));
            if (!todos) {
                printf("erro: sem memoria para decodificar\n");
                rc = 1;
            } else {
                for (i = 0; i < n_prompt; i++)
                    todos[i] = prompt_ids[i];
                for (i = 0; i < n_gerados; i++)
                    todos[n_prompt + i] = out_ids[i];
                texto = (char *)malloc((size_t)total * 300 + 1);
                if (!texto) {
                    printf("erro: sem memoria para decodificar\n");
                    rc = 1;
                } else if ((net.char_mode
                                ? tokenizer_decode_char(&v, todos,
                                                        (size_t)total, texto,
                                                        (size_t)total * 300 + 1)
                                : tokenizer_decode(&v, todos, (size_t)total,
                                                   texto,
                                                   (size_t)total * 300 + 1)) != 0) {
                    printf("erro: nao consegui decodificar a saida\n");
                    free(texto);
                    rc = 1;
                } else {
                    printf("ABR %s — geracao verbosa (modelo: %s, %d token(s) gerado(s))\n",
                           ABR_VERSION, model_path, n_gerados);
                    if (net.char_mode)
                        print_passos_char(steps, n_steps);
                    else
                        print_passos(steps, n_steps);
                    if (tem_cerebro)
                        printf("geração no cérebro: %llu passo(s), %llu disparo(s), maior potencial %d, menor %d, %zu saturada(s)\n",
                               (unsigned long long)cg.passos,
                               (unsigned long long)cg.disparos,
                               cg.maior_v, cg.menor_v, cg.n_saturados);
                    printf("%s\n", texto);
                    free(texto);
                }
                free(todos);
            }
        }
    } else {
        if (!tem_cerebro)
            n_gerados = ar_generate(&net, &v, prompt_ids, (size_t)n_prompt,
                                    n_tokens, out_ids);
        if (n_gerados < 0) {
            printf("erro: a geracao falhou\n");
            rc = 1;
        } else {
            /* Junta prompt + gerados e decodifica tudo. */
            int total = n_prompt + n_gerados;
            int *todos = (int *)malloc((size_t)total * sizeof(int));
            if (!todos) {
                printf("erro: sem memoria para decodificar\n");
                rc = 1;
            } else {
                for (i = 0; i < n_prompt; i++)
                    todos[i] = prompt_ids[i];
                for (i = 0; i < n_gerados; i++)
                    todos[n_prompt + i] = out_ids[i];
                texto = (char *)malloc((size_t)total * 300 + 1);
                if (!texto) {
                    printf("erro: sem memoria para decodificar\n");
                    rc = 1;
                } else if ((net.char_mode
                                ? tokenizer_decode_char(&v, todos,
                                                        (size_t)total, texto,
                                                        (size_t)total * 300 + 1)
                                : tokenizer_decode(&v, todos, (size_t)total,
                                                   texto,
                                                   (size_t)total * 300 + 1)) != 0) {
                    printf("erro: nao consegui decodificar a saida\n");
                    free(texto);
                    rc = 1;
                } else {
                    printf("ABR %s — geracao (modelo: %s, %d token(s) gerado(s))\n",
                           ABR_VERSION, model_path, n_gerados);
                    printf("%s\n", texto);
                    free(texto);
                }
                free(todos);
            }
        }
    }
    free(prompt_ids);
    free(out_ids);
    if (tem_cerebro)
        n5_free(&n5_cerebro);
    ar_free(&net);
    vocab_free(&v);
    return rc;
}

/* ---------------- sistema de conhecimento ---------------- */

/* Carrega uma base de conhecimento de um arquivo. Se o arquivo não
 * existe e `criar` é 1, começa com uma base vazia (retorna 0).
 * Retorna 0 ou -1. */
static int carregar_base(KnowledgeBase *kb, const char *path, int criar)
{
    FILE *f;
    if (kb_init(kb) != 0)
        return -1;
    f = fopen(path, "rb");
    if (!f) {
        if (criar)
            return 0;
        printf("erro: nao consegui ler a base '%s' (aprenda primeiro: abr aprender <arquivo.txt>)\n", path);
        kb_free(kb);
        return -1;
    }
    fclose(f);
    if (kb_load(kb, path) < 0) {
        printf("erro: nao consegui ler a base '%s'\n", path);
        kb_free(kb);
        return -1;
    }
    return 0;
}

/* Imprime uma lista ("Rótulo: a, b e c."). */
static void print_lista(const char *rotulo, char **items, size_t n)
{
    size_t i;
    printf("%s: ", rotulo);
    for (i = 0; i < n; i++) {
        if (i > 0)
            printf(i == n - 1 ? " e " : ", ");
        printf("%s", items[i]);
    }
    printf("\n");
}

/* Aprende os conceitos de um arquivo [CONCEITO] e os guarda na base
 * (cria a base se não existe; reler um conceito atualiza, sem
 * duplicar). */
static int cmd_aprender(const char *path, const char *base_path)
{
    KnowledgeBase kb;
    int n;
    if (carregar_base(&kb, base_path, 1) != 0)
        return 1;
    n = kb_load(&kb, path);
    if (n < 0) {
        printf("erro: nao consegui ler '%s'\n", path);
        kb_free(&kb);
        return 1;
    }
    if (kb_save(&kb, base_path) != 0) {
        printf("erro: nao consegui salvar a base '%s'\n", base_path);
        kb_free(&kb);
        return 1;
    }
    printf("ABR %s — aprender conceitos\n", ABR_VERSION);
    printf("%d conceito(s) aprendido(s) de '%s' | base '%s': %d conceito(s) no total\n",
           n, path, base_path, (int)kb_count(&kb));
    kb_free(&kb);
    return 0;
}

/* Mostra um conceito e suas relações (diretas e reversas). */
static int cmd_conceito(const char *nome, const char *base_path)
{
    KnowledgeBase kb;
    Concept *c;
    const Concept *rel[64];
    size_t n_rel, n_rev, i;
    if (carregar_base(&kb, base_path, 0) != 0)
        return 1;
    c = kb_find(&kb, nome);
    if (!c) {
        printf("conceito '%s' nao encontrado na base '%s' (%d conceito(s)).\n",
               nome, base_path, (int)kb_count(&kb));
        kb_free(&kb);
        return 1;
    }
    printf("ABR %s — conceito\n", ABR_VERSION);
    printf("Nome: %s\n", c->name);
    if (c->category)
        printf("Categoria: %s\n", c->category);
    if (c->definition)
        printf("Definição: %s\n", c->definition);
    if (c->n_properties > 0)
        print_lista("Propriedades", c->properties, c->n_properties);
    if (c->n_relations > 0)
        print_lista("Relações", c->relations, c->n_relations);
    n_rel = kb_related(&kb, c->name, rel, 64);
    if (n_rel > 0 && n_rel < c->n_relations) {
        printf("Na base (%d): ", (int)n_rel);
        for (i = 0; i < n_rel; i++)
            printf("%s%s", i ? ", " : "", rel[i]->name);
        printf("\n");
    }
    n_rev = kb_related_to(&kb, c->name, rel, 64);
    if (n_rev > 0) {
        printf("Também relacionado por (%d): ", (int)n_rev);
        for (i = 0; i < n_rev; i++)
            printf("%s%s", i ? ", " : "", rel[i]->name);
        printf("\n");
    }
    kb_free(&kb);
    return 0;
}

/* Lista os conceitos da base. */
static int cmd_conceitos(const char *base_path)
{
    KnowledgeBase kb;
    size_t i;
    if (carregar_base(&kb, base_path, 0) != 0)
        return 1;
    printf("ABR %s — conceitos (%d)\n", ABR_VERSION, (int)kb_count(&kb));
    for (i = 0; i < kb_count(&kb); i++) {
        const Concept *c = kb_get(&kb, i);
        if (c->category)
            printf("  %d. %s (%s)\n", (int)i + 1, c->name, c->category);
        else
            printf("  %d. %s\n", (int)i + 1, c->name);
    }
    kb_free(&kb);
    return 0;
}

/* Gera as frases de treino dos conceitos e as salva em arquivo. */
static int cmd_frases(const char *base_path, const char *saida)
{
    KnowledgeBase kb;
    char *texto;
    FILE *f;
    size_t n_frases;
    if (carregar_base(&kb, base_path, 0) != 0)
        return 1;
    texto = kb_training_text(&kb);
    if (!texto) {
        printf("base '%s' sem conceitos — nada para gerar.\n", base_path);
        kb_free(&kb);
        return 1;
    }
    n_frases = kb_training_sentence_count(&kb);
    f = fopen(saida, "w");
    if (!f) {
        printf("erro: nao consegui escrever '%s'\n", saida);
        free(texto);
        kb_free(&kb);
        return 1;
    }
    fputs(texto, f);
    fclose(f);
    printf("ABR %s — frases de treino\n", ABR_VERSION);
    printf("%d frase(s) de %d conceito(s) salvas em '%s'\n",
           (int)n_frases, (int)kb_count(&kb), saida);
    free(texto);
    kb_free(&kb);
    return 0;
}

/* Ensina a rede com as frases dos conceitos: se o modelo já existe,
 * é treino contínuo; se não existe, é treino inicial. */
static int cmd_ensinar(const char *base_path, const char *model_path,
                       int epochs)
{
    KnowledgeBase kb;
    char *texto;
    FILE *f;
    int rc;
    if (carregar_base(&kb, base_path, 0) != 0)
        return 1;
    texto = kb_training_text(&kb);
    if (!texto) {
        printf("base '%s' sem conceitos — nada para ensinar.\n", base_path);
        kb_free(&kb);
        return 1;
    }
    printf("ABR %s — ensinar com conceitos\n", ABR_VERSION);
    printf("base '%s': %d conceito(s), %d frase(s) de treino\n",
           base_path, (int)kb_count(&kb),
           (int)kb_training_sentence_count(&kb));
    f = fopen(model_path, "rb");
    if (f) {
        fclose(f);
        printf("modelo '%s' existe: treino contínuo (sem replay).\n", model_path);
        rc = continuar_texto_mem(model_path, texto, (long)strlen(texto),
                                 NULL, epochs, model_path, -1, 0, 0.0, 0);
    } else {
        printf("modelo '%s' nao existe: treino inicial.\n", model_path);
        rc = treinar_texto_mem(texto, (long)strlen(texto), epochs, model_path, 0, 0, 0, 0);
    }
    free(texto);
    kb_free(&kb);
    return rc;
}

/* ---------------- sistema de memória ---------------- */

/* Imprime o estado de uma memória: os seis tipos. */
static void print_mem_state(Memory *m)
{
    size_t i;
    printf("memória (tick %llu):\n",
           (unsigned long long)m->tick);
    printf("  sensorial (%d): ", (int)mem_count(m, MEM_SENSORIAL));
    for (i = 0; i < mem_count(m, MEM_SENSORIAL); i++) {
        const MemItem *it = mem_get(m, MEM_SENSORIAL, i);
        printf("%s%s", i ? " | " : "", it->text);
    }
    printf("\n");
    printf("  curto prazo (%d):\n", (int)mem_count(m, MEM_CURTO_PRAZO));
    for (i = 0; i < mem_count(m, MEM_CURTO_PRAZO); i++) {
        const MemItem *it = mem_get(m, MEM_CURTO_PRAZO, i);
        printf("    - %s (usos: %llu)\n", it->text,
               (unsigned long long)it->uses);
    }
    printf("  longo prazo (%d):\n", (int)mem_count(m, MEM_LONGO_PRAZO));
    for (i = 0; i < mem_count(m, MEM_LONGO_PRAZO); i++) {
        const MemItem *it = mem_get(m, MEM_LONGO_PRAZO, i);
        printf("    - %s (usos: %llu)\n", it->text,
               (unsigned long long)it->uses);
    }
    printf("  associativa (%d):\n", (int)mem_count(m, MEM_ASSOCIATIVA));
    for (i = 0; i < mem_count(m, MEM_ASSOCIATIVA); i++) {
        const MemAssoc *a = mem_assoc_get(m, i);
        printf("    - %s -> %s (força %.1f)\n", a->from, a->to, a->strength);
    }
    printf("  episódica (%d):\n", (int)mem_count(m, MEM_EPISODICA));
    for (i = 0; i < mem_count(m, MEM_EPISODICA); i++) {
        const MemEpisode *e = mem_episode_get(m, i);
        printf("    - [tick %llu] %s\n",
               (unsigned long long)e->tick, e->text);
    }
    printf("  contextual: %s\n",
           mem_context(m) ? mem_context(m) : "(nenhum)");
}

/* Demonstração do sistema de memória: registra estímulos, lembra,
 * consolida, associa, importa conceitos e persiste/recarrega. */
static int cmd_demo_memoria(void)
{
    Memory m, m2;
    KnowledgeBase kb;
    const MemItem *achados[8];
    const MemAssoc *assoc[8];
    size_t n_ach, n_assoc, i;
    int n_cons;

    printf("ABR %s — demo do sistema de memória\n", ABR_VERSION);
    mem_init(&m);
    mem_set_context(&m, "conversando sobre o gato");

    printf("\n1. estímulos (sensorial):\n");
    mem_tick(&m);
    mem_stimulus(&m, "o gato dorme no sofá");
    mem_tick(&m);
    mem_stimulus(&m, "o café é forte");
    mem_tick(&m);
    mem_stimulus(&m, "o gato brinca com a bola");
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o café é forte");
    print_mem_state(&m);

    printf("\n2. lembrar \"gato\" (curto prazo + longo prazo):\n");
    n_ach = mem_recall(&m, "gato", achados, 8);
    for (i = 0; i < n_ach; i++)
        printf("    - %s (usos: %llu)\n", achados[i]->text,
               (unsigned long long)achados[i]->uses);

    printf("\n3. associações (o que lembra o quê):\n");
    mem_associate(&m, "gato", "sofá");
    mem_associate(&m, "gato", "sofá");
    mem_associate(&m, "café", "manhã");
    n_assoc = mem_recall_assoc(&m, "gato", assoc, 8);
    for (i = 0; i < n_assoc; i++)
        printf("    - gato -> %s (força %.1f)\n", assoc[i]->to,
               assoc[i]->strength);

    printf("\n4. repetir e consolidar (3 usos -> longo prazo):\n");
    mem_remember(&m, "o gato dorme no sofá");
    mem_remember(&m, "o gato dorme no sofá");
    n_cons = mem_consolidate(&m);
    printf("    consolidados agora: %d | longo prazo: %d item(ns)\n",
           n_cons, (int)mem_count(&m, MEM_LONGO_PRAZO));

    printf("\n5. episódio e expiração do sensorial:\n");
    mem_episode(&m, "o usuário perguntou sobre o gato");
    printf("    sensorial antes: %d item(ns)\n",
           (int)mem_count(&m, MEM_SENSORIAL));
    for (i = 0; i < 6; i++)
        mem_tick(&m);
    printf("    sensorial depois de 6 ticks: %d item(ns) (expiraram)\n",
           (int)mem_count(&m, MEM_SENSORIAL));

    printf("\n6. importar conceitos para o longo prazo:\n");
    kb_init(&kb);
    if (kb_load(&kb, "data/conceitos.txt") < 0) {
        printf("    (sem data/conceitos.txt — pulei a importação)\n");
    } else {
        int n_imp = mem_import_kb(&m, &kb);
        printf("    %d conceito(s) importados | longo prazo: %d item(ns)\n",
               n_imp, (int)mem_count(&m, MEM_LONGO_PRAZO));
        n_assoc = mem_recall_assoc(&m, "Terra", assoc, 8);
        for (i = 0; i < n_assoc; i++)
            printf("    - Terra -> %s (força %.1f)\n", assoc[i]->to,
                   assoc[i]->strength);
    }
    kb_free(&kb);

    printf("\n7. persistir e recarregar:\n");
    if (mem_save(&m, "memoria-demo.txt") != 0) {
        printf("    erro: nao consegui salvar\n");
        mem_free(&m);
        return 1;
    }
    mem_init(&m2);
    if (mem_load(&m2, "memoria-demo.txt") != 0) {
        printf("    erro: nao consegui carregar\n");
        mem_free(&m);
        mem_free(&m2);
        return 1;
    }
    printf("    recarregado: longo prazo %d, episódios %d, associações %d\n",
           (int)mem_count(&m2, MEM_LONGO_PRAZO),
           (int)mem_count(&m2, MEM_EPISODICA),
           (int)mem_count(&m2, MEM_ASSOCIATIVA));
    mem_free(&m2);
    remove("memoria-demo.txt");

    printf("\n8. nova atividade (transitórios esvaziam, duráveis ficam):\n");
    mem_new_activity(&m);
    printf("    curto prazo: %d | sensorial: %d | contexto: %s\n",
           (int)mem_count(&m, MEM_CURTO_PRAZO),
           (int)mem_count(&m, MEM_SENSORIAL),
           mem_context(&m) ? mem_context(&m) : "(nenhum)");
    printf("    longo prazo: %d | episódios: %d | associações: %d\n",
           (int)mem_count(&m, MEM_LONGO_PRAZO),
           (int)mem_count(&m, MEM_EPISODICA),
           (int)mem_count(&m, MEM_ASSOCIATIVA));

    mem_free(&m);
    return 0;
}

/* Mostra o estado da memória salva em arquivo. */
static int cmd_memoria(const char *path)
{
    Memory m;
    FILE *f;
    mem_init(&m);
    f = fopen(path, "rb");
    if (!f) {
        printf("sem memória salva em '%s' — converse primeiro: abr conversar\n",
               path);
        mem_free(&m);
        return 1;
    }
    fclose(f);
    if (mem_load(&m, path) != 0) {
        printf("erro: nao consegui ler a memória '%s'\n", path);
        mem_free(&m);
        return 1;
    }
    printf("ABR %s — memória de '%s'\n", ABR_VERSION, path);
    print_mem_state(&m);
    mem_free(&m);
    return 0;
}

/* Tira os espaços das pontas de uma linha lida (no lugar). */
static void trim_linha(char *s)
{
    size_t len = strlen(s), a = 0, b = len;
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
        a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
        b--;
    if (a > 0)
        memmove(s, s + a, b - a);
    s[b - a] = '\0';
}

/* Conversa gerativa: cada fala passa pelo motor cognitivo (que
 * mostra os pensamentos — o que entendeu, o conceito, o que
 * lembrou, a inferência) e a resposta vem do fato da base, quando
 * acha o conceito, ou da rede, palavra por palavra, com as 3
 * candidatas de cada passo. Sem modelo, responde só com fatos.
 * /sair salva a memória. */
/* Declaração antecipada: a impressão da simulação é definida
 * depois, junto com print_resposta_mental. */
static void print_simulacao(const MentResult *s);

/* 1 se a linha parece uma pergunta (tem '?' ou começa com palavra
 * de pergunta): uma pergunta nova não é ensino — o ensino pendente
 * é a explicação, não outra pergunta. */
static int eh_pergunta_simples(const char *linha)
{
    static const char *prefixos[] = {
        "o que", "quem", "como", "onde", "por que", "porque",
        "qual", "quando", "quanto", "cadê", NULL
    };
    char dobrada[256];
    size_t len, i;
    if (!linha)
        return 0;
    if (strchr(linha, '?') != NULL)
        return 1;
    len = strlen(linha);
    if (len >= sizeof(dobrada))
        len = sizeof(dobrada) - 1;
    memcpy(dobrada, linha, len);
    dobrada[len] = '\0';
    for (i = 0; dobrada[i] != '\0'; i++) {
        unsigned char c = (unsigned char)dobrada[i];
        if (c >= 'A' && c <= 'Z')
            dobrada[i] = (char)(c - 'A' + 'a');
    }
    for (i = 0; prefixos[i]; i++) {
        if (strncmp(dobrada, prefixos[i], strlen(prefixos[i])) == 0)
            return 1;
    }
    return 0;
}

static int cmd_conversar(const char *mem_path, const char *kb_path,
                         const char *model_path, int char_req,
                         int usar_cerebro)
{
    Memory m;
    KnowledgeBase kb;
    CogEngine eng;
    Vocabulary v;
    AutoregressiveNet net;
    AutoAprendiz ap;
    Brain nucleo;
    Life vida;
    int tem_nucleo = 0;
    Nucleo5 nucleo5;
    int tem_nucleo5 = 0;
    /* --cerebro: o modelo mora no núcleo (só modo caracteres). */
    CerebroGen cg;
    int tem_cerebro = 0;
    /* Quatro modelos pequenos: pensamento/cálculo/imaginação
     * carregados da pasta do modelo ou do cwd (ABR_MODELOS=0
     * desliga para ablação). */
    ModelosPecas modelos;
    char linha[2048];
    char ensino_alvo[128];
    int has_net = 0;
    Identity identidade;

    mem_init(&m);
    if (mem_load(&m, mem_path) == 0)
        printf("memória carregada de '%s' (longo prazo: %d, episódios: %d).\n",
               mem_path, (int)mem_count(&m, MEM_LONGO_PRAZO),
               (int)mem_count(&m, MEM_EPISODICA));
    /* Sem base passada, usa conceitos.txt quando existe (é onde o
     * `aprender` e o ensino guardam os conceitos): sem ela, o
     * ensino valeria só nesta sessão. */
    if (!kb_path) {
        FILE *f = fopen("conceitos.txt", "rb");
        if (f) {
            fclose(f);
            kb_path = "conceitos.txt";
        } else {
            /* Sem base do usuário, usa a base do projeto: sem ela o
             * caminho de conceitos (fato conhecido) ficava desligado
             * no conversar, diferente do servir/harness. */
            f = fopen("data/conceitos.txt", "rb");
            if (f) {
                fclose(f);
                kb_path = "data/conceitos.txt";
            }
        }
    }
    kb_init(&kb);
    if (kb_path && kb_load(&kb, kb_path) >= 0) {
        int n_imp = mem_import_kb(&m, &kb);
        if (n_imp > 0)
            printf("%d conceito(s) de '%s' no longo prazo.\n",
                   n_imp, kb_path);
    }
    /* Sem modelo passado, usa conversa.bin quando existe (o modelo
     * treinado com data/dataset-v1-treino.txt, sem marcadores). */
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
        if (ok && erro_modo(model_path, char_req, net.char_mode)) {
            ar_free(&net);
            vocab_free(&v);
            mem_free(&m);
            kb_free(&kb);
            return 1;
        }
        if (ok) {
            has_net = 1;
            printf("modelo de conversa: '%s' (vocabulário: %d %s).\n",
                   model_path, (int)vocab_size(&v),
                   net.char_mode ? "caractere(s) (fixo)" : "palavra(s)");
        } else {
            printf("aviso: nao consegui carregar o modelo '%s' — respostas só com fatos.\n",
                   model_path);
        }
    } else {
        printf("sem modelo de conversa — respostas só com fatos (treine um: abr treinar data/dataset-v1-treino.txt 250 conversa.bin --char --mlp=16).\n");
    }
    /* Geração pelos neurônios é o padrão (requisito do Sergio):
     * modelo de caracteres carrega direto para dentro do núcleo.
     * --sem-cerebro volta para a tabela (comparação/depuração). */
    if (usar_cerebro == 0 && has_net && net.char_mode && !net.attn)
        usar_cerebro = 1;
    if (has_net && net.attn) {
        usar_cerebro = 0;
        printf("atenção causal: %d cabeças, dim %d, %d camadas, contexto %d, %zu parâmetros — a geração nasce dos neurônios com ordem.\n",
               net.attn->cabecas, net.attn->dim, net.attn->camadas,
               net.attn->contexto, atn_n_params(net.attn));
    }
    if (usar_cerebro < 0)
        usar_cerebro = 0;
    /* --cerebro precisa de um modelo de caracteres carregado: sem
     * ele não há o que importar para o núcleo. */
    if (usar_cerebro && (!has_net || !net.char_mode)) {
        printf("erro: --cerebro precisa de um modelo de caracteres carregado (rode com --char e um modelo char)\n");
        if (has_net) {
            ar_free(&net);
            vocab_free(&v);
        }
        mem_free(&m);
        kb_free(&kb);
        return 1;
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
    /* Hipocampo + gânglios + homeostase persistem ao lado do
     * nucleo.bin: o cérebro acorda lembrando os episódios e os
     * valores aprendidos. Sem arquivo, estado basal. */
    {
        int rc_ch = ch_carregar(&eng.ch, CH_HIPOCAMPO_PATH);
        if (rc_ch == 0)
            printf("hipocampo restaurado de '%s' (%zu episódio(s), %zu valor(es) nos gânglios).\n",
                   CH_HIPOCAMPO_PATH, eng.ch.hip.n, eng.ch.gan.n);
        else if (rc_ch < 0)
            printf("aviso: '%s' corrompido ou incompatível — hipocampo novo.\n",
                   CH_HIPOCAMPO_PATH);
    }
    /* Histórico emocional curto (peça 6): arquivo próprio
     * versionado; ausente/corrompido começa vazio, sem derrubar
     * a conversa nem o checkpoint antigo. */
    {
        int rc_em = emocao_carregar(&eng.emocao, EMOCAO_PATH);
        if (rc_em == 0 && eng.emocao.n > 0)
            printf("emoções restauradas de '%s' (%zu estado(s) no histórico, último: %s).\n",
                   EMOCAO_PATH, eng.emocao.n,
                   emocao_nome(eng.emocao.atual.nome));
        else if (rc_em < 0)
            printf("aviso: '%s' corrompido ou incompatível — histórico emocional novo.\n",
                   EMOCAO_PATH);
    }
    /* Preferências aprendidas (peça 7): arquivo próprio
     * versionado; ausente/corrompido começa vazio. */
    {
        int rc_pref = pref_carregar(&eng.preferencias, PREF_PATH);
        if (rc_pref == 0 && eng.preferencias.n > 0)
            printf("preferências restauradas de '%s' (%zu tema(s) com experiência).\n",
                   PREF_PATH, eng.preferencias.n);
        else if (rc_pref < 0)
            printf("aviso: '%s' corrompido ou incompatível — preferências novas.\n",
                   PREF_PATH);
    }
    /* Identidade formalizada (portada da v1.0.0 local): carrega
     * identidade.txt quando existe (formato [IDENTIDADE ABR 1]);
     * sem ele, usa a padrão — "quem é você?" passa a responder
     * com a identidade, não com o corpus. O log alimenta o
     * resumo autobiográfico sobre o hipocampo. */
    if (id_load_or_default(&identidade, ID_PATH))
        printf("identidade carregada de '%s'.\n", ID_PATH);
    else
        printf("identidade padrão (sem '%s').\n", ID_PATH);
    cog_attach_identity(&eng, &identidade);
    cog_set_log_path(&eng, "data/conversas.txt");
    /* O núcleo é o cérebro do modo único. Primeiro tenta
     * RESTAURAR a memória persistida (`nucleo.bin`, como a
     * memoria.txt faz com a conversa): se o arquivo existe e está
     * íntegro, o cérebro acorda com os rótulos e traços da sessão
     * anterior — nada de semeadura fresca. Sem arquivo, semeia os
     * 2.000 padrão; arquivo corrompido ou incompatível, avisa e
     * semeia fresco (nunca trava a sessão). */
    brain_init(&nucleo);
    life_init(&vida);
    n5_init(&nucleo5);
    {
        int rc_nucleo = nucleo_carregar(NUCLEO_MEMORIA_PATH, &nucleo,
                                        &vida, &nucleo5, &tem_nucleo5);
        if (rc_nucleo == 0) {
            cog_usar_nucleo(&eng, &nucleo);
            tem_nucleo = 1;
            if (tem_nucleo5)
                cog_usar_nucleo5(&eng, &nucleo5);
            printf("núcleo restaurado de '%s' (%d neurônios, %d com rótulo de palavra; compacto %zu neurônios, %zu rótulos).\n",
                   NUCLEO_MEMORIA_PATH, (int)nucleo.web.n_neurons,
                   (int)nucleo_n_rotulos(&nucleo),
                   n5_n_neuronios(&nucleo5),
                   nucleo_n_rotulos_n5(&nucleo5));
        } else {
            if (rc_nucleo < 0)
                printf("aviso: '%s' corrompido ou incompatível — semeando um núcleo novo.\n",
                       NUCLEO_MEMORIA_PATH);
            /* As regiões precisam existir antes da semeadura: o
             * nascimento escolhe a região com mais neurônios — sem
             * região, nada nasce (life_birth retorna sem criar). */
            brain_add_region(&nucleo, "entrada");
            brain_add_region(&nucleo, "processamento");
            brain_add_region(&nucleo, "saida");
            brain_add_region(&nucleo, "memoria");
            life_seed(&vida, &nucleo, LIFE_DEFAULT_NEURONS);
            cog_usar_nucleo(&eng, &nucleo);
            tem_nucleo = 1;
            printf("núcleo: %d neurônios semeados (teto %d).\n",
                   (int)nucleo.web.n_neurons, LIFE_MAX_NEURONS);
            /* O núcleo compacto (5M, INT8) nasce junto, na escala
             * da sessão (2.000 neurônios, 50/45/5): a reconstrução
             * passa também por ele — Tokens -> Ativação -> Memória
             * -> Tokens. */
            if (n5_semear(&nucleo5, LIFE_DEFAULT_NEURONS) == 0) {
                cog_usar_nucleo5(&eng, &nucleo5);
                tem_nucleo5 = 1;
                printf("núcleo compacto: %zu neurônios semeados (ativação %zu, memória %zu, tokens %zu).\n",
                       n5_n_neuronios(&nucleo5),
                       n5_n_neuronios_regiao(&nucleo5, N5_ATIVACAO),
                       n5_n_neuronios_regiao(&nucleo5, N5_MEMORIA),
                       n5_n_neuronios_regiao(&nucleo5, N5_TOKENS));
            }
        }
    }
    /* --cerebro: importa o modelo de caracteres para dentro do
     * núcleo compacto (o modelo vira sinapses na Ativação) e liga
     * o gerador ao motor: a partir daqui a geração nasce da
     * ativação, não da tabela. O núcleo restaurado já traz os
     * pesos de uma sessão anterior (eles persistem em nucleo.bin)
     * — a importação reescreve os mesmos pesos (idempotente) e
     * garante que o cérebro está sincronizado com a tabela. */
    if (usar_cerebro) {
        if (!tem_nucleo5 ||
            cg_importar(&cg, &nucleo5, &net, &v, 0.0, cerebro_modo_temporal()) != 0) {
            printf("erro: nao consegui importar o modelo para o cérebro\n");
            if (tem_nucleo)
                brain_free(&nucleo);
            if (tem_nucleo5)
                n5_free(&nucleo5);
            ar_free(&net);
            vocab_free(&v);
            mem_free(&m);
            kb_free(&kb);
            return 1;
        }
        cog_usar_cerebro(&eng, &cg);
        tem_cerebro = 1;
        if (net.mlp_h > 0)
            printf("cérebro: modelo de caracteres MLP importado para o núcleo (129 caracteres, %d unidades escondidas em grupos de neurônios, %d neurônios do modelo, modo %s) — a geração nasce da ativação.\n",
                   net.mlp_h,
                   cg_n_modelo_neuronios_mlp(net.context, net.mlp_h),
                   cerebro_modo_temporal() ? "temporal" : "uniforme");
        else
            printf("cérebro: modelo de caracteres importado para o núcleo (129 caracteres, %d sinapses, modo %s) — a geração nasce da ativação.\n",
                   cg_n_modelo_neuronios(net.context) * 32,
                   cerebro_modo_temporal() ? "temporal" : "uniforme");
    }
    /* Peças dos quatro modelos pequenos no turno: pensamento
     * sempre ativo, cálculo confere a geração, imaginação
     * dispara pela rota. Ausente/corrompida = desligada honesta
     * (a linha impressa diz quais ligaram). */
    modelos_carregar(&modelos, model_path, 0);
    modelos_ligar(&modelos, &eng);
    mem_set_context(&m, "conversa com o usuário");
    auto_init(&ap);
    ensino_alvo[0] = '\0';
    ui_init();
    {
        int rc_auto = auto_carregar_estado(&ap, "data/conversas.txt",
                                           model_path);
        if (rc_auto == AUTO_ESTADO_MODELO_DIFERENTE)
            printf("aviso: o sidecar pendente pertence ao modelo '%s'; foi preservado e não será aplicado. Retome usando esse caminho de checkpoint.\n",
                   ap.modelo_path[0] ? ap.modelo_path : "(sem caminho)");
        else if (rc_auto == AUTO_ESTADO_MODELO_SEM_VINCULO)
            printf("aviso: sidecar antigo sem vínculo de modelo; foi preservado e não aplicado. Revise data/conversas.txt.pendentes para recuperar manualmente as trocas.\n");
        else if (rc_auto != 0)
            printf("aviso: o estado pendente do treino autônomo está inválido; o arquivo foi preservado para inspeção.\n");
        else if (ap.tem_pendente || ap.n_recuperacao > 0)
            printf("treino autônomo: sessão anterior recuperada (%d troca(s) pendente(s), %d para retentar).\n",
                   ap.tem_pendente, (int)ap.n_recuperacao);
    }
    printf("%s╭───────────────────────────────────────────────%s\n", UI_DIM, UI_RESET);
    printf("%s│%s  %sABR%s · Assistente Bioinspirado Reativo %s(v%s)%s\n",
           UI_DIM, UI_RESET, UI_ABR, UI_RESET, UI_DIM, ABR_VERSION, UI_RESET);
    if (has_net)
        printf("%s│%s  %s%d %s · modelo %s%s\n", UI_DIM, UI_RESET,
               UI_DIM, (int)vocab_size(&v),
               net.char_mode ? "caracteres (fixo)" : "palavras",
               model_path, UI_RESET);
    if (tem_cerebro)
        printf("%s│%s  %sgeração no cérebro (modelo dentro do núcleo)%s\n",
               UI_DIM, UI_RESET, UI_DIM, UI_RESET);
    printf("%s╰───────────────────────────────────────────────%s\n", UI_DIM, UI_RESET);
    printf("%scomandos: /memoria /consolidar /episodios /associar A B /identidade /autobiografia /dormir /sair%s\n\n",
           UI_DIM, UI_RESET);

    while (fgets(linha, sizeof(linha), stdin)) {
        ChatReply r;
        MentResult sim;
        size_t i;
        int sono_auto = 0;          /* dormiu antes deste turno */
        double sono_energia_antes = 0.0;
        double sono_necessidade_antes = 0.0;
        int sono_replay = 0;

        trim_linha(linha);
        if (linha[0] == '\0')
            continue;
        if (strcmp(linha, "/sair") == 0)
            break;
        if (strcmp(linha, "/memoria") == 0) {
            print_mem_state(&m);
            continue;
        }
        if (strcmp(linha, "/identidade") == 0) {
            char desc[ID_DESCRIBE_MAX];
            if (id_describe(&identidade, desc, sizeof(desc)) == 0)
                printf("%s", desc);
            printf("(a identidade é um registro de dados — nome, propósito, princípios e história — não experiência subjetiva.)\n\n");
            continue;
        }
        if (strcmp(linha, "/autobiografia") == 0) {
            BioResumo bio_r;
            char bio_texto_buf[BIO_TEXTO_MAX];
            bio_resumo(&eng.ch, "data/conversas.txt", &bio_r);
            if (bio_texto(&bio_r, bio_texto_buf,
                          sizeof(bio_texto_buf)) == 0)
                printf("%s\n", bio_texto_buf);
            printf("(só contagem e recuperação de episódios do hipocampo — nada inventado.)\n\n");
            continue;
        }
        if (strcmp(linha, "/preferencias") == 0) {
            char lista[8192];
            if (eng.preferencias.n == 0)
                printf("nenhuma preferência aprendida ainda — opinião nasce da experiência, não de frase pronta.\n\n");
            else {
                pref_listar(&eng.preferencias, lista, sizeof(lista));
                printf("%s\n", lista);
            }
            continue;
        }
        if (strcmp(linha, "/consolidar") == 0) {
            int n_cons = mem_consolidate(&m);
            printf("consolidados: %d | longo prazo: %d item(ns)\n",
                   n_cons, (int)mem_count(&m, MEM_LONGO_PRAZO));
            continue;
        }
        if (strcmp(linha, "/dormir") == 0) {
            /* Sono: replay dos episódios salientes, consolidação
             * e poda — visível, como todo o raciocínio. */
            ChSonoResultado sono;
            ch_dormir(&eng.ch, has_net ? &net : NULL,
                      has_net ? &v : NULL, &m,
                      tem_nucleo5 ? &nucleo5 : NULL, 16, &sono);
            printf("sono: replay de %d episódio(s) (perda média %.4f), %d consolidado(s), %d neurônio(s) reciclado(s) na poda. Acordei descansado.\n\n",
                   sono.episodios_replay, sono.perda_media,
                   sono.consolidados, sono.reciclados);
            if (has_net && model_path)
                cont_save_atomic(&net, &v, model_path);
            if (tem_cerebro)
                cg_importar(&cg, &nucleo5, &net, &v, 0.0,
                            cerebro_modo_temporal());
            continue;
        }
        if (strcmp(linha, "/episodios") == 0) {
            for (i = 0; i < mem_count(&m, MEM_EPISODICA); i++) {
                const MemEpisode *e = mem_episode_get(&m, i);
                printf("  [tick %llu] %s\n",
                       (unsigned long long)e->tick, e->text);
            }
            continue;
        }
        if (strncmp(linha, "/associar ", 10) == 0) {
            char a[256], b[256];
            if (sscanf(linha + 10, "%255s %255s", a, b) == 2) {
                int rc = mem_associate(&m, a, b);
                printf("%s -> %s (%s)\n", a, b,
                       rc == 0 ? "nova associação" : rc == 1 ? "reforçada" : "erro");
            } else {
                printf("uso: /associar PALAVRA PALAVRA\n");
            }
            continue;
        }

        /* Uma fala do usuário: pensa e responde. */
        mem_tick(&m);
        mem_remember(&m, linha);
        printf("%svocê ›%s %s\n", UI_VOCE, UI_RESET, linha);

        /* Ensino pendente: o modelo disse que não conhecia algo e
         * convidou o ensino ("Me ensina?"). A próxima fala que não
         * é pergunta é a explicação — vira conceito na base (e é
         * salva no arquivo da base), não uma resposta gerada. Uma
         * pergunta nova cancela o ensino pendente. */
        if (ensino_alvo[0] != '\0') {
            if (eh_pergunta_simples(linha) || !strchr(linha, ' ')) {
                /* Pergunta nova ou fala de uma palavra ("oi",
                 * "abr") cancela o ensino: não é explicação. */
                ensino_alvo[0] = '\0';
            } else {
                const char *destino = kb_path ? kb_path : "conceitos.txt";
                int ens = chat_ensinar(&eng, ensino_alvo, linha);
                char alvo_guardado[128];
                snprintf(alvo_guardado, sizeof(alvo_guardado), "%s",
                         ensino_alvo);
                ensino_alvo[0] = '\0';
                if (ens >= 0) {
                    if (kb_save(&kb, destino) == 0) {
                        printf("%sABR ›%s Aprendi! Guardei '%s' em '%s' — na próxima vez que perguntarem, eu respondo.\n",
                               UI_ABR, UI_RESET, alvo_guardado, destino);
                    } else {
                        printf("%sABR ›%s Aprendi '%s' (só nesta sessão — não consegui salvar em '%s').\n",
                               UI_ABR, UI_RESET, alvo_guardado, destino);
                    }
                    {
                        char episodio[256];
                        snprintf(episodio, sizeof(episodio),
                                 "abr disse: aprendi o que é '%s'.",
                                 alvo_guardado);
                        mem_episode(&m, episodio);
                    }
                } else {
                    printf("%sABR ›%s Não consegui aprender isso — me explica de novo?\n",
                           UI_ABR, UI_RESET);
                }
                printf("\n");
                continue;
            }
        }

        /* Sono automático (órgão do HOST, nunca de
         * chat_reply/ment_reply): gatilho único
         * ch_precisa_dormir (necessidade > 0,7 ou energia <
         * 0,25, piso 0,10 contido) dorme ANTES de responder a
         * este turno, com salvamento imediato do modelo.
         * ABR_SONO_AUTO=0 desliga.
         * Correção pendente: se esta fala corrige a troca
         * anterior, NÃO dorme neste turno — adia um turno. A
         * correção é registrada acordado logo abaixo (gan -1,
         * dopamina, auto_troca treina só a fala com força
         * >= 1,8) e o sono dispara no próximo turno sem
         * correção. Nada se perde e o replay nunca consolida
         * a resposta corrigida antes do registro. */
        if (ch_sono_automatico_devido(&eng.ch) &&
            !(ap.tem_pendente && auto_eh_correcao(linha))) {
            ChSonoResultado sono;
            sono_energia_antes = eng.ch.hom.energia;
            sono_necessidade_antes = eng.ch.hom.necessidade_sono;
            ch_dormir(&eng.ch, has_net ? &net : NULL,
                      has_net ? &v : NULL, &m,
                      tem_nucleo5 ? &nucleo5 : NULL, 16, &sono);
            sono_auto = 1;
            sono_replay = sono.episodios_replay;
            if (has_net && model_path)
                cont_save_atomic(&net, &v, model_path);
            ch_salvar(&eng.ch, CH_HIPOCAMPO_PATH);
            if (tem_cerebro)
                cg_importar(&cg, &nucleo5, &net, &v, 0.0,
                            cerebro_modo_temporal());
            printf("  %s├ sono automático: necessidade %.2f, energia %.2f — dormi antes de responder (replay de %d episódio(s), %d consolidado(s), modelo salvo); acordei com energia %.2f, necessidade %.2f%s\n",
                   UI_DIM, sono_necessidade_antes,
                   sono_energia_antes, sono.episodios_replay,
                   sono.consolidados, eng.ch.hom.energia,
                   eng.ch.hom.necessidade_sono, UI_RESET);
        }

        /* Correção da resposta anterior: erro de previsão —
         * dopamina sobe (marca a troca) e o valor da resposta
         * corrigida cai nos gânglios da base. */
        if (ap.tem_pendente && auto_eh_correcao(linha)) {
            ch_observar_turno(&eng.ch, 0.5, 0.7, 1, 0);
            ch_gan_atualizar(&eng.ch, ap.fala, ap.resposta, -1.0);
        }
        if (ment_reply(&eng, linha, &r, &sim) != 0) {
            printf("erro: nao consegui responder\n\n");
            continue;
        }
        r.sono_automatico = sono_auto;
        r.sono_energia_antes = sono_energia_antes;
        r.sono_necessidade_antes = sono_necessidade_antes;
        r.sono_replay = sono_replay;
        printf("  %s┌ pensando%s\n", UI_DIM, UI_RESET);
        for (i = 0; i < r.cog.n_thoughts; i++) {
            printf("  %s│%s %d. %s[%s %.2f]%s %s\n", UI_DIM, UI_RESET,
                   (int)i + 1, UI_DIM,
                   cog_thought_kind_name(r.cog.thoughts[i].kind),
                   r.cog.thoughts[i].confidence, UI_RESET,
                   r.cog.thoughts[i].text);
        }
        if (r.pensamento[0] != '\0')
            printf("  %s│  pensamento gerado: %s%s\n", UI_DIM,
                   r.pensamento, UI_RESET);
        /* Sinal do modelo de pensamento (sempre ativo antes da
         * geração) ou o fallback honesto quando desligado. */
        if (r.pensamento_disponivel)
            printf("  %s├ pensamento (modelo): rota %s · estilo %s · plano: %s%s\n",
                   UI_DIM, r.pensamento_rota, r.pensamento_estilo,
                   r.pensamento_plano, UI_RESET);
        else
            printf("  %s├ pensamento (modelo): desligado — %s%s\n",
                   UI_DIM, r.pensamento_plano, UI_RESET);
        if ((r.calculo_conferiu &&
             r.calculo_veredito != MC_VEREDITO_SEM_CONTA) ||
            r.calculo_corrigiu || r.calculo_rejeitou)
            printf("  %s├ cálculo: %s%s\n", UI_DIM,
                   r.calculo_explicacao, UI_RESET);
        if (r.imaginacao_gerou) {
            char grade_ascii[IMAG_GRADE * (IMAG_GRADE + 1) + 1];
            const char *linha_grade;
            if (imaginacao_escrever_ascii("imaginacao.txt",
                                          r.imaginacao_grade) == 0)
                printf("  %s├ imaginação: %s (grade salva em imaginacao.txt)%s\n",
                       UI_DIM, r.imaginacao_conceitos, UI_RESET);
            else
                printf("  %s├ imaginação: %s (não consegui salvar imaginacao.txt)%s\n",
                       UI_DIM, r.imaginacao_conceitos, UI_RESET);
            if (modelos_grade_ascii(r.imaginacao_grade,
                                    grade_ascii,
                                    sizeof(grade_ascii)) == 0) {
                linha_grade = grade_ascii;
                while (*linha_grade) {
                    const char *fim = strchr(linha_grade, '\n');
                    if (!fim)
                        break;
                    printf("  %s│  %.*s%s\n", UI_DIM,
                           (int)(fim - linha_grade), linha_grade,
                           UI_RESET);
                    linha_grade = fim + 1;
                }
            }
        } else if (r.imaginacao_aviso[0] != '\0') {
            printf("  %s├ imaginação: %s%s\n", UI_DIM,
                   r.imaginacao_aviso, UI_RESET);
        }
        print_simulacao(&sim);
        /* Sistemas do cérebro humano, sempre visíveis:
         * neuromoduladores, saliência e a força com que esta
         * troca vai treinar. */
        printf("  %s├ neuromoduladores: dopamina %.2f · acetilcolina %.2f · noradrenalina %.2f · serotonina %.2f (saliência %.2f, força do treino %.2f, energia %.2f, necessidade de sono %.2f)%s\n",
               UI_DIM, r.dopamina, r.acetilcolina, r.noradrenalina,
               r.serotonina, r.saliencia, ch_forca_treino(&eng.ch),
               r.energia, eng.ch.hom.necessidade_sono, UI_RESET);
        if (r.usou_opiniao)
            printf("  %s├ opinião: tema '%s' -> %s (valência %+.2f, confiança %.2f — posição da experiência, frase dos neurônios)%s\n",
                   UI_DIM, r.opiniao_tema,
                   pref_posicao_nome((PrefPosicao)r.opiniao_posicao),
                   r.opiniao_valencia, r.opiniao_confianca, UI_RESET);
        if (r.emocao_nome[0] != '\0')
            printf("  %s├ emoção nomeada: %s (intensidade %.2f — %s; estado funcional, não sentimento humano)%s\n",
                   UI_DIM, r.emocao_nome, r.emocao_intensidade,
                   r.emocao_motivo, UI_RESET);
        if (r.hip_recuperado)
            printf("  %s├ hipocampo: episódio recuperado por completação (semelhança %.2f): \"%s\"%s\n",
                   UI_DIM, r.hip_similaridade, r.hip_episodio,
                   UI_RESET);
        if (r.habito)
            printf("  %s├ gânglios da base: hábito (resposta aprendida por recompensa, caminho rápido)%s\n",
                   UI_DIM, UI_RESET);
        if (r.precisa_dormir)
            printf("  %s├ homeostase: energia %.2f, necessidade de sono alta — /dormir consolida os episódios%s\n",
                   UI_DIM, r.energia, UI_RESET);
        /* A reconstrução aparece no raciocínio: quantos passos a
         * fileira rodou, quantos neurônios trabalharam e quais
         * palavras o núcleo encontrou — antes da resposta sair. */
        if (r.usou_reconstrucao) {
            printf("  %s├ reconstrução no núcleo: %d passos, %d neurônio(s) ativo(s), %llu disparo(s)%s\n",
                   UI_DIM, r.n_passos_reconstrucao,
                   (int)r.n_neuronios_ativos,
                   (unsigned long long)r.n_disparos_reconstrucao,
                   UI_RESET);
            if (r.palavras_reconstruidas[0] != '\0')
                printf("  %s│  palavras reconstruídas: %s%s\n",
                       UI_DIM, r.palavras_reconstruidas, UI_RESET);
        }
        if (r.usou_nucleo5) {
            if (r.palavras_n5[0] != '\0')
                printf("  %s├ reconstrução compacta: %s (disparos ativação %zu, memória %zu, tokens %zu)%s\n",
                       UI_DIM, r.palavras_n5, r.disp_n5[0],
                       r.disp_n5[1], r.disp_n5[2], UI_RESET);
            else
                printf("  %s├ reconstrução compacta: (sem palavras de volta; disparos ativação %zu, memória %zu, tokens %zu)%s\n",
                       UI_DIM, r.disp_n5[0], r.disp_n5[1],
                       r.disp_n5[2], UI_RESET);
        }
        if (r.from_identity || r.bio || r.conta || r.from_fact) {
            printf("  %s├ sinal interno (%s) → geração dos neurônios%s\n",
                   UI_DIM,
                   r.conta ? "modelo de cálculo" :
                   r.from_identity ? "identidade" :
                   r.bio ? "autobiografia" : "fato",
                   UI_RESET);
            if (r.n_steps > 0 && has_net && net.char_mode)
                print_passos_char(r.steps, r.n_steps);
            printf("%sABR ›%s %s\n", UI_ABR, UI_RESET, sim.answer);
        } else if (r.nao_sei) {
            printf("  %s└ não sei%s\n", UI_DIM, UI_RESET);
            printf("%sABR ›%s %s\n", UI_ABR, UI_RESET, sim.answer);
        } else if (sim.rejeitou_tudo) {
            printf("  %s└ geração rejeitada (%s)%s\n", UI_DIM, sim.motivo,
                   UI_RESET);
            printf("%sABR ›%s %s\n", UI_ABR, UI_RESET, sim.answer);
        } else {
            /* A geração consultou o conhecimento e o reforço pesou
             * em pelo menos uma palavra escolhida: a tela mostra o
             * que foi consultado. */
            if (r.usou_conhecimento && r.n_reforcadas > 0) {
                printf("  %s├ conhecimento consultado: %s (%d palavra(s) reforçada(s))%s\n",
                       UI_DIM,
                       r.conhecimento[0] ? r.conhecimento : "memória",
                       (int)r.n_reforcadas, UI_RESET);
            }
            if (r.n_steps > 0) {
                printf("  %s├ gerando %s%s\n", UI_DIM,
                       (has_net && net.char_mode) ? "letra por letra"
                                                  : "palavra por palavra",
                       UI_RESET);
                if (has_net && net.char_mode)
                    print_passos_char(r.steps, r.n_steps);
                else
                    print_passos(r.steps, r.n_steps);
            }
            /* A geração no cérebro aparece no raciocínio como o
             * mecanismo principal (não como reforço): quantos
             * passos a fileira rodou e quais potenciais foram
             * lidos. */
            if (r.usou_atencao) {
                printf("  %s├ geração com atenção causal: %zu passo(s) letra por letra (ordem do contexto no cálculo)%s\n",
                       UI_DIM, r.n_steps, UI_RESET);
            }
            if (r.usou_cerebro) {
                printf("  %s├ geração no cérebro: %llu passo(s), %llu disparo(s), maior potencial %d, menor %d, %zu saturada(s)%s\n",
                       UI_DIM,
                       (unsigned long long)r.n_passos_cerebro,
                       (unsigned long long)r.n_disparos_cerebro,
                       r.cerebro_maior_v, r.cerebro_menor_v,
                       r.cerebro_saturados, UI_RESET);
            }
            printf("  %s└%s\n", UI_DIM, UI_RESET);
            printf("%sABR ›%s %s\n", UI_ABR, UI_RESET, sim.answer);
        }
        /* "Não sei" com alvo: a próxima fala pode ser o ensino
         * (a explicação vira conceito). Qualquer outra resposta
         * limpa o ensino pendente. */
        if (r.nao_sei && r.cog.target[0] != '\0' &&
            (r.cog.type == COG_O_QUE || r.cog.type == COG_QUEM ||
             r.cog.nao_conhece))
            snprintf(ensino_alvo, sizeof(ensino_alvo), "%s",
                     r.cog.target);
        else
            ensino_alvo[0] = '\0';
        /* Treino autônomo (v0.9.3): depois de responder — a resposta
         * já foi mostrada, o treino não a atrasa. A troca pendente
         * só é treinada se esta fala não a corrige. */
        {
            int treino_rc = auto_troca(&ap, has_net ? &net : NULL,
                                       has_net ? &v : NULL,
                                       "data/conversas.txt", model_path,
                                       linha, sim.answer);
            if (treino_rc == AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO)
                printf("aviso: o sidecar foi renomeado e está visível, "
                       "mas o fsync do diretório falhou; a durabilidade "
                       "do nome é incerta.\n");
            else if (treino_rc != 0)
                printf("aviso: falha no treino autônomo; a troca foi "
                       "mantida para nova tentativa.\n");
        }
        /* A força com que ESTA troca vai treinar quando for
         * validada: a saliência que a amígdala marcou nela. */
        ap.forca = ch_forca_treino(&eng.ch);
        /* Treino autônomo mudou a tabela: o cérebro é um snapshot
         * dos pesos — reimporta para a próxima fala nascer dos
         * pesos novos, não dos velhos (a importação é idempotente;
         * quando nada mudou, reescreve os mesmos pesos). */
        if (!ap.persistencia_bloqueada) {
            int estado_rc = auto_salvar_estado(
                &ap, "data/conversas.txt", model_path);
            if (estado_rc == AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO)
                printf("aviso: a alteração do sidecar foi aplicada, mas o "
                       "fsync do diretório falhou; sua durabilidade é incerta.\n");
            else if (estado_rc != 0)
                printf("aviso: não consegui persistir a força da troca "
                       "pendente.\n");
        }
        if (tem_cerebro)
            cg_importar(&cg, &nucleo5, &net, &v, 0.0, cerebro_modo_temporal());
        printf("\n");
    }

    /* Sono ao sair, se configurado (ABR_DORMIR_AO_SAIR=1):
     * consolida os episódios da sessão antes de salvar. */
    {
        const char *dormir_sair = getenv("ABR_DORMIR_AO_SAIR");
        if (dormir_sair && strcmp(dormir_sair, "1") == 0) {
            ChSonoResultado sono;
            ch_dormir(&eng.ch, has_net ? &net : NULL,
                      has_net ? &v : NULL, &m,
                      tem_nucleo5 ? &nucleo5 : NULL, 16, &sono);
            printf("sono ao sair: replay de %d episódio(s), %d consolidado(s), %d reciclado(s).\n",
                   sono.episodios_replay, sono.consolidados,
                   sono.reciclados);
            if (has_net && model_path)
                cont_save_atomic(&net, &v, model_path);
        }
    }
    /* Fecha a sessão: treina só a última fala (a última resposta
     * nunca foi validada — não há fala seguinte). */
    {
        int fechar_rc = auto_fechar_sessao(
            &ap, has_net ? &net : NULL, has_net ? &v : NULL,
            "data/conversas.txt", model_path);
        if (fechar_rc == AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO)
            printf("aviso: a alteração do sidecar foi aplicada, mas o "
                   "fsync do diretório falhou; sua durabilidade não foi "
                   "confirmada.\n");
        else if (fechar_rc != 0)
            printf("aviso: o treino autônomo não foi concluído; as trocas "
                   "registradas em data/conversas.txt podem ser recuperadas.\n");
    }
    if (ap.aprendeu_alguma)
        printf("treino autônomo: aprendi com esta conversa (modelo '%s' atualizado).\n",
               model_path);

    if (mem_save(&m, mem_path) != 0) {
        printf("erro: nao consegui salvar a memória em '%s'\n", mem_path);
        modelos_liberar(&modelos);
        if (tem_nucleo)
            brain_free(&nucleo);
        if (tem_nucleo5)
            n5_free(&nucleo5);
        if (has_net) {
            ar_free(&net);
            vocab_free(&v);
        }
        mem_free(&m);
        kb_free(&kb);
        return 1;
    }
    printf("memória salva em '%s' (longo prazo: %d, episódios: %d, associações: %d).\n",
           mem_path, (int)mem_count(&m, MEM_LONGO_PRAZO),
           (int)mem_count(&m, MEM_EPISODICA),
           (int)mem_count(&m, MEM_ASSOCIATIVA));
    /* A memória do núcleo persiste junto (só a população viva —
     * rótulos, pesos, traços e contadores): na próxima sessão o
     * cérebro acorda de onde parou, em vez de nascer zerado. */
    if (tem_nucleo || tem_nucleo5) {
        if (nucleo_salvar(NUCLEO_MEMORIA_PATH,
                           tem_nucleo ? &nucleo : NULL, &vida,
                           tem_nucleo5 ? &nucleo5 : NULL) == 0) {
            size_t nf, sf, nn5, sn5;
            long bytes_nucleo;
            if (nucleo_info(NUCLEO_MEMORIA_PATH, &nf, &sf, &nn5,
                             &sn5, &bytes_nucleo) == 0)
                printf("núcleo salvo em '%s' (%zu neurônios, %zu com rótulo de palavra; compacto %zu neurônios, %zu rótulos; %ld bytes).\n",
                       NUCLEO_MEMORIA_PATH, nf,
                       nucleo_n_rotulos(&nucleo), nn5,
                       nucleo_n_rotulos_n5(&nucleo5), bytes_nucleo);
            else
                printf("núcleo salvo em '%s'.\n", NUCLEO_MEMORIA_PATH);
        } else {
            printf("aviso: nao consegui salvar o núcleo em '%s'.\n",
                   NUCLEO_MEMORIA_PATH);
        }
    }
    if (ch_salvar(&eng.ch, CH_HIPOCAMPO_PATH) == 0)
        printf("hipocampo salvo em '%s' (%zu episódio(s), %zu valor(es)).\n",
               CH_HIPOCAMPO_PATH, eng.ch.hip.n, eng.ch.gan.n);
    if (emocao_salvar(&eng.emocao, EMOCAO_PATH) == 0 &&
        eng.emocao.n > 0)
        printf("histórico emocional salvo em '%s' (%zu estado(s)).\n",
               EMOCAO_PATH, eng.emocao.n);
    if (pref_salvar(&eng.preferencias, PREF_PATH) == 0 &&
        eng.preferencias.n > 0)
        printf("preferências salvas em '%s' (%zu tema(s)).\n",
               PREF_PATH, eng.preferencias.n);
    modelos_liberar(&modelos);
    if (tem_nucleo)
        brain_free(&nucleo);
    if (tem_nucleo5)
        n5_free(&nucleo5);
    if (has_net) {
        ar_free(&net);
        vocab_free(&v);
    }
    mem_free(&m);
    kb_free(&kb);
    return 0;
}

/* Sono offline: replay dos episódios mais salientes do
 * hipocampo treinando a rede lenta, consolidação da memória e
 * poda do núcleo. `abr dormir [memoria] [conceitos] [modelo]`. */
static int cmd_dormir(const char *mem_path, const char *kb_path,
                      const char *model_path)
{
    Memory m;
    KnowledgeBase kb;
    CogEngine eng;
    Vocabulary v;
    AutoregressiveNet net;
    Brain nucleo;
    Life vida;
    Nucleo5 nucleo5;
    int tem_nucleo5 = 0, has_net = 0, rc = 0;
    ChSonoResultado sono;

    (void)kb_path;
    mem_init(&m);
    if (mem_load(&m, mem_path) == 0)
        printf("memória carregada de '%s' (longo prazo: %d, episódios: %d).\n",
               mem_path, (int)mem_count(&m, MEM_LONGO_PRAZO),
               (int)mem_count(&m, MEM_EPISODICA));
    kb_init(&kb);
    if (!model_path) {
        FILE *f = fopen("conversa.bin", "rb");
        if (f) {
            fclose(f);
            model_path = "conversa.bin";
        }
    }
    if (model_path && vocab_init(&v, 0) == 0 &&
        ar_init(&net, 0, 0, 0) == 0) {
        if (ar_load(&net, &v, model_path) == 0) {
            has_net = 1;
            printf("modelo: '%s' (vocabulário: %d %s).\n", model_path,
                   (int)vocab_size(&v),
                   net.char_mode ? "caractere(s) (fixo)" : "palavra(s)");
        } else {
            ar_free(&net);
            vocab_free(&v);
            printf("aviso: nao consegui carregar o modelo '%s' — sono sem replay.\n",
                   model_path);
        }
    }
    if (cog_init(&eng, &kb, &m, has_net ? &net : NULL,
                 has_net ? &v : NULL) != 0) {
        printf("erro: nao consegui criar o motor cognitivo\n");
        return 1;
    }
    if (ch_carregar(&eng.ch, CH_HIPOCAMPO_PATH) == 0)
        printf("hipocampo restaurado de '%s' (%zu episódio(s)).\n",
               CH_HIPOCAMPO_PATH, eng.ch.hip.n);
    brain_init(&nucleo);
    life_init(&vida);
    n5_init(&nucleo5);
    if (nucleo_carregar(NUCLEO_MEMORIA_PATH, &nucleo, &vida,
                        &nucleo5, &tem_nucleo5) != 0)
        tem_nucleo5 = 0;
    printf("dormindo: replay dos episódios mais salientes, consolidação e poda...\n");
    if (ch_dormir(&eng.ch, has_net ? &net : NULL,
                  has_net ? &v : NULL, &m,
                  tem_nucleo5 ? &nucleo5 : NULL, 16, &sono) != 0) {
        printf("erro: o sono falhou\n");
        rc = 1;
    } else {
        printf("acordei: replay de %d episódio(s) (perda média %.4f), %d consolidado(s) no longo prazo, %d neurônio(s) reciclado(s) na poda.\n",
               sono.episodios_replay, sono.perda_media,
               sono.consolidados, sono.reciclados);
    }
    if (has_net && model_path)
        cont_save_atomic(&net, &v, model_path);
    if (mem_save(&m, mem_path) != 0)
        rc = 1;
    if (ch_salvar(&eng.ch, CH_HIPOCAMPO_PATH) != 0)
        rc = 1;
    if (tem_nucleo5 || nucleo.web.n_neurons > 0)
        nucleo_salvar(NUCLEO_MEMORIA_PATH, &nucleo, &vida,
                      tem_nucleo5 ? &nucleo5 : NULL);
    brain_free(&nucleo);
    if (tem_nucleo5)
        n5_free(&nucleo5);
    if (has_net) {
        ar_free(&net);
        vocab_free(&v);
    }
    mem_free(&m);
    kb_free(&kb);
    return rc;
}

/* ---------------- motor cognitivo ---------------- */

/* O que o CLI carrega para o motor cognitivo: base (obrigatória),
 * memória (opcional, salva de volta se foi passada) e modelo
 * (opcional, para a sugestão do modelo). */
typedef struct {
    KnowledgeBase kb;
    Memory mem;
    int has_mem;
    char mem_path[512];
    AutoregressiveNet net;
    Vocabulary vocab;
    int has_net;
} CogCli;

/* Carrega a base, a memória (se o arquivo existe) e o modelo (se
 * passado). Retorna 0 ou -1. */
static int cog_carregar(CogCli *c, const char *base_path,
                        const char *mem_path, const char *model_path)
{
    memset(c, 0, sizeof(*c));
    if (kb_init(&c->kb) != 0)
        return -1;
    if (kb_load(&c->kb, base_path) < 0) {
        printf("erro: nao consegui ler a base '%s' (aprenda primeiro: abr aprender <arquivo.txt>)\n",
               base_path);
        kb_free(&c->kb);
        return -1;
    }
    mem_init(&c->mem);
    if (mem_path) {
        FILE *f = fopen(mem_path, "rb");
        if (f) {
            fclose(f);
            if (mem_load(&c->mem, mem_path) != 0) {
                printf("erro: nao consegui ler a memória '%s'\n", mem_path);
                kb_free(&c->kb);
                mem_free(&c->mem);
                return -1;
            }
        }
        snprintf(c->mem_path, sizeof(c->mem_path), "%s", mem_path);
        c->has_mem = 1;
    }
    if (model_path) {
        if (vocab_init(&c->vocab, 0) != 0 ||
            ar_init(&c->net, 0, 0, 0) != 0) {
            printf("erro: nao consegui criar a rede\n");
            kb_free(&c->kb);
            mem_free(&c->mem);
            return -1;
        }
        if (ar_load(&c->net, &c->vocab, model_path) != 0) {
            printf("erro: nao consegui carregar o modelo '%s' (treine primeiro: abr treinar <arquivo>)\n",
                   model_path);
            kb_free(&c->kb);
            mem_free(&c->mem);
            ar_free(&c->net);
            vocab_free(&c->vocab);
            return -1;
        }
        c->has_net = 1;
    }
    return 0;
}

/* Salva a memória (se foi passada) e libera tudo. */
static int cog_salvar_e_liberar(CogCli *c)
{
    int rc = 0;
    if (c->has_mem) {
        if (mem_save(&c->mem, c->mem_path) != 0) {
            printf("erro: nao consegui salvar a memória em '%s'\n",
                   c->mem_path);
            rc = 1;
        } else {
            printf("memória salva em '%s' (longo prazo: %d, episódios: %d).\n",
                   c->mem_path,
                   (int)mem_count(&c->mem, MEM_LONGO_PRAZO),
                   (int)mem_count(&c->mem, MEM_EPISODICA));
        }
    }
    if (c->has_net) {
        ar_free(&c->net);
        vocab_free(&c->vocab);
    }
    mem_free(&c->mem);
    kb_free(&c->kb);
    return rc;
}

/* Imprime a simulação do ambiente mental: as hipóteses testadas,
 * a avaliação de cada uma e o estado interno. */
static void print_simulacao(const MentResult *s)
{
    size_t i;
    if (s->n_hyps == 0) {
        printf("  %s├ simulação:%s nenhuma hipótese para testar (%s)\n",
               UI_DIM, UI_RESET, s->motivo);
    } else {
        printf("  %s├ simulação%s\n", UI_DIM, UI_RESET);
        for (i = 0; i < s->n_hyps; i++) {
            const MentHypothesis *h = &s->hyps[i];
            printf("  %s│%s %s%s%s hipótese %d %s[%s · nível %d · confiança %.2f · nota %.2f]%s %s\n",
                   UI_DIM, UI_RESET,
                   h->eval.accepted ? UI_OK : UI_NAO,
                   h->eval.accepted ? "✓" : "✗", UI_RESET,
                   (int)i + 1, UI_DIM, ment_hyp_kind_name(h->kind),
                   h->level, h->confidence, h->eval.score, UI_RESET,
                   h->text);
            printf("  %s│   %s%s\n", UI_DIM, h->eval.motivo, UI_RESET);
        }
    }
    printf("  %s├ estado interno:%s %s\n", UI_DIM, UI_RESET,
           ment_state_name(s->state));
}

/* Imprime os pensamentos intermediários, a simulação e a resposta
 * final do ambiente mental. */
static void print_resposta_mental(const CogAnswer *a, const MentResult *s)
{
    size_t i;
    for (i = 0; i < a->n_thoughts; i++) {
        printf("  %d. [%s %.2f] %s\n", (int)i + 1,
               cog_thought_kind_name(a->thoughts[i].kind),
               a->thoughts[i].confidence, a->thoughts[i].text);
    }
    print_simulacao(s);
    if (s->rejeitou_tudo)
        printf("resposta (não sei — %s): %s\n", s->motivo, s->answer);
    else
        printf("resposta (confiança %.2f): %s\n", s->confidence,
               s->answer);
}

/* Pensa sobre uma pergunta só e responde. */
static int cmd_perguntar(const char *pergunta, const char *base_path,
                         const char *mem_path, const char *model_path)
{
    CogCli c;
    CogEngine eng;
    CogAnswer ans;
    MentResult sim;
    Identity identidade;
    int rc = 0;

    if (cog_carregar(&c, base_path, mem_path, model_path) != 0)
        return 1;
    if (cog_init(&eng, &c.kb, &c.mem,
                 c.has_net ? &c.net : NULL,
                 c.has_net ? &c.vocab : NULL) != 0) {
        printf("erro: nao consegui criar o motor cognitivo\n");
        cog_salvar_e_liberar(&c);
        return 1;
    }
    id_load_or_default(&identidade, ID_PATH);
    cog_attach_identity(&eng, &identidade);
    cog_set_log_path(&eng, "data/conversas.txt");
    ch_carregar(&eng.ch, CH_HIPOCAMPO_PATH);
    printf("ABR %s — perguntar\n", ABR_VERSION);
    printf("pergunta: %s\n", pergunta);
    if (ment_ask(&eng, pergunta, &ans, &sim) != 0) {
        printf("erro: nao consegui pensar sobre a pergunta\n");
        rc = 1;
    } else {
        print_resposta_mental(&ans, &sim);
    }
    if (cog_salvar_e_liberar(&c) != 0)
        rc = 1;
    return rc;
}

/* Modo interativo do motor cognitivo: lê perguntas do stdin. */
static int cmd_pensar(const char *base_path, const char *mem_path,
                      const char *model_path)
{
    CogCli c;
    CogEngine eng;
    char linha[2048];
    Identity identidade;
    int rc = 0;

    if (cog_carregar(&c, base_path, mem_path, model_path) != 0)
        return 1;
    if (cog_init(&eng, &c.kb, &c.mem,
                 c.has_net ? &c.net : NULL,
                 c.has_net ? &c.vocab : NULL) != 0) {
        printf("erro: nao consegui criar o motor cognitivo\n");
        cog_salvar_e_liberar(&c);
        return 1;
    }
    id_load_or_default(&identidade, ID_PATH);
    cog_attach_identity(&eng, &identidade);
    cog_set_log_path(&eng, "data/conversas.txt");
    ch_carregar(&eng.ch, CH_HIPOCAMPO_PATH);
    printf("ABR %s — pensar (motor cognitivo)\n", ABR_VERSION);
    printf("base '%s': %d conceito(s). Digite a pergunta, /sair sai.\n\n",
           base_path, (int)kb_count(&c.kb));
    while (fgets(linha, sizeof(linha), stdin)) {
        CogAnswer ans;
        MentResult sim;
        trim_linha(linha);
        if (linha[0] == '\0')
            continue;
        if (strcmp(linha, "/sair") == 0)
            break;
        mem_tick(&c.mem);
        printf("pergunta: %s\n", linha);
        if (ment_ask(&eng, linha, &ans, &sim) != 0) {
            printf("erro: nao consegui pensar sobre a pergunta\n");
            continue;
        }
        print_resposta_mental(&ans, &sim);
        printf("\n");
    }
    if (cog_salvar_e_liberar(&c) != 0)
        rc = 1;
    return rc;
}

/* Mostra a identidade do ABR (portada da v1.0.0 local): carrega
 * do arquivo quando existe e é válido; senão, mostra a padrão —
 * e a salva, para o Sergio editar depois. */
static int cmd_identidade(const char *path)
{
    Identity id;
    char desc[ID_DESCRIBE_MAX];
    int do_arquivo = id_load_or_default(&id, path);
    printf("ABR %s — identidade%s\n", ABR_VERSION,
           do_arquivo ? " (do arquivo)"
                      : " (padrão — sem arquivo de identidade)");
    if (!do_arquivo) {
        if (id_save(&id, path) == 0)
            printf("identidade padrão salva em '%s' (edite o arquivo para mudar).\n", path);
    }
    if (id_describe(&id, desc, sizeof(desc)) != 0) {
        printf("erro: nao consegui descrever a identidade\n");
        return 1;
    }
    printf("%s", desc);
    printf("(a identidade é um registro de dados — nome, propósito, princípios e história — não experiência subjetiva.)\n");
    return 0;
}

/* Lê as associações do registro da VM (linhas "assoc de para peso
 * usos" do vm-plugins.txt): conta e acha a mais forte, para o
 * resumo autobiográfico. Sem registro, retorna 0. */
static size_t ler_associacoes_vm(const char *registro_path,
                                 char *de, size_t de_size,
                                 char *para, size_t para_size,
                                 double *peso)
{
    FILE *f;
    char linha[512];
    size_t n = 0;
    *peso = 0.0;
    if (de_size > 0)
        de[0] = '\0';
    if (para_size > 0)
        para[0] = '\0';
    if (!registro_path)
        return 0;
    f = fopen(registro_path, "rb");
    if (!f)
        return 0;
    while (fgets(linha, sizeof(linha), f)) {
        char a[64], b[64];
        double w = 0.0;
        unsigned long long usos = 0;
        if (sscanf(linha, "assoc %63s %63s %lf %llu",
                   a, b, &w, &usos) >= 3) {
            n++;
            if (w > *peso) {
                *peso = w;
                snprintf(de, de_size, "%s", a);
                snprintf(para, para_size, "%s", b);
            }
        }
    }
    fclose(f);
    return n;
}

/* Resume a história do ABR (portada da v1.0.0 local, adaptada):
 * os episódios REAIS do hipocampo (hipocampo.bin, anel de 512),
 * o log de conversas e as associações da VM viram contagem,
 * temas recorrentes e primeiro/último episódio. */
static int cmd_autobiografia(const char *hip_path, const char *log_path,
                             const char *registro_path)
{
    CerebroHumano ch;
    BioResumo r;
    char texto[BIO_TEXTO_MAX];
    char de[64], para[64];
    double peso;
    size_t n_assoc;
    int rc;
    ch_init(&ch);
    rc = ch_carregar(&ch, hip_path);
    if (rc == 0)
        printf("hipocampo carregado de '%s' (%zu episódio(s)).\n",
               hip_path, ch.hip.n);
    else if (rc > 0)
        printf("sem hipocampo salvo em '%s' — converse primeiro: abr conversar\n",
               hip_path);
    else
        printf("aviso: '%s' corrompido ou incompatível — resumo sem episódios.\n",
               hip_path);
    bio_resumo(&ch, log_path, &r);
    n_assoc = ler_associacoes_vm(registro_path, de, sizeof(de),
                                 para, sizeof(para), &peso);
    if (n_assoc > 0)
        bio_definir_vm(&r, n_assoc, de, para, peso);
    if (bio_texto(&r, texto, sizeof(texto)) != 0) {
        printf("erro: nao consegui resumir a história\n");
        return 1;
    }
    printf("ABR %s — autobiografia (o que eu vivi, pelos registros do hipocampo)\n",
           ABR_VERSION);
    printf("%s\n", texto);
    printf("(só contagem e recuperação de episódios registrados — nada inventado; o anel guarda os %d mais recentes.)\n",
           CH_MAX_EPISODIOS);
    return 0;
}

/* Demonstração da integração (portada da v1.0.0 local, adaptada
 * à base sincronizada): duas vias da linguagem, SGC multi-frase
 * (tabela em palavras, tabela em caracteres e geração no
 * cérebro), identidade persistente e autobiografia sobre o
 * hipocampo real. A seção de desenvolvimento da v1.0.0 não veio:
 * a base já cobre reciclagem/poda no núcleo compacto e no sono. */
static int cmd_demo_integracao(void)
{
    static const char *texto_kb =
        "[CONCEITO]\n"
        "Nome: Gato\n"
        "Categoria: Animal\n"
        "Definição: O gato é um animal doméstico que dorme no sofá.\n"
        "Propriedades: Pelo, bigode e rabo.\n"
        "Relações: Sofá, casa, senhor.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Terra\n"
        "Categoria: Planeta\n"
        "Definição: A Terra é um planeta do Sistema Solar.\n"
        "Propriedades: Água, atmosfera e solo.\n"
        "Relações: Sol, Lua, vida e água.\n"
        "[/CONCEITO]\n"
        "\n"
        "[CONCEITO]\n"
        "Nome: Sol\n"
        "Categoria: Estrela\n"
        "Definição: O Sol é uma estrela no centro do Sistema Solar.\n"
        "Propriedades: Luz, calor e energia.\n"
        "Relações: Terra, Lua.\n"
        "[/CONCEITO]\n";
    KnowledgeBase kb;
    Memory mem;
    AutoregressiveNet net;
    Vocabulary v;
    double perda;

    printf("ABR %s — demo da integração (identidade + autobiografia + SGC, portados da v1.0.0 local)\n",
           ABR_VERSION);
    kb_init(&kb);
    if (kb_parse(&kb, texto_kb) < 0) {
        printf("erro: nao consegui montar a base de demonstração\n");
        kb_free(&kb);
        return 1;
    }
    mem_init(&mem);

    /* --- 1. Duas vias da linguagem --- */
    printf("\n-- duas vias da linguagem --\n");
    {
        CogEngine eng;
        SemResult sem;
        char arrumada[STRUCT_SENTENCE_MAX];
        char issues[512];
        int n_iss;
        if (cog_init(&eng, &kb, &mem, NULL, NULL) != 0) {
            printf("erro: nao consegui criar o motor cognitivo\n");
            mem_free(&mem);
            kb_free(&kb);
            return 1;
        }
        sem_ask(&eng, "o que é a Terra?", &sem);
        printf("via semântica: \"o que é a Terra?\" -> tipo '%s', alvo '%s', conceito '%s' (%s), %d fato(s), %d associação(ões), confiança %.2f\n",
               cog_type_name(sem.type), sem.target,
               sem.concept ? sem.concept->name : "(nenhum)",
               sem.concept && sem.concept->category ? sem.concept->category : "",
               (int)sem.n_fatos, (int)sem.n_links, sem.confidence);
        printf("  sinal interno: %s\n", sem.sinal);
        struct_fix_sentence("o gato dorme no sofá", arrumada, sizeof(arrumada));
        printf("via estrutural: \"o gato dorme no sofá\" -> \"%s\"\n", arrumada);
        struct_fix_sentence("olá , mundo!!", arrumada, sizeof(arrumada));
        printf("via estrutural: \"olá , mundo!!\" -> \"%s\"\n", arrumada);
        n_iss = struct_check("olá , mundo", issues, sizeof(issues));
        printf("via estrutural: \"olá , mundo\" tem %d problema(s): %s\n",
               n_iss, issues);
        printf("(a via estrutural são regras de superfície — maiúscula, pontuação, espaçamento — não gramática.)\n");
    }

    /* --- 2. SGC: geração contínua multi-frase (palavras) --- */
    printf("\n-- SGC: geração contínua multi-frase (tabela, palavras) --\n");
    if (ar_init(&net, 0, 0, 0) != 0 || vocab_init(&v, 0) != 0) {
        printf("erro: nao consegui criar a rede\n");
        mem_free(&mem);
        kb_free(&kb);
        return 1;
    }
    perda = ar_train_text(&net, &v,
        "o gato dorme no sofá. o gato é um animal doméstico. "
        "o gato tem pelo e bigode. o gato brinca na casa. "
        "o gato dorme no sofá. o gato é um animal doméstico. "
        "o gato tem pelo e bigode. o gato brinca na casa. "
        "o gato dorme no sofá. o gato é um animal doméstico. "
        "o gato tem pelo e bigode. o gato brinca na casa. ",
        500);
    printf("modelo pequeno treinado (perda %.4f, vocabulário %d palavra(s)) com 4 frases sobre o gato, 3 vezes cada.\n",
           perda, (int)vocab_size(&v));
    {
        Sgc sgc;
        char texto[2048];
        size_t i;
        int n;
        const Concept *gato = kb_find(&kb, "Gato");
        sgc_init(&sgc, &net, &v, &kb, gato, "Gato");
        n = sgc_generate(&sgc, "o gato dorme no sofá.", 3, texto, sizeof(texto));
        printf("SGC a partir de \"o gato dorme no sofá.\" (%d frases):\n", n);
        for (i = 0; i < sgc.n_sentences; i++)
            printf("  %d. %s\n", (int)i + 1, sgc.sentences[i]);
        printf("  tentativas: %d | rejeitadas por coerência: %d | por repetição: %d\n",
               (int)sgc.n_attempts, (int)sgc.n_rejected,
               (int)sgc.n_repeated);
        sgc_init(&sgc, &net, &v, &kb, gato, "Gato");
        n = sgc_generate(&sgc, "o gato é um animal doméstico que dorme no sofá.",
                         2, texto, sizeof(texto));
        printf("SGC continuando a definição (%d frases): %s\n", n, texto);
        printf("coerência (ambiente mental): \"o gato tem pelo e bigode.\" -> %s; \"o gato é uma estrela\" -> %s\n",
               sgc_coerente(&kb, gato, "Gato", "o gato tem pelo e bigode.", 0.9) ? "aceita" : "rejeitada",
               sgc_coerente(&kb, gato, "Gato", "o gato é uma estrela", 0.9) ? "aceita" : "rejeitada");
    }
    /* Anti-repetição: um modelo que só sabe uma frase. */
    {
        AutoregressiveNet net2;
        Vocabulary v2;
        Sgc sgc;
        char texto[2048];
        int n;
        if (ar_init(&net2, 0, 0, 0) == 0 && vocab_init(&v2, 0) == 0) {
            ar_train_text(&net2, &v2,
                "o gato dorme no sofá. o gato dorme no sofá. "
                "o gato dorme no sofá. o gato dorme no sofá. "
                "o gato dorme no sofá. o gato dorme no sofá. ", 300);
            sgc_init(&sgc, &net2, &v2, &kb, kb_find(&kb, "Gato"), "Gato");
            n = sgc_generate(&sgc, "o gato dorme no sofá.", 3, texto, sizeof(texto));
            printf("anti-repetição (modelo que só sabe uma frase): pediu 3, saiu %d: \"%s\" — %d repetição(ões) descartada(s).\n",
                   n, texto, (int)sgc.n_repeated);
            ar_free(&net2);
            vocab_free(&v2);
        }
    }

    /* --- 3. SGC em caracteres: tabela e cérebro --- */
    printf("\n-- SGC em caracteres (tabela e geração no cérebro) --\n");
    {
        AutoregressiveNet cnet;
        Vocabulary cv;
        Nucleo5 n5;
        CerebroGen cg;
        Sgc sgc;
        char texto[2048];
        int n, tem_n5 = 0;
        if (vocab_init(&cv, 0) == 0 &&
            ar_init(&cnet, AR_CHAR_CONTEXT, AR_CHAR_DIM, 0) == 0) {
            cnet.char_mode = 1;
            ar_train_text(&cnet, &cv,
                "o gato dorme no sofa. o gato tem pelo. "
                "o gato dorme no sofa. o gato tem pelo. "
                "o gato dorme no sofa. o gato tem pelo. "
                "o gato dorme no sofa. o gato tem pelo. ",
                300);
            sgc_init(&sgc, &cnet, &cv, NULL, NULL, NULL);
            n = sgc_generate(&sgc, "o gato dorme no sofa.", 2,
                             texto, sizeof(texto));
            printf("SGC caracteres (tabela): %d frase(s): %s\n", n, texto);
            n5_init(&n5);
            if (n5_semear(&n5, 2000) == 0) {
                tem_n5 = 1;
                if (cg_importar(&cg, &n5, &cnet, &cv, 0.0, 0) == 0) {
                    sgc_init_cerebro(&sgc, &cg, &cv, NULL, NULL, NULL);
                    n = sgc_generate(&sgc, "o gato dorme no sofa.", 2,
                                     texto, sizeof(texto));
                    printf("SGC caracteres (cérebro, modo uniforme, sem consultar a tabela): %d frase(s): %s\n",
                           n, texto);
                } else {
                    printf("SGC cérebro: importação recusada (recusa honesta).\n");
                }
            }
            if (tem_n5)
                n5_free(&n5);
            ar_free(&cnet);
            vocab_free(&cv);
        } else {
            printf("erro: nao consegui criar o modelo de caracteres\n");
        }
        printf("(sem planejamento de conteúdo: a coerência é checagem frase a frase, não um plano; no cérebro com corpus minúsculo, as letras saem imperfeitas — é o modelo, não o SGC.)\n");
    }

    /* --- 4. Identidade persistente --- */
    printf("\n-- identidade persistente --\n");
    {
        Identity id, id2;
        char desc[ID_DESCRIBE_MAX];
        char resposta[ID_ANSWER_MAX];
        id_init_default(&id);
        if (id_describe(&id, desc, sizeof(desc)) == 0)
            printf("%s", desc);
        if (id_answer(&id, resposta, sizeof(resposta)) == 0)
            printf("pergunta \"quem é você?\" -> %s\n", resposta);
        if (id_save(&id, "identidade-demo.txt") == 0 &&
            id_load(&id2, "identidade-demo.txt") == 0) {
            printf("persistência: salva em 'identidade-demo.txt' e recarregada — nome '%s', %d princípios, propósito igual: %s\n",
                   id2.name, (int)id2.n_principles,
                   strcmp(id2.purpose, id.purpose) == 0 ? "sim" : "não");
        }
        remove("identidade-demo.txt");
        printf("(a identidade é um registro de dados — nome, propósito, princípios e história — não experiência subjetiva.)\n");
    }

    /* --- 5. Autobiografia sobre o hipocampo real --- */
    printf("\n-- autobiografia (hipocampo real) --\n");
    {
        CogEngine eng;
        Identity id;
        ChatReply r;
        BioResumo bio_r;
        char texto[BIO_TEXTO_MAX];
        char lembra[BIO_TEXTO_MAX];
        FILE *f;
        id_init_default(&id);
        if (cog_init(&eng, &kb, &mem, &net, &v) == 0) {
            cog_attach_identity(&eng, &id);
            /* Episódios reais no hipocampo: conversa + sensorial
             * da VM, como o conversar/servir gravam. */
            ch_hip_registrar(&eng.ch, NULL, "o que é o gato?",
                             "o gato é um animal doméstico que dorme no sofá.", 0.6);
            ch_hip_registrar(&eng.ch, NULL, "vi vermelho claro-direita",
                             "episodio de VISAO via plugin visao", 0.8);
            ch_hip_registrar(&eng.ch, NULL, "o que é a Terra?",
                             "a Terra é um planeta do Sistema Solar.", 0.5);
            f = fopen("conversas-demo.txt", "w");
            if (f) {
                fputs("Senhor: o que é o gato?\nABR: o gato é um animal doméstico.\nSenhor: o que é a Terra?\nABR: a Terra é um planeta.\n", f);
                fclose(f);
            }
            bio_resumo(&eng.ch, "conversas-demo.txt", &bio_r);
            bio_definir_vm(&bio_r, 1, "vermelho", "vermelho", 0.38);
            if (bio_texto(&bio_r, texto, sizeof(texto)) == 0)
                printf("%s\n", texto);
            if (bio_lembra(&eng.ch, "gato", lembra, sizeof(lembra)) >= 0)
                printf("pergunta \"o que você lembra do gato?\" -> %s\n", lembra);
            remove("conversas-demo.txt");
            printf("(só contagem e recuperação de episódios do hipocampo — nada inventado.)\n");

            /* --- 6. Integração: a conversa com identidade --- */
            printf("\n-- integração: a conversa com identidade --\n");
            if (chat_reply(&eng, "quem é você?", &r) == 0)
                printf("você: quem é você?\nABR: %s\n", r.answer);
            if (chat_reply(&eng, "o que você lembra de mim?", &r) == 0)
                printf("você: o que você lembra de mim?\nABR: %s\n", r.answer);
        }
    }

    ar_free(&net);
    vocab_free(&v);
    mem_free(&mem);
    kb_free(&kb);
    return 0;
}

/* Demonstração do motor cognitivo: perguntas fixas sobre os
 * conceitos de data/conceitos.txt (ou conceitos.txt). */
static int cmd_demo_cognicao(void)
{
    CogCli c;
    CogEngine eng;
    static const char *perguntas[] = {
        "o que é a Terra?",
        "o que é o Sol?",
        "quem é o gato?",
        "onde está a Lua?",
        "por que a Terra tem água?",
        "o que é o café?",
        "o que é o senhor?",
        NULL
    };
    int i;
    const char *base = "data/conceitos.txt";
    FILE *f = fopen(base, "rb");

    if (!f)
        base = "conceitos.txt";
    else
        fclose(f);
    if (cog_carregar(&c, base, NULL, NULL) != 0)
        return 1;
    if (cog_init(&eng, &c.kb, &c.mem, NULL, NULL) != 0) {
        printf("erro: nao consegui criar o motor cognitivo\n");
        cog_salvar_e_liberar(&c);
        return 1;
    }
    printf("ABR %s — demo do motor cognitivo\n", ABR_VERSION);
    printf("base '%s': %d conceito(s)\n", base, (int)kb_count(&c.kb));
    for (i = 0; perguntas[i]; i++) {
        CogAnswer ans;
        MentResult sim;
        printf("\npergunta: %s\n", perguntas[i]);
        if (ment_ask(&eng, perguntas[i], &ans, &sim) != 0) {
            printf("erro: nao consegui pensar sobre a pergunta\n");
            continue;
        }
        print_resposta_mental(&ans, &sim);
    }
    cog_salvar_e_liberar(&c);
    return 0;
}

/* Demonstração do ambiente mental: perguntas fixas sobre os
 * conceitos de data/conceitos.txt (ou conceitos.txt), com o modelo
 * de conversa (conversa.bin, quando existe) para a frase do modelo
 * — e um teste de contradição com uma hipótese inventada. */
static int cmd_demo_mental(void)
{
    CogCli c;
    CogEngine eng;
    static const char *perguntas[] = {
        "o que é a Terra?",
        "o que é Marte?",
        "o que é o Sol?",
        "o que é abacaxi?",
        "o que é o senhor?",
        NULL
    };
    int i;
    const char *base = "data/conceitos.txt";
    const char *model = NULL;
    FILE *f = fopen(base, "rb");

    if (!f)
        base = "conceitos.txt";
    else
        fclose(f);
    f = fopen("conversa.bin", "rb");
    if (f) {
        fclose(f);
        model = "conversa.bin";
    }
    if (cog_carregar(&c, base, NULL, model) != 0)
        return 1;
    if (cog_init(&eng, &c.kb, &c.mem,
                 c.has_net ? &c.net : NULL,
                 c.has_net ? &c.vocab : NULL) != 0) {
        printf("erro: nao consegui criar o motor cognitivo\n");
        cog_salvar_e_liberar(&c);
        return 1;
    }
    printf("ABR %s — demo do ambiente mental\n", ABR_VERSION);
    printf("base '%s': %d conceito(s)%s\n", base, (int)kb_count(&c.kb),
           model ? " | modelo de conversa: 'conversa.bin'" :
                   " | sem modelo de conversa (treine um: abr treinar data/dataset-v1-treino.txt 250 conversa.bin --char --mlp=16)");
    for (i = 0; perguntas[i]; i++) {
        CogAnswer ans;
        MentResult sim;
        printf("\npergunta: %s\n", perguntas[i]);
        if (ment_ask(&eng, perguntas[i], &ans, &sim) != 0) {
            printf("erro: nao consegui pensar sobre a pergunta\n");
            continue;
        }
        print_resposta_mental(&ans, &sim);
    }

    /* Contradição inventada: a avaliação tem que rejeitar uma
     * frase que contradiz a base, mesmo ela falando da Terra. */
    {
        const Concept *terra = kb_find(&c.kb, "Terra");
        MentEval ev;
        printf("\nhipótese inventada para teste: 'a Terra é uma estrela'\n");
        ment_eval_hypothesis(&c.kb, terra, "Terra",
                             "a Terra é uma estrela", 0.9,
                             MENT_HIP_MODELO, &ev);
        printf("  avaliação: nota %.2f, %s — %s\n", ev.score,
               ev.accepted ? "aceita" : "rejeitada", ev.motivo);
    }
    cog_salvar_e_liberar(&c);
    return 0;
}

/* Demo da VM do cérebro (fase 1): cirurgia de plugins dentro do
 * processo. Pluga a visão falsa e um plugin de linguagem, ensina a
 * associação por co-ocorrência, mostra a recordação e o episódio no
 * hipocampo, despluga a visão e prova que o núcleo continua. */
static int cmd_demo_vm(void)
{
    static Vm vm; /* grande: fora da pilha */
    Nucleo5 n5;
    CerebroHumano ch;
    VmTickResultado res;
    VmFeature palavras[2];
    char nomes[8][VM_NOME_MAX];
    double pesos[8];
    ChEpisodio ep;
    double sim = 0.0;
    int visao, lingua, n, i;
    static const char *const vocab[] = { "gato", "sofá" };
    VmManifesto m;

    printf("ABR %s — demo da máquina virtual do cérebro (VM fase 1)\n",
           ABR_VERSION);
    n5_init(&n5);
    if (n5_semear(&n5, 2000) != 0) {
        printf("erro: nao consegui semear o nucleo\n");
        return 1;
    }
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    printf("nucleo semeado: %zu neuronios (Ativacao %zu, Memoria %zu, "
           "Tokens %zu); guarda de RAM %zu MiB\n",
           n5_n_neuronios(&n5),
           n5_n_neuronios_regiao(&n5, N5_ATIVACAO),
           n5_n_neuronios_regiao(&n5, N5_MEMORIA),
           n5_n_neuronios_regiao(&n5, N5_TOKENS),
           n5.ram_max_bytes / (1024 * 1024));

    /* Cirurgia: plugar os dois plugins (vale na fronteira do tick). */
    visao = vm_visao_falsa_plugar(&vm);
    memset(&m, 0, sizeof(m));
    m.nome = "linguagem-demo";
    m.versao = "0.1";
    m.porta = VM_LINGUAGEM;
    m.esquema = VM_ESQUEMA;
    m.caracteristicas = vocab;
    m.n_caracteristicas = 2;
    lingua = vm_plugar(&vm, &m);
    printf("\ncirurgia: plugando 'visao-falsa' (porta VISAO, id %d) e "
           "'linguagem-demo' (porta LINGUAGEM, id %d)\n", visao, lingua);
    vm_tick(&vm, &res);
    printf("tick %llu: plugins ativos %d (a cirurgia valeu na "
           "fronteira do tick)\n",
           (unsigned long long)res.tick, vm_plugins_ativos(&vm));

    /* Ensino por co-ocorrência: olho e palavra no mesmo tick. */
    memset(palavras, 0, sizeof(palavras));
    snprintf(palavras[0].nome, VM_NOME_MAX, "gato");
    palavras[0].intensidade = 1.0;
    snprintf(palavras[1].nome, VM_NOME_MAX, "sofá");
    palavras[1].intensidade = 0.8;
    vm_visao_falsa_quadro(&vm, visao, 0);
    vm_enviar(&vm, lingua, palavras, 2, 0.5);
    vm_tick(&vm, &res);
    printf("\nquadro da visao {gato:0,9, sofá:0,6, borda-h:0,3} + "
           "palavras 'gato sofá' no mesmo tick\n");
    printf("tick %llu: %d sinais, %d caracteristicas injetadas, "
           "%llu disparos, %d associacoes, %d episodio(s)\n",
           (unsigned long long)res.tick, res.sinais_processados,
           res.features_injetadas,
           (unsigned long long)res.disparos, res.associacoes,
           res.episodios);

    /* Visão sozinha: recordação das palavras associadas. */
    vm_visao_falsa_quadro(&vm, visao, 1);
    vm_tick(&vm, &res);
    n = vm_recordar(&vm, "gato", nomes, pesos, 8);
    printf("\nvisao sozinha {gato:0,8, sofá:0,5} -> palavras "
           "associadas a 'gato':");
    for (i = 0; i < n; i++)
        printf(" %s (%.2f)", nomes[i], pesos[i]);
    printf("\n");
    if (ch_hip_recuperar(&ch, "gato sofá", &ep, &sim) == 1)
        printf("hipocampo: episodio recuperado pela pista 'gato sofá': "
               "\"%s\" (%s, similaridade %.2f)\n",
               ep.fala, ep.resposta, sim);

    /* Desplugar sem parar o núcleo. */
    vm_desplugar(&vm, visao);
    vm_tick(&vm, &res);
    printf("\ncirurgia: 'visao-falsa' desplugada no tick %llu; "
           "plugins ativos %d\n",
           (unsigned long long)res.tick, vm_plugins_ativos(&vm));
    printf("sinal da visao desplugada: %s\n",
           vm_visao_falsa_quadro(&vm, visao, 0) != 0
               ? "recusado (como deve ser)" : "ACEITO (erro!)");
    vm_enviar(&vm, lingua, palavras, 1, 0.5);
    vm_tick(&vm, &res);
    printf("o nucleo continua: palavra 'gato' processada no tick "
           "%llu (%llu disparos); associacao gato->gato guardada: "
           "%.2f (desplugar nao apaga o aprendido)\n",
           (unsigned long long)res.tick,
           (unsigned long long)res.disparos,
           vm_associacao_peso(&vm, "gato", "gato"));
    printf("\nlimite honesto: fase 1 e dentro do processo e o sinal "
           "e ativacao nomeada, nao pixel — a qualidade da 'visao' "
           "e a do plugin. Socket + visao de verdade: fase 2.\n");
    n5_free(&n5);
    return 0;
}

/* ---------------- demo-vm2 (fase 2: socket + visão) ---------------- */

/* Gera uma imagem de teste: metade esquerda cor A, metade
 * direita cor B (propriedades conhecidas). */
static int demo_vm2_imagem(const char *path, int r1, int g1, int b1,
                           int r2, int g2, int b2)
{
    VisaoImagem img;
    int x, y, r;
    img.largura = 64;
    img.altura = 64;
    img.rgb = (unsigned char *)malloc(64 * 64 * 3);
    if (!img.rgb)
        return -1;
    for (y = 0; y < 64; y++)
        for (x = 0; x < 64; x++) {
            unsigned char *px = img.rgb + (y * 64 + x) * 3;
            if (x < 32) {
                px[0] = (unsigned char)r1;
                px[1] = (unsigned char)g1;
                px[2] = (unsigned char)b1;
            } else {
                px[0] = (unsigned char)r2;
                px[1] = (unsigned char)g2;
                px[2] = (unsigned char)b2;
            }
        }
    r = visao_salvar_ppm(path, &img);
    visao_liberar(&img);
    return r;
}

/* Caminho do próprio executável (para subir o plugin de visão
 * como processo separado). */
static const char *demo_vm2_exe(const char *argv0, char *buf,
                                size_t buf_size)
{
    ssize_t n = readlink("/proc/self/exe", buf, buf_size - 1);
    if (n > 0) {
        buf[n] = '\0';
        return buf;
    }
    return argv0;
}

/* Sobe `abr visao ...` como processo filho. Retorna o pid ou -1. */
static pid_t demo_vm2_filho(const char *exe, int porta,
                            const char *imagem, int segurar)
{
    char porta_txt[16];
    pid_t pid;
    snprintf(porta_txt, sizeof(porta_txt), "%d", porta);
    fflush(stdout);
    pid = fork();
    if (pid == 0) {
        if (segurar)
            execl(exe, exe, "visao", porta_txt, "--segurar",
                  imagem, (char *)NULL);
        else
            execl(exe, exe, "visao", porta_txt, imagem,
                  (char *)NULL);
        _exit(127);
    }
    return pid;
}

/* Loop do hospedeiro enquanto o filho roda: coleta sinais do
 * socket, ensina as palavras das características mais fortes no
 * mesmo tick (co-ocorrência) e roda o tick do cérebro. */
static void demo_vm2_rodar(Vm *vm, VmTransporte *t, int lingua,
                           pid_t filho, int ensinar)
{
    int iter, status;
    for (iter = 0; iter < 400; iter++) {
        int aceitos = vmt_passo(t, vm, 25);
        if (aceitos > 0 && ensinar && t->tem_ultimo_sinal &&
            t->ultimo_sinal.porta == VM_VISAO) {
            VmFeature palavras[5];
            int n = t->ultimo_sinal.n_features, k;
            if (n > 5)
                n = 5;
            for (k = 0; k < n; k++) {
                memset(&palavras[k], 0, sizeof(palavras[k]));
                snprintf(palavras[k].nome, VM_NOME_MAX, "%s",
                         t->ultimo_sinal.features[k].nome);
                palavras[k].intensidade = 1.0;
            }
            vm_enviar(vm, lingua, palavras, (size_t)n, 0.5);
            printf("hospedeiro: ensinando as palavras das "
                   "caracteristicas mais fortes no mesmo tick\n");
        }
        vm_tick(vm, NULL);
        if (filho > 0 && waitpid(filho, &status, WNOHANG) > 0)
            break;
    }
    /* Drena o que restou (desplugue, EOF) em alguns ticks. */
    for (iter = 0; iter < 10; iter++) {
        vmt_passo(t, vm, 10);
        vm_tick(vm, NULL);
    }
}

static int cmd_demo_vm2(const char *argv0)
{
    static Vm vm;            /* grande: fora da pilha */
    static VmTransporte t;   /* idem */
    Nucleo5 n5;
    CerebroHumano ch;
    VmManifesto m;
    VmFeature palavra;
    char exe_buf[512], nomes[8][VM_NOME_MAX];
    double pesos[8], sim = 0.0;
    ChEpisodio ep;
    const char *exe;
    int lingua, n, i, porta;
    pid_t filho;
    uint64_t desplugues_antes;

    printf("ABR %s — demo da VM fase 2 (socket + visao de "
           "verdade)\n", ABR_VERSION);
    n5_init(&n5);
    if (n5_semear(&n5, 2000) != 0) {
        printf("erro: nao consegui semear o nucleo\n");
        return 1;
    }
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    if (vmt_abrir(&t, 0) != 0) {
        printf("erro: nao consegui abrir o socket da VM\n");
        n5_free(&n5);
        return 1;
    }
    porta = vmt_porta(&t);
    printf("cerebro ouvindo plugins em 127.0.0.1:%d (so local)\n",
           porta);
    memset(&m, 0, sizeof(m));
    m.nome = "linguagem-demo2";
    m.versao = "0.1";
    m.porta = VM_LINGUAGEM;
    m.esquema = VM_ESQUEMA;
    lingua = vm_plugar(&vm, &m);
    vm_tick(&vm, NULL);
    exe = demo_vm2_exe(argv0, exe_buf, sizeof(exe_buf));

    if (demo_vm2_imagem("demo-vm2-vermelho.ppm",
                        255, 0, 0, 255, 255, 255) != 0 ||
        demo_vm2_imagem("demo-vm2-azul.ppm",
                        0, 0, 180, 0, 0, 40) != 0) {
        printf("erro: nao consegui gerar as imagens de teste\n");
        vmt_fechar(&t, &vm);
        n5_free(&n5);
        return 1;
    }

    /* 1. Visão de verdade, processo separado, imagem vermelha/
     * branca: características reais dos pixels + ensino. */
    printf("\n-- plugin de visao (outro processo) com imagem "
           "vermelho/branco --\n");
    filho = demo_vm2_filho(exe, porta, "demo-vm2-vermelho.ppm", 0);
    demo_vm2_rodar(&vm, &t, lingua, filho, 1);
    printf("transporte: %llu sinal(is) aceito(s), %llu plugin(s) "
           "plugado(s); associacao vermelho->vermelho: %.2f\n",
           (unsigned long long)t.sinais_aceitos,
           (unsigned long long)t.plugins_plugados,
           vm_associacao_peso(&vm, "vermelho", "vermelho"));
    {
        char pista[256];
        int pos = 0, k, n_pista = t.ultimo_sinal.n_features;
        if (n_pista > 5)
            n_pista = 5;
        pista[0] = '\0';
        for (k = 0; k < n_pista; k++)
            pos += snprintf(pista + pos, sizeof(pista) - (size_t)pos,
                            "%s%s", k ? " " : "",
                            t.ultimo_sinal.features[k].nome);
        if (ch_hip_recuperar(&ch, pista, &ep, &sim) == 1)
            printf("hipocampo: episodio recuperado pela pista "
                   "'%s': \"%s\" (similaridade %.2f)\n",
                   pista, ep.fala, sim);
        else
            printf("hipocampo: %zu episodio(s) guardado(s)\n",
                   ch.hip.n);
    }

    /* 2. Visão sozinha de novo (repluga): recordação. */
    printf("\n-- visao repluga e manda a mesma imagem, sem "
           "ensino --\n");
    filho = demo_vm2_filho(exe, porta, "demo-vm2-vermelho.ppm", 0);
    demo_vm2_rodar(&vm, &t, lingua, filho, 0);
    n = vm_recordar(&vm, "vermelho", nomes, pesos, 8);
    printf("palavras associadas a 'vermelho':");
    for (i = 0; i < n; i++)
        printf(" %s (%.2f)", nomes[i], pesos[i]);
    printf("\n");

    /* 3. Isolamento: matar o plugin no meio. */
    printf("\n-- isolamento: plugin segurado e morto no meio --\n");
    desplugues_antes = t.desplugues_automaticos;
    filho = demo_vm2_filho(exe, porta, "demo-vm2-azul.ppm", 1);
    {
        uint64_t aceitos_antes = t.sinais_aceitos;
        int iter;
        for (iter = 0; iter < 200 &&
             t.sinais_aceitos == aceitos_antes; iter++) {
            vmt_passo(&t, &vm, 25);
            vm_tick(&vm, NULL);
        }
    }
    printf("plugin de visao conectado e sinal aceito; matando o "
           "processo (SIGKILL)...\n");
    if (filho > 0) {
        int status, iter;
        kill(filho, SIGKILL);
        waitpid(filho, &status, 0);
        for (iter = 0; iter < 100 &&
             t.desplugues_automaticos == desplugues_antes; iter++) {
            vmt_passo(&t, &vm, 25);
            vm_tick(&vm, NULL);
        }
    }
    printf("desplugue automatico: %s; plugins ativos: %d\n",
           t.desplugues_automaticos > desplugues_antes
               ? "sim (conexao morta detectada)"
               : "NAO (erro!)",
           vm_plugins_ativos(&vm));
    memset(&palavra, 0, sizeof(palavra));
    snprintf(palavra.nome, VM_NOME_MAX, "vermelho");
    palavra.intensidade = 1.0;
    vm_enviar(&vm, lingua, &palavra, 1, 0.5);
    vm_tick(&vm, NULL);
    printf("o cerebro continua: palavra processada no tick %llu; "
           "associacao guardada: %.2f\n",
           (unsigned long long)vm.tick,
           vm_associacao_peso(&vm, "vermelho", "vermelho"));

    /* 4. Lixo no socket não derruba nada. */
    printf("\n-- lixo no socket --\n");
    {
        VmCliente cru;
        char resp[128];
        int iter;
        if (vmc_conectar(&cru, "127.0.0.1", porta) == 0) {
            vmc_enviar_linha(&cru, "lixo!!!\n");
            vmc_enviar_linha(&cru, "SINAL abc\n");
            for (iter = 0; iter < 50; iter++) {
                vmt_passo(&t, &vm, 10);
                vm_tick(&vm, NULL);
                if (vmc_receber_linha(&cru, resp, sizeof(resp),
                                      0) == 0)
                    break;
            }
            printf("resposta ao lixo: %s (linhas malformadas "
                   "contadas: %llu)\n", resp,
                   (unsigned long long)t.linhas_malformadas);
            vmc_fechar(&cru);
            for (iter = 0; iter < 10; iter++) {
                vmt_passo(&t, &vm, 10);
                vm_tick(&vm, NULL);
            }
        }
    }
    printf("cerebro vivo no tick %llu, %d plugin(s) ativo(s)\n",
           (unsigned long long)vm.tick, vm_plugins_ativos(&vm));
    printf("\nlimite honesto: a visao e classica (cores, brilho, "
           "contraste, bordas) — nao reconhece objetos; regra "
           "do Sergio: nao misturar modelos externos no ABR; "
           "entrada e arquivo de imagem, ainda nao e camera; "
           "socket so em 127.0.0.1, sem autenticacao.\n");
    remove("demo-vm2-vermelho.ppm");
    remove("demo-vm2-azul.ppm");
    vmt_fechar(&t, &vm);
    n5_free(&n5);
    return 0;
}

/* ---------------- demo-vm3 (fase 3: cirurgia + ACAO) ---------------- */

/* Manda uma linha do protocolo e espera a resposta intercalando
 * o passo do hospedeiro (transporte + tick + HTTP) no mesmo
 * processo. */
static int demo_vm3_troca(VmCliente *cli, SrvHost *host,
                          const char *linha, char *resp,
                          size_t resp_size)
{
    int iter;
    if (vmc_enviar_linha(cli, linha) != 0)
        return -1;
    for (iter = 0; iter < 300; iter++) {
        srv_host_passo(host, 10);
        if (vmc_receber_linha(cli, resp, resp_size, 0) == 0)
            return 0;
    }
    return -1;
}

/* GET HTTP local intercalando o passo do hospedeiro. Retorna os
 * bytes lidos ou -1. */
static long demo_vm3_http(SrvHost *host, const char *path,
                          char *buf, size_t cap)
{
    int fd, flags, iter;
    struct sockaddr_in addr;
    char req[256];
    size_t n = 0;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port =
        htons((unsigned short)srv_host_porta_http(host));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    snprintf(req, sizeof(req),
             "GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", path);
    if (send(fd, req, strlen(req), MSG_NOSIGNAL) < 0) {
        close(fd);
        return -1;
    }
    flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    for (iter = 0; iter < 300; iter++) {
        ssize_t r;
        srv_host_passo(host, 10);
        r = recv(fd, buf + n, cap - 1 - n, 0);
        if (r > 0) {
            n += (size_t)r;
            if (n >= cap - 1)
                break;
        } else if (r == 0) {
            break; /* servidor fechou: resposta completa */
        }
    }
    close(fd);
    buf[n] = '\0';
    return (long)n;
}

static int cmd_demo_vm3(const char *argv0)
{
    SrvHostOpcoes opcoes;
    SrvHost *host;
    Vm *vm;
    VmCliente visao, atuador;
    char exe_buf[512], resp[512];
    static char http[65536];
    const char *exe;
    int porta_vm, rodada, iter, status;
    int escolhas_aproximar = 0, ultimas_aproximar = 0;
    const int rodadas = 12;
    pid_t filho;
    uint64_t desplugues_antes;

    printf("ABR %s — demo da VM fase 3 (página da cirurgia + "
           "porta ACAO com gânglios)\n", ABR_VERSION);
    memset(&opcoes, 0, sizeof(opcoes));
    opcoes.porta_http = 0; /* efêmeras: demo não briga por porta */
    opcoes.porta_vm = 0;
    opcoes.kb_path = "data/conceitos.txt";
    opcoes.model_path = "demo-vm3-sem-modelo.bin";
    opcoes.silencioso = 1;
    host = srv_host_criar(&opcoes);
    if (!host) {
        printf("erro: nao consegui subir o hospedeiro do servir\n");
        return 1;
    }
    vm = srv_host_vm(host);
    porta_vm = srv_host_porta_vm(host);
    printf("servir hospedando a VM: chat/cirurgia em "
           "http://127.0.0.1:%d/cirurgia, plugins em "
           "127.0.0.1:%d\n",
           srv_host_porta_http(host), porta_vm);
    exe = demo_vm2_exe(argv0, exe_buf, sizeof(exe_buf));

    /* 1. Visão de verdade (outro processo) manda a característica;
     * o hospedeiro ensina a palavra no mesmo tick. */
    if (demo_vm2_imagem("demo-vm3-vermelho.ppm",
                        255, 0, 0, 255, 255, 255) != 0) {
        printf("erro: nao consegui gerar a imagem de teste\n");
        srv_host_destruir(host);
        return 1;
    }
    filho = demo_vm2_filho(exe, porta_vm,
                           "demo-vm3-vermelho.ppm", 0);
    for (iter = 0; iter < 400; iter++) {
        srv_host_passo(host, 10);
        if (filho > 0 && waitpid(filho, &status, WNOHANG) > 0)
            break;
    }
    for (iter = 0; iter < 10; iter++)
        srv_host_passo(host, 10);
    {
        char nomes[8][VM_NOME_MAX];
        double pesos[8];
        int nr = vm_recordar(vm, "vermelho", nomes, pesos, 8), k;
        printf("\nvisao (outro processo) mandou as caracteristicas "
               "da imagem vermelho/branco; associacao "
               "vermelho->vermelho: %.2f; palavras associadas a "
               "'vermelho':",
               vm_associacao_peso(vm, "vermelho", "vermelho"));
        for (k = 0; k < nr; k++)
            printf(" %s (%.2f)", nomes[k], pesos[k]);
        printf("\n");
    }

    /* 2. Atuador falso pluga na ACAO; visão demo pluga na VISAO. */
    if (vmc_conectar(&atuador, "127.0.0.1", porta_vm) != 0 ||
        demo_vm3_troca(&atuador, host,
                       "PLUGAR atuador-falso 0.1 ACAO 1 8 8 5 -\n",
                       resp, sizeof(resp)) != 0 ||
        vmc_conectar(&visao, "127.0.0.1", porta_vm) != 0 ||
        demo_vm3_troca(&visao, host,
                       "PLUGAR visao-demo3 0.1 VISAO 1 8 24 20 "
                       "vermelho,contraste,claro\n",
                       resp, sizeof(resp)) != 0) {
        printf("erro: nao consegui plugar visao/atuador\n");
        remove("demo-vm3-vermelho.ppm");
        srv_host_destruir(host);
        return 1;
    }
    printf("cirurgia: 'atuador-falso' na porta ACAO e "
           "'visao-demo3' na porta VISAO\n");
    printf("valores dos ganglios antes: aproximar %.2f, "
           "afastar %.2f\n",
           vm_valor_acao(vm, "vermelho", "aproximar"),
           vm_valor_acao(vm, "vermelho", "afastar"));

    /* 3. Rodadas: visão vê vermelho e propõe dois candidatos
     * (afastar tem impulso maior, mas é a ação errada); os
     * gânglios selecionam; o atuador executa e recompensa
     * (+1 aproximar, -1 afastar). A seleção tem que convergir. */
    printf("\n-- rodadas de selecao (impulso: aproximar 0,55, "
           "afastar 0,75) --\n");
    for (rodada = 1; rodada <= rodadas; rodada++) {
        char acao[64];
        int lidas = 0;
        /* As três linhas vão juntas: sinal + candidatos entram
         * no mesmo passo/tick, competindo entre si. */
        vmc_enviar_linha(&visao, "SINAL 0.85 vermelho=0.9 "
                                 "contraste=0.8\n");
        vmc_enviar_linha(&visao,
                         "CANDIDATO vermelho aproximar 0.55\n");
        vmc_enviar_linha(&visao,
                         "CANDIDATO vermelho afastar 0.75\n");
        for (iter = 0; iter < 300 && lidas < 3; iter++) {
            srv_host_passo(host, 10);
            while (vmc_receber_linha(&visao, resp, sizeof(resp),
                                     0) == 0)
                lidas++;
        }
        if (demo_vm3_troca(&atuador, host, "ACAO\n", resp,
                           sizeof(resp)) != 0 ||
            sscanf(resp, "ACAO %63s", acao) != 1) {
            printf("erro: atuador nao recebeu acao na rodada %d\n",
                   rodada);
            break;
        }
        {
            int certa = strcmp(acao, "aproximar") == 0;
            char linha[64];
            if (certa) {
                escolhas_aproximar++;
                if (rodada > rodadas - 10)
                    ultimas_aproximar++;
            }
            printf("rodada %2d: ganglios escolheram '%s' "
                   "(valores: aproximar %.2f, afastar %.2f) -> "
                   "recompensa %+d\n",
                   rodada, acao,
                   vm_valor_acao(vm, "vermelho", "aproximar"),
                   vm_valor_acao(vm, "vermelho", "afastar"),
                   certa ? 1 : -1);
            snprintf(linha, sizeof(linha), "RECOMPENSA %s\n",
                     certa ? "1" : "-1");
            demo_vm3_troca(&atuador, host, linha, resp,
                           sizeof(resp));
        }
    }
    printf("convergencia: aproximar escolhido %d/%d no total, "
           "%d/10 nas ultimas 10 rodadas\n",
           escolhas_aproximar, rodadas, ultimas_aproximar);
    printf("valores dos ganglios depois: aproximar %.2f, "
           "afastar %.2f\n",
           vm_valor_acao(vm, "vermelho", "aproximar"),
           vm_valor_acao(vm, "vermelho", "afastar"));

    /* 4. Página da cirurgia + JSON servindo o estado ao vivo. */
    printf("\n-- pagina da cirurgia --\n");
    if (demo_vm3_http(host, "/cirurgia", http, sizeof(http)) > 0)
        printf("GET /cirurgia: %s, pagina '%s' com polling de "
               "/api/vm\n",
               strstr(http, "200 OK") ? "200" : "?",
               strstr(http, "cirurgia da VM") ? "ABR — cirurgia"
                                              : "?");
    if (demo_vm3_http(host, "/api/vm", http, sizeof(http)) > 0)
        printf("GET /api/vm: %s, JSON com atuador-falso=%s, "
               "sinais recentes=%s, ultima acao aproximar=%s, "
               "estado interno=%s\n",
               strstr(http, "200 OK") ? "200" : "?",
               strstr(http, "atuador-falso") ? "sim" : "NAO",
               strstr(http, "sinais_recentes") ? "sim" : "NAO",
               strstr(http, "\"acao\":\"aproximar\"") ? "sim"
                                                      : "NAO",
               strstr(http, "dopamina") ? "sim" : "NAO");
    if (demo_vm3_http(host, "/", http, sizeof(http)) > 0)
        printf("GET / (chat): %s, continua servindo\n",
               strstr(http, "200 OK") ? "200" : "?");

    /* 5. Isolamento: atuador morre sem desplugar. */
    printf("\n-- isolamento: atuador cai sem desplugar --\n");
    desplugues_antes =
        srv_host_transporte(host)->desplugues_automaticos;
    vmc_fechar(&atuador);
    vmc_fechar(&visao);
    for (iter = 0; iter < 100; iter++)
        srv_host_passo(host, 10);
    printf("desplugue automatico: %s; plugins ativos: %d\n",
           srv_host_transporte(host)->desplugues_automaticos >
                   desplugues_antes
               ? "sim" : "NAO (erro!)",
           vm_plugins_ativos(vm));
    if (demo_vm3_http(host, "/api/vm", http, sizeof(http)) > 0)
        printf("cerebro vivo: GET /api/vm %s depois da queda\n",
               strstr(http, "200 OK") ? "200" : "?");
    printf("\nlimite honesto: servidor sequencial sem streaming "
           "(pagina por polling); selecao por valor aprendido, "
           "nao planejamento; atuador falso, sem hardware real; "
           "tudo so em 127.0.0.1, sem autenticacao.\n");
    remove("demo-vm3-vermelho.ppm");
    srv_host_destruir(host);
    return 0;
}

/* ---------------- demo-vm4 (fase 4: visão em fluxo) ---------------- */

/* Quadro de teste: quadrado branco 16x16 sobre fundo preto, com
 * o canto esquerdo em x0 (objeto se movendo para a direita). */
static int demo_vm4_quadro(const char *path, int x0)
{
    VisaoImagem img;
    int x, y, r;
    img.largura = 64;
    img.altura = 64;
    img.rgb = (unsigned char *)calloc(64 * 64, 3);
    if (!img.rgb)
        return -1;
    for (y = 24; y < 40; y++)
        for (x = x0; x < x0 + 16 && x < 64; x++) {
            unsigned char *px = img.rgb + (y * 64 + x) * 3;
            px[0] = px[1] = px[2] = 255;
        }
    r = visao_salvar_ppm(path, &img);
    visao_liberar(&img);
    return r;
}

static int cmd_demo_vm4(const char *argv0)
{
    static Vm vm;
    static VmTransporte t;
    Nucleo5 n5;
    CerebroHumano ch;
    VmManifesto m;
    VmFeature palavra;
    char exe_buf[512], nomes[8][VM_NOME_MAX];
    double pesos[8], sim = 0.0;
    ChEpisodio ep;
    const char *exe;
    const char *pasta = "demo-vm4-quadros";
    int lingua, n, i, porta, iter, status;
    pid_t filho;
    char porta_txt[16];

    printf("ABR %s — demo da VM fase 4 (visao classica em fluxo, "
           "sem modelo externo)\n", ABR_VERSION);
    printf("regra do Sergio: nao misturar modelos — a visao que "
           "pluga e codigo proprio (caracteristicas dos pixels)\n");
    n5_init(&n5);
    if (n5_semear(&n5, 2000) != 0) {
        printf("erro: nao consegui semear o nucleo\n");
        return 1;
    }
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    if (vmt_abrir(&t, 0) != 0) {
        printf("erro: nao consegui abrir o socket da VM\n");
        n5_free(&n5);
        return 1;
    }
    porta = vmt_porta(&t);
    memset(&m, 0, sizeof(m));
    m.nome = "linguagem-demo4";
    m.versao = "0.1";
    m.porta = VM_LINGUAGEM;
    m.esquema = VM_ESQUEMA;
    lingua = vm_plugar(&vm, &m);
    vm_tick(&vm, NULL);
    exe = demo_vm2_exe(argv0, exe_buf, sizeof(exe_buf));

    /* Sequência: objeto anda para a direita, com um quadro
     * repetido no meio (o limiar tem que pular o repetido). */
    mkdir(pasta, 0777);
    if (demo_vm4_quadro("demo-vm4-quadros/q001.ppm", 4) != 0 ||
        demo_vm4_quadro("demo-vm4-quadros/q002.ppm", 4) != 0 ||
        demo_vm4_quadro("demo-vm4-quadros/q003.ppm", 20) != 0 ||
        demo_vm4_quadro("demo-vm4-quadros/q004.ppm", 36) != 0) {
        printf("erro: nao consegui gerar os quadros de teste\n");
        vmt_fechar(&t, &vm);
        n5_free(&n5);
        return 1;
    }
    printf("\nquadros em '%s': quadrado branco andando para a "
           "direita (x=4, x=4 repetido, x=20, x=36)\n", pasta);
    printf("cerebro ouvindo plugins em 127.0.0.1:%d; subindo "
           "'abr visao --fluxo' como outro processo...\n\n", porta);
    snprintf(porta_txt, sizeof(porta_txt), "%d", porta);
    fflush(stdout);
    filho = fork();
    if (filho == 0) {
        execl(exe, exe, "visao", porta_txt, "--fluxo", pasta,
              "--uma-vez", "--saliencia", "0.85", (char *)NULL);
        _exit(127);
    }
    /* Hospedeiro: coleta sinais e ensina a palavra "movimento"
     * no mesmo tick em que a visão manda movimento-direita. */
    for (iter = 0; iter < 600; iter++) {
        int aceitos = vmt_passo(&t, &vm, 25);
        if (aceitos > 0 && t.tem_ultimo_sinal &&
            t.ultimo_sinal.porta == VM_VISAO) {
            int k, tem_mov = 0;
            for (k = 0; k < t.ultimo_sinal.n_features; k++)
                if (strcmp(t.ultimo_sinal.features[k].nome,
                           "movimento-direita") == 0)
                    tem_mov = 1;
            if (tem_mov) {
                memset(&palavra, 0, sizeof(palavra));
                snprintf(palavra.nome, VM_NOME_MAX, "movimento");
                palavra.intensidade = 1.0;
                vm_enviar(&vm, lingua, &palavra, 1, 0.5);
                printf("hospedeiro: movimento-direita no sinal; "
                       "ensinando a palavra 'movimento' no "
                       "mesmo tick\n");
            }
        }
        vm_tick(&vm, NULL);
        if (filho > 0 && waitpid(filho, &status, WNOHANG) > 0)
            break;
    }
    for (iter = 0; iter < 10; iter++) {
        vmt_passo(&t, &vm, 10);
        vm_tick(&vm, NULL);
    }
    printf("\ntransporte: %llu sinal(is) aceito(s) de 4 quadros "
           "(o repetido foi pulado pelo limiar)\n",
           (unsigned long long)t.sinais_aceitos);
    printf("associacao movimento-direita->movimento: %.2f\n",
           vm_associacao_peso(&vm, "movimento-direita",
                              "movimento"));
    n = vm_recordar(&vm, "movimento-direita", nomes, pesos, 8);
    printf("palavras associadas a 'movimento-direita':");
    for (i = 0; i < n; i++)
        printf(" %s (%.2f)", nomes[i], pesos[i]);
    printf("\n");
    printf("hipocampo: %zu episodio(s) guardado(s)\n", ch.hip.n);
    if (ch_hip_recuperar(&ch, "vi movimento-direita", &ep,
                         &sim) == 1)
        printf("episodio recuperado pela pista 'vi "
               "movimento-direita': \"%s\" (similaridade %.2f)\n",
               ep.fala, sim);
    printf("\nlimite honesto: movimento e diferenca de pixels "
           "(luz mudando tambem conta), nao rastreamento de "
           "objeto; aqui os quadros sao gerados — camera de "
           "verdade so no telefone (CAMERA.md), e a captura por "
           "foto em laco nao e video 30fps.\n");
    remove("demo-vm4-quadros/q001.ppm");
    remove("demo-vm4-quadros/q002.ppm");
    remove("demo-vm4-quadros/q003.ppm");
    remove("demo-vm4-quadros/q004.ppm");
    rmdir(pasta);
    vmt_fechar(&t, &vm);
    n5_free(&n5);
    return 0;
}

/* ---------------- ciclo de acerto de tags ---------------- */

static void tags_imprimir_metricas(const char *rotulo,
                                   const TagsMetricas *m)
{
    printf("%s: precisao %.3f revocacao %.3f top-1 %.3f F1 %.3f "
           "(TP %d FP %d FN %d, %d imagens)\n",
           rotulo, m->precisao, m->revocacao, m->top1, m->f1,
           m->tp, m->fp, m->fn, m->imagens);
}

/* Prova detalhada imagem a imagem: gabarito x recordadas. */
static void tags_prova_detalhada(Vm *vm, int visao,
                                 const TagsDataset *ds,
                                 int conjunto)
{
    int i, j;
    for (i = 0; i < ds->n; i++) {
        const TagsExemplo *ex = &ds->exemplos[i];
        TagsRecordada rec[TAGS_MAX_RECORDADAS];
        int n_rec, alguma = 0;
        if (ex->conjunto != conjunto)
            continue;
        n_rec = tags_recordar(vm, visao, ds, ex, rec,
                              TAGS_MAX_RECORDADAS);
        printf("  %s%s%s\n    certas:   ", ex->imagem,
               ex->imagem2[0] ? ">" : "",
               ex->imagem2[0] ? ex->imagem2 : "");
        for (j = 0; j < ex->n_tags; j++)
            printf("%s%s", j ? " " : "", ex->tags[j]);
        printf("\n    recordou: ");
        for (j = 0; j < n_rec; j++) {
            if (rec[j].nota < TAGS_LIMIAR_RECALL)
                continue;
            printf("%s%s (%.2f)", alguma ? " " : "", rec[j].nome,
                   rec[j].nota);
            alguma = 1;
        }
        if (!alguma)
            printf("(nenhuma acima do limiar %.2f)",
                   TAGS_LIMIAR_RECALL);
        printf("\n");
    }
}

static int cmd_demo_tags(const char *pasta)
{
    static Vm vm; /* grande: fora da pilha */
    static TagsDataset ds;
    Nucleo5 n5;
    CerebroHumano ch;
    TagsMetricas curva_treino[20], curva_teste[20];
    TagsMetricas m;
    TagsTreinoResultado res;
    int visao, lingua, gerou, pontos, i, n_treino = 0, n_teste = 0;

    printf("ABR %s — ciclo de acerto de tags (dataset em "
           "arquivos, ensino adaptativo)\n", ABR_VERSION);
    gerou = tags_dataset_gerar_inicial(pasta);
    if (gerou < 0) {
        printf("erro: nao consegui gerar o dataset em %s\n",
               pasta);
        return 1;
    }
    printf("dataset: %s (%s)\n", pasta,
           gerou == 0 ? "inicial gerado agora: imagens PPM + "
                        "treino.tags.txt + teste.tags.txt"
                      : "manifestos que ja estavam na pasta, "
                        "sem sobrescrever");
    if (tags_dataset_carregar(pasta, &ds) != 0 || ds.n == 0) {
        printf("erro: nenhum exemplo lido de %s "
               "(manifestos *.tags.txt)\n", pasta);
        return 1;
    }
    for (i = 0; i < ds.n; i++)
        if (ds.exemplos[i].conjunto == TAGS_TREINO)
            n_treino++;
        else
            n_teste++;
    printf("%d manifestos, %d exemplos de treino, %d de teste "
           "(variacoes), %d linhas invalidas\n",
           ds.n_manifestos, n_treino, n_teste,
           ds.linhas_invalidas);

    n5_init(&n5);
    if (n5_semear(&n5, 2000) != 0) {
        printf("erro: nao consegui semear o nucleo\n");
        return 1;
    }
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    if (tags_plugar(&vm, &visao, &lingua) != 0) {
        printf("erro: nao consegui plugar visao/linguagem\n");
        n5_free(&n5);
        return 1;
    }
    printf("cirurgia: 'visao-tags' (VISAO) e 'linguagem-tags' "
           "(LINGUAGEM) plugados; limiar de recordacao %.2f\n\n",
           TAGS_LIMIAR_RECALL);

    pontos = tags_treinar_adaptativo(&vm, visao, lingua, &ds, -1,
                                     1, 15, curva_treino,
                                     curva_teste, 20, &res);
    if (pontos < 0) {
        printf("erro no ciclo de treino adaptativo\n");
        n5_free(&n5);
        return 1;
    }
    for (i = 0; i < pontos; i++) {
        if (i == 0)
            printf("antes do ensino:\n");
        else if (i == 1)
            printf("apos ensinar cada imagem 1 vez "
                   "(co-ocorrencia imagem+tags):\n");
        else
            printf("apos correcao adaptativa %d "
                   "(so imagem errada e corrigida):\n", i - 1);
        tags_imprimir_metricas("  treino", &curva_treino[i]);
        tags_imprimir_metricas("  teste ", &curva_teste[i]);
    }
    printf("\nadaptativo: %d ensinos, %d rodadas de correcao, "
           "%d erros corrigidos no total, %d imagens precisaram "
           "correcao, %d dominadas no fim; melhor F1 de treino "
           "%.3f (ponto %d da curva, restaurado)\n",
           res.ensinos_total, res.rodadas_correcao,
           res.correcoes_total, res.exemplos_corrigidos,
           res.exemplos_dominados, res.melhor_f1_treino,
           res.rodada_melhor);
    printf("vezes ensinado por imagem de treino (dominada nao "
           "reensina; correcao e separada):\n  ");
    for (i = 0; i < ds.n; i++) {
        if (ds.exemplos[i].conjunto != TAGS_TREINO)
            continue;
        printf("%s=%d/%d ", ds.exemplos[i].imagem,
               ds.exemplos[i].vezes_ensinado,
               ds.exemplos[i].correcoes);
    }
    printf("\n\nprova final no conjunto de teste (visao "
           "sozinha, sem palavra):\n");
    tags_prova_detalhada(&vm, visao, &ds, TAGS_TESTE);
    if (tags_avaliar(&vm, visao, &ds, TAGS_TESTE, -1, &m) == 0)
        tags_imprimir_metricas("teste final", &m);
    if (tags_avaliar(&vm, visao, &ds, TAGS_TREINO, -1, &m) == 0)
        tags_imprimir_metricas("treino final", &m);
    printf("\nlimite honesto: tags do vocabulario classico do "
           "orgao (cor, brilho, borda, movimento) — nao e "
           "reconhecer objeto, e sem modelo externo (o proprio "
           "ABR e o modelo). Imagem gerada e mais limpa que foto "
           "de camera: luz e ruido derrubam o acerto.\n");
    printf("ensinar tag nova: ponha imagens PPM/PGM e um "
           "arquivo novo *.tags.txt em %s e rode "
           "`abr tags-treinar` (so o novo e incorporado).\n",
           pasta);
    n5_free(&n5);
    return 0;
}

/* Incorpora manifestos novos/editados da pasta ao registro da
 * VM (dedup por hash ao lado do registro). */
static int cmd_tags_treinar(const char *pasta, int rodadas,
                            const char *registro)
{
    static Vm vm;
    static TagsDataset ds;
    Nucleo5 n5;
    CerebroHumano ch;
    char incorporados[768];
    int visao, lingua, i, novos = 0, r, cerebro_treinado = 0;
    TagsMetricas m;

    printf("ABR %s — tags: incorporar dataset de %s\n",
           ABR_VERSION, pasta);
    r = tags_dataset_gerar_inicial(pasta);
    if (r < 0 || tags_dataset_carregar(pasta, &ds) != 0 ||
        ds.n == 0) {
        printf("erro: nenhum exemplo lido de %s\n", pasta);
        return 1;
    }
    snprintf(incorporados, sizeof(incorporados),
             "%s.tags-incorporados.txt", registro);
    n5_init(&n5);
    if (n5_semear(&n5, 2000) != 0) {
        printf("erro: nao consegui semear o nucleo\n");
        return 1;
    }
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    r = vm_carregar_registro(&vm, registro);
    if (r < 0) {
        printf("erro: registro %s corrompido\n", registro);
        n5_free(&n5);
        return 1;
    }
    cerebro_treinado = (r == 0);
    printf("registro %s: %s\n", registro,
           r == 0 ? "associacoes carregadas"
                  : "ainda nao existe, comecando do zero");
    if (tags_plugar(&vm, &visao, &lingua) != 0) {
        printf("erro: nao consegui plugar visao/linguagem\n");
        n5_free(&n5);
        return 1;
    }
    for (i = 0; i < ds.n_manifestos; i++) {
        TagsManifesto *man = &ds.manifestos[i];
        TagsTreinoResultado res;
        int tem_treino = 0, j;
        for (j = 0; j < ds.n; j++)
            if (ds.exemplos[j].manifesto == i &&
                ds.exemplos[j].conjunto == TAGS_TREINO)
                tem_treino = 1;
        if (tags_ja_incorporado(incorporados, man->hash)) {
            printf("  %s: ja incorporado (hash %016llx), "
                   "nao retreina\n", man->nome,
                   (unsigned long long)man->hash);
            continue;
        }
        if (!tem_treino) {
            printf("  %s: so tem teste, nada a ensinar; "
                   "marcado como incorporado\n", man->nome);
        } else {
            printf("  %s: NOVO/editado, incorporando "
                   "(ensino adaptativo, ate %d correcoes)...\n",
                   man->nome, rodadas);
            /* Cérebro já treinado (registro existia ou outro
             * manifesto já incorporou nesta execução): dataset
             * novo entra com ensino reforçado (3 apresentações,
             * novidade pede atenção). Do zero, 1 apresentação,
             * igual ao demo. */
            if (tags_treinar_adaptativo(
                    &vm, visao, lingua, &ds, i,
                    cerebro_treinado ? 3 : 1,
                    rodadas, NULL, NULL, 0, &res) < 0) {
                printf("erro incorporando %s\n", man->nome);
                n5_free(&n5);
                return 1;
            }
            printf("    %d ensinos, %d correcoes, melhor F1 de "
                   "treino %.3f, %d dominadas\n",
                   res.ensinos_total, res.correcoes_total,
                   res.melhor_f1_treino, res.exemplos_dominados);
            if (tags_avaliar(&vm, visao, &ds, TAGS_TREINO, i,
                             &m) == 0)
                tags_imprimir_metricas("    treino dele", &m);
            cerebro_treinado = 1;
        }
        if (tags_marcar_incorporado(incorporados, man) != 0) {
            printf("erro gravando %s\n", incorporados);
            n5_free(&n5);
            return 1;
        }
        novos++;
    }
    if (novos == 0)
        printf("nada novo para incorporar (dedup por hash).\n");
    if (vm_salvar_registro(&vm, registro) != 0) {
        printf("erro salvando registro %s\n", registro);
        n5_free(&n5);
        return 1;
    }
    printf("associacoes salvas em %s; incorporados em %s\n",
           registro, incorporados);
    if (tags_avaliar(&vm, visao, &ds, TAGS_TESTE, -1, &m) == 0 &&
        m.imagens > 0)
        tags_imprimir_metricas("teste (tudo)", &m);
    n5_free(&n5);
    return 0;
}


/* visao-nomear: o órgão de visão clássica extrai as
 * características reais da imagem e o cérebro de linguagem
 * treinado com tags (dataset v3) nomeia o que vê, pelo prompt
 * "<|VISAO|> tag, tag\n<|THINK|>". Sem modelo externo: visão e
 * linguagem são código do ABR (regra: não misturar modelos). */
static int cmd_visao_nomear(const char *imagem, const char *modelo)
{
    VisaoImagem img;
    VmFeature feats[16];
    double saliencia = 0.0;
    int n, i, rc = 1;
    Vocabulary v;
    AutoregressiveNet net;
    char lista[512] = "";
    char prompt[1024];
    int prompt_ids[512], out_ids[200];
    int n_prompt, n_gerados;
    char gerado[2048];
    const char *abr_tag, *ini, *fim;

    if (visao_carregar(imagem, &img) != 0) {
        printf("erro: nao consegui ler a imagem '%s' (PPM/PGM)\n",
               imagem);
        return 1;
    }
    n = visao_extrair(&img, feats, 16, &saliencia);
    visao_liberar(&img);
    if (n <= 0) {
        printf("ABR %s — visao-nomear: nenhuma característica "
               "acima do limiar em '%s'\n", ABR_VERSION, imagem);
        return 0;
    }
    if (n > 5)
        n = 5; /* as 5 mais fortes, como no ensino da VM */
    for (i = 0; i < n; i++) {
        size_t usado = strlen(lista);
        snprintf(lista + usado, sizeof(lista) - usado, "%s%.60s",
                 i > 0 ? ", " : "", feats[i].nome);
    }
    printf("ABR %s — visao-nomear '%s'\n", ABR_VERSION, imagem);
    printf("características do órgão de visão: %s (saliência %.2f)\n",
           lista, saliencia);
    if (vocab_init(&v, 0) != 0 || ar_init(&net, 0, 0, 0) != 0)
        return 1;
    if (ar_load(&net, &v, modelo) != 0) {
        printf("erro: nao consegui carregar o modelo '%s'\n", modelo);
        goto fim;
    }
    if (!net.attn || !net.formato_tags) {
        printf("erro: o modelo '%s' não foi treinado com tags; "
               "nomeie com um modelo --tags\n", modelo);
        goto fim;
    }
    snprintf(prompt, sizeof(prompt), "%s %s\n%s",
             abr_tag_olhos(net.formato_tags), lista,
             abr_tag_pensamento(net.formato_tags));
    n_prompt = tokenizer_encode_char(prompt, prompt_ids, 512);
    if (n_prompt <= 0)
        goto fim;
    n_gerados = atn_gerar(net.attn, prompt_ids, (size_t)n_prompt,
                          200, out_ids, NULL, 0, NULL, 0.7, 10, 2);
    if (n_gerados <= 0 ||
        tokenizer_decode_char(&v, out_ids, (size_t)n_gerados,
                              gerado, sizeof(gerado)) != 0)
        goto fim;
    /* Tags geram em minúsculas (alfabeto sem maiúsculas). */
    abr_tag = strstr(gerado, "<|abr|>");
    if (!abr_tag)
        abr_tag = strstr(gerado, "<|ABR|>");
    ini = abr_tag ? abr_tag + 7 : gerado;
    while (*ini == ' ' || *ini == '\n')
        ini++;
    fim = ini;
    while (*fim && *fim != '\n' &&
           strncmp(fim, "<|fim|>", 7) != 0 &&
           strncmp(fim, "<|FIM|>", 7) != 0)
        fim++;
    if (abr_tag && abr_tag > gerado)
        printf("pensamento gerado: %.*s\n",
               (int)(abr_tag - gerado), gerado);
    printf("ABR nomeia: %.*s\n", (int)(fim - ini), ini);
    rc = 0;
fim:
    ar_free(&net);
    vocab_free(&v);
    return rc;
}

static int cmd_tags_provar(const char *pasta, const char *registro)
{
    static Vm vm;
    static TagsDataset ds;
    Nucleo5 n5;
    CerebroHumano ch;
    TagsMetricas m;
    int visao, lingua, r;

    printf("ABR %s — tags: prova com as associacoes de %s\n",
           ABR_VERSION, registro);
    if (tags_dataset_carregar(pasta, &ds) != 0 || ds.n == 0) {
        printf("erro: nenhum exemplo lido de %s "
               "(rode `abr demo-tags` ou `abr tags-treinar` "
               "antes)\n", pasta);
        return 1;
    }
    n5_init(&n5);
    if (n5_semear(&n5, 2000) != 0) {
        printf("erro: nao consegui semear o nucleo\n");
        return 1;
    }
    ch_init(&ch);
    vm_init(&vm, &n5, &ch);
    r = vm_carregar_registro(&vm, registro);
    if (r != 0) {
        printf("erro: registro %s %s (rode `abr tags-treinar` "
               "antes)\n", registro,
               r == 1 ? "nao existe" : "corrompido");
        n5_free(&n5);
        return 1;
    }
    if (tags_plugar(&vm, &visao, &lingua) != 0) {
        printf("erro: nao consegui plugar visao/linguagem\n");
        n5_free(&n5);
        return 1;
    }
    printf("prova no conjunto de teste (visao sozinha):\n");
    tags_prova_detalhada(&vm, visao, &ds, TAGS_TESTE);
    if (tags_avaliar(&vm, visao, &ds, TAGS_TESTE, -1, &m) == 0)
        tags_imprimir_metricas("teste", &m);
    if (tags_avaliar(&vm, visao, &ds, TAGS_TREINO, -1, &m) == 0)
        tags_imprimir_metricas("treino", &m);
    n5_free(&n5);
    return 0;
}


/* Quatro modelos pequenos (2026-12-16): pensamento, linguagem (conversa.bin),
 * calculo, imaginacao/sonho + aprendizado/dashboard. Checkpoints proprios ao
 * lado do conversa.bin; ausente = peca desligada honesta. */
static int cmd_modelos(int argc, char **argv) {
    const char *sub = argc >= 3 ? argv[2] : "ajuda";
    if (strcmp(sub, "pensar") == 0 && argc >= 4) {
        ModeloPensamento mp; memset(&mp,0,sizeof mp);
        int rc = mp_carregar(&mp, "pensamento.bin");
        MpSinal sinal; mp_pensar(rc==0?&mp:NULL, NULL, argv[3], &sinal);
        printf("%s\n", sinal.sinal);
        if (rc==0) mp_liberar(&mp);
        return 0;
    }
    if (strcmp(sub, "calcular") == 0 && argc >= 4) {
        McErro erro; ModeloCalculo *mc = mc_carregar("calculo.bin", &erro);
        McVerificacao v; McVeredito ver = mc_verificar_resposta(mc, argv[3], &v);
        printf("veredito %d: %s\n", (int)ver, v.explicacao);
        if (ver == MC_VEREDITO_CORRIGE) printf("%s\n", v.texto_corrigido);
        mc_liberar(mc); return 0;
    }
    if (strcmp(sub, "imaginar") == 0 && argc >= 4) {
        ModeloImaginacao mi; memset(&mi,0,sizeof mi);
        if (imaginacao_carregar(&mi, "imaginacao.bin") != 0) {
            printf("imaginacao desligada (sem imaginacao.bin), Senhor.\n"); return 0; }
        uint8_t grade[IMAG_CELULAS];
        if (imaginacao_gerar(&mi, argv[3], 0, 42, grade) == 0) {
            imaginacao_escrever_ascii("imaginacao.txt", grade);
            printf("imaginei assim, Senhor: grade em imaginacao.txt\n");
        } else printf("nao conheco esse conceito pra imaginar, Senhor.\n");
        imaginacao_liberar(&mi); return 0;
    }
    if (strcmp(sub, "emocoes") == 0) {
        EmocaoDashboard d; emocao_dashboard_init(&d);
        char json[8192];
        if (emocao_dashboard_json(&d, json, sizeof json) > 0) printf("%s\n", json);
        return 0;
    }
    printf("uso: %s modelos pensar|calcular|imaginar \"texto\" | modelos emocoes\n", argv[0]);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-v") == 0) {
        printf("ABR %s\n", ABR_VERSION);
        return 0;
    }
    /* --char / --caracteres: modo caracteres. Só vale para treinar
     * (cria o modelo), continuar, retomar, gerar e conversar (nos
     * quatro últimos, só valida o modo do arquivo). */
    int char_req = -1;
    if (strcmp(argv[1], "treinar") == 0 ||
        strcmp(argv[1], "continuar") == 0 ||
        strcmp(argv[1], "retomar") == 0 ||
        strcmp(argv[1], "gerar") == 0 ||
        strcmp(argv[1], "conversar") == 0) {
        if (extrair_flag_char(&argc, argv))
            char_req = 1;
    }
    /* --cerebro: geração no cérebro. Só vale para gerar e
     * conversar, junto com --char. */
    int cerebro_req = 0;
    if (strcmp(argv[1], "gerar") == 0 ||
        strcmp(argv[1], "conversar") == 0) {
        cerebro_req = extrair_flag_cerebro(&argc, argv);
    }
    /* --mlp[=H]: camada escondida. Só vale para os comandos de
     * treino; gerar/conversar leem a arquitetura do arquivo. */
    int mlp_req = 0;
    if (strcmp(argv[1], "treinar") == 0 ||
        strcmp(argv[1], "continuar") == 0 ||
        strcmp(argv[1], "retomar") == 0) {
        mlp_req = extrair_flag_mlp(&argc, argv);
    }
    /* --atencao: atenção causal (formato v6), implica --char. */
    PedidoAtencao atn_req;
    memset(&atn_req, 0, sizeof(atn_req));
    if (strcmp(argv[1], "treinar") == 0 ||
        strcmp(argv[1], "continuar") == 0 ||
        strcmp(argv[1], "retomar") == 0) {
        atn_req = extrair_pedido_atencao(&argc, argv);
        if (atn_req.ativa)
            char_req = 1;
    }
    /* --lr=X: taxa do ajuste fino. Só continuar/retomar. */
    double lr_req = 0.0;
    if (strcmp(argv[1], "continuar") == 0 ||
        strcmp(argv[1], "retomar") == 0) {
        lr_req = extrair_flag_lr(&argc, argv);
        if (lr_req < 0.0) {
            printf("erro: --lr=X fora do intervalo (0, 1]\n");
            return 1;
        }
    }
    /* --dim=N: dimensão ao criar o modelo; com atenção, é a dim
     * do transformer (validada contra o arquivo em
     * continuar/retomar). */
    int dim_req = 0;
    if (strcmp(argv[1], "treinar") == 0 ||
        strcmp(argv[1], "continuar") == 0 ||
        strcmp(argv[1], "retomar") == 0) {
        dim_req = extrair_flag_dim(&argc, argv);
        if (atn_req.ativa)
            atn_req.dim = dim_req;
    }
    if (strcmp(argv[1], "demo") == 0)
        return demo();
    if (strcmp(argv[1], "demo-vivo") == 0)
        return demo_vivo();
    if (strcmp(argv[1], "nucleo") == 0) {
        if (argc >= 3 && strcmp(argv[2], "cheio") == 0)
            return cmd_nucleo_cheio();
        return cmd_nucleo();
    }
    if (strcmp(argv[1], "tokens") == 0) {
        if (argc < 3) {
            printf("Uso: %s tokens \"texto\"\n", argv[0]);
            return 1;
        }
        return cmd_tokens(argv[2]);
    }
    if (strcmp(argv[1], "treinar") == 0) {
        int epochs = 100;
        const char *out = "abr.bin";
        if (argc < 3) {
            printf("Uso: %s treinar <arquivo.txt> [epocas] [saida]\n", argv[0]);
            return 1;
        }
        if (argc >= 4)
            epochs = atoi(argv[3]);
        if (argc >= 5)
            out = argv[4];
        if (epochs < 1)
            epochs = 1;
        if (epochs > 10000)
            epochs = 10000;
        return cmd_treinar(argv[2], epochs, out, char_req == 1 ? 1 : 0,
                           mlp_req, dim_req, &atn_req);
    }
    if (strcmp(argv[1], "continuar") == 0) {
        int epochs = 50;
        const char *out = NULL;
        const char *replay = NULL;
        if (argc < 4) {
            printf("Uso: %s continuar <modelo.bin> <novo.txt> [epocas] [saida] [replay.txt]\n", argv[0]);
            return 1;
        }
        if (argc >= 5)
            epochs = atoi(argv[4]);
        if (argc >= 6)
            out = argv[5];
        if (argc >= 7)
            replay = argv[6];
        if (!out)
            out = argv[2];
        if (epochs < 1)
            epochs = 1;
        if (epochs > 10000)
            epochs = 10000;
        return cmd_continuar(argv[2], argv[3], epochs, out, replay, char_req,
                             mlp_req, lr_req, &atn_req);
    }
    if (strcmp(argv[1], "retomar") == 0) {
        int epochs = 50;
        const char *out = NULL;
        if (argc < 4) {
            printf("Uso: %s retomar <checkpoint> <texto.txt> [epocas] [saida]\n", argv[0]);
            return 1;
        }
        if (argc >= 5)
            epochs = atoi(argv[4]);
        if (argc >= 6)
            out = argv[5];
        if (!out)
            out = argv[2];
        if (epochs < 1)
            epochs = 1;
        if (epochs > 10000)
            epochs = 10000;
        return cmd_retomar(argv[2], argv[3], epochs, out, char_req,
                           mlp_req, lr_req, &atn_req);
    }
    if (strcmp(argv[1], "info") == 0) {
        if (argc < 3) {
            printf("Uso: %s info <modelo.bin>\n", argv[0]);
            return 1;
        }
        return cmd_info(argv[2]);
    }
    if (strcmp(argv[1], "gerar") == 0) {
        int n_tokens = 20;
        const char *model = "abr.bin";
        int verbose = 0, a;
        if (argc < 3) {
            printf("Uso: %s gerar \"texto\" [n_tokens] [modelo] [-v]\n", argv[0]);
            return 1;
        }
        for (a = 3; a < argc; a++) {
            if (strcmp(argv[a], "-v") == 0)
                verbose = 1;
            else if (argv[a][0] >= '0' && argv[a][0] <= '9')
                n_tokens = atoi(argv[a]);
            else
                model = argv[a];
        }
        if (n_tokens < 1)
            n_tokens = 1;
        if (n_tokens > 500)
            n_tokens = 500;
        return cmd_gerar(argv[2], n_tokens, model, verbose, char_req,
                         cerebro_req);
    }
    if (strcmp(argv[1], "aprender") == 0) {
        const char *base = "conceitos.txt";
        if (argc < 3) {
            printf("Uso: %s aprender <arquivo.txt> [base]\n", argv[0]);
            return 1;
        }
        if (argc >= 4)
            base = argv[3];
        return cmd_aprender(argv[2], base);
    }
    if (strcmp(argv[1], "conceito") == 0) {
        const char *base = "conceitos.txt";
        if (argc < 3) {
            printf("Uso: %s conceito <nome> [base]\n", argv[0]);
            return 1;
        }
        if (argc >= 4)
            base = argv[3];
        return cmd_conceito(argv[2], base);
    }
    if (strcmp(argv[1], "conceitos") == 0) {
        const char *base = "conceitos.txt";
        if (argc >= 3)
            base = argv[2];
        return cmd_conceitos(base);
    }
    if (strcmp(argv[1], "frases") == 0) {
        const char *saida = "conceitos-treino.txt";
        if (argc < 3) {
            printf("Uso: %s frases <base> [saida]\n", argv[0]);
            return 1;
        }
        if (argc >= 4)
            saida = argv[3];
        return cmd_frases(argv[2], saida);
    }
    if (strcmp(argv[1], "ensinar") == 0) {
        int epochs = 50;
        const char *model = "abr.bin";
        if (argc < 3) {
            printf("Uso: %s ensinar <base> [modelo] [epocas]\n", argv[0]);
            return 1;
        }
        if (argc >= 4)
            model = argv[3];
        if (argc >= 5)
            epochs = atoi(argv[4]);
        if (epochs < 1)
            epochs = 1;
        if (epochs > 10000)
            epochs = 10000;
        return cmd_ensinar(argv[2], model, epochs);
    }
    if (strcmp(argv[1], "demo-memoria") == 0)
        return cmd_demo_memoria();
    if (strcmp(argv[1], "conversar") == 0) {
        const char *mem = "memoria.txt";
        const char *kb = NULL;
        const char *model = NULL;
        if (argc >= 3)
            mem = argv[2];
        if (argc >= 4)
            kb = argv[3];
        if (argc >= 5)
            model = argv[4];
        return cmd_conversar(mem, kb, model, char_req, cerebro_req);
    }
    if (strcmp(argv[1], "preferencias") == 0) {
        Preferencias pref;
        char lista[16384];
        int rc = pref_carregar(&pref,
                               argc >= 3 ? argv[2] : PREF_PATH);
        if (rc == 1) {
            printf("nenhuma preferência aprendida ainda (sem '%s').\n",
                   argc >= 3 ? argv[2] : PREF_PATH);
            return 0;
        }
        if (rc < 0) {
            printf("aviso: '%s' corrompido ou incompatível.\n",
                   argc >= 3 ? argv[2] : PREF_PATH);
            return 1;
        }
        pref_listar(&pref, lista, sizeof(lista));
        printf("%s", lista);
        return 0;
    }
    if (strcmp(argv[1], "dormir") == 0) {
        const char *mem = "memoria.txt";
        const char *kb = NULL;
        const char *model = NULL;
        if (argc >= 3)
            mem = argv[2];
        if (argc >= 4)
            kb = argv[3];
        if (argc >= 5)
            model = argv[4];
        return cmd_dormir(mem, kb, model);
    }
    if (strcmp(argv[1], "memoria") == 0) {
        const char *mem = "memoria.txt";
        if (argc >= 3)
            mem = argv[2];
        return cmd_memoria(mem);
    }
    if (strcmp(argv[1], "perguntar") == 0) {
        const char *base = "conceitos.txt";
        const char *mem = NULL;
        const char *model = NULL;
        if (argc < 3) {
            printf("Uso: %s perguntar \"pergunta\" [base] [memoria.txt] [modelo.bin]\n", argv[0]);
            return 1;
        }
        if (argc >= 4)
            base = argv[3];
        if (argc >= 5)
            mem = argv[4];
        if (argc >= 6)
            model = argv[5];
        return cmd_perguntar(argv[2], base, mem, model);
    }
    if (strcmp(argv[1], "pensar") == 0) {
        const char *base = "conceitos.txt";
        const char *mem = NULL;
        const char *model = NULL;
        if (argc >= 3)
            base = argv[2];
        if (argc >= 4)
            mem = argv[3];
        if (argc >= 5)
            model = argv[4];
        return cmd_pensar(base, mem, model);
    }
    if (strcmp(argv[1], "modelos") == 0)
        return cmd_modelos(argc, argv);
    if (strcmp(argv[1], "demo-integracao") == 0)
        return cmd_demo_integracao();
    if (strcmp(argv[1], "identidade") == 0) {
        const char *path = ID_PATH;
        if (argc >= 3)
            path = argv[2];
        return cmd_identidade(path);
    }
    if (strcmp(argv[1], "autobiografia") == 0) {
        const char *hip = CH_HIPOCAMPO_PATH;
        const char *log = "data/conversas.txt";
        const char *registro = VM_REGISTRO_PATH;
        if (argc >= 3)
            hip = argv[2];
        if (argc >= 4)
            log = argv[3];
        if (argc >= 5)
            registro = argv[4];
        return cmd_autobiografia(hip, log, registro);
    }
    if (strcmp(argv[1], "demo-cognicao") == 0)
        return cmd_demo_cognicao();
    if (strcmp(argv[1], "demo-mental") == 0)
        return cmd_demo_mental();
    if (strcmp(argv[1], "demo-vm") == 0)
        return cmd_demo_vm();
    if (strcmp(argv[1], "demo-vm2") == 0)
        return cmd_demo_vm2(argv[0]);
    if (strcmp(argv[1], "demo-vm3") == 0)
        return cmd_demo_vm3(argv[0]);
    if (strcmp(argv[1], "demo-vm4") == 0)
        return cmd_demo_vm4(argv[0]);
    if (strcmp(argv[1], "visao") == 0)
        return visao_executar(argc - 2, argv + 2);
    if (strcmp(argv[1], "visao-nomear") == 0) {
        if (argc < 3) {
            printf("Uso: %s visao-nomear <imagem.ppm|pgm> [modelo.bin]\n",
                   argv[0]);
            return 1;
        }
        return cmd_visao_nomear(argv[2],
                                argc >= 4 ? argv[3] : "conversa.bin");
    }
    if (strcmp(argv[1], "demo-tags") == 0)
        return cmd_demo_tags(argc >= 3 ? argv[2]
                                       : TAGS_PASTA_PADRAO);
    if (strcmp(argv[1], "tags-treinar") == 0) {
        const char *pasta = TAGS_PASTA_PADRAO;
        const char *registro = VM_REGISTRO_PATH;
        int rodadas = 15;
        if (argc >= 3)
            pasta = argv[2];
        if (argc >= 4)
            rodadas = atoi(argv[3]);
        if (argc >= 5)
            registro = argv[4];
        if (rodadas < 0 || rodadas > 200) {
            printf("rodadas fora do intervalo (0 a 200)\n");
            return 1;
        }
        return cmd_tags_treinar(pasta, rodadas, registro);
    }
    if (strcmp(argv[1], "tags-provar") == 0)
        return cmd_tags_provar(argc >= 3 ? argv[2]
                                         : TAGS_PASTA_PADRAO,
                               argc >= 4 ? argv[3]
                                         : VM_REGISTRO_PATH);
    if (strcmp(argv[1], "servir") == 0) {
        int porta = 8080;
        const char *mem = "memoria.txt";
        const char *kb = "data/conceitos.txt";
        const char *model = NULL;
        if (argc >= 3) {
            porta = atoi(argv[2]);
            if (porta < 1 || porta > 65535) {
                printf("porta inválida: %s (use 1 a 65535)\n", argv[2]);
                return 1;
            }
        }
        if (argc >= 4)
            mem = argv[3];
        if (argc >= 5)
            kb = argv[4];
        if (argc >= 6)
            model = argv[5];
        return srv_servir(porta, mem, kb, model);
    }
    if (strcmp(argv[1], "observar") == 0) {
        int epochs = AUTO_OBSERVAR_EPOCAS;
        const char *model = "conversa.bin";
        if (argc < 3) {
            printf("Uso: %s observar <pasta> [modelo] [epocas]\n", argv[0]);
            return 1;
        }
        if (argc >= 4)
            model = argv[3];
        if (argc >= 5)
            epochs = atoi(argv[4]);
        if (epochs < 1)
            epochs = 1;
        if (epochs > 10000)
            epochs = 10000;
        return cmd_observar(argv[2], model, epochs);
    }
    if (strcmp(argv[1], "test") == 0) {
        printf("O teste não é um comando da CLI. Execute: make test\n");
        return 1;
    }
    usage(argv[0]);
    return 1;
}

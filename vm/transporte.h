/* ABR — Assistente Bioinspirado Reativo
 * vm/transporte.h — Transporte por socket da VM, fase 2
 *
 * Desenho: VM-CEREBRO.md §4/§11. Plugins rodam FORA do processo
 * do cérebro e falam com ele por socket TCP só em 127.0.0.1
 * (mesmo espírito do `servir`: local, sem autenticação). O
 * protocolo é de linhas de texto UTF-8 terminadas em '\n' —
 * simples de depurar no Termux e de implementar em qualquer
 * projeto externo:
 *
 *   cliente -> cérebro                cérebro -> cliente
 *   PLUGAR nome versao PORTA esquema sinais features ms f1,f2,...
 *                                     OK <plugin_id> | ERRO <cod>
 *   SINAL saliencia nome=intens [...] OK | ERRO <cod>
 *   DESPLUGAR                         OK | ERRO <cod>
 *   REPLUGAR                          OK | ERRO <cod>
 *   ESTADO                            ESTADO tick=N plugins=N ...
 *   ACAO                              ACAO <comando> | ACAO - | ERRO
 *   CANDIDATO contexto acao impulso   OK | ERRO <cod>   (fase 3)
 *   RECOMPENSA valor [contexto acao]  OK | ERRO <cod>   (fase 3)
 *   PING                              PONG tick=N
 *
 * Fase 3 (porta ACAO com gânglios): qualquer plugin plugado
 * (menos ESTADO, só leitura) propõe CANDIDATO; a seleção
 * competitiva roda no tick e a vencedora sai pela linha ACAO de
 * sempre (compatível com a fase 2). O plugin ACAO devolve
 * RECOMPENSA (valor em [-1,1], vírgula decimal aceita); sem
 * contexto/ação, vale para a última ação entregue a ele.
 *
 * PORTA é o nome (VISAO, AUDICAO, LINGUAGEM, MEMORIA, ACAO,
 * ESTADO); a lista de características do PLUGAR é separada por
 * vírgula, ou "-" para qualquer nome válido. Números aceitam
 * ponto ou vírgula decimal. Códigos de erro: os mesmos da fase 1
 * (-1 inválido/não ativo, -2 orçamento, -3 quarentena) e -9
 * linha malformada.
 *
 * Isolamento de verdade: leitura não-bloqueante com poll() e
 * teto de linhas por passo (plugin lento não trava o tick, sem
 * threads); linha malformada é descartada e contada (excesso
 * fecha a conexão); conexão morta (EOF/erro/kill do plugin) é
 * desplugue automático na fronteira do tick. Toda a validação
 * da fase 1 continua valendo — orçamento, quarentena, portão do
 * tálamo, energia, guarda de 512 MiB — porque o transporte só
 * traduz linha -> vm_plugar/vm_enviar/vm_desplugar. Plugin
 * continua sem receber ponteiro nem índice cru de neurônio.
 *
 * O loop do hospedeiro intercala transporte e cérebro:
 *   vmt_passo(&t, &vm, 50);   // coleta sinais (timeout curto)
 *   vm_tick(&vm, &res);       // cirurgia + injeção + aprendizado
 *
 * A struct VmTransporte é grande (buffers por conexão): aloque
 * static ou no heap.
 */
#ifndef ABR_VM_TRANSPORTE_H
#define ABR_VM_TRANSPORTE_H

#include <stddef.h>
#include <stdint.h>
#include "vm/vm.h"

#define VMT_MAX_CONEXOES 16
#define VMT_LINHA_MAX 4096        /* maior linha aceita, em bytes */
#define VMT_MALFORMADOS_MAX 16    /* por conexão; excesso fecha */
#define VMT_MAX_LINHAS_PASSO 128  /* teto de trabalho por passo */
#define VMT_ERRO_MALFORMADO (-9)

/* Uma conexão de plugin (um plugin por conexão). */
typedef struct {
    int fd;                       /* -1 = livre */
    int plugin_id;                /* 0 = ainda não plugou */
    int porta;                    /* VmPorta do plugin plugado */
    char buf[VMT_LINHA_MAX];
    size_t n_buf;
    int malformados;
} VmtConexao;

typedef struct {
    int listen_fd;                /* -1 = fechado */
    int porta;                    /* porta real (0 na abertura =
                                   * efêmera, escolhida pelo SO) */
    VmtConexao conexoes[VMT_MAX_CONEXOES];
    /* Estatísticas do transporte (inspeção/teste). */
    uint64_t conexoes_total;
    uint64_t plugins_plugados;
    uint64_t sinais_aceitos;
    uint64_t sinais_recusados;
    uint64_t candidatos_aceitos;
    uint64_t candidatos_recusados;
    uint64_t recompensas;
    uint64_t linhas_malformadas;
    uint64_t desplugues_automaticos; /* conexão morta/fechada */
    /* Cópia do último sinal aceito, para o hospedeiro inspecionar
     * (ex.: ensinar a palavra associada no mesmo tick). Não é
     * exposta ao plugin. */
    VmSinal ultimo_sinal;
    int tem_ultimo_sinal;
} VmTransporte;

/* Abre o socket de escuta em 127.0.0.1:`porta` (0 = efêmera).
 * Retorna 0 ou -1 (socket/bind/listen). */
int vmt_abrir(VmTransporte *t, int porta);
/* Porta real de escuta, ou -1 se fechado. */
int vmt_porta(const VmTransporte *t);
/* Conexões abertas agora. */
int vmt_conexoes_ativas(const VmTransporte *t);

/* Um passo do transporte: espera atividade por até `timeout_ms`
 * (poll), aceita conexões novas, lê o que houver (não-bloqueante,
 * com teto de linhas), processa cada linha contra a VM e
 * responde. Conexão morta vira desplugue automático (vale na
 * fronteira do próximo vm_tick). Retorna quantos sinais foram
 * ACEITOS neste passo, ou -1 se o transporte está fechado. */
int vmt_passo(VmTransporte *t, Vm *vm, int timeout_ms);

/* Fecha tudo: despluga os plugins das conexões abertas (o
 * aprendido fica) e fecha os sockets. */
void vmt_fechar(VmTransporte *t, Vm *vm);

#endif /* ABR_VM_TRANSPORTE_H */

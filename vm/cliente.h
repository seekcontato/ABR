/* ABR — Assistente Bioinspirado Reativo
 * vm/cliente.h — Cliente do transporte da VM (lado do plugin)
 *
 * Biblioteca mínima para um projeto externo plugar no cérebro
 * por socket local (127.0.0.1): conectar, plugar com manifesto,
 * mandar sinais de características nomeadas, consultar estado,
 * desplugar. É o que o plugin de visão (visao/visao.c) usa; um
 * projeto em outra linguagem pode falar o protocolo de linhas
 * direto (ver vm/transporte.h).
 *
 * As chamadas são síncronas (manda a linha, espera a resposta
 * com timeout). Para hospedeiros/testes que precisam intercalar
 * o passo do transporte no mesmo processo, há o par de baixo
 * nível vmc_enviar_linha/vmc_receber_linha.
 */
#ifndef ABR_VM_CLIENTE_H
#define ABR_VM_CLIENTE_H

#include <stddef.h>
#include <stdint.h>
#include "vm/vm.h"

#define VMC_LINHA_MAX 4096
#define VMC_TIMEOUT_MS 2000   /* espera máxima por resposta */
#define VMC_ERRO_CONEXAO (-10)

typedef struct {
    int fd;                   /* -1 = desconectado */
    int plugin_id;            /* 0 = ainda não plugou */
    char buf[VMC_LINHA_MAX];
    size_t n_buf;
} VmCliente;

/* Conecta em host:porta (host NULL ou "127.0.0.1"). Retorna 0
 * ou VMC_ERRO_CONEXAO. */
int vmc_conectar(VmCliente *cli, const char *host, int porta);
/* Fecha a conexão (sem DESPLUGAR: o cérebro faz o desplugue
 * automático ao ver a conexão morta). */
void vmc_fechar(VmCliente *cli);

/* Pluga com o manifesto da fase 1. Retorna o plugin_id (>0),
 * -1 (recusado pelo cérebro) ou VMC_ERRO_CONEXAO. A cirurgia
 * vale na fronteira do próximo tick do cérebro: um SINAL
 * imediato pode voltar -1 até o tick rodar (tente de novo). */
int vmc_plugar(VmCliente *cli, const VmManifesto *manifesto);
/* Manda um sinal. Retorna 0 (aceito), -1/-2/-3 (os códigos da
 * fase 1), -9 (malformado) ou VMC_ERRO_CONEXAO. */
int vmc_sinal(VmCliente *cli, const VmFeature *features,
              size_t n_features, double saliencia);
/* Despluga (o aprendido fica no cérebro). 0 ou erro. */
int vmc_desplugar(VmCliente *cli);
/* Repluga depois de desplugar, na mesma conexão. */
int vmc_replugar(VmCliente *cli);
/* Consulta o estado do cérebro (qualquer plugin plugado). */
int vmc_estado(VmCliente *cli, VmEstado *out);
/* Porta ACAO: lê um comando enfileirado. Retorna 1 (comando em
 * `out`), 0 (nenhum) ou erro. */
int vmc_acao(VmCliente *cli, char *out, size_t out_size);
/* Fase 3: propõe um candidato de ação (contexto, ação, impulso
 * em [-1,1]) para a seleção dos gânglios. 0 ou erro. */
int vmc_propor_acao(VmCliente *cli, const char *contexto,
                    const char *acao, double impulso);
/* Fase 3: devolve a recompensa ([-1,1]) da última ação lida com
 * vmc_acao (só plugin ACAO). 0 ou erro. */
int vmc_recompensar(VmCliente *cli, double recompensa);
/* PING: confirma que o cérebro está vivo; tick atual em
 * `tick_out` (pode ser NULL). */
int vmc_ping(VmCliente *cli, uint64_t *tick_out);

/* Baixo nível (testes/hospedeiro no mesmo processo): envia uma
 * linha crua do protocolo e lê uma linha de resposta. */
int vmc_enviar_linha(VmCliente *cli, const char *linha);
int vmc_receber_linha(VmCliente *cli, char *out, size_t out_size,
                      int timeout_ms);

#endif /* ABR_VM_CLIENTE_H */

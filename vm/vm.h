/* ABR — Assistente Bioinspirado Reativo
 * vm/vm.h — Máquina virtual do cérebro, fase 1 (dentro do processo)
 *
 * Desenho: VM-CEREBRO.md (2026-12-12, pedido do Sergio). O cérebro
 * roda em ticks; projetos externos se registram como PLUGINS em
 * PORTAS de região e trocam SINAIS ESPARSOS com ele. Plugar e
 * desplugar ("cirurgia") acontece na fronteira do tick, sem parar
 * o núcleo; desplugar não apaga o que foi aprendido.
 *
 * Regra de endereçamento: plugin NUNCA recebe ponteiro nem índice
 * cru de neurônio. Ele manda CARACTERÍSTICAS NOMEADAS ("gato",
 * intensidade 0,9); a VM traduz característica -> neurônio (hash
 * determinístico dentro da sub-faixa da porta, mapa persistido no
 * registro), injeta pelo gancho real do núcleo compacto
 * (n5_injetar) e roda os passos com as pontes entre regiões.
 *
 * Portas: VISAO/AUDICAO entram em sub-faixas da Ativação;
 * LINGUAGEM entra na região Tokens (a porta de palavras que já
 * existia); MEMORIA registra episódio no hipocampo; ACAO e ESTADO
 * são saídas (comandos enfileirados / leitura dos moduladores e da
 * homeostase). O portão do tálamo e a energia valem também para
 * sinais de plugin.
 *
 * Aprendizado de associação: característica sensorial (VISAO/
 * AUDICAO) que co-ocorre no mesmo tick com palavra da porta
 * LINGUAGEM ganha associação com ela (quem dispara junto, liga);
 * depois o sinal sensorial sozinho recorda as palavras associadas
 * (vm_recordar). Episódio saliente vai para o hipocampo.
 *
 * Orçamento e isolamento: sinais/tick e características/sinal por
 * plugin; excedente é descartado e contado; violações repetidas
 * levam à QUARENTENA (porta fechada até vm_reabrir). O registro
 * persiste em arquivo próprio (vm-plugins.txt), FORA do
 * nucleo.bin/hipocampo.bin — checkpoints antigos continuam
 * carregando.
 *
 * Fase 3: a porta ACAO deixa de ser só uma fila manual. Plugins
 * (e impulsos internos vindos de associações) propõem candidatos
 * (contexto, ação, impulso); os gânglios da base fazem a seleção
 * competitiva somando impulso + valor aprendido por erro de
 * previsão + bônus de associação. A ação vencedora vai para a
 * fila dos plugins ACAO e a recompensa que volta atualiza o
 * valor — repetindo, a seleção converge para a ação recompensada
 * (hábito). Sinais recentes e histórico de ações ficam em anéis
 * pequenos para a página da cirurgia do `servir` mostrar.
 *
 * Limites honestos: seleção por valor aprendido não é
 * planejamento; sinal é ativação, não mágica — a qualidade é a
 * do plugin.
 *
 * A struct Vm é grande (filas e mapas): aloque static ou no heap,
 * não na pilha de uma função pequena.
 */
#ifndef ABR_VM_H
#define ABR_VM_H

#include <stddef.h>
#include <stdint.h>
#include "core/nucleo5.h"
#include "cognition/cerebro_humano.h"
#include "cognition/preferencia.h"

#define VM_ESQUEMA 1            /* versão do protocolo de sinal */
#define VM_MAX_PLUGINS 16
#define VM_MAX_FEATURES_MAPA 256
#define VM_MAX_ASSOC 512
#define VM_MAX_SINAIS_FILA 64
#define VM_MAX_FEATURES_SINAL 32
#define VM_MAX_ACOES 16
#define VM_MAX_SINAIS_RECENTES 32
#define VM_MAX_CANDIDATOS_ACAO 32
#define VM_MAX_HISTORICO_ACOES 32
#define VM_NOME_MAX 48
#define VM_REGISTRO_PATH "vm-plugins.txt"
/* Violações de orçamento/declaração até a quarentena. */
#define VM_VIOLACOES_QUARENTENA 3
/* Saliência mínima para virar episódio no hipocampo. */
#define VM_SALIENCIA_EPISODIO 0.7

/* Portas por região. */
typedef enum {
    VM_VISAO = 0,   /* entrada: sub-faixa da Ativação */
    VM_AUDICAO,     /* entrada: outra sub-faixa da Ativação */
    VM_LINGUAGEM,   /* entrada/saída: região Tokens (palavras) */
    VM_MEMORIA,     /* entrada: episódio direto no hipocampo */
    VM_ACAO,        /* saída: comandos para o plugin executor */
    VM_ESTADO,      /* saída (leitura): moduladores/homeostase */
    VM_N_PORTAS
} VmPorta;

/* Estado de um plugin no registro (cirurgia na fronteira do tick). */
typedef enum {
    VM_PLUGIN_DESPLUGADO = 0,
    VM_PLUGIN_PENDENTE_PLUGAR,     /* entra no próximo tick */
    VM_PLUGIN_ATIVO,
    VM_PLUGIN_PENDENTE_DESPLUGAR,  /* sai no próximo tick */
    VM_PLUGIN_QUARENTENA           /* estourou o orçamento */
} VmPluginEstado;

/* Orçamento por plugin (bioenergética). Zeros = padrão da VM. */
typedef struct {
    int sinais_por_tick;    /* teto VM_MAX_SINAIS_FILA */
    int features_por_sinal; /* teto VM_MAX_FEATURES_SINAL */
    int ms_por_tick;        /* declarado; fase 1 não mede tempo */
} VmOrcamento;

/* Manifesto de registro do plugin. `caracteristicas` é a lista de
 * nomes que ele pode mandar (NULL/0 = qualquer nome válido). */
typedef struct {
    const char *nome;
    const char *versao;
    int porta;              /* VmPorta */
    int esquema;            /* deve ser VM_ESQUEMA */
    VmOrcamento orcamento;
    const char *const *caracteristicas;
    size_t n_caracteristicas;
} VmManifesto;

/* Uma característica nomeada de um sinal. Intensidade em [-1,1],
 * saturante: a VM clampa qualquer valor fora da faixa. Nome sem
 * espaços (letras, dígitos, '.', '_', '-' e UTF-8). */
typedef struct {
    char nome[VM_NOME_MAX];
    double intensidade;
} VmFeature;

/* Envelope do sinal esparso (protocolo "ABRS", versão 1). */
typedef struct {
    int plugin_id;
    int porta;
    uint64_t tick;          /* tick em que foi aceito */
    double saliencia;       /* dica 0..1; quem decide é o tálamo */
    int n_features;
    VmFeature features[VM_MAX_FEATURES_SINAL];
} VmSinal;

/* Resultado de um tick da VM. */
typedef struct {
    uint64_t tick;
    int sinais_processados;
    int sinais_descartados;   /* portão do tálamo/energia */
    int features_injetadas;
    int episodios;            /* episódios gravados no hipocampo */
    int associacoes;          /* associações criadas/reforçadas */
    int acoes_selecionadas;   /* gânglios escolheram neste tick */
    uint64_t disparos;        /* disparos do núcleo no tick */
} VmTickResultado;

/* Leitura da porta ESTADO. */
typedef struct {
    uint64_t tick;
    int plugins_ativos;
    double dopamina, acetilcolina, noradrenalina, serotonina;
    double saliencia, energia, necessidade_sono;
    int talamo_limite;
    size_t ram_bytes;         /* bytes alocados do núcleo compacto */
    size_t ram_max_bytes;     /* guarda global (512 MiB) */
} VmEstado;

/* --- internos do registro (expostos para teste/inspeção) --- */
typedef struct {
    int usado;
    int id;
    char nome[64];
    char versao[16];
    int porta;
    int estado;               /* VmPluginEstado */
    VmOrcamento orcamento;
    char declaradas[VM_MAX_FEATURES_SINAL][VM_NOME_MAX];
    size_t n_declaradas;
    int sinais_neste_tick;
    int sinais_ultimo_tick;   /* orçamento usado no tick anterior */
    int candidatos_neste_tick;
    uint64_t sinais_aceitos, sinais_descartados;
    uint64_t candidatos_aceitos, candidatos_descartados;
    uint64_t violacoes;
    /* Última ação entregue a este plugin ACAO: é contra ela que
     * uma RECOMPENSA sem contexto/ação explícitos é aplicada. */
    char ultima_acao_contexto[64];
    char ultima_acao[64];
    uint64_t ultima_acao_tick;
} VmPlugin;

typedef struct {
    int usado;
    char nome[VM_NOME_MAX];
    uint32_t id;              /* hash FNV-1a do nome */
    int porta;
    int regiao_n5;            /* região do núcleo compacto */
    size_t neuronio;          /* índice traduzido (nunca exposto
                               * ao plugin; persiste no registro) */
    uint64_t usos;
} VmFeatureMapa;

typedef struct {
    int usado;
    int de;                   /* índice no mapa (sensorial) */
    int para;                 /* índice no mapa (palavra) */
    double peso;              /* 0..1 */
    uint64_t usos;
} VmAssociacao;

/* Sinal aceito recentemente (anel para inspeção/página). */
typedef struct {
    int plugin_id;
    char plugin[64];
    int porta;
    uint64_t tick;            /* tick em que entra no cérebro */
    double saliencia;
    int n_features;
    VmFeature features[VM_MAX_FEATURES_SINAL];
} VmSinalRecente;

/* Candidato de ação proposto por plugin (origem > 0), pelo
 * hospedeiro (origem 0) ou por impulso interno de associação
 * (origem -1). Contexto e ação são nomes sem espaços. */
typedef struct {
    int usado;
    int origem;
    char contexto[64];
    char acao[64];
    double impulso;           /* -1..1, força inicial da proposta */
    uint64_t tick;
    uint64_t ordem;           /* desempate determinístico */
} VmAcaoCandidata;

/* Ação selecionada pelos gânglios (também é o item da fila ACAO
 * e do histórico). nota = impulso + valor_ganglios + bonus. */
typedef struct {
    char contexto[64];
    char acao[64];
    double impulso;
    double valor_ganglios;    /* valor aprendido antes da seleção */
    double bonus_associacao;  /* 0..0,5 */
    double nota;
    uint64_t tick;
    double recompensa;        /* válido se recompensada != 0 */
    int recompensada;
} VmAcaoSelecionada;

typedef struct {
    Nucleo5 *n5;              /* núcleo compacto (não é dono) */
    CerebroHumano *ch;        /* sistemas humanos (não é dono) */
    Preferencias *pref;       /* peça da opinião (não é dono;
                               * recompensa ACAO vira sinal) */
    uint64_t tick;
    int proximo_id;
    VmPlugin plugins[VM_MAX_PLUGINS];
    VmFeatureMapa mapa[VM_MAX_FEATURES_MAPA];
    VmAssociacao assoc[VM_MAX_ASSOC];
    VmSinal fila[VM_MAX_SINAIS_FILA];
    size_t n_fila;
    VmSinalRecente recentes[VM_MAX_SINAIS_RECENTES];
    size_t n_recentes;
    size_t proximo_recente;
    VmAcaoCandidata candidatos[VM_MAX_CANDIDATOS_ACAO];
    size_t n_candidatos;
    uint64_t proxima_ordem_acao;
    VmAcaoSelecionada acoes[VM_MAX_ACOES];
    size_t n_acoes;
    VmAcaoSelecionada historico_acoes[VM_MAX_HISTORICO_ACOES];
    size_t n_historico_acoes;
    size_t proximo_historico_acao;
    VmAcaoSelecionada ultima_acao;
    int tem_ultima_acao;
    uint64_t candidatos_total, selecoes_total, recompensas_total;
    uint64_t sinais_descartados_total;
} Vm;

/* Nome da porta ("VISAO", ...) ou "?" se inválida. */
const char *vm_porta_nome(int porta);
/* Nome do estado do plugin em pt-BR ("ativo", "quarentena", ...). */
const char *vm_plugin_estado_nome(int estado);
/* 1 se a porta é de entrada de sinais. */
int vm_porta_entrada(int porta);
/* Id determinístico de uma característica (hash do nome). */
uint32_t vm_feature_id(const char *nome);

/* Inicializa a VM sobre o núcleo e os sistemas humanos (qualquer
 * um pode ser NULL: sem núcleo não injeta; sem ch não há tálamo
 * nem hipocampo). Não é dono de nenhum dos dois. */
void vm_init(Vm *vm, Nucleo5 *n5, CerebroHumano *ch);
/* Liga a peça da opinião: recompensa da porta ACAO também
 * move a valência do tema da ação (F1). NULL desliga. */
void vm_ligar_preferencias(Vm *vm, Preferencias *pref);

/* CIRURGIA: registra o plugin e agenda a entrada para a fronteira
 * do próximo tick. Retorna o plugin_id (>0) ou -1 (manifesto
 * inválido, porta/esquema/orçamento fora do teto, nome duplicado
 * ativo na mesma porta, registro cheio, ou núcleo acima da guarda
 * de RAM). */
int vm_plugar(Vm *vm, const VmManifesto *manifesto);
/* Agenda a saída para a fronteira do próximo tick. O aprendido
 * (mapa, associações, episódios) fica. Retorna 0 ou -1. */
int vm_desplugar(Vm *vm, int plugin_id);
/* Repluga um plugin desplugado (retoma de onde estava). */
int vm_replugar(Vm *vm, int plugin_id);
/* Reabre um plugin em quarentena (zera as violações). */
int vm_reabrir(Vm *vm, int plugin_id);
/* Estado atual do plugin, ou -1 se não existe. */
int vm_plugin_estado(const Vm *vm, int plugin_id);
int vm_plugins_ativos(const Vm *vm);

/* Enfileira um sinal do plugin para o próximo tick. Retorna 0
 * (aceito), -1 (plugin inexistente/não ativo, porta de saída,
 * nome inválido), -2 (orçamento: sinal descartado e contado) ou
 * -3 (quarentena). Características acima do orçamento do plugin
 * são cortadas (e contam como violação). */
int vm_enviar(Vm *vm, int plugin_id, const VmFeature *features,
              size_t n_features, double saliencia);

/* Um tick da VM: aplica a cirurgia pendente, passa os sinais pelo
 * portão do tálamo/energia, injeta as características traduzidas
 * (n5_injetar), roda os passos do núcleo com as pontes, aprende
 * (Hebb + associações por co-ocorrência) e grava episódio
 * saliente no hipocampo. `res` pode ser NULL. */
void vm_tick(Vm *vm, VmTickResultado *res);

/* Recordação: palavras associadas a uma característica sensorial,
 * da mais forte para a mais fraca. Preenche nomes/pesos (qualquer
 * um pode ser NULL) até `max`; retorna quantas. */
int vm_recordar(const Vm *vm, const char *feature,
                char nomes[][VM_NOME_MAX], double *pesos, int max);
/* Peso da associação feature -> palavra (0 se não existe). */
double vm_associacao_peso(const Vm *vm, const char *feature,
                          const char *palavra);
/* Correção de associação (aprendizado por erro, ex.: ciclo de
 * tags): delta > 0 reforça (peso += delta*(1-peso), cria a
 * associação se preciso); delta < 0 enfraquece (peso += delta,
 * piso 0; associação inexistente é no-op). `porta` é a porta
 * sensorial da característica (VISAO/AUDICAO). É o mecanismo de
 * "tag errada enfraquece, tag certa reforça" — o delta quem
 * decide é quem corrige (erro medido), não a VM. 0 ou -1. */
int vm_ajustar_associacao(Vm *vm, int porta, const char *feature,
                          const char *palavra, double delta);

/* Porta ACAO (fase 3): candidatos competem nos gânglios da base.
 * `plugin_id` > 0 exige plugin ativo (ESTADO é só leitura e não
 * propõe); 0 = hospedeiro. O orçamento de propostas por tick é o
 * mesmo sinais_por_tick do manifesto; excedente conta violação e
 * pode levar à quarentena. Retorna 0, -1 (inválido/não ativo),
 * -2 (orçamento/fila cheia) ou -3 (quarentena). */
int vm_propor_acao(Vm *vm, int plugin_id, const char *contexto,
                   const char *acao, double impulso);
/* Seleção competitiva imediata: escolhe a maior nota entre os
 * candidatos (só os de `contexto`, se não NULL), consome os
 * candidatos daquele contexto, enfileira a vencedora para os
 * plugins ACAO e guarda no histórico. O vm_tick chama isto uma
 * vez por tick quando há candidatos. Retorna 1 (selecionou, `out`
 * pode ser NULL), 0 (sem candidato) ou -1 (fila ACAO cheia). */
int vm_selecionar_acao(Vm *vm, const char *contexto,
                       VmAcaoSelecionada *out);
/* Valor aprendido (contexto, ação) nos gânglios; 0 se nunca
 * recompensado ou sem sistemas humanos ligados. */
double vm_valor_acao(const Vm *vm, const char *contexto,
                     const char *acao);
/* Feedback: recompensa em [-1,1] atualiza o valor por erro de
 * previsão (ch_gan_atualizar) e o histórico. `plugin_id` > 0
 * exige plugin ativo na porta ACAO; contexto/ação NULL usam a
 * última ação entregue àquele plugin. 0 ou -1. */
int vm_recompensar_acao(Vm *vm, int plugin_id,
                        const char *contexto, const char *acao,
                        double recompensa);
/* Compatibilidade fase 1: o hospedeiro enfileira um comando
 * direto (contexto "manual", sem passar pelos gânglios); o plugin
 * ativo na porta ACAO lê um por vez. Retornam 0 ou -1. */
int vm_publicar_acao(Vm *vm, const char *comando);
int vm_ler_acao(Vm *vm, int plugin_id, char *out, size_t out_size);

/* Porta ESTADO: plugin ativo na porta ESTADO lê o estado. */
int vm_ler_estado(Vm *vm, int plugin_id, VmEstado *out);

/* Leitura geral do estado pelo hospedeiro/transporte (sem exigir
 * plugin na porta ESTADO): a fase 2 usa para responder a consulta
 * ESTADO de qualquer plugin plugado por socket. */
void vm_estado_geral(const Vm *vm, VmEstado *out);

/* Persistência do registro (manifesto + mapa característica->
 * neurônio + associações) em arquivo próprio, fora do
 * nucleo.bin. Salva atômico (.tmp + rename). Ao carregar, os
 * plugins voltam DESPLUGADOS (replugar é cirurgia explícita).
 * vm_carregar_registro retorna 0, 1 (sem arquivo) ou -1. */
int vm_salvar_registro(const Vm *vm, const char *path);
int vm_carregar_registro(Vm *vm, const char *path);

#endif /* ABR_VM_H */

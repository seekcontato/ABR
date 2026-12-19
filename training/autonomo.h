/* ABR — Artificial Brain Runtime
 * training/autonomo.h — Treino autônomo (etapa v0.9.3)
 *
 * O ABR continua aprendendo sozinho, nos dois modos que o Sergio
 * escolheu ("os dois"):
 *
 *   (a) Aprender das conversas com ele: a cada troca no `conversar`
 *       e no `servir`, a troca vai para o log `data/conversas.txt`
 *       (formato de diálogo, para um dia virar
 *       corpus) e a rede treina com ela — poucas épocas por troca
 *       (AUTO_TREINO_EPOCAS), com o treino contínuo que já existe
 *       (`cont_train_new_text`: dedup por hash, lr reduzida,
 *       checkpoint). A troca só é treinada quando a fala seguinte
 *       do usuário NÃO é uma correção: se ele corrige ("não, é
 *       5", "errado"), a resposta errada não entra no treino —
 *       só a fala dele. A última troca da sessão nunca é validada
 *       (não há fala seguinte): ao fechar, treina só a última
 *       fala, nunca a última resposta.
 *   (b) Treinar sozinho com .txt novos numa pasta: `abr observar
 *       <pasta>` (e a varredura automática ao iniciar o `servir`)
 *       treina cada .txt novo da pasta com `cont_train_new_text`
 *       e move o arquivo processado para `<pasta>/treinados/`,
 *       para não treinar duas vezes. Sem vigia em tempo real (sem
 *       inotify no Termux; varredura por comando/início é simples
 *       e cabe na memória/CPU do telefone).
 *
 * O treino é leve e nunca trava a resposta: ele acontece DEPOIS
 * de responder (a resposta já foi mostrada/enviada quando o
 * treino roda), com poucas épocas por troca. Sem modelo carregado,
 * as trocas só vão para o log (o treino fica para depois).
 *
 * Ver MODELO.md §21.
 */
#ifndef ABR_AUTONOMO_H
#define ABR_AUTONOMO_H

#include <stddef.h>
#include "network/autoregressive.h"
#include "language/vocabulary.h"

#define AUTO_TREINO_EPOCAS 3       /* épocas por troca de conversa (leve) */
#define AUTO_OBSERVAR_EPOCAS 50    /* épocas por arquivo em data/novos/ */
#define AUTO_MAX_TEXTO (1024 * 1024) /* maior arquivo .txt observado */
#define AUTO_FALA_MAX 2048         /* maior fala guardada como pendente */
#define AUTO_RESPOSTA_MAX 2048     /* maior resposta guardada como pendente */
#define AUTO_TEXTO_TROCA_MAX 8192  /* maior texto de treino de uma troca */
#define AUTO_RECUPERACAO_MAX 8     /* trocas validadas aguardando retry */
#define AUTO_MODELO_PATH_MAX 1024  /* caminho exato do checkpoint vinculado */

/* Resultados especiais de persistência; erros preservam recovery. */
#define AUTO_ESTADO_MODELO_DIFERENTE (-2)
#define AUTO_ESTADO_MODELO_SEM_VINCULO (-3)
#define AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO (-4)

#ifdef ABR_AUTONOMO_TESTING
#define AUTO_ESTADO_TESTE_FALHA_FSYNC 1
#define AUTO_ESTADO_TESTE_FALHA_RENAME 2
#define AUTO_ESTADO_TESTE_FALHA_FSYNC_DIRETORIO 3
void auto_estado_teste_falha(int etapa);
#endif

/* Uma troca validada cujo treino precisa ser repetido após falha. */
typedef struct {
    char fala[AUTO_FALA_MAX];
    char resposta[AUTO_RESPOSTA_MAX];
    double forca;
} AutoTrocaRecuperacao;

/* Uma troca de conversa aguardando validação: a resposta só entra
 * no treino quando a fala seguinte do usuário não a corrige. */
typedef struct {
    char fala[AUTO_FALA_MAX];
    char resposta[AUTO_RESPOSTA_MAX];
    int tem_pendente;   /* 1 = há uma troca aguardando validação */
    int aprendeu_alguma; /* 1 = treinou ao menos uma troca (salvar o modelo) */
    double forca;        /* força do treino da troca pendente
                          * (saliência/amígdala: rotina treina
                          * fraco, correção/novidade forte;
                          * 1,0 = força de sempre) */
    AutoTrocaRecuperacao recuperacao[AUTO_RECUPERACAO_MAX];
    size_t n_recuperacao;
    int persistencia_bloqueada;
    char modelo_path[AUTO_MODELO_PATH_MAX];
    int modelo_vinculado;
} AutoAprendiz;

/* Resultado de uma varredura de `abr observar`. */
typedef struct {
    int total;       /* .txt encontrados na pasta */
    int treinados;   /* treinados e movidos para treinados/ */
    int duplicados;  /* já treinados antes, movidos para treinados/ */
    int erros;       /* falharam (ficaram na pasta) */
    int ignorados;   /* vazios ou grandes demais (ficaram na pasta) */
} AutoObsResultado;

/* Zera o aprendiz (sem troca pendente). */
void auto_init(AutoAprendiz *a);

/* Estado em <log_path>.pendentes, vinculado ao caminho exato do checkpoint.
 * Caminhos diferentes não compartilham pendências. Erro, incompatibilidade
 * ou sidecar antigo sem vínculo preservam o arquivo e bloqueiam gravações.
 * auto_salvar_estado retorna 0 em sucesso, -1 se não alterou o destino,
 * ou AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO quando rename/unlink ocorreu mas
 * o fsync do diretório falhou: a mudança está visível nesta execução, porém
 * sua durabilidade após queda é incerta; preserve o estado em memória e tente
 * sincronizar de novo. Sem log_path é no-op. */
int auto_carregar_estado(AutoAprendiz *a, const char *log_path,
                         const char *model_path);
int auto_salvar_estado(const AutoAprendiz *a, const char *log_path,
                       const char *model_path);

/* 1 se a fala parece uma correção da resposta anterior ("não, é
 * 5", "errado", "você errou", "o certo é...", "na verdade...").
 * Detecção simples, por marcadores: pode errar — quando erra, erra
 * para o lado seguro (a resposta não é treinada). Ver MODELO.md
 * §21.1. Retorna 0 ou 1. */
int auto_eh_correcao(const char *fala);

/* 1 se a resposta é uma recusa ("não sei..."): o fallback pronto,
 * o "não sei" honesto de conceito sem resposta ou a geração
 * degenerada. Uma recusa nunca entra no treino autônomo como
 * resposta — treinar "pergunta curta -> não sei" faz o modelo
 * responder "não sei" até para "oi" (ciclo vicioso medido em
 * réplica: P('oi' | "oi") 0,60 -> 0,22 numa sessão). A recusa
 * honesta não precisa de treino: ela vem da regra do motor
 * cognitivo, não da rede. Só o prefixo conta. Sem resposta,
 * também é recusa. Retorna 0 ou 1. */
int auto_eh_recusa(const char *resposta);

/* Registra uma troca no log (formato de diálogo: "Senhor:
 * ...\nABR: ...\n"). `resposta` NULL registra só a fala. Retorna
 * 0 ou -1 (não conseguiu abrir o log — o treino continua mesmo
 * assim, o log é só registro). */
int auto_log_troca(const char *log_path, const char *fala,
                   const char *resposta);

/* Monta o texto de treino de uma troca (fala + resposta, sem
 * marcadores, no formato de data/dataset-v1-treino.txt: uma linha
 * por fala, com ponto final). `resposta` NULL monta só a fala.
 * Escreve em `out` (até out_size-1 bytes) e retorna 0, ou -1
 * (fala vazia ou não cabe). */
int auto_texto_troca(const char *fala, const char *resposta,
                     char *out, size_t out_size);

/* Igual, no formato com tags do dataset v3:
 * "<|PROMPT|> fala\n<|THINK|> Respondo ao Senhor.\n<|ABR|>
 * resposta\n<|FIM|>". É o formato de treino de um modelo com
 * formato_tags — treinar sem tags num modelo com tags bagunça
 * a estrutura que ele aprendeu (Sergio, 2026-12-14). */
int auto_texto_troca_tags(const char *fala, const char *resposta,
                          char *out, size_t out_size);

/* Igual, escolhendo o sistema de tags pelo formato do modelo
 * (1 = antigas, 2 = próprias <|FALA|>/<|PENSAMENTO|>...). */
int auto_texto_troca_tags_formato(int formato, const char *fala,
                                  const char *resposta,
                                  char *out, size_t out_size);

/* Aprende com uma troca: registra no log e treina a rede com o
 * texto da troca (AUTO_TREINO_EPOCAS épocas, lr reduzida, dedup
 * por hash — `cont_train_new_text`; o modelo é salvo em
 * `model_path` depois do treino, quando passado). Sem rede
 * (`net` NULL), só registra no log. Retorna 0 (treinou — ou só
 * logou, sem modelo), 1 (texto já treinado: duplicado) ou -1
 * (erro). */
/* Como auto_aprender_troca, com a força do treino modulada pela
 * saliência (neuromoduladores): épocas e lr escalam com `forca`
 * (0,35 = rotina calma, 2,2 = correção/novidade). Nunca zero:
 * o treino autônomo continua ligado. */
int auto_aprender_troca_forca(AutoregressiveNet *net, Vocabulary *v,
                        const char *log_path, const char *model_path,
                        const char *fala, const char *resposta,
                        double forca);

int auto_aprender_troca(AutoregressiveNet *net, Vocabulary *v,
                        const char *log_path, const char *model_path,
                        const char *fala, const char *resposta);

/* Processa uma fala nova DEPOIS de responder: valida a troca
 * pendente e guarda a atual. Se o treino falhar, a troca validada
 * fica na fila de recuperação e a atual continua pendente. Retorna
 * 0 ou -1. */
int auto_troca(AutoAprendiz *a, AutoregressiveNet *net, Vocabulary *v,
               const char *log_path, const char *model_path,
               const char *fala, const char *resposta);

/* Fecha a sessão: a última troca nunca foi validada, então treina só
 * a última fala. Falhas permanecem na fila de recuperação. */
int auto_fechar_sessao(AutoAprendiz *a, AutoregressiveNet *net,
                       Vocabulary *v, const char *log_path,
                       const char *model_path);

/* Varre `pasta` por arquivos .txt novos e treina cada um com
 * `cont_train_new_text` (epochs épocas, lr reduzida, dedup por
 * hash; o modelo é salvo em `model_path` a cada arquivo). O
 * arquivo treinado — ou já treinado antes — é movido para
 * `<pasta>/treinados/`, para não treinar duas vezes. Arquivo com
 * erro ou vazio/grande demais fica na pasta. Preenche `res`
 * (pode ser NULL) com as contagens. Retorna quantos .txt foram
 * encontrados (>= 0) ou -1 (pasta não existe, não conseguiu
 * criar `treinados/` ou argumento inválido). */
int auto_observar_pasta(const char *pasta, AutoregressiveNet *net,
                        Vocabulary *v, const char *model_path,
                        int epochs, AutoObsResultado *res);

#endif /* ABR_AUTONOMO_H */

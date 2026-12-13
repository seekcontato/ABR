/* ABR — Assistente Bioinspirado Reativo
 * visao/tags.h — Ciclo de acerto de tags (2026-12-13)
 *
 * Pedido do Sergio: "o ABR acertar tags" — olhar para uma
 * imagem e nomear certo o que vê — com o acréscimo dele:
 * "tipo nos arquivos datasets seja adaptativo".
 *
 * Como funciona:
 *   1. DATASET EM ARQUIVOS: a pasta (padrão data/tags/) guarda
 *      manifestos .tags.txt editáveis à mão ligando imagem ->
 *      tags certas, e as imagens PPM/PGM ao lado. Formato de
 *      cada linha (caminhos relativos à pasta):
 *          treino vermelho.ppm vermelho escuro liso
 *          teste  vermelho-var.ppm vermelho escuro liso
 *          treino antes.ppm>depois.ppm movimento movimento-direita
 *      Linha com '#' é comentário. O par antes>depois é para
 *      movimento (características entre os dois quadros). O
 *      demo gera o dataset inicial nesses arquivos; depois o
 *      ciclo lê SÓ dos arquivos — editar o manifesto muda o
 *      ensino sem recompilar.
 *   2. ENSINO: imagem + tags certas no mesmo tick (co-ocorrência
 *      sensorial x palavra da VM, mecanismo que já existia).
 *   3. PROVA: só a imagem (visão sozinha, sem palavra); a
 *      recordação soma, por característica presente,
 *      intensidade x peso da associação característica->tag.
 *      Tag recordada = nota >= TAGS_LIMIAR_RECALL. Mede-se
 *      precisão, revocação e top-1 contra o gabarito, em
 *      treino e em teste (variações não idênticas: outro tom,
 *      tamanho, posição — generalização, não pixel decorado).
 *   4. ADAPTATIVO: rodada de correção prova o TREINO e só mexe
 *      nas imagens erradas — tag errada recordada enfraquece
 *      as associações que votaram nela, tag certa esquecida
 *      reforça (vm_ajustar_associacao; a correção também marca
 *      dopamina/saliência nos neuromoduladores). Imagem
 *      dominada não é reensinada à toa. A parada e o "melhor
 *      ponto" são decididos pelo F1 de TREINO — o conjunto de
 *      teste nunca decide nada (sem gabarito vazando).
 *   5. DATASET NOVO: manifesto novo (ou editado) na pasta é
 *      incorporado pelo `abr tags-treinar` sem recompilar;
 *      dedup por hash (manifesto + imagens referenciadas)
 *      registrado ao lado do registro da VM — o que já foi
 *      incorporado não retreina. Ensinar tag nova = adicionar
 *      arquivo .tags.txt + imagens na pasta e rodar o comando.
 *
 * Regra do Sergio: não misturar modelos — o próprio ABR é o
 * modelo. As tags são do vocabulário clássico do órgão de
 * visão (cor, brilho, contraste, borda, movimento...).
 *
 * Limites honestos: acertar tag clássica não é reconhecer
 * objeto ("gato" continua fora); imagem gerada é mais limpa
 * que foto de câmera (luz/ruído derrubam o acerto); acerto
 * medido aqui não é acerto garantido no telefone.
 */
#ifndef ABR_VISAO_TAGS_H
#define ABR_VISAO_TAGS_H

#include <stddef.h>
#include <stdint.h>
#include "vm/vm.h"
#include "visao/visao.h"

#define TAGS_PASTA_PADRAO "data/tags"
#define TAGS_MAX_EXEMPLOS 256
#define TAGS_MAX_TAGS 8
#define TAGS_MAX_MANIFESTOS 64
#define TAGS_MAX_RECORDADAS 64
/* Característica fraca é ruído para o ciclo de tags: abaixo
 * disto ela nem ensina nem vota na recordação. */
#define TAGS_LIMIAR_FEATURE 0.20
/* Nota mínima (soma intensidade x peso) para a tag contar
 * como recordada na prova. Fixo e documentado: é a régua da
 * medição, não um botão ajustado no conjunto de teste. */
#define TAGS_LIMIAR_RECALL 0.80
/* Taxa da correção por erro (enfraquecer/reforçar). */
#define TAGS_CORRECAO_LR 0.15

enum { TAGS_TREINO = 0, TAGS_TESTE = 1 };

typedef struct {
    char imagem[256];         /* relativo à pasta do dataset */
    char imagem2[256];        /* quadro "depois" (movimento) */
    int conjunto;             /* TAGS_TREINO / TAGS_TESTE */
    int manifesto;            /* índice em TagsDataset.manifestos */
    int n_tags;
    char tags[TAGS_MAX_TAGS][VM_NOME_MAX];
    int vezes_ensinado;       /* adaptativo: quem domina, menos */
    int correcoes;            /* rodadas em que foi corrigido */
    int erros_ultima_prova;   /* FP+FN na última prova de treino */
} TagsExemplo;

typedef struct {
    char nome[128];           /* ex.: "treino.tags.txt" */
    uint64_t hash;            /* FNV-1a manifesto + imagens */
    int n_exemplos;
} TagsManifesto;

typedef struct {
    char pasta[512];
    TagsExemplo exemplos[TAGS_MAX_EXEMPLOS];
    int n;
    TagsManifesto manifestos[TAGS_MAX_MANIFESTOS];
    int n_manifestos;
    int linhas_invalidas;     /* linhas puladas na leitura */
} TagsDataset;

typedef struct {
    double precisao;          /* TP/(TP+FP) */
    double revocacao;         /* TP/(TP+FN) */
    double top1;              /* tag mais forte está no gabarito */
    double f1;
    int tp, fp, fn, imagens;
} TagsMetricas;

typedef struct {
    char nome[VM_NOME_MAX];
    double nota;              /* soma intensidade x peso */
} TagsRecordada;

typedef struct {
    int rodadas_correcao;     /* rodadas de correção rodadas */
    int correcoes_total;      /* FP+FN corrigidos, somando tudo */
    int exemplos_corrigidos;  /* imagens que precisaram correção */
    int exemplos_dominados;   /* treino sem erro na prova final */
    int ensinos_total;        /* apresentações de ensino */
    double melhor_f1_treino;
    int rodada_melhor;        /* ponto da curva restaurado */
} TagsTreinoResultado;

/* Gera o dataset inicial na pasta (imagens PPM + treino.tags.txt
 * + teste.tags.txt + README.md do formato) SOMENTE se ainda não
 * houver nenhum manifesto .tags.txt lá — dataset editado pelo
 * Sergio nunca é sobrescrito. Retorna 0 (gerou), 1 (já tinha
 * manifesto, não mexeu) ou -1 (erro). */
int tags_dataset_gerar_inicial(const char *pasta);

/* Lê todos os manifestos *.tags.txt da pasta (ordem de nome,
 * determinístico). Retorna 0 (ds preenchido, n pode ser 0) ou
 * -1 (pasta inválida). Linhas inválidas são puladas e contadas
 * em ds->linhas_invalidas, nunca derrubam a leitura. */
int tags_dataset_carregar(const char *pasta, TagsDataset *ds);

/* Pluga (ou repluga, se já estiverem no registro carregado) os
 * plugins do ciclo: "visao-tags" na porta VISAO declarando o
 * vocabulário clássico + movimento, "linguagem-tags" na porta
 * LINGUAGEM aceitando qualquer tag (tag nova não exige código
 * novo). Roda um tick para a cirurgia valer. Retorna 0 ou -1. */
int tags_plugar(Vm *vm, int *visao_id, int *lingua_id);

/* Características do exemplo pelo órgão de visão (clássicas +
 * movimento quando há par de quadros), já filtradas pelo
 * TAGS_LIMIAR_FEATURE. Retorna quantas, ou -1 (imagem inválida). */
int tags_caracteristicas(const TagsDataset *ds,
                         const TagsExemplo *ex,
                         VmFeature *out, int max,
                         double *saliencia_out);

/* Ensino de um exemplo: visão + tags certas no mesmo tick. */
int tags_ensinar(Vm *vm, int visao_id, int lingua_id,
                 const TagsDataset *ds, TagsExemplo *ex);

/* Prova de um exemplo: visão SOZINHA (sem palavra) e recordação
 * agregada das associações. Preenche `out` ordenado por nota
 * (todas as candidatas com nota > 0; recordada é nota >=
 * TAGS_LIMIAR_RECALL). Retorna quantas candidatas, ou -1. */
int tags_recordar(Vm *vm, int visao_id, const TagsDataset *ds,
                  const TagsExemplo *ex, TagsRecordada *out,
                  int max);

/* Mede precisão/revocação/top-1/F1 num conjunto (treino ou
 * teste). `manifesto_filtro` >= 0 limita aos exemplos daquele
 * manifesto (incorporação de dataset novo). Retorna 0 ou -1. */
int tags_avaliar(Vm *vm, int visao_id, const TagsDataset *ds,
                 int conjunto, int manifesto_filtro,
                 TagsMetricas *out);

/* Uma rodada de correção adaptativa sobre o TREINO: prova cada
 * imagem de treino e só corrige as erradas (FP enfraquece,
 * FN reforça, proporcional à intensidade da característica).
 * Retorna o total de erros corrigidos (FP+FN), ou -1. */
int tags_corrigir_rodada(Vm *vm, int visao_id, TagsDataset *ds,
                         int manifesto_filtro);

/* Ciclo completo adaptativo: mede antes, ensina o treino uma
 * vez, mede, e roda até `rodadas_max` rodadas de correção,
 * medindo treino e teste a cada rodada. `manifesto_filtro`
 * >= 0 limita o ENSINO àquele manifesto (incorporação de
 * dataset novo), mas a prova/correção é sobre todo o treino
 * da pasta (replay anti-esquecimento: manter os manifestos
 * antigos na pasta). `repeticoes_ensino` é quantas vezes cada
 * imagem filtrada é apresentada no ensino (1 no ciclo do zero;
 * incorporação em cérebro já treinado usa 3 — novidade pede
 * atenção). A curva (se os arrays
 * não forem NULL) recebe: [0]=antes, [1]=após ensino,
 * [2..]=após cada correção. Para quando o F1 de treino não
 * melhora por 3 rodadas seguidas e restaura as associações do
 * melhor ponto de treino (o teste só é medido, nunca decide).
 * Retorna quantos pontos a curva tem, ou -1. */
int tags_treinar_adaptativo(Vm *vm, int visao_id, int lingua_id,
                            TagsDataset *ds, int manifesto_filtro,
                            int repeticoes_ensino,
                            int rodadas_max,
                            TagsMetricas *curva_treino,
                            TagsMetricas *curva_teste,
                            int curva_max,
                            TagsTreinoResultado *res);

/* Dedup de incorporação: arquivo texto com uma linha por
 * manifesto já incorporado ("<hash> <nome> <n_exemplos>").
 * tags_ja_incorporado retorna 1/0; tags_marcar_incorporado
 * acrescenta (cria o arquivo se preciso). 0/-1 nos retornos
 * de escrita. */
int tags_ja_incorporado(const char *path_incorporados,
                        uint64_t hash);
int tags_marcar_incorporado(const char *path_incorporados,
                            const TagsManifesto *manifesto);

#endif /* ABR_VISAO_TAGS_H */

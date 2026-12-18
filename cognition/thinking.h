/* ABR — Artificial Brain Runtime
 * cognition/thinking.h — Motor cognitivo (PLANO.md §8, etapa 10)
 *
 * Fluxo neural de pensamento sequencial sobre os módulos que já
 * existem (conhecimento da v0.5.0, memória da v0.6.0 e rede
 * autorregressiva da v0.3.0):
 *
 *   1. interpretar a pergunta (tipo + conceito perguntado);
 *   2. identificar o conceito na base de conhecimento;
 *   3. recuperar conhecimentos (definição, propriedades, relações
 *      e o que a memória de longo prazo lembra);
 *   4. ativar associações (association.c);
 *   5. produzir pensamentos intermediários (o caminho do raciocínio,
 *      em texto, com a confiança de cada passo);
 *   6. desenvolver novos pensamentos (inferências — reasoning.c);
 *   7. construir a conclusão e responder em português.
 *
 * Cada pensamento tem um tipo e uma confiança (ver MODELO.md §16):
 * fato da base 1.0, memória de longo prazo 0.9, associação 0.4–0.7,
 * inferência 0.5–0.7, sugestão do modelo = a probabilidade do
 * token. A resposta final é composta a partir dos fatos; a
 * inferência aparece marcada como sugestão, nunca como fato.
 *
 * O motor não é dono da base, da memória nem da rede: ele só lê
 * (a memória registra a pergunta como estímulo/episódio e reforça
 * a definição lembrada — ver MODELO.md §16.5). A base apontada por
 * `concept` em CogAnswer continua válida enquanto a base viver.
 */
#ifndef ABR_COG_THINKING_H
#define ABR_COG_THINKING_H

#include <stddef.h>
#include "cognition/cerebro_humano.h"
#include "cognition/emocao.h"
#include "cognition/modelo_calculo.h"
#include "cognition/modelo_imaginacao.h"
#include "cognition/modelo_pensamento.h"
#include "cognition/preferencia.h"
#include "core/brain.h"
#include "core/nucleo5.h"
#include "knowledge/concept.h"
#include "memory/memory.h"
#include "network/autoregressive.h"
#include "identity/identity.h"

#define COG_MAX_THOUGHTS 64    /* pensamentos por resposta */
#define COG_THOUGHT_MAX 512    /* maior pensamento, em bytes */
#define COG_ANSWER_MAX 2048    /* maior resposta final, em bytes */
#define COG_TARGET_MAX 128     /* maior alvo da pergunta, em bytes */

/* Tipo da pergunta (detectado pelo começo dela). */
typedef enum {
    COG_O_QUE = 0,  /* "o que é ...?" / "qual é ...?" */
    COG_QUEM,       /* "quem é ...?" */
    COG_ONDE,       /* "onde está ...?" / "onde fica ...?" */
    COG_COMO,       /* "como ...?" */
    COG_PORQUE,     /* "por que ...?" / "porque ...?" */
    COG_OUTRO       /* nenhum prefixo conhecido */
} CogQType;

/* Tipo do pensamento intermediário. */
typedef enum {
    COG_PENS_FATO = 0,       /* fato da base de conhecimento */
    COG_PENS_MEMORIA,        /* lembrado da memória de longo prazo */
    COG_PENS_ASSOCIACAO,     /* associação ativada */
    COG_PENS_INFERENCIA,     /* inferência (regra — sugestão, não fato) */
    COG_PENS_MODELO          /* sugestão da rede autorregressiva */
} CogThoughtKind;

/* Um passo do pensamento: texto + confiança. */
typedef struct {
    CogThoughtKind kind;
    double confidence;              /* 0.0 a 1.0 */
    char text[COG_THOUGHT_MAX];
} CogThought;

/* O resultado de pensar sobre uma pergunta. */
typedef struct {
    CogQType type;                  /* tipo detectado */
    char target[COG_TARGET_MAX];    /* conceito perguntado (texto) */
    const Concept *concept;         /* conceito identificado (NULL se nenhum) */
    CogThought thoughts[COG_MAX_THOUGHTS];
    size_t n_thoughts;
    char sinal[COG_ANSWER_MAX];     /* SINAL INTERNO (fato/identidade/
                                     * memória recuperados): entra no
                                     * contexto da geração, NUNCA é a
                                     * resposta ao usuário */
    double confidence;              /* confiança da resposta */
    int found;                      /* 1 se achou o conceito */
    int pergunta_fato;              /* 1 = intenção positiva de
                                     * fato (definição pedida);
                                     * menção em conversa comum
                                     * NÃO injeta sinal de fato
                                     * (conceito espúrio, 2026-12-18) */
    int conta;                      /* 1 = a resposta é uma conta
                                     * calculada pela regra (v0.9.1,
                                     * MODELO.md §19.3), não um fato
                                     * da base nem geração */
    int identidade;                 /* 1 = a resposta é a identidade
                                     * formalizada (portada da v1.0.0
                                     * local): "quem é você?" responde
                                     * com a identidade, não com o
                                     * corpus nem com a base */
    int nao_conhece;                /* 1 = "não conheço X" honesto
                                     * (intenção conhece/sabe sobre/
                                     * existe com entidade fora da
                                     * base) */
    int bio;                        /* 1 = a resposta é a memória
                                     * autobiográfica sobre o
                                     * hipocampo real: contagem e
                                     * recuperação de episódios */
} CogAnswer;

/* O motor: base de conhecimento (obrigatória), memória (opcional),
 * rede + vocabulário (opcionais — sem eles, não há pensamento do
 * modelo) e núcleo (opcional — sem ele, não há reconstrução: a
 * geração usa só a tabela). O motor não é dono de nenhum deles. */
typedef struct CerebroGen CerebroGen;

typedef struct {
    KnowledgeBase *kb;
    Memory *mem;                    /* NULL = sem memória */
    const AutoregressiveNet *net;   /* NULL = sem modelo */
    Vocabulary *vocab;              /* NULL = sem modelo */
    Brain *brain;                   /* NULL = sem núcleo */
    Nucleo5 *nucleo5;               /* NULL = sem núcleo compacto
                                     * (5M, INT8) */
    EmocaoEstado emocao;            /* peça das emoções nomeadas:
                                     * estado funcional com nome da
                                     * lista do Sergio + histórico
                                     * curto (emocao.h) */
    Preferencias preferencias;      /* peça da opinião (frontal):
                                     * valência+confiança por tema
                                     * aprendidas da experiência
                                     * (preferencia.h) */
    CerebroHumano ch;               /* sistemas do cérebro humano:
                                     * neuromoduladores, hipocampo,
                                     * gânglios da base, homeostase
                                     * (cerebro_humano.h) */
    CerebroGen *cerebro;            /* NULL = geração pela tabela;
                                     * não-NULL = o modelo mora no
                                     * núcleo e a geração nasce dele
                                     * (só modo caracteres) */
    ModeloPensamento *pensamento;   /* NULL = peça desligada: o
                                     * turno declara o fallback e a
                                     * linguagem segue como hoje
                                     * (quatro modelos pequenos) */
    ModeloCalculo *calculo;         /* NULL = peça desligada: a
                                     * resposta gerada sai sem a
                                     * conferência dígito a dígito */
    ModeloImaginacao *imaginacao;   /* NULL = peça desligada: rota
                                     * de imaginação declara o
                                     * limite, não inventa grade */
    const Identity *identity;       /* NULL = sem identidade
                                     * formalizada ("quem é você?"
                                     * segue o caminho de antes) */
    /* Registro adiado (2026-12-17): quem roda o gate mental
     * (ment_reply) liga antes do chat_reply; episódio do
     * hipocampo e episódios da memória só são gravados na
     * confirmação, com a resposta FINAL (aceita ou o "não sei"
     * honesto) — resposta rejeitada/inventada nunca vira
     * histórico/assunto. Chamador direto do chat_reply não liga
     * e o registro segue imediato, como sempre. */
    int registro_adiado;
    int registro_pendente;          /* 1 = turno aguardando gate */
    char pend_fala[512];            /* fala original do turno */
    char pend_resposta[2048];       /* resposta gerada (pré-gate) */
    double pend_saliencia;
    const char *log_path;           /* NULL = sem log de conversas
                                     * no resumo autobiográfico */
    size_t bio_vm_associacoes;      /* associações da VM p/ o resumo */
    char bio_vm_forte[160];         /* "de -> para" da mais forte */
    double bio_vm_peso;             /* peso dela (0..1) */
} CogEngine;

/* Inicializa o motor (kb é obrigatório; os demais podem ser NULL).
 * Retorna 0 ou -1. */
int cog_init(CogEngine *e, KnowledgeBase *kb, Memory *mem,
             const AutoregressiveNet *net, Vocabulary *vocab);

/* Liga o núcleo ao motor (v1.0.0 — reconstrução): a partir daí o
 * `chat_reply` reconstrói as palavras dentro dos neurônios antes
 * de gerar. `b` NULL desliga. O motor não é dono do núcleo. */
void cog_usar_nucleo(CogEngine *e, Brain *b);

/* Liga o núcleo COMPACTO (5M, INT8) ao motor: a reconstrução
 * passa também por ele (Tokens -> Ativação -> Memória -> Tokens).
 * `n` NULL desliga. O motor não é dono do núcleo. */
void cog_usar_nucleo5(CogEngine *e, Nucleo5 *n);

/* Liga o GERADOR DO CÉREBRO ao motor: a partir daí o `chat_reply`
 * gera com o núcleo (o modelo importado), não com a tabela. `cg`
 * NULL desliga (volta a tabela). O motor não é dono do gerador. */
void cog_usar_cerebro(CogEngine *e, CerebroGen *cg);

/* Liga as peças dos quatro modelos pequenos ao motor (o motor não
 * é dono de nenhuma; quem hospeda carrega os .bin e libera).
 * NULL desliga a peça: desplugar é honestidade, não invenção —
 * sem pensamento o sinal vem em fallback declarado, sem cálculo a
 * resposta gerada não é conferida, sem imaginação nenhuma grade
 * é fingida. Ver cognition/modelos_ligacao.h (carga nos hosts). */
void cog_usar_pensamento(CogEngine *e, ModeloPensamento *mp);
void cog_usar_calculo(CogEngine *e, ModeloCalculo *mc);
void cog_usar_imaginacao(CogEngine *e, ModeloImaginacao *mi);

/* Anexa a identidade formalizada ao motor (NULL desanexa): com
 * ela, "quem é você?" / "o que é você?" respondem com a
 * identidade (identity/identity.h). O motor não é dono dela. */
void cog_attach_identity(CogEngine *e, const Identity *id);

/* Caminho do log de conversas para o resumo autobiográfico (NULL
 * desanexa; sem log, o resumo usa só o hipocampo). */
void cog_set_log_path(CogEngine *e, const char *log_path);

/* Informa as associações aprendidas pela VM para o resumo
 * autobiográfico (quem hospeda a VM atualiza antes de responder;
 * sem isto, o resumo não menciona a VM). `de`/`para` podem ser
 * NULL quando não há associação. */
void cog_definir_bio_vm(CogEngine *e, size_t n_associacoes,
                        const char *de, const char *para, double peso);

/* Interpreta a pergunta: detecta o tipo e extrai o alvo (o texto
 * depois do prefixo, sem artigos e sem '?'). Escreve o alvo em
 * `target` (até target_size-1 bytes) e retorna o tipo. */
CogQType cog_parse_question(const char *question, char *target,
                            size_t target_size);

/* Nome do tipo ("o que é", "quem é", "onde", "como", "por que",
 * "outra") e do tipo de pensamento ("fato", "memória", "associação",
 * "inferência", "modelo"). */
const char *cog_type_name(CogQType type);
const char *cog_thought_kind_name(CogThoughtKind kind);

/* Pensa sobre a pergunta: roda o fluxo completo e preenche `ans`.
 * Retorna 0 ou -1 (motor sem base, pergunta NULL). */
int cog_ask(CogEngine *e, const char *question, CogAnswer *ans);

#endif /* ABR_COG_THINKING_H */

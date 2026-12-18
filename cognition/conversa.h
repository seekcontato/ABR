/* ABR — Artificial Brain Runtime
 * cognition/conversa.h — Conversa gerativa
 *
 * Sem resposta pré-programada: fato, identidade, autobiografia,
 * hábito, limite e resultado do modelo de cálculo entram só como
 * sinal interno no contexto; quem fala é a rede de linguagem,
 * gerando pelos neurônios. Se ela não ancora no sinal, inventa
 * apesar de um limite conhecido ou não verbaliza o resultado que
 * o modelo de cálculo calculou, o gate admite só "não sei".
 * A regra aritmética nunca responde: é apenas conferente interno
 * declarado do modelo de cálculo. Sem rede de linguagem, também
 * só resta a admissão mínima do gate.
 */
#ifndef ABR_CONVERSA_H
#define ABR_CONVERSA_H

#include <stddef.h>
#include <stdint.h>
#include "cognition/thinking.h"
#include "core/reconstrucao.h"
#include "language/generation.h"

#define CHAT_MAX_TOKENS 200     /* maior resposta gerada, em tokens (caracteres: a resposta média do dataset tem ~73; 40 cortava no meio) */
#define CHAT_MAX_STEPS 224      /* maior geração verbosa, em passos */
#define CHAT_ANSWER_MAX 2048    /* maior resposta final, em bytes */
#define CHAT_FALLBACK "não sei" /* admissão mínima do gate; não é resposta pronta */

/* O resultado de uma fala na conversa. */
typedef struct {
    CogAnswer cog;              /* pensamentos do motor cognitivo */
    int from_fact;              /* 1 = sinal de fato usado na geração */
    int nao_sei;                /* 1 = "não sei" (pergunta sem conceito
                                 * ou fala sem palavra conhecida) */
    int from_identity;          /* 1 = sinal de identidade usado */
    int bio;                    /* 1 = sinal autobiográfico usado */
    int conta;                  /* 1 = fala com conta p/ o modelo */
    int usou_conhecimento;      /* 1 = a geração consultou o
                                 * conhecimento (conceitos/memória) e
                                 * reforçou palavras (v1.0.0) */
    size_t n_reforcadas;        /* quantas palavras escolhidas estavam
                                 * no conjunto de reforço */
    char conhecimento[256];     /* nomes dos conceitos consultados,
                                 * separados por ", " (vazio = só
                                 * memória, sem conceito) */
    /* --- Reconstrução no núcleo (v1.0.0, modo único) ---
     * Antes de responder, o modelo analisa a fala e reconstrói as
     * palavras lá dentro dos neurônios (a fase roda antes das
     * saídas de fato e de "não sei": o traço aparece no raciocínio
     * mesmo quando a resposta é um fato da base). */
    int usou_reconstrucao;      /* 1 = o núcleo reconstruiu */
    int n_passos_reconstrucao;  /* passos da fileira na reconstrução */
    size_t n_neuronios_ativos;  /* neurônios na fileira após reconstruir */
    uint64_t n_disparos_reconstrucao; /* disparos durante a reconstrução */
    size_t n_palavras_reconstruidas;  /* palavras devolvidas pelo núcleo */
    char palavras_reconstruidas[256]; /* nomes das palavras, ", " */
    size_t n_reforcadas_reconstrucao; /* palavras escolhidas que vieram
                                 * da fileira (não só do conhecimento) */
    /* --- Reconstrução compacta (núcleo 5M, INT8) ---
     * As palavras que voltaram do núcleo compacto (Tokens ->
     * Ativação -> Memória -> Tokens) entram no reforço junto com
     * as do núcleo float. */
    int usou_nucleo5;           /* 1 = o compacto reconstruiu */
    size_t n_palavras_n5;       /* palavras devolvidas pelo compacto */
    char palavras_n5[256];      /* nomes das palavras, ", " */
    size_t disp_n5[3];          /* disparos por região no compacto */
    /* --- Geração no cérebro (o modelo mora no núcleo) ---
     * Quando o motor tem o gerador ligado, a resposta nasce da
     * ativação dos neurônios, não da tabela. Os números abaixo
     * são o diagnóstico da geração (passos de núcleo, disparos,
     * potenciais lidos) e aparecem no raciocínio. */
    int usou_cerebro;           /* 1 = gerou no cérebro */
    int usou_atencao;           /* 1 = gerou com atenção causal
                                 * (neurônios com ordem, v6) */
    uint64_t n_passos_cerebro;  /* passos de núcleo na geração */
    uint64_t n_disparos_cerebro; /* disparos durante a geração */
    int cerebro_maior_v;        /* maior potencial lido */
    int cerebro_menor_v;        /* menor potencial lido */
    size_t cerebro_saturados;   /* saídas com |v| == 127 */
    /* --- Sistemas do cérebro humano (cerebro_humano.h) --- */
    double saliencia;           /* amígdala: quanto a troca importa */
    double dopamina, acetilcolina, noradrenalina, serotonina;
    int hip_recuperado;         /* 1 = hipocampo completou um episódio */
    double hip_similaridade;
    char hip_episodio[256];     /* fala do episódio recuperado */
    int habito;                 /* 1 = resposta veio dos gânglios */
    int talamo_limite;          /* sinais que o portão deixou passar */
    double energia;             /* homeostase */
    int precisa_dormir;         /* necessidade de consolidação */
    /* Sono automático do HOST neste turno (preenchido por
     * cmd_conversar/atender_cliente DEPOIS do ment_reply, que
     * zera a struct; chat_reply nunca dorme): visível na
     * tela/JSON, nunca vira texto da resposta. */
    int sono_automatico;        /* 1 = dormiu antes deste turno */
    double sono_energia_antes;  /* energia ao disparar */
    double sono_necessidade_antes; /* necessidade_sono ao disparar */
    int sono_replay;            /* episódios revividos no sono */
    char answer[CHAT_ANSWER_MAX];
    /* Pensamento gerado pelos neurônios (dataset v3 com tags):
     * o trecho entre <|THINK|> e <|ABR|> da geração, separado
     * da resposta — aparece no "pensando", nunca vaza para a
     * resposta. Vazio em modelo sem tags. */
    char pensamento[512];
    int usou_tags;              /* 1 = prompt/parse com tags */
    int n_historico;            /* trocas anteriores no prompt
                                 * (<|HISTORICO|>, contexto maior) */
    char contexto_ancora[1536]; /* historico+memoria injetados:
                                 * gate mental ancora neles tambem */
    int usou_memoria_episodica; /* 1 = episódio do hipocampo entrou
                                 * como <|MEMORIA|> no prompt */
    int usou_emocao;            /* 1 = estado emocional entrou
                                 * como <|EMOCAO|> no prompt */
    char emocao_nome[48];       /* estado nomeado do turno
                                 * (lista de 29 do Sergio) */
    double emocao_intensidade;  /* força do estado [0,1] */
    char emocao_motivo[160];    /* regra que nomeou o estado */
    int usou_opiniao;           /* 1 = posição entrou como
                                 * <|OPINIAO|> no prompt */
    char opiniao_tema[64];      /* tema da pergunta de opinião */
    int opiniao_posicao;        /* PrefPosicao da posição dada */
    double opiniao_valencia;    /* valência aprendida do tema */
    double opiniao_confianca;   /* confiança da preferência */
    /* --- Quatro modelos pequenos ligados no turno ---
     * Pensamento sempre ativo antes da geração: o sinal
     * rota/estilo/plano fica aqui para o host exibir. A rota vira
     * CÓDIGO (conta força o cálculo, imaginação dispara a grade);
     * o sinal NÃO é injetado no prompt da linguagem — o v9 não
     * treinou com ele e injetar degradaria a geração (fallback
     * então, nem pensar). Estilo é exibido; ainda não muda a
     * frase, pelo mesmo motivo. */
    int pensamento_disponivel;  /* 1 = sinal veio dos neurônios;
                                 * 0 = fallback honesto declarado */
    char pensamento_rota[24];   /* conversa/fato/conta/... ou
                                 * "desconhecida" no fallback */
    char pensamento_estilo[24]; /* normal/elegante-1988/... */
    char pensamento_plano[288]; /* plano curto (ou o motivo do
                                 * fallback) */
    char pensamento_sinal[512]; /* "<|PENSAMENTO|> rota: ..." */
    /* Cálculo confere a resposta gerada no fim do chat_reply,
     * ANTES de registrar memória: CORRIGE substitui o número,
     * NAO_SEI rejeita no gate sem segunda chance (o número
     * errado nunca vira episódio). */
    int calculo_conferiu;       /* 1 = a peça conferiu a resposta */
    int calculo_veredito;       /* McVeredito, ou -1 sem conferência */
    int calculo_corrigiu;       /* 1 = CORRIGE substituiu a resposta */
    int calculo_rejeitou;       /* 1 = NAO_SEI: gate rejeita direto */
    char calculo_explicacao[512]; /* por que esse veredito (ou por
                                 * que não conferiu: peça desligada) */
    /* Imaginação disparada pela rota: a grade 24x24 mora aqui e o
     * host salva/exibe (imaginacao.txt). Conceito fora do
     * vocabulário da peça é limite declarado, não invenção. */
    int imaginacao_gerou;       /* 1 = grade válida abaixo */
    int imaginacao_desconhecido;/* 1 = rota pediu, conceito fora
                                 * do vocabulário da peça */
    char imaginacao_conceitos[256]; /* conceitos imaginados, ", " */
    char imaginacao_aviso[256]; /* honesto: desligada/desconhecido */
    uint8_t imaginacao_grade[IMAG_CELULAS];
    /* --- Manter conversa (2026-12-17) --- */
    int antecedente_usado;      /* 1 = fala curta/elíptica carregou
                                 * o assunto anterior resolvido
                                 * antes da rota (pensamento) e do
                                 * cog_ask */
    char antecedente[384];      /* falas recentes do Senhor que
                                 * resolvem o antecedente */
    int tamanho_prompt;         /* chars do prompt com tags
                                 * (janela protegida: nunca passa
                                 * da janela de atenção) */
    char rascunho[128];         /* fonte da cabeça de cópia na 2ª
                                 * chance de conversa (entidade do
                                 * histórico, <=90 chars: l_max da
                                 * cabeça é 96) */
    GenStep steps[CHAT_MAX_STEPS];
    size_t n_steps;             /* passos verbosos (0 quando é fato
                                 * ou "não sei") */
} ChatReply;

/* Registro adiado até o gate mental (2026-12-17): ment_reply liga
 * antes do chat_reply e confirma depois do veredito com a resposta
 * FINAL — episódio do hipocampo e da memória gravam fala +
 * resposta que passou (ou o "não sei" honesto), nunca o texto
 * rejeitado/inventado. Confirmar sem pendente é no-op (sem
 * duplicar); turno pendente esquecido é confirmado no início do
 * próximo chat_reply (sem perder). Chamador direto não liga:
 * registro imediato, como sempre. */
void chat_registro_adia(CogEngine *eng, int adia);
void chat_confirmar_registro(CogEngine *eng, const char *resposta_final);

/* Responde a uma fala: pensa com o motor cognitivo e, se não achar
 * conceito, gera com a rede (quando o motor tem uma). A resposta
 * gerada vira episódio na memória (quando o motor tem uma).
 * Retorna 0 ou -1 (motor sem base, fala NULL). */
int chat_reply(CogEngine *eng, const char *fala, ChatReply *out);

/* Ensina um conceito novo ao modelo (aprendizado por experiência):
 * o usuário explica o que é `alvo` ("Python é uma linguagem de
 * programação...") e a explicação vira um conceito na base (nome =
 * alvo, definição = explicação) e um episódio na memória — na
 * próxima vez que perguntarem, a resposta é o fato ensinado, não
 * o "não sei". Devolve 0 (conceito novo) ou 1 (atualizou um
 * conceito com o mesmo nome), ou -1 em erro (motor sem base, alvo
 * ou explicação vazios). Quem chama decide a persistência
 * (kb_save) — sem salvar, o ensino vale só nesta sessão. */
int chat_ensinar(CogEngine *eng, const char *alvo,
                 const char *explicacao);

/* Score de sopa da resposta gerada (gate anti-sopa, 2026-12-17):
 * 0 = frase limpa, 2 = leve, >= 4 = sopa grave (palavra
 * inventada fora do léxico conhecido e do contexto, vazamento
 * de bloco, cláusula sem verbo, fragmento). Só barra/retenta;
 * nunca produz texto de resposta. Conta é isenta no chamador. */
int chat_resposta_sopa(const char *resposta, const char *contexto);
/* Gate de ancoragem de conversa sem fato (coerência): 1 se a
 * resposta não compartilha palavra de conteúdo com a fala nem
 * é reação social/honesta. Só barra; nunca escreve texto. */
int chat_conversa_sem_ancora(const char *fala, const char *resposta);

#endif /* ABR_CONVERSA_H */

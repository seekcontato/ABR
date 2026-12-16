/* ABR — Assistente Bioinspirado Reativo
 * cognition/preferencia.h — Peça das preferências/opinião
 * (quebra-cabeça, peça 7, lobo frontal F1+F2; 2026-12-15).
 *
 * Função única: gosto aprendido da experiência. Cada tema tem
 * valência [-1,1] (desgosto..gosto) e confiança [0,1]
 * (quanta experiência sustenta a valência), separadas: uma
 * experiência forte não vira opinião formada. Atualização por
 * erro de predição, igual aos gânglios da base:
 *   valencia += alfa * (recompensa - valencia)
 * Experiência contrária move a valência de volta — opinião
 * pode mudar, que é a prova central da peça.
 *
 * Sinais reais (nenhum gosto escrito à mão): correção do
 * Sergio, elogio/confirmação, troca pendente validada (não
 * corrigida), hipótese rejeitada na simulação, recompensa da
 * porta ACAO e retorno voluntário ao tema. A posição
 * declarada do Sergio ("eu gosto de X") é registrada à parte
 * e NUNCA move a valência do ABR (anti-eco: opinião não é
 * espelho do dono) — ela só permite discordância honesta.
 *
 * Opinião sem experiência/confiança não existe: a posição é
 * PREF_SEM_OPINIAO e a resposta honesta é "ainda não tenho
 * opinião sobre isso". A posição vem da valência aprendida
 * (dado de experiência); a frase vem dos neurônios, com o
 * contexto <|OPINIAO|> no prompt — mesmo estatuto do fato da
 * base de conceitos. Não é alegação de gosto humano.
 *
 * Persistência: arquivo próprio versionado `preferencias.bin`
 * (magic + versão + checksum, escrita atômica), regra de
 * encaixe do quebra-cabeça: ausente = começa vazio;
 * corrompido = avisa e começa vazio; nunca quebra checkpoint
 * antigo (conversa.bin/hipocampo.bin não mudam de formato).
 */
#ifndef ABR_COG_PREFERENCIA_H
#define ABR_COG_PREFERENCIA_H

#include <stddef.h>
#include <stdint.h>

#define PREF_MAX_TEMAS 256
#define PREF_TEMA_MAX 64
#define PREF_PATH "preferencias.bin"

/* Limiares da opinião formada (desenho F1; calibrar medindo). */
#define PREF_CONFIANCA_MIN 0.35
#define PREF_VALENCIA_MIN 0.15

typedef enum {
    PREF_SEM_OPINIAO = 0,  /* sem experiência/confiança */
    PREF_GOSTO,
    PREF_NAO_GOSTO,
    PREF_NEUTRO            /* experiência, valência perto de 0 */
} PrefPosicao;

typedef struct {
    uint64_t chave;              /* hash do tema normalizado */
    char tema[PREF_TEMA_MAX];    /* tema legível normalizado */
    double valencia;             /* [-1,1] */
    double confianca;            /* [0,1] */
    int experiencias;            /* sinais recebidos */
    int positivas;
    int negativas;
    int posicao_sergio;          /* -1/0/+1: posição declarada
                                  * dele (não move a valência) */
    uint64_t ultimo_tick;
} PrefTema;

typedef struct {
    PrefTema temas[PREF_MAX_TEMAS];
    size_t n;
    uint64_t tick;
} Preferencias;

void pref_init(Preferencias *p);

/* Normaliza um tema: minúsculas, sem pontuação nas pontas,
 * singular simples (gatos -> gato). Devolve 1 se sobrou tema. */
int pref_normalizar_tema(const char *texto, char *out, size_t cap);

/* Tema existente ou NULL (não cria). */
const PrefTema *pref_buscar(const Preferencias *p, const char *tema);

/* Registra um sinal de experiência sobre o tema: recompensa
 * em [-1,1], alfa = força/confiabilidade do sinal. Cria o
 * tema se preciso (despeja o menos confiante/mais antigo no
 * teto). Devolve o tema atualizado ou NULL (tema inválido). */
PrefTema *pref_registrar_sinal(Preferencias *p, const char *tema,
                               double recompensa, double alfa);

/* Registra a posição declarada do Sergio sobre o tema
 * (-1 não gosta, +1 gosta) SEM mover valência/confiança. */
void pref_registrar_posicao_sergio(Preferencias *p,
                                   const char *tema, int posicao);

/* Posição atual sobre o tema (limiares acima). */
PrefPosicao pref_posicao(const Preferencias *p, const char *tema);
const char *pref_posicao_nome(PrefPosicao pos);

/* Extrai temas de conteúdo de um texto (palavras fora do
 * enchimento/verbos genéricos, normalizadas, sem repetir).
 * Devolve quantos (até max). */
size_t pref_extrair_temas(const char *texto,
                          char temas[][PREF_TEMA_MAX], size_t max);

/* 1 se a fala é pergunta de opinião ("o que você acha de X",
 * "você gosta de X", "qual sua opinião sobre X", "você prefere
 * X ou Y"); extrai tema (e tema2 na preferência entre dois).
 * "o que você acha que é um buraco negro?" NÃO é opinião. */
int pref_pergunta_opiniao(const char *fala, char *tema, size_t cap,
                          char *tema2, size_t cap2);

/* 1 se a fala declara a posição do Sergio ("eu gosto de X",
 * "eu não gosto de X", "adoro X", "odeio X"); extrai tema e
 * sinal (+1/-1). Não é pergunta de opinião. */
int pref_posicao_declarada(const char *fala, char *tema, size_t cap,
                           int *sinal);

/* Polaridade lexical de um texto gerado: +1 gosto, -1 não
 * gosto, 0 sem marcador / honesto sem opinião. Conservadora:
 * é a trava contra contradição clara, não juiz de estilo. */
int pref_polaridade_texto(const char *texto);

/* 1 se o texto afirma honestamente não ter opinião. */
int pref_texto_sem_opiniao(const char *texto);

/* Sinais de uma troca: a fala atual julga a troca anterior
 * (correção -0,7/alfa 0,30; elogio +0,8/0,30; validada
 * +0,25/0,10) sobre os temas da troca anterior; posição
 * declarada na fala atual é registrada sem mover valência;
 * retorno voluntário a tema conhecido (fora da troca
 * anterior e fora de pergunta de opinião) vale +0,2/0,05.
 * `saliencia` modula o alfa com piso. Tema principal (o da
 * fala anterior) recebe o sinal cheio; os demais, fração. */
void pref_sinais_troca(Preferencias *p,
                       const char *fala_anterior,
                       const char *resposta_anterior,
                       const char *fala_atual,
                       int corrigido, int elogio, double saliencia);

/* Hipótese rejeitada na simulação: -0,3/alfa 0,10 nos temas
 * da troca rejeitada. */
void pref_sinal_rejeicao(Preferencias *p, const char *fala,
                         const char *resposta);

/* Recompensa da porta ACAO: ±recompensa/alfa 0,20 no tema da
 * ação (contexto+ação). */
void pref_sinal_acao(Preferencias *p, const char *contexto,
                     const char *acao, double recompensa);

/* Lista legível (uma linha por tema, mais confiante primeiro)
 * para `abr preferencias` e /preferencias. Devolve bytes. */
size_t pref_listar(const Preferencias *p, char *out, size_t cap);

/* Persistência versionada. pref_salvar: 0 ok, -1 erro.
 * pref_carregar: 0 ok, 1 sem arquivo (vazio), -1 corrompido
 * (vazio). */
int pref_salvar(const Preferencias *p, const char *path);
int pref_carregar(Preferencias *p, const char *path);

#endif /* ABR_COG_PREFERENCIA_H */

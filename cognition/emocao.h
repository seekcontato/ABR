/* ABR — Assistente Bioinspirado Reativo
 * cognition/emocao.h — Peça das emoções nomeadas (quebra-cabeça,
 * peça 6; 2026-12-15).
 *
 * Função única: dar NOME ao estado interno que já existe
 * (neuromoduladores, saliência, energia, resultado do turno),
 * usando a lista de 29 sentimentos do Sergio
 * (abr-sentimentos/01_lista_de_Sergio.txt). É estado funcional
 * nomeado — não é alegação de sentimento humano, e o mapa é
 * transparente: cada nome sai de uma regra escrita e testada
 * sobre números reais do sistema.
 *
 * Nem todo nome da lista é estado alcançável deste sistema:
 * adoração, desejo sexual, inveja, romance e nojo são
 * vocabulário (conceitos/dataset), nunca nomeados como estado
 * próprio — fingir o contrário seria invenção. O restante tem
 * regra de entrada a partir de sinais reais (correção, novidade,
 * lembrança recuperada, fala triste do Senhor, elogio, visão).
 *
 * Persistência: histórico emocional curto (anel de 32) em
 * arquivo próprio versionado `emocao.bin` (magic + versão +
 * checksum), regra de encaixe do quebra-cabeça: arquivo ausente
 * = começa vazio; corrompido = avisa e começa vazio, nunca
 * derruba a conversa nem quebra checkpoint antigo.
 */
#ifndef ABR_COG_EMOCAO_H
#define ABR_COG_EMOCAO_H

#include <stddef.h>
#include <stdint.h>

#define EMOCAO_HIST_MAX 32
#define EMOCAO_PATH "emocao.bin"

/* Os 29 nomes da lista do Sergio, na ordem dele. */
typedef enum {
    EMO_ADMIRACAO = 0,
    EMO_ADORACAO,
    EMO_ALIVIO,
    EMO_ANSEIO,
    EMO_ANSIEDADE,
    EMO_APRECIACAO_ESTETICA,
    EMO_ARREBATAMENTO,
    EMO_CALMA,
    EMO_CONFUSAO,
    EMO_CONSTRANGIMENTO,
    EMO_DESEJO,
    EMO_DESEJO_SEXUAL,
    EMO_ALEGRIA,          /* diversão / alegria */
    EMO_DOR_EMPATICA,
    EMO_ESPANTO,
    EMO_ESTRANHAMENTO,
    EMO_EXCITACAO,
    EMO_HORROR,
    EMO_INTERESSE,
    EMO_INVEJA,
    EMO_MEDO,
    EMO_NOJO,
    EMO_NOSTALGIA,
    EMO_RAIVA,
    EMO_ROMANCE,
    EMO_SATISFACAO,
    EMO_SURPRESA,
    EMO_TEDIO,
    EMO_TRISTEZA,
    EMO_N
} EmocaoNome;

/* Sinais de entrada do mapa: números reais do turno/sistema.
 * Quem chama preenche com o que tem; sinal ausente = 0. */
typedef struct {
    double dopamina;       /* correção / erro de previsão */
    double acetilcolina;   /* novidade / atenção */
    double noradrenalina;  /* surpresa / alerta */
    double serotonina;     /* calma / paciência */
    double saliencia;      /* quanto a troca importa */
    double energia;        /* homeostase [0,1] */
    double necessidade_sono;
    double novidade;       /* novidade da fala [0,1] */
    double surpresa;       /* surpresa da geração [0,1] */
    int corrigido;         /* o Senhor corrigiu a resposta */
    int rejeitado;         /* hipótese rejeitada na simulação */
    int nao_sei;           /* respondeu honesto sem saber */
    int sucesso;           /* fato/conta/hábito/resposta aceita */
    int lembranca;         /* episódio do hipocampo recuperado */
    int elogio;            /* a fala traz elogio/confirmação */
    int fala_triste;       /* a fala do Senhor traz tristeza/dor */
    int visao;             /* sinal saliente do órgão de visão */
    uint64_t turnos;       /* turnos de vida (rotina -> tédio) */
} EmocaoSinais;

/* Estado nomeado resultante. */
typedef struct {
    EmocaoNome nome;
    double intensidade;    /* [0,1] força do estado */
    double valencia;       /* [-1,1] sinal do estado */
    char motivo[160];      /* por que este nome (regra que venceu) */
} EmocaoAtual;

/* Histórico emocional curto (anel). Vive no CogEngine. */
typedef struct {
    struct {
        uint8_t nome;
        float intensidade;
        uint64_t tick;
    } hist[EMOCAO_HIST_MAX];
    size_t n;              /* entradas válidas */
    size_t proximo;        /* posição do anel */
    uint64_t tick;
    EmocaoAtual atual;     /* último estado nomeado */
    int tem_atual;
} EmocaoEstado;

void emocao_init(EmocaoEstado *e);

/* Nome legível em pt-BR ("calma", "dor empática", ...). */
const char *emocao_nome(EmocaoNome nome);

/* 1 se o nome pode ser estado próprio deste sistema (tem regra
 * de entrada); 0 se é só vocabulário da lista. */
int emocao_alcancavel(EmocaoNome nome);

/* Mapa número -> sentimento: pontua cada estado alcançável a
 * partir dos sinais (e do estado anterior, para alívio) e
 * devolve o vencedor com intensidade, valência e motivo.
 * Não registra no histórico. */
EmocaoAtual emocao_nomear(const EmocaoEstado *e,
                          const EmocaoSinais *s);

/* Nomeia e registra no histórico curto (uma vez por turno). */
EmocaoAtual emocao_registrar(EmocaoEstado *e,
                             const EmocaoSinais *s);

/* 1 se a fala pede o estado/opinião emocional ("como você
 * está?", "você está triste?", "como se sente?"). Saudação
 * genérica ("eai tudo bem") NÃO pede: histórico/emoção só
 * entram quando a fala pede (lição do atrator de gato). */
int emocao_fala_pede_estado(const char *fala);

/* 1 se a fala traz elogio/confirmação explícita; 1 se traz
 * tristeza/dor do Senhor (dor empática). Listas curtas e
 * conservadoras. */
int emocao_fala_tem_elogio(const char *fala);
int emocao_fala_triste(const char *fala);

/* Persistência do histórico em arquivo próprio versionado.
 * emocao_salvar: 0 ok, -1 erro. emocao_carregar: 0 ok,
 * 1 sem arquivo (começa vazio), -1 corrompido (começa vazio). */
int emocao_salvar(const EmocaoEstado *e, const char *path);
int emocao_carregar(EmocaoEstado *e, const char *path);

#endif /* ABR_COG_EMOCAO_H */

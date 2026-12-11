/* ABR novo — um único cérebro de neurônios que disparam.
 * Não há tabela atrás dos neurônios: o que ele sabe está nas sinapses. */
#ifndef CEREBRO_H
#define CEREBRO_H

#include <stdint.h>
#include <stddef.h>

#define NTOK 64          /* <bos> <fim> + 62 caracteres do alfabeto do Sergio */
#define TOK_BOS 0
#define TOK_FIM 1
#define TOK_QUEBRA 3     /* '\n' é o segundo caractere do alfabeto */

enum { REG_ENTRADA = 0, REG_ASSOCIACAO = 1, REG_MEMORIA = 2, REG_SAIDA = 3 };

typedef struct Cerebro Cerebro;

typedef struct {
    int token;          /* próximo caractere previsto (vencedor da saída) */
    float prob;         /* força relativa do vencedor */
    float potencial;    /* potencial bruto do vencedor */
    float segundo;      /* potencial do segundo colocado */
    int fileira;        /* neurônios de associação/memória que dispararam */
    int disparos;       /* disparos totais neste passo */
    float surpresa;     /* erro de previsão da rede (0..1), se houve alvo */
    int nasceu;         /* neurônio recrutado neste passo */
} PassoInfo;

typedef struct {
    uint32_t neuronios;
    uint32_t por_regiao[4];
    uint32_t sinapses;
    uint32_t teto;
    uint64_t nascidos;
    uint64_t substituidos;
    uint64_t passos;
    uint64_t disparos;
    int episodios;
} CerebroStats;

/* Semeadura: 2000 neurônios no total (entrada+saída+tônico+associação).
 * teto = capacidade máxima da população (crescimento gradual até lá). */
Cerebro *cerebro_novo(uint32_t teto, uint32_t semente);
void cerebro_liberar(Cerebro *c);

/* Texto <-> tokens do alfabeto. Codificar: minúsculas, fora do alfabeto é
 * descartado. Retorna quantos tokens escreveu. */
int cerebro_codificar(const char *texto, uint8_t *tokens, int max);
const char *cerebro_token_texto(int token); /* texto UTF-8 do token */

/* Limpa potenciais, traços e entregas: conversa nova, cérebro o mesmo. */
void cerebro_reset_contexto(Cerebro *c);

/* Um passo: apresenta o token de entrada, a ativação se espalha, a fileira
 * compete e a saída prevê o próximo token. Se alvo >= 0, há ensino: a
 * plasticidade local age com a escala de lr dada (surpresa modula dentro).
 * Retorna o token previsto. */
int cerebro_passo(Cerebro *c, int token_entrada, int alvo, float escala_lr,
                  PassoInfo *info);

/* Alimenta um par (fala, resposta) por N épocas, gradual, par a par.
 * A plasticidade é maior nos tokens da resposta. Se acc != NULL, devolve a
 * fração de acertos de próximo caractere na resposta, na última época. */
void cerebro_treinar_par(Cerebro *c, const uint8_t *fala, int n_fala,
                         const uint8_t *resp, int n_resp, int epocas,
                         float *acc);

/* Gera a resposta a uma fala: a ativação produz caractere a caractere até a
 * quebra de linha. Se nenhum padrão completa (atividade fraca), devolve
 * -1 e *honesto = 1 (não sabe). Senão devolve o nº de tokens gerados.
 * resumo (opcional) recebe fileira/disparos somados e a prob média. */
int cerebro_gerar_resposta(Cerebro *c, const uint8_t *fala, int n_fala,
                           uint8_t *saida, int max_saida, PassoInfo *resumo,
                           int *honesto);

/* Ensino por experiência: grava o par com plasticidade alta e guarda o
 * episódio para replay no sono. */
void cerebro_ensinar(Cerebro *c, const uint8_t *fala, int n_fala,
                     const uint8_t *resp, int n_resp);

/* Sono: replay dos episódios vividos com plasticidade baixa + poda de
 * sinapses fracas. Devolve quantos episódios replayou e quantas podou. */
void cerebro_dormir(Cerebro *c, int *replay, int *podadas);

void cerebro_stats(const Cerebro *c, CerebroStats *st);

/* O cérebro inteiro num arquivo só. 0 = ok. */
int cerebro_salvar(const Cerebro *c, const char *caminho);
Cerebro *cerebro_carregar(const char *caminho);

#endif

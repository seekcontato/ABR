/* ABR — Artificial Brain Runtime
 * core/nucleo5.h — Núcleo compacto de 5M (v1.0.0, modo único)
 *
 * A DIVISÃO DO SERGIO (2026-12-09) para texto limpo contínuo:
 *
 *   Região              Fração    Neurônios    Sinapses/neurônio
 *   Ativação            50%       2.500.000    32
 *   Memória de Livro    45%       2.250.000     8
 *   Entrada/Saída       5%         250.000     8
 *   TOTAL                          5.000.000   100.000.000 sinapses
 *
 *   Ativação processa (o pensamento). Memória de Livro guarda o
 *   contexto dos livros. Tokens é a porta de entrada e saída das
 *   palavras: no `conversar`, a fala entra pelos neurônios de Tokens
 *   e as palavras reconstruídas saem por eles — o sinal passa por
 *   Tokens -> Ativação -> Memória -> Tokens.
 *
 * ARMAZENAMENTO COMPACTO (regra do Sergio — 4 bytes/sinapse):
 *   - neurônio: 4 bytes (potencial int8 escala 1/32, energia uint8,
 *     limiar int8 desvio de 1,0, flags uint8) -> 5M x 4 B = 19,07 MiB
 *   - sinapse: 4 bytes, sempre:
 *       { int8 peso (q = peso*127), uint16 alvo, int8 traço }
 *     O alvo é o índice LOCAL do neurônio destino DENTRO DO BLOCO
 *     (blocos de 65.536 neurônios, endereçáveis por uint16): é
 *     assim que o índice uint16 endereça 5M de neurônios — o bloco
 *     é o contexto, não um campo da sinapse. O traço é o delta de
 *     aprendizado Hebbiano acumulado (dobrado nos pesos por
 *     n5_aprender). Não há byte de bloco na sinapse.
 *   - mapa palavra->token: só a região de Tokens carrega rótulo de
 *     palavra (int32 por neurônio de Tokens) -> 250.000 x 4 B.
 *
 * RAM REAL (base 5M, medida pela fórmula — n5_bytes_estimados):
 *   neurônios 5M x 4 B = 19,07 MiB
 *   sinapses 100M x 4 B = 381,47 MiB
 *   mapa token->palavra = 0,95 MiB
 *   TOTAL LEITURA+APRENDIZADO = 401,50 MiB
 *   (o traço já está nos 4 B: não há custo extra de aprendizado.)
 *
 * PONTES ENTRE REGIÕES (a única decisão que a regra deixa em
 * aberto, documentada aqui): como a sinapse só endereça o próprio
 * bloco, a comunicação entre blocos/regiões é feita pelo motor do
 * passo — a cada passo, 1 em cada 8 neurônios que dispararam no
 * passo anterior estimula o seu ESPELHO (mesmo bloco, mesmo índice
 * local) na próxima região do ciclo Tokens -> Ativação -> Memória
 * -> Tokens, com peso fixo 0,5. É o que faz as três regiões
 * funcionarem como um só cérebro apesar do índice local.
 *
 * CRESCIMENTO ADAPTATIVO (regra do Sergio — raiz quadrada):
 *   degraus = floor(sqrt(nº de livros)), cada degrau +327.680
 *   neurônios (= 5 blocos de 65.536), no máximo 4 degraus:
 *     base (0-1 livro): 5.000.000 neurônios
 *     4 livros:  2 degraus -> 5.655.360
 *     9 livros:  3 degraus -> 5.983.040
 *     16 livros: 4 degraus -> 6.310.720 (TETO)
 *   O degrau é exato por região: Ativação +163.840, Memória
 *   +147.456, Tokens +16.384 (50/45/5 de 327.680) — os blocos
 *   novos podem ser parciais (o último bloco de cada região é
 *   completado pelo degrau).
 *
 * GUARDA DE MEMÓRIA (regra do Sergio — MAX_RAM_MB = 512):
 *   o núcleo nunca passa de 512 MiB. No teto (4 degraus):
 *     neurônios 6.310.720 x 4 B = 24,07 MiB
 *     sinapses ~126,2M x 4 B = 481,47 MiB
 *     mapa token->palavra = 1,20 MiB
 *     TOTAL = 506,74 MiB (< 512 MiB, folga de 5,3 MiB)
 *   (o número dele, 505,5 MiB, é neurônios + sinapses — o mapa
 *   de palavras soma 1,20 MiB; o medido real é 506,74 MiB.)
 *   Ao bater o teto (4 degraus ou 512 MiB), a criação de novos
 *   neurônios TRAVA e só resta RECICLAGEM/PODA (n5_reciclar):
 *   o neurônio fraco (que nunca disparou) é substituído — nasce
 *   um novo no mesmo lugar, herdando as conexões (a regra que já
 *   existe no life.c) — e as sinapses mais fracas (|peso| quase
 *   zero) são podadas. Crescer de novo, nunca.
 *
 * O passo é ESPARSO como o do Brain: só a fileira ativa é
 * processada (O(ativos)); dormente fica congelado. Ops/token:
 * 100M sinapses x 2 = 200M (leitura) / 400M (aprendizado);
 * esparso top-10%: 20M / 40M — os números dele.
 *
 * O núcleo compacto NÃO substitui o Brain (float) — ele é a camada
 * de escala do modo único: o `conversar` semeia o compacto junto
 * com o Brain, e a reconstrução passa também por ele (Tokens).
 */
#ifndef ABR_NUCLEO5_H
#define ABR_NUCLEO5_H

#include <stddef.h>
#include <stdint.h>

#define N5_BLOCK 65536      /* neurônios por bloco (endereçável por uint16) */
#define N5_MAX_BLOCOS 256   /* teto de blocos globais (id uint8) = 16,7M neurônios */
#define N5_BASE_NEURONIOS 5000000 /* base da divisão (0-1 livro) */
#define N5_DEGRAU_NEURONIOS 327680 /* neurônios por degrau de livros (5 blocos) */
#define N5_MAX_DEGRAUS 4    /* teto de degraus (regra do Sergio) */
#define N5_RAM_MAX_MB 512   /* guarda de memória (regra do Sergio) */

/* Regiões do núcleo compacto (a divisão do Sergio). */
typedef enum {
    N5_ATIVACAO = 0,   /* 50% — processa (o pensamento) */
    N5_MEMORIA = 1,    /* 45% — contexto de livro */
    N5_TOKENS = 2      /*  5% — entrada/saída de palavras */
} N5Regiao;

#define N5_N_REGIOES 3

/* Densidade de sinapses por neurônio de cada região (todas
 * locais ao bloco: o índice uint16 só endereça o próprio bloco). */
#define N5_DENS_ATIVACAO 32
#define N5_DENS_MEMORIA 8
#define N5_DENS_TOKENS 8

/* Peso da ponte entre regiões (0,5 em unidades de V) e fração de
 * neurônios que fazem ponte (1 em cada 8 que dispararam). */
#define N5_PONTE_PESO 16    /* 0,5 x 32 (escala do potencial) */
#define N5_PONTE_FRACAO 8

/* Peso inicial das sinapses de um neurônio reciclado (0,1, como
 * LIFE_BIRTH_WEIGHT) e limiar de poda (|peso| abaixo disso some). */
#define N5_RECICLADO_PESO_Q 13   /* q8(0.1) */
#define N5_PODA_LIMIAR_Q 2       /* |q| <= 2 -> sinapse podada */

/* Flags do neurônio compacto (campo fl, 1 byte). */
#define N5_FL_DISPAROU 0x01  /* disparou neste passo */
#define N5_FL_ATIVO 0x02     /* está na fileira */
#define N5_FL_PRE 0x04       /* disparou no passo anterior (pré p/ propagação) */
#define N5_FL_REPOUSO 0x08   /* em repouso neste passo (refratário) */
#define N5_FL_JA_DISPAROU 0x10 /* já disparou alguma vez na vida */
#define N5_FL_RECICLADO 0x20 /* já foi reciclado (não recicla de novo) */

/* Um bloco de neurônios (até N5_BLOCK) com suas sinapses.
 * Tudo SoA, densidade fixa por região -> endereçamento implícito:
 * as sinapses do neurônio local i são [i*dens .. ]. Nada por
 * neurônio além dos 4 B. A sinapse tem 4 B: peso int8, alvo
 * uint16 (local ao bloco), traço int8. */
typedef struct {
    size_t n_neuronios;
    int8_t *v;    /* potencial, escala 1/32 (v=32 <-> V=1,0) */
    uint8_t *e;   /* energia 0..255 (x 1/255) */
    int8_t *th;   /* limiar: desvio de 1,0 em unidades de 1/32 */
    uint8_t *fl;  /* flags (N5_FL_*) */
    int8_t *w;    /* pesos (q = peso*127) */
    uint16_t *tgt; /* alvos (índice local no MESMO bloco) */
    int8_t *tr;   /* traço de aprendizado Hebbiano acumulado */
} N5Bloco;

typedef struct {
    size_t n_neuronios;
    N5Bloco *blocos;
    size_t n_blocos, cap_blocos;
} N5RegiaoSt;

/* O núcleo compacto. */
typedef struct {
    N5RegiaoSt regiao[N5_N_REGIOES];
    int32_t *token_palavra; /* rótulo de palavra por neurônio de
                             * Tokens (-1 = sem rótulo); só Tokens
                             * carrega palavra */
    size_t token_cap;       /* capacidade do mapa (neurônios de Tokens) */
    uint64_t passos;        /* passos executados */
    uint64_t disparos;      /* disparos totais */
    uint64_t disp_regiao[N5_N_REGIOES]; /* disparos por região */
    size_t degraus;         /* degraus de crescimento já aplicados (0..4) */
    int teto_travado;       /* 1 = criação travada (4 degraus ou 512 MiB) */
    uint64_t reciclados;    /* neurônios reciclados (acumulado) */
    uint64_t podadas;       /* sinapses podadas (acumulado) */
    /* Pontuação isolada (geração no cérebro): 1 = o passo NÃO
     * executa as pontes entre regiões. A geração do cérebro é um
     * cálculo controlado: só os neurônios do modelo podem
     * disparar — um espelho acordado pela ponte propagaria
     * sinapses aleatórias para dentro das saídas e a geração
     * deixaria de ser determinística (a mesma fala daria
     * respostas diferentes entre duas rodadas). Fora da
     * pontuação, as pontes funcionam normalmente. */
    int sem_pontes;
    size_t ram_max_bytes;   /* guarda de memória */
    uint32_t *ativos;       /* fileira: id empacotado (região<<24)|idx */
    size_t n_ativos, cap_ativos;
} Nucleo5;

/* Resultado de uma reconstrução compacta (o sinal passou por
 * Tokens -> Ativação -> Memória -> Tokens, pelas pontes). */
typedef struct {
    size_t estimulados;  /* neurônios de Tokens estimulados */
    size_t ativos;       /* neurônios na fileira após os passos */
    uint64_t disparos;   /* disparos durante os passos */
    size_t disp_regiao[N5_N_REGIOES]; /* disparos por região */
    int palavras[32];    /* ids das palavras reconstruídas */
    size_t n_palavras;
} N5Rec;

/* Nome da região ("ativacao", "memoria", "tokens"). */
const char *n5_regiao_nome(int regiao);

/* Fração da base (por cento) e densidade de uma região. */
size_t n5_regiao_fracao(int regiao);
int n5_densidade(int regiao);
size_t n5_base_neuronios(int regiao);

/* Quantiza um peso [-1,1] em int8 (q = peso*127) e dequantiza. */
int8_t n5_q8(double peso);
double n5_dq8(int8_t q);

/* Degraus de crescimento para um nº de livros: floor(sqrt(livros)),
 * no máximo N5_MAX_DEGRAUS. */
size_t n5_degraus_para_livros(size_t n_livros);

/* Inicializa um núcleo vazio (lê a guarda de ABR_NUCLEO5_RAM_MAX_MB,
 * padrão N5_RAM_MAX_MB). */
void n5_init(Nucleo5 *n);

/* Libera toda a memória do núcleo. */
void n5_free(Nucleo5 *n);

/* RAM estimada (fórmula) para uma população total: neurônios x 4 B
 * + sinapses x 4 B + mapa token->palavra. Na base de 5M: 401,50
 * MiB; no teto (6.310.720): 506,74 MiB. */
size_t n5_bytes_estimados(size_t total_neuronios);

/* Bytes realmente alocados pelo núcleo (soma de todos os arrays). */
size_t n5_bytes(const Nucleo5 *n);

/* Semeia `total` neurônios distribuídos 50/45/5 pelas regiões, com
 * as densidades da divisão e sinapses determinísticas. Retorna 0
 * ou -1 (núcleo já semeado / sem memória). */
int n5_semear(Nucleo5 *n, size_t total);

/* Reserva um bloco vazio de `n_neuronios` neurônios na região r
 * (arrays alocados, neurônios zerados, energia cheia — sem gerar
 * sinapses): usado pela persistência para reconstruir o núcleo
 * salvo sem semear nada novo. Retorna o índice do bloco ou -1. */
int n5_reservar_bloco(Nucleo5 *n, int regiao, size_t n_neuronios);

/* Estende o bloco 0 da região r até `minimo` neurônios (realloc
 * dos arrays; os neurônios novos nascem zerados, com energia
 * cheia e sinapses zeradas — inertes até que alguém as escreva).
 * Usado pela geração no cérebro (modo por posição), que precisa
 * de mais neurônios contíguos no bloco 0 da Ativação do que os
 * 1.000 semeados. Não toca nos neurônios existentes nem nas suas
 * sinapses. Retorna 0 (já tinha ou estendeu) ou -1 (sem blocos,
 * `minimo` acima de N5_BLOCK, ou sem memória). */
int n5_estender_bloco0(Nucleo5 *n, int regiao, size_t minimo);

/* Quantos neurônios / sinapses há no núcleo (total e por região). */
size_t n5_n_neuronios(const Nucleo5 *n);
size_t n5_n_neuronios_regiao(const Nucleo5 *n, int regiao);
size_t n5_n_sinapses(const Nucleo5 *n);
size_t n5_n_sinapses_regiao(const Nucleo5 *n, int regiao);
size_t n5_n_ativos(const Nucleo5 *n);
uint64_t n5_disparos(const Nucleo5 *n);

/* Guarda de memória: teto em bytes (padrão 512 MiB). */
void n5_set_ram_max(Nucleo5 *n, size_t bytes);

/* Crescimento adaptativo: +1 degrau de livros (+327.680 neurônios,
 * 5 blocos, quota 50/45/5). Retorna 0 (cresceu), 1 (travado: 4
 * degraus ou 512 MiB — criação bloqueada, só reciclagem) ou -1
 * (erro). Quando trava, acende teto_travado. */
int n5_crescer_degrau(Nucleo5 *n);

/* Cresce até os degraus de `n_livros` livros (floor(sqrt), máx 4):
 * aplica degrau por degrau até o alvo ou até travar. Retorna os
 * degraus aplicados (0..4) ou -1 (erro). */
int n5_crescer_livros(Nucleo5 *n, size_t n_livros);

/* Reciclagem/poda (só faz sentido no teto, mas funciona sempre):
 * substitui até 64 neurônios fracos (nunca dispararam, nunca
 * reciclados) — o novo nasce no mesmo lugar, herda as conexões
 * com peso inicial 0,1 — e poda as sinapses mais fracas (|peso|
 * <= N5_PODA_LIMIAR_Q, viram peso 0). Retorna os neurônios
 * reciclados. */
int n5_reciclar(Nucleo5 *n);

/* Um passo esparso de simulação (O(ativos)): propagação intra-
 * bloco, pontes entre regiões, update, Hebb (no traço) e
 * regulação. */
void n5_passo(Nucleo5 *n);

/* Dobra os traços acumulados nos pesos (Hebb aplicado) e zera os
 * traços. */
void n5_aprender(Nucleo5 *n);

/* Estimula o neurônio de Tokens de uma palavra (hash determinístico
 * do id) e o rotula com ela. Retorna 0 ou -1 (sem Tokens). */
int n5_estimular_palavra(Nucleo5 *n, int word_id);

/* Injeta um estímulo num neurônio qualquer (região, índice global):
 * soma `valor` ao potencial (saturante) e o traz para a fileira.
 * É o gancho de entrada do cérebro-gerador: os neurônios do modelo
 * são estimulados por aqui (o estímulo de um caractere de contexto
 * é N5_ESTIMULO). Retorna 0 ou -1 (região/índice inválido). */
int n5_injetar(Nucleo5 *n, int regiao, size_t idx, int valor);

/* Liga/desliga as pontes entre regiões nos passos seguintes
 * (`sem` != 0 desliga). Usado pela geração no cérebro para isolar
 * a pontuação (ver o campo `sem_pontes`). */
void n5_sem_pontes(Nucleo5 *n, int sem);

/* Reconstrução compacta: estimula os neurônios de Tokens das
 * palavras (e os seus espelhos em Ativação e Memória), roda
 * `passos` passos (o sinal atravessa as regiões pelas pontes) e
 * devolve as palavras dos neurônios de Tokens que dispararam —
 * as palavras que voltaram do núcleo. */
void n5_reconstruir(Nucleo5 *n, const int *word_ids, size_t n_ids,
                    int passos, N5Rec *out);

#endif /* ABR_NUCLEO5_H */

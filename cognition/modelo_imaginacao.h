/* ABR — Assistente Bioinspirado Reativo
 * cognition/modelo_imaginacao.h — Modelo de imaginação + sonho
 * (quatro modelos pequenos, frente imaginação+sonho, 2026-12-16).
 *
 * Função única: redesenhar por dentro. A partir de conceitos
 * ("gato janela noite"), gera uma grade visual própria 24x24 com
 * paleta própria de 16 cores, célula a célula, autoregressivamente
 * (condição = conceitos; contexto = células já geradas à esquerda,
 * acima e nas diagonais). Não é câmera, não é foto, não é modelo
 * externo: é imaginação declarada como imaginação, treinada em
 * cenas próprias (tools/treinar_imaginacao.py).
 *
 * Sonho (visão do Sergio, 2026-12-16): dormindo, o cérebro remonta
 * fragmentos da memória vivida — episódios com emoção — numa grade
 * animada de quadros que deformam e vão formando uma palavra/forma;
 * valência negativa vira pesadelo (mais escuro, mais vermelho, mais
 * deformado, fragmentado — diferença medida, não só nome); e ele
 * aprende com o sonho: o resumo volta pra memória como episódio de
 * origem "sonho" e um passo pequeno de treino consolida a forma
 * sonhada (perda antes/depois medida). Honestidade: é remontagem
 * interna de fragmentos, não sonho humano nem consciência.
 *
 * Checkpoint próprio versionado `imaginacao.bin` (magic + versão +
 * dimensões + checksum FNV-1a): ausente = peça desligada e honesta
 * ("não consigo imaginar agora"); corrompido = erro declarado,
 * nunca derruba a conversa nem toca em conversa.bin.
 *
 * Desplugar: sem imaginacao.bin, gerar/sonhar retornam erro
 * honesto; conversa, memória e visão real seguem intactas.
 */
#ifndef ABR_COG_MODELO_IMAGINACAO_H
#define ABR_COG_MODELO_IMAGINACAO_H

#include <stddef.h>
#include <stdint.h>

#define IMAG_GRADE 24
#define IMAG_CELULAS (IMAG_GRADE * IMAG_GRADE)
#define IMAG_PALETA_N 16
#define IMAG_CONCEITOS_N 16
#define IMAG_OCULTO 128
#define IMAG_OCULTO2 128
/* Entrada one-hot esparsa: conceitos(16) + posx(24) + posy(24) +
 * 4 cores anteriores x 17 (16 cores + "fora da grade") = 132.
 * One-hot deixa o sonho interpolar a condição entre fragmentos
 * como vetor de pesos sobre os conceitos. */
#define IMAG_ENTRADA (IMAG_CONCEITOS_N + 2 * IMAG_GRADE + \
                      4 * (IMAG_PALETA_N + 1))
/* Layout dos pesos no checkpoint (float32, nesta ordem). */
#define IMAG_OFF_W1 0
#define IMAG_OFF_B1 (IMAG_OFF_W1 + IMAG_ENTRADA * IMAG_OCULTO)
#define IMAG_OFF_W2 (IMAG_OFF_B1 + IMAG_OCULTO)
#define IMAG_OFF_B2 (IMAG_OFF_W2 + IMAG_OCULTO * IMAG_OCULTO2)
#define IMAG_OFF_W3 (IMAG_OFF_B2 + IMAG_OCULTO2)
#define IMAG_OFF_B3 (IMAG_OFF_W3 + IMAG_OCULTO2 * IMAG_PALETA_N)
#define IMAG_N_PESOS (IMAG_OFF_B3 + IMAG_PALETA_N)
#define IMAG_PATH "imaginacao.bin"
#define IMAG_SONHO_QUADROS_MAX 12
#define IMAG_FRAGMENTOS_MAX 8

/* Paleta própria: índice -> nome pt-BR e RGB (mesma tabela do
 * treinador). */
extern const char *const imag_paleta_nomes[IMAG_PALETA_N];
extern const uint8_t imag_paleta_rgb[IMAG_PALETA_N][3];
/* Conceitos que a peça sabe imaginar (vocabulário próprio). */
extern const char *const imag_conceitos[IMAG_CONCEITOS_N];

typedef struct {
    float *pesos;          /* dono: liberar com imaginacao_liberar */
    size_t n_pesos;
    uint32_t cenas_treino; /* metadados do checkpoint */
    float perda_teste;     /* perda teacher-forced em cenas novas */
    float acerto_teste;    /* acerto de célula em cenas novas */
    int carregado;
} ModeloImaginacao;

/* Análise clássica da grade gerada ("olhar a própria imaginação"):
 * cor dominante, luminância, escuridão, bordas, centroide do
 * brilho e simetria — métrica própria, sem reconhecer objeto. */
typedef struct {
    double fracao[IMAG_PALETA_N];
    int dominante[3];      /* índices da paleta, maior primeiro */
    double luminancia;     /* [0,1] média */
    double fracao_escura;  /* células preto/azul-noite */
    double bordas;         /* fração de vizinhos diferentes */
    double centroide_x;    /* centro do brilho [0,23] */
    double centroide_y;
    double simetria;       /* [0,1] espelho esquerda-direita */
} ImagAnalise;

/* Fragmento de memória vivida que alimenta o sonho: texto do
 * episódio (conceitos citados são extraídos), valência da emoção
 * do episódio [-1,1] e saliência [0,1]. */
typedef struct {
    char texto[128];
    double valencia;
    double saliencia;
} ImagFragmento;

typedef struct {
    int pesadelo;          /* 1 se a valência média é negativa */
    int n_quadros;
    uint8_t quadros[IMAG_SONHO_QUADROS_MAX][IMAG_CELULAS];
    double valencia_media;
    /* métricas medidas dos quadros (sonho x pesadelo) */
    double luminancia_media;
    double fracao_escura;
    double fracao_vermelha;   /* vermelho+roxo */
    double mudanca_media;     /* células que mudam entre quadros */
    double deformacao;        /* amplitude do warp aplicada */
    char palavra_final[32];   /* palavra que os quadros formam */
    int conceito_final;       /* conceito da palavra, ou -1 */
    /* resumo pra memória (origem: sonho) e aprendizado sugerido */
    char resumo[512];
    char aprendizado[320];
    double saliencia_aprendizado;
} ImagSonho;

/* Inicializa pesos aleatórios (semente dada) — peça sem treino,
 * só pra teste/estrutura. Retorna 0 ou -1. */
int imaginacao_init_aleatorio(ModeloImaginacao *m, uint64_t seed);
void imaginacao_liberar(ModeloImaginacao *m);

/* Checkpoint: carregar retorna 0 ok, 1 sem arquivo (peça desligada,
 * honesto), -1 corrompido/incompatível. salvar: 0 ok, -1 erro. */
int imaginacao_carregar(ModeloImaginacao *m, const char *path);
int imaginacao_salvar(const ModeloImaginacao *m, const char *path);

/* Extrai conceitos conhecidos de um texto livre (sem acento, caixa
 * baixa; aliases: árvore->arvore, coração->coracao...). Devolve
 * quantos achou (sem repetir); palavras desconhecidas contam em
 * *desconhecidas (pode ser NULL) — conceito fora do vocabulário é
 * limite declarado, não invenção. */
int imaginacao_parse_conceitos(const char *texto, int *ids, int max,
                               int *desconhecidas);
const char *imaginacao_conceito_nome(int id);

/* Gera a grade autoregressivamente. temperatura <= 0 = greedy
 * (determinístico); > 0 amostra com a semente. Retorna 0 ok,
 * -2 nenhum conceito conhecido no texto (honesto: não sei
 * imaginar isso), -1 modelo não carregado. */
int imaginacao_gerar(ModeloImaginacao *m, const char *texto,
                     double temperatura, uint64_t seed,
                     uint8_t grade[IMAG_CELULAS]);
int imaginacao_gerar_ids(ModeloImaginacao *m, const int *ids, int n,
                         double temperatura, uint64_t seed,
                         uint8_t grade[IMAG_CELULAS]);

/* Perda (entropia cruzada teacher-forced) de uma grade sob os
 * conceitos — mede quanto o modelo "entende" aquela imagem. */
double imaginacao_perda(ModeloImaginacao *m, const int *ids, int n,
                        const uint8_t grade[IMAG_CELULAS]);

/* Um passo de aprendizado sobre uma grade (backprop completo,
 * gradiente em lote sobre as 576 células, teto de lr/épocas):
 * consolidação, não retreino gigante.
 * Devolve a perda de antes em *perda_antes e a de depois em
 * *perda_depois (podem ser NULL). 0 ok, -1 erro. */
int imaginacao_treinar_grade(ModeloImaginacao *m, const int *ids, int n,
                             const uint8_t grade[IMAG_CELULAS],
                             double lr, int epocas,
                             double *perda_antes, double *perda_depois);

void imaginacao_analisar(const uint8_t grade[IMAG_CELULAS],
                         ImagAnalise *out);

/* Saídas pra ver a imaginação: PPM binário ampliado e ASCII. */
int imaginacao_escrever_ppm(const char *path,
                            const uint8_t grade[IMAG_CELULAS],
                            int escala);
int imaginacao_escrever_ascii(const char *path,
                              const uint8_t grade[IMAG_CELULAS]);

/* Sonha: remonta os fragmentos (ordenados por saliência) em
 * n_quadros grades que deformam de um fragmento pro outro e
 * formam a palavra do conceito principal no fim. Valência média
 * negativa => pesadelo. Preenche métricas, resumo pra memória e
 * aprendizado. Retorna 0 ok, -2 nenhum fragmento com conceito
 * conhecido (honesto: sem memória vivida, não inventa sonho),
 * -1 modelo não carregado. */
int imaginacao_sonhar(ModeloImaginacao *m,
                      const ImagFragmento *fragmentos, int n_fragmentos,
                      int n_quadros, uint64_t seed, ImagSonho *out);

/* Aprende com o sonho: passo pequeno em lote sobre o quadro
 * final (a forma/palavra sonhada) sob conceito+noite, seguido de
 * replay de cenas-âncora pra não esquecer o resto (sem replay o
 * esquecimento catastrófico apaga a imaginação — medido). Perda
 * antes/depois do quadro final. Quem chama decide salvar o
 * checkpoint depois — aprendizado em cópia, como o sono já faz.
 * 0 ok, -1 erro. */
int imaginacao_sonho_aprender(ModeloImaginacao *m, const ImagSonho *sonho,
                              double *perda_antes, double *perda_depois);

#endif /* ABR_COG_MODELO_IMAGINACAO_H */

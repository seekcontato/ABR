/* ABR — Assistente Bioinspirado Reativo
 * visao/visao.c — Plugin de visão de verdade (ver visao/visao.h)
 *
 * Extração clássica, sem dependência: médias de cor e dominância
 * (vermelho/verde/azul/amarelo/ciano/magenta/cinza), brilho
 * (claro/escuro), contraste (desvio da luminância), bordas e
 * orientação (gradiente), metades claras (cima/baixo/esquerda/
 * direita), proporção (largo/alto/quadrado) e textura (liso).
 * Não reconhece objetos. Regra do Sergio: não misturar modelos
 * externos no ABR — a visão que pluga é código próprio.
 *
 * Fase 4: modo fluxo (--fluxo <pasta>) — observa quadros novos,
 * calcula movimento/mudança/direção (visao/movimento.c) e só
 * manda sinal quando a mudança passa do limiar anti-inundação.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

#include "visao/visao.h"
#include "visao/fluxo_util.h"
#include "vm/cliente.h"
#include "visao/movimento.h"

const char *const visao_caracteristicas[] = {
    "claro", "escuro", "contraste",
    "vermelho", "verde", "azul", "amarelo", "ciano", "magenta",
    "cinza", "bordas", "borda-vertical", "borda-horizontal",
    "liso", "claro-cima", "claro-baixo", "claro-esquerda",
    "claro-direita", "largo", "alto", "quadrado",
    "movimento", "apareceu", "sumiu", "movimento-direita",
    "movimento-esquerda", "movimento-baixo", "movimento-cima"
};
const size_t visao_n_caracteristicas =
    sizeof(visao_caracteristicas) /
    sizeof(visao_caracteristicas[0]);

static double clamp01(double v)
{
    if (!(v >= 0.0)) /* também pega NaN */
        return 0.0;
    return v > 1.0 ? 1.0 : v;
}

/* ---------------- carga de imagem (PPM/PGM) ---------------- */

/* Lê o próximo inteiro do cabeçalho pulando espaços e
 * comentários '#'. Deixa o arquivo logo após o número. */
static int ler_inteiro_cabecalho(FILE *f, long *out)
{
    int c;
    long valor = 0;
    int digitos = 0;
    for (;;) {
        c = fgetc(f);
        if (c == EOF)
            return -1;
        if (c == '#') {
            while (c != EOF && c != '\n')
                c = fgetc(f);
            if (c == EOF)
                return -1;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            continue;
        break;
    }
    while (c >= '0' && c <= '9') {
        valor = valor * 10 + (c - '0');
        if (valor > 100000000L)
            return -1;
        digitos++;
        c = fgetc(f);
    }
    if (!digitos)
        return -1;
    if (c != EOF)
        ungetc(c, f);
    *out = valor;
    return 0;
}

int visao_carregar(const char *path, VisaoImagem *out)
{
    FILE *f;
    int tipo, canais, binario;
    long largura, altura, maxval;
    size_t n_pixels, i;
    unsigned char *rgb;

    if (!path || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    f = fopen(path, "rb");
    if (!f)
        return -1;
    if (fgetc(f) != 'P') {
        fclose(f);
        return -1;
    }
    tipo = fgetc(f);
    if (tipo == '6' || tipo == '3') {
        canais = 3;
        binario = tipo == '6';
    } else if (tipo == '5' || tipo == '2') {
        canais = 1;
        binario = tipo == '5';
    } else {
        fclose(f);
        return -1;
    }
    if (ler_inteiro_cabecalho(f, &largura) != 0 ||
        ler_inteiro_cabecalho(f, &altura) != 0 ||
        ler_inteiro_cabecalho(f, &maxval) != 0 ||
        largura < 1 || altura < 1 ||
        largura > VISAO_MAX_LADO || altura > VISAO_MAX_LADO ||
        largura * altura > VISAO_MAX_PIXELS ||
        maxval < 1 || maxval > 255) {
        fclose(f);
        return -1;
    }
    n_pixels = (size_t)(largura * altura);
    rgb = (unsigned char *)malloc(n_pixels * 3);
    if (!rgb) {
        fclose(f);
        return -1;
    }
    if (binario) {
        int c;
        /* Um único espaço em branco separa cabeçalho e pixels. */
        c = fgetc(f);
        if (c == '\r') {
            c = fgetc(f);
            if (c != '\n')
                ungetc(c, f);
        } else if (c != ' ' && c != '\t' && c != '\n') {
            free(rgb);
            fclose(f);
            return -1;
        }
        for (i = 0; i < n_pixels; i++) {
            int k;
            for (k = 0; k < canais; k++) {
                int v = fgetc(f);
                if (v == EOF) {
                    free(rgb);
                    fclose(f);
                    return -1;
                }
                v = (int)((v * 255L) / maxval);
                if (canais == 3)
                    rgb[i * 3 + (size_t)k] = (unsigned char)v;
                else
                    rgb[i * 3] = rgb[i * 3 + 1] =
                        rgb[i * 3 + 2] = (unsigned char)v;
            }
        }
    } else {
        for (i = 0; i < n_pixels; i++) {
            int k;
            for (k = 0; k < canais; k++) {
                long v;
                if (ler_inteiro_cabecalho(f, &v) != 0 ||
                    v < 0 || v > maxval) {
                    free(rgb);
                    fclose(f);
                    return -1;
                }
                v = (v * 255L) / maxval;
                if (canais == 3)
                    rgb[i * 3 + (size_t)k] = (unsigned char)v;
                else
                    rgb[i * 3] = rgb[i * 3 + 1] =
                        rgb[i * 3 + 2] = (unsigned char)v;
            }
        }
    }
    fclose(f);
    out->largura = (int)largura;
    out->altura = (int)altura;
    out->rgb = rgb;
    return 0;
}

void visao_liberar(VisaoImagem *img)
{
    if (!img)
        return;
    free(img->rgb);
    img->rgb = NULL;
    img->largura = img->altura = 0;
}

int visao_salvar_ppm(const char *path, const VisaoImagem *img)
{
    FILE *f;
    if (!path || !img || !img->rgb)
        return -1;
    f = fopen(path, "wb");
    if (!f)
        return -1;
    fprintf(f, "P6\n%d %d\n255\n", img->largura, img->altura);
    if (fwrite(img->rgb, 1,
               (size_t)img->largura * (size_t)img->altura * 3,
               f) != (size_t)img->largura * (size_t)img->altura * 3) {
        fclose(f);
        return -1;
    }
    return fclose(f) == 0 ? 0 : -1;
}

/* ---------------- extração de características ---------------- */

static double luminancia(const unsigned char *px)
{
    return (0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2]) /
           255.0;
}

typedef struct {
    const char *nome;
    double intensidade;
} Candidata;

static int comparar_candidata(const void *a, const void *b)
{
    double d = ((const Candidata *)b)->intensidade -
               ((const Candidata *)a)->intensidade;
    return d > 0.0 ? 1 : d < 0.0 ? -1 : 0;
}

int visao_extrair(const VisaoImagem *img, VmFeature *out, int max,
                  double *saliencia_out)
{
    int w, h, x, y, passo, n = 0, i;
    double soma_r = 0, soma_g = 0, soma_b = 0, soma_y = 0;
    double soma_y2 = 0, soma_sat = 0, amostras = 0;
    double cima = 0, baixo = 0, esquerda = 0, direita = 0;
    double n_cima = 0, n_baixo = 0, n_esq = 0, n_dir = 0;
    double bordas = 0, bordas_v = 0, bordas_h = 0, n_grad = 0;
    double r, g, b, y_medio, contraste, sat, razao;
    Candidata cand[32];
    int n_cand = 0;

    if (!img || !img->rgb || !out || max <= 0)
        return 0;
    w = img->largura;
    h = img->altura;
    /* Amostragem para as estatísticas em imagem grande (RAM/
     * tempo do telefone); o gradiente usa vizinhos reais. */
    passo = 1;
    while ((w / passo) * (h / passo) > 262144)
        passo++;

    for (y = 0; y < h; y += passo) {
        for (x = 0; x < w; x += passo) {
            const unsigned char *px =
                img->rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            double lum = luminancia(px);
            int mx = px[0] > px[1]
                         ? (px[0] > px[2] ? px[0] : px[2])
                         : (px[1] > px[2] ? px[1] : px[2]);
            int mn = px[0] < px[1]
                         ? (px[0] < px[2] ? px[0] : px[2])
                         : (px[1] < px[2] ? px[1] : px[2]);
            soma_r += px[0] / 255.0;
            soma_g += px[1] / 255.0;
            soma_b += px[2] / 255.0;
            soma_y += lum;
            soma_y2 += lum * lum;
            soma_sat += mx > 0 ? (double)(mx - mn) / (double)mx
                               : 0.0;
            amostras++;
            if (y < h / 2) { cima += lum; n_cima++; }
            else           { baixo += lum; n_baixo++; }
            if (x < w / 2) { esquerda += lum; n_esq++; }
            else           { direita += lum; n_dir++; }
        }
    }
    /* Gradiente (diferença para a direita e para baixo). */
    for (y = 0; y < h - 1; y += passo) {
        for (x = 0; x < w - 1; x += passo) {
            const unsigned char *px =
                img->rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            double gx = fabs(luminancia(px + 3) - luminancia(px));
            double gy = fabs(luminancia(px + (size_t)w * 3) -
                             luminancia(px));
            if (gx + gy > 0.25)
                bordas++;
            if (gx > 0.25 && gx >= gy)
                bordas_v++;   /* aresta vertical: muda em x */
            if (gy > 0.25 && gy > gx)
                bordas_h++;   /* aresta horizontal: muda em y */
            n_grad++;
        }
    }

    r = soma_r / amostras;
    g = soma_g / amostras;
    b = soma_b / amostras;
    y_medio = soma_y / amostras;
    contraste = clamp01(2.0 * sqrt(soma_y2 / amostras -
                                   y_medio * y_medio > 0.0
                                       ? soma_y2 / amostras -
                                             y_medio * y_medio
                                       : 0.0));
    sat = soma_sat / amostras;
    bordas = n_grad > 0 ? clamp01(bordas / n_grad * 6.0) : 0.0;
    bordas_v = n_grad > 0 ? clamp01(bordas_v / n_grad * 6.0) : 0.0;
    bordas_h = n_grad > 0 ? clamp01(bordas_h / n_grad * 6.0) : 0.0;
    razao = h > 0 ? (double)w / (double)h : 1.0;

#define ADICIONA(nome_, valor_) do { \
        cand[n_cand].nome = (nome_); \
        cand[n_cand].intensidade = clamp01(valor_); \
        n_cand++; \
    } while (0)
    ADICIONA("claro", y_medio);
    ADICIONA("escuro", 1.0 - y_medio);
    ADICIONA("contraste", contraste);
    ADICIONA("vermelho", (r - (g > b ? g : b)) * 1.5);
    ADICIONA("verde", (g - (r > b ? r : b)) * 1.5);
    ADICIONA("azul", (b - (r > g ? r : g)) * 1.5);
    ADICIONA("amarelo", ((r < g ? r : g) - b) * 1.5);
    ADICIONA("ciano", ((g < b ? g : b) - r) * 1.5);
    ADICIONA("magenta", ((r < b ? r : b) - g) * 1.5);
    ADICIONA("cinza", 1.0 - sat);
    ADICIONA("bordas", bordas);
    ADICIONA("borda-vertical", bordas_v);
    ADICIONA("borda-horizontal", bordas_h);
    ADICIONA("liso", 1.0 - bordas * 2.0);
    if (n_cima > 0)
        ADICIONA("claro-cima", cima / n_cima);
    if (n_baixo > 0)
        ADICIONA("claro-baixo", baixo / n_baixo);
    if (n_esq > 0)
        ADICIONA("claro-esquerda", esquerda / n_esq);
    if (n_dir > 0)
        ADICIONA("claro-direita", direita / n_dir);
    if (razao > 1.1)
        ADICIONA("largo", razao - 1.0);
    else if (razao < 0.9)
        ADICIONA("alto", 1.0 / razao - 1.0);
    else
        ADICIONA("quadrado", 0.8);
#undef ADICIONA

    qsort(cand, (size_t)n_cand, sizeof(cand[0]),
          comparar_candidata);
    for (i = 0; i < n_cand && n < max; i++) {
        if (cand[i].intensidade <= VISAO_LIMIAR)
            continue;
        memset(&out[n], 0, sizeof(out[n]));
        snprintf(out[n].nome, VM_NOME_MAX, "%s", cand[i].nome);
        out[n].intensidade = cand[i].intensidade;
        n++;
    }
    if (saliencia_out)
        *saliencia_out = clamp01(0.30 + 0.45 * contraste +
                                 0.25 * bordas + 0.20 * sat);
    return n;
}

/* ---------------- processo cliente ---------------- */

static void visao_uso(void)
{
    printf("Uso: abr visao [host] <porta> [--nome N] "
           "[--saliencia X] [--segurar] <imagem.ppm|pgm> [...]\n");
    printf("     abr visao [host] <porta> --fluxo <pasta> "
           "[--intervalo-ms N] [--limiar X] [--max-quadros N] "
           "[--uma-vez]\n");
    printf("  pluga na porta VISAO do cerebro em host:porta "
           "(padrao host 127.0.0.1) e manda caracteristicas "
           "classicas + movimento entre quadros. No fluxo, "
           "observa a pasta e so manda quadro com mudanca "
           "acima do limiar (padrao 0.01).\n");
}

/* Manda um sinal esperando a fronteira do tick (a cirurgia vale
 * no próximo tick: sinal imediato pode voltar -1). */
static int visao_mandar(VmCliente *cli, const VmFeature *feats,
                        int n, double saliencia)
{
    int r = -1, tentativas;
    for (tentativas = 0; tentativas < 100 && r == -1;
         tentativas++) {
        r = vmc_sinal(cli, feats, (size_t)n, saliencia);
        if (r == -1)
            usleep(20000);
    }
    return r;
}

static void visao_imprimir(const char *rotulo,
                           const VisaoImagem *img,
                           const VmFeature *feats, int n,
                           double saliencia)
{
    int k;
    printf("visao: %s (%dx%d) ->", rotulo, img->largura,
           img->altura);
    for (k = 0; k < n; k++)
        printf(" %s:%.2f", feats[k].nome, feats[k].intensidade);
    printf(" (saliencia %.2f)\n", saliencia);
    fflush(stdout);
}

/* --- fluxo: pasta de quadros --- */

#define VISAO_FLUXO_MAX_NOMES 4096

typedef struct {
    char (*nomes)[256];
    size_t n, cap;
} NomesVistos;

static int nomes_contem(const NomesVistos *v, const char *nome)
{
    size_t i;
    for (i = 0; i < v->n; i++)
        if (strcmp(v->nomes[i], nome) == 0)
            return 1;
    return 0;
}

static int nomes_adicionar(NomesVistos *v, const char *nome)
{
    if (v->n >= VISAO_FLUXO_MAX_NOMES)
        return -1;
    if (v->n == v->cap) {
        size_t nova = v->cap ? v->cap * 2 : 64;
        char (*tmp)[256] = (char (*)[256])realloc(
            v->nomes, nova * sizeof(*tmp));
        if (!tmp)
            return -1;
        v->nomes = tmp;
        v->cap = nova;
    }
    if (visao_fluxo_copiar_nome(v->nomes[v->n],
                                sizeof(v->nomes[v->n]), nome) != 0)
        return -1;
    v->n++;
    return 0;
}

static int tem_extensao_quadro(const char *nome)
{
    size_t n = strlen(nome);
    if (n < 5)
        return 0;
    return strcmp(nome + n - 4, ".ppm") == 0 ||
           strcmp(nome + n - 4, ".pgm") == 0 ||
           strcmp(nome + n - 4, ".PPM") == 0 ||
           strcmp(nome + n - 4, ".PGM") == 0;
}

static int comparar_nome(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

/* Lista os quadros novos da pasta (ordenados por nome: a captura
 * nomeia com contador/data, então nome = ordem no tempo).
 * Preenche `caminhos` com até `max` caminhos completos e marca
 * os nomes como vistos. Retorna quantos, ou -1 (pasta ilegível). */
static int fluxo_quadros_novos(const char *pasta,
                               NomesVistos *vistos,
                               char (*caminhos)[512], int max)
{
    DIR *d = opendir(pasta);
    struct dirent *e;
    static char nomes[512][256];
    int n_nomes = 0, n = 0, i;
    if (!d)
        return -1;
    while ((e = readdir(d)) != NULL && n_nomes < 512) {
        if (!tem_extensao_quadro(e->d_name))
            continue;
        if (nomes_contem(vistos, e->d_name))
            continue;
        if (visao_fluxo_copiar_nome(nomes[n_nomes],
                                    sizeof(nomes[n_nomes]),
                                    e->d_name) != 0)
            continue;
        n_nomes++;
    }
    closedir(d);
    qsort(nomes, (size_t)n_nomes, 256, comparar_nome);
    for (i = 0; i < n_nomes && n < max; i++) {
        struct stat st;
        if (visao_fluxo_montar_caminho(caminhos[n],
                                       sizeof(caminhos[n]),
                                       pasta, nomes[i]) != 0)
            return -1;
        /* Arquivo ainda sendo escrito (tamanho 0 ou mudando):
         * espera a próxima varredura, sem marcar como visto. */
        if (stat(caminhos[n], &st) != 0 || st.st_size < 16)
            continue;
        if (nomes_adicionar(vistos, nomes[i]) != 0)
            break;
        n++;
    }
    return n;
}

int visao_executar(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    const char *nome = "visao-classica";
    const char *fluxo_pasta = NULL;
    double saliencia_fixa = -1.0;
    double limiar = VISAO_MOV_LIMIAR_PADRAO;
    int segurar = 0, uma_vez = 0, porta = 0, i, id;
    int intervalo_ms = 500, max_quadros = 0;
    int enviadas = 0, puladas = 0;
    VmCliente cli;
    VmManifesto m;
    VisaoImagem anterior;
    int tem_anterior = 0;

    memset(&anterior, 0, sizeof(anterior));
    for (i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--nome") == 0 && i + 1 < argc) {
            nome = argv[++i];
        } else if (strcmp(argv[i], "--saliencia") == 0 &&
                   i + 1 < argc) {
            saliencia_fixa = strtod(argv[++i], NULL);
        } else if (strcmp(argv[i], "--segurar") == 0) {
            segurar = 1;
        } else if (strcmp(argv[i], "--fluxo") == 0 &&
                   i + 1 < argc) {
            fluxo_pasta = argv[++i];
        } else if (strcmp(argv[i], "--intervalo-ms") == 0 &&
                   i + 1 < argc) {
            intervalo_ms = atoi(argv[++i]);
            if (intervalo_ms < 10)
                intervalo_ms = 10;
        } else if (strcmp(argv[i], "--limiar") == 0 &&
                   i + 1 < argc) {
            limiar = strtod(argv[++i], NULL);
            if (limiar < 0.0)
                limiar = 0.0;
            if (limiar > 1.0)
                limiar = 1.0;
        } else if (strcmp(argv[i], "--max-quadros") == 0 &&
                   i + 1 < argc) {
            max_quadros = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--uma-vez") == 0) {
            uma_vez = 1;
        } else if (porta == 0) {
            char *fim;
            long p = strtol(argv[i], &fim, 10);
            if (*fim == '\0' && p >= 1 && p <= 65535) {
                porta = (int)p;
            } else {
                host = argv[i];
            }
        } else {
            break; /* daqui em diante são imagens */
        }
    }
    if (porta == 0 || (!fluxo_pasta && i >= argc)) {
        visao_uso();
        return 1;
    }
    if (vmc_conectar(&cli, host, porta) != 0) {
        printf("visao: nao consegui conectar em %s:%d\n", host,
               porta);
        return 1;
    }
    memset(&m, 0, sizeof(m));
    m.nome = nome;
    m.versao = "0.2";
    m.porta = VM_VISAO;
    m.esquema = VM_ESQUEMA;
    m.orcamento.sinais_por_tick = 4;
    m.orcamento.features_por_sinal = VM_MAX_FEATURES_SINAL;
    m.orcamento.ms_por_tick = 20;
    m.caracteristicas = visao_caracteristicas;
    m.n_caracteristicas = visao_n_caracteristicas;
    id = vmc_plugar(&cli, &m);
    if (id <= 0) {
        printf("visao: o cerebro recusou o plugar (erro %d)\n", id);
        vmc_fechar(&cli);
        return 1;
    }
    printf("visao: plugada na porta VISAO (id %d) em %s:%d\n", id,
           host, porta);
    fflush(stdout);

    if (fluxo_pasta) {
        NomesVistos vistos;
        memset(&vistos, 0, sizeof(vistos));
        printf("visao: observando quadros em '%s' (intervalo "
               "%d ms, limiar de mudanca %.3f%s)\n",
               fluxo_pasta, intervalo_ms, limiar,
               uma_vez ? ", uma varredura" : "");
        fflush(stdout);
        for (;;) {
            static char caminhos[64][512];
            int n_novos = fluxo_quadros_novos(
                fluxo_pasta, &vistos, caminhos, 64);
            int k;
            if (n_novos < 0) {
                printf("visao: nao consegui ler a pasta '%s'\n",
                       fluxo_pasta);
                free(vistos.nomes);
                vmc_fechar(&cli);
                return 1;
            }
            for (k = 0; k < n_novos; k++) {
                VisaoImagem img;
                VmFeature feats[VM_MAX_FEATURES_SINAL];
                VisaoMovimento mov;
                double saliencia = 0.0;
                int n, r;
                if (visao_carregar(caminhos[k], &img) != 0) {
                    printf("visao: quadro ilegivel, pulando: %s\n",
                           caminhos[k]);
                    continue;
                }
                if (tem_anterior &&
                    visao_movimento(&anterior, &img, &mov) == 0 &&
                    !visao_movimento_vale_sinal(&mov, limiar)) {
                    /* Anti-inundação: quadro repetido não vira
                     * sinal e NÃO atualiza a referência, para
                     * mudança lenta acumular até passar. */
                    puladas++;
                    printf("visao: %s sem mudanca suficiente "
                           "(movimento %.4f <= limiar %.3f), "
                           "pulado\n",
                           caminhos[k], mov.movimento, limiar);
                    fflush(stdout);
                    visao_liberar(&img);
                    continue;
                }
                n = visao_extrair(&img, feats,
                                  VM_MAX_FEATURES_SINAL,
                                  &saliencia);
                if (tem_anterior &&
                    visao_movimento(&anterior, &img, &mov) == 0) {
                    n = visao_movimento_features(
                        &mov, feats, n, VM_MAX_FEATURES_SINAL);
                    if (mov.movimento > saliencia)
                        saliencia = mov.movimento;
                    if (saliencia > 1.0)
                        saliencia = 1.0;
                }
                if (saliencia_fixa >= 0.0)
                    saliencia = saliencia_fixa;
                visao_imprimir(caminhos[k], &img, feats, n,
                               saliencia);
                r = visao_mandar(&cli, feats, n, saliencia);
                if (r != 0) {
                    printf("visao: sinal recusado (erro %d)\n", r);
                    visao_liberar(&img);
                    free(vistos.nomes);
                    vmc_fechar(&cli);
                    return 1;
                }
                enviadas++;
                visao_liberar(&anterior);
                anterior = img;
                tem_anterior = 1;
                if (max_quadros > 0 && enviadas >= max_quadros)
                    goto fim_fluxo;
            }
            if (uma_vez)
                break;
            usleep((useconds_t)intervalo_ms * 1000);
        }
    fim_fluxo:
        free(vistos.nomes);
        printf("visao: fluxo encerrado: %d quadro(s) enviado(s), "
               "%d pulado(s) pelo limiar\n",
               enviadas, puladas);
    } else {
        for (; i < argc; i++) {
            VisaoImagem img;
            VmFeature feats[VM_MAX_FEATURES_SINAL];
            double saliencia = 0.0;
            int n, r;
            if (visao_carregar(argv[i], &img) != 0) {
                printf("visao: nao consegui ler '%s' (PPM/PGM)\n",
                       argv[i]);
                continue;
            }
            n = visao_extrair(&img, feats, VM_MAX_FEATURES_SINAL,
                              &saliencia);
            if (tem_anterior) {
                VisaoMovimento mov;
                if (visao_movimento(&anterior, &img, &mov) == 0) {
                    n = visao_movimento_features(
                        &mov, feats, n, VM_MAX_FEATURES_SINAL);
                    if (mov.movimento > saliencia)
                        saliencia = mov.movimento > 1.0
                                        ? 1.0 : mov.movimento;
                }
            }
            if (saliencia_fixa >= 0.0)
                saliencia = saliencia_fixa;
            visao_imprimir(argv[i], &img, feats, n, saliencia);
            r = visao_mandar(&cli, feats, n, saliencia);
            if (r != 0) {
                printf("visao: sinal recusado (erro %d)\n", r);
                visao_liberar(&img);
                visao_liberar(&anterior);
                vmc_fechar(&cli);
                return 1;
            }
            enviadas++;
            visao_liberar(&anterior);
            anterior = img;
            tem_anterior = 1;
        }
    }
    visao_liberar(&anterior);
    if (segurar) {
        printf("visao: segurando a conexao (mate o processo "
               "para testar o isolamento)\n");
        fflush(stdout);
        for (;;)
            sleep(60);
    }
    vmc_desplugar(&cli);
    vmc_fechar(&cli);
    printf("visao: %d imagem(ns) enviada(s), desplugada\n",
           enviadas);
    return enviadas > 0 ? 0 : 1;
}

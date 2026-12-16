/* ABR — Assistente Bioinspirado Reativo
 * tests/teste_modelo_imaginacao.c — teste standalone da frente
 * imaginação+sonho (NÃO entra no Makefile/teste_unidade; compila
 * sozinho, sem tocar nos testes existentes):
 *
 *   cc -std=c11 -Wall -Wextra -O2 -I. -o /tmp/teste_imaginacao \
 *      tests/teste_modelo_imaginacao.c \
 *      cognition/modelo_imaginacao.c visao/visao.c \
 *      visao/movimento.c -lm
 *   /tmp/teste_imaginacao imaginacao.bin [pasta-exemplos]
 *
 * Mede: honestidade (conceito desconhecido, checkpoint ausente/
 * corrompido), reconhecimento cor/forma das grades geradas por
 * métrica própria E pelo órgão clássico de visão (visao_extrair),
 * sonho x pesadelo (diferença medida), palavra formada no fim do
 * sonho e aprendizado com o sonho (perda antes/depois).
 * Os stubs vmc_* abaixo existem só porque visao.c traz o processo
 * cliente junto; o teste usa apenas visao_extrair (clássica).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cognition/modelo_imaginacao.h"
#include "visao/visao.h"
#include "vm/cliente.h"

/* stubs do transporte (não usados neste teste) */
int vmc_conectar(VmCliente *cli, const char *host, int porta)
{ (void)cli; (void)host; (void)porta; return -10; }
void vmc_fechar(VmCliente *cli) { (void)cli; }
int vmc_plugar(VmCliente *cli, const VmManifesto *m)
{ (void)cli; (void)m; return -1; }
int vmc_sinal(VmCliente *cli, const VmFeature *f, size_t n, double s)
{ (void)cli; (void)f; (void)n; (void)s; return -1; }
int vmc_desplugar(VmCliente *cli) { (void)cli; return -1; }

static int checagens = 0, falhas = 0;
#define CHECA(cond, ...) do { \
        checagens++; \
        if (!(cond)) { \
            falhas++; \
            printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

static double fracao_cores(const uint8_t *grade, const int *cores, int n)
{
    int i, j, conta = 0;
    for (i = 0; i < IMAG_CELULAS; i++)
        for (j = 0; j < n; j++)
            if (grade[i] == cores[j])
                conta++;
    return (double)conta / IMAG_CELULAS;
}

/* intensidade de uma característica clássica na grade ampliada */
static double visao_feature(const uint8_t *grade, const char *nome)
{
    VisaoImagem img;
    VmFeature feats[32];
    int escala = 8, x, y, sx, sy, n, i;
    double valor = 0.0;
    img.largura = IMAG_GRADE * escala;
    img.altura = IMAG_GRADE * escala;
    img.rgb = (unsigned char *)malloc((size_t)img.largura *
                                      img.altura * 3);
    if (!img.rgb)
        return -1.0;
    for (y = 0; y < IMAG_GRADE; y++)
        for (x = 0; x < IMAG_GRADE; x++) {
            const uint8_t *rgb =
                imag_paleta_rgb[grade[y * IMAG_GRADE + x]];
            for (sy = 0; sy < escala; sy++)
                for (sx = 0; sx < escala; sx++) {
                    unsigned char *p = img.rgb +
                        ((size_t)(y * escala + sy) * img.largura +
                         (x * escala + sx)) * 3;
                    p[0] = rgb[0]; p[1] = rgb[1]; p[2] = rgb[2];
                }
        }
    n = visao_extrair(&img, feats, 32, NULL);
    for (i = 0; i < n; i++)
        if (strcmp(feats[i].nome, nome) == 0)
            valor = feats[i].intensidade;
    free(img.rgb);
    return valor;
}

static void salvar_exemplo(const char *pasta, const char *nome,
                           const uint8_t *grade)
{
    char caminho[512];
    if (!pasta)
        return;
    snprintf(caminho, sizeof(caminho), "%s/%s.ppm", pasta, nome);
    imaginacao_escrever_ppm(caminho, grade, 16);
    snprintf(caminho, sizeof(caminho), "%s/%s.txt", pasta, nome);
    imaginacao_escrever_ascii(caminho, grade);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "imaginacao.bin";
    const char *exemplos = argc > 2 ? argv[2] : NULL;
    ModeloImaginacao m;
    uint8_t grade[IMAG_CELULAS], grade2[IMAG_CELULAS];
    int ids[IMAG_CONCEITOS_N], desc = 0, n, i;

    /* --- honestidade e parsing --- */
    n = imaginacao_parse_conceitos("imagina um gato na janela à noite",
                                   ids, IMAG_CONCEITOS_N, &desc);
    CHECA(n == 3, "parse gato/janela/noite achou %d", n);
    n = imaginacao_parse_conceitos("árvore e coração", ids,
                                   IMAG_CONCEITOS_N, &desc);
    CHECA(n == 2, "parse com acento achou %d", n);
    n = imaginacao_parse_conceitos("um dragao roxo voando", ids,
                                   IMAG_CONCEITOS_N, &desc);
    CHECA(n == 0 && desc >= 1,
          "conceito desconhecido: n=%d desc=%d", n, desc);
    {
        ModeloImaginacao vazio;
        CHECA(imaginacao_carregar(&vazio, "/tmp/nao-existe-imag.bin")
                  == 1,
              "checkpoint ausente devia ser 1 (desligado honesto)");
        FILE *f = fopen("/tmp/imag-corrompido.bin", "wb");
        if (f) {
            fputs("lixo lixo lixo", f);
            fclose(f);
        }
        CHECA(imaginacao_carregar(&vazio, "/tmp/imag-corrompido.bin")
                  == -1,
              "checkpoint corrompido devia ser -1");
        CHECA(imaginacao_gerar(&vazio, "gato", 0.0, 1, grade) == -1,
              "sem modelo, gerar devia recusar");
    }

    /* --- checkpoint treinado --- */
    CHECA(imaginacao_carregar(&m, path) == 0,
          "nao carregou %s (treinou antes?)", path);
    if (!m.carregado) {
        printf("sem checkpoint: %d checagens, %d falhas\n",
               checagens, falhas);
        return 1;
    }
    printf("checkpoint: %zu pesos, %u cenas de treino, perda teste "
           "%.4f, acerto-celula teste %.1f%%\n",
           m.n_pesos, m.cenas_treino, m.perda_teste,
           m.acerto_teste * 100.0);
    CHECA(imaginacao_gerar(&m, "um dragao roxo", 0.0, 1, grade) == -2,
          "conceito fora do vocabulario devia ser honesto (-2)");

    /* determinismo greedy + amostragem válida */
    CHECA(imaginacao_gerar(&m, "gato janela noite", 0.0, 7, grade) == 0,
          "gerar gato janela noite");
    CHECA(imaginacao_gerar(&m, "gato janela noite", 0.0, 99, grade2)
              == 0 &&
          memcmp(grade, grade2, IMAG_CELULAS) == 0,
          "greedy devia ser deterministico");
    CHECA(imaginacao_gerar(&m, "sol dia", 0.8, 42, grade2) == 0,
          "gerar com temperatura");

    /* --- reconhecimento cor/forma (métrica própria) --- */
    {
        static const struct {
            const char *texto;
            int cores[4];
            int n_cores;
            double minimo;
            const char *nome_exemplo;
        } sondas[] = {
            {"gato janela noite", {0, 11, 1, 0}, 3, 0.45,
             "imaginacao-gato-janela-noite"},
            {"sol dia", {6, 7, 0, 0}, 2, 0.03, "imaginacao-sol-dia"},
            {"lua noite estrela", {1, 6, 0, 0}, 2, 0.40,
             "imaginacao-lua-noite-estrela"},
            {"casa arvore dia", {8, 14, 5, 4}, 4, 0.15,
             "imaginacao-casa-arvore-dia"},
            {"mar peixe", {2, 3, 7, 0}, 3, 0.25,
             "imaginacao-mar-peixe"},
            {"flor dia", {9, 6, 0, 0}, 2, 0.04, "imaginacao-flor-dia"},
            {"coracao noite", {8, 0, 0, 0}, 1, 0.05,
             "imaginacao-coracao-noite"},
            {"montanha sol", {12, 13, 0, 0}, 2, 0.12,
             "imaginacao-montanha-sol"},
            {"chuva dia", {12, 3, 0, 0}, 2, 0.08,
             "imaginacao-chuva-dia"},
            {"fogo noite", {8, 7, 6, 0}, 3, 0.04,
             "imaginacao-fogo-noite"},
            {"arvore dia", {5, 4, 11, 0}, 3, 0.15,
             "imaginacao-arvore-dia"},
            {"gato dia", {7, 0, 0, 0}, 1, 0.04, "imaginacao-gato-dia"},
        };
        int ok = 0, total = (int)(sizeof(sondas) / sizeof(sondas[0]));
        for (i = 0; i < total; i++) {
            ImagAnalise an;
            double frac;
            imaginacao_gerar(&m, sondas[i].texto, 0.0, 1, grade);
            imaginacao_analisar(grade, &an);
            frac = fracao_cores(grade, sondas[i].cores,
                                sondas[i].n_cores);
            printf("sonda %-22s fracao-esperada %5.1f%% (min %.0f%%) "
                   "dominante %s bordas %.2f %s\n",
                   sondas[i].texto, frac * 100, sondas[i].minimo * 100,
                   imag_paleta_nomes[an.dominante[0]], an.bordas,
                   frac >= sondas[i].minimo ? "OK" : "FALHOU");
            if (frac >= sondas[i].minimo)
                ok++;
            salvar_exemplo(exemplos, sondas[i].nome_exemplo, grade);
        }
        printf("reconhecimento (metrica propria): %d/%d\n", ok, total);
        CHECA(ok >= total - 1, "reconhecimento %d/%d", ok, total);
    }

    /* --- reconhecimento pela visão clássica (órgão existente) ---
     * Limite honesto medido: as características clássicas são de
     * cor MÉDIA global — o céu azul-claro apaga o amarelo do sol
     * na média (amarelo=0.00 com sol presente na grade). O que a
     * visão clássica reconhece bem aqui é brilho/cor dominante e
     * forma (bordas); a cor local quem mede é a métrica própria
     * acima. Cobrar dela o que ela mede, sem maquiagem. */
    {
        double escuro_noite, claro_noite, claro_dia, azul_mar,
            bordas_casa, bordas_noite, liso_noite;
        imaginacao_gerar(&m, "lua noite estrela", 0.0, 1, grade);
        escuro_noite = visao_feature(grade, "escuro");
        claro_noite = visao_feature(grade, "claro");
        bordas_noite = visao_feature(grade, "bordas");
        liso_noite = visao_feature(grade, "liso");
        imaginacao_gerar(&m, "sol dia", 0.0, 1, grade);
        claro_dia = visao_feature(grade, "claro");
        imaginacao_gerar(&m, "mar peixe", 0.0, 1, grade);
        azul_mar = visao_feature(grade, "azul");
        imaginacao_gerar(&m, "casa arvore dia", 0.0, 1, grade);
        bordas_casa = visao_feature(grade, "bordas");
        printf("visao classica: noite escuro=%.2f claro=%.2f "
               "bordas=%.2f liso=%.2f | dia claro=%.2f | mar "
               "azul=%.2f | casa bordas=%.2f\n",
               escuro_noite, claro_noite, bordas_noite, liso_noite,
               claro_dia, azul_mar, bordas_casa);
        CHECA(escuro_noite > claro_noite,
              "visao: noite devia ser mais escura que clara");
        CHECA(claro_dia > claro_noite,
              "visao: dia devia ser mais claro que noite");
        CHECA(azul_mar > 0.05, "visao: mar sem azul (%.2f)", azul_mar);
        CHECA(bordas_casa > bordas_noite,
              "visao: casa devia ter mais bordas que noite lisa");
    }

    /* --- sonho x pesadelo (mesmos fragmentos, valência oposta) --- */
    {
        ImagFragmento bom[3] = {
            {"gato na janela a noite", 0.7, 0.9},
            {"lua e estrela no ceu", 0.6, 0.6},
            {"casa com arvore de dia", 0.5, 0.4},
        };
        ImagFragmento ruim[3] = {
            {"gato na janela a noite", -0.8, 0.9},
            {"fogo e chuva na montanha", -0.7, 0.7},
            {"mar de noite sem lua", -0.6, 0.5},
        };
        ImagSonho sonho, pesadelo;
        double perda_antes = 0.0, perda_depois = 0.0;
        int cor_letra[1] = {6};
        double frac_letra;
        CHECA(imaginacao_sonhar(&m, bom, 3, 8, 20261216, &sonho) == 0,
              "sonhar fragmentos bons");
        CHECA(imaginacao_sonhar(&m, ruim, 3, 8, 20261216, &pesadelo)
                  == 0,
              "sonhar fragmentos ruins");
        printf("sonho:    pesadelo=%d valencia %+.2f luminancia %.3f "
               "escura %.3f vermelha %.3f mudanca %.3f deformacao "
               "%.2f palavra '%s'\n",
               sonho.pesadelo, sonho.valencia_media,
               sonho.luminancia_media, sonho.fracao_escura,
               sonho.fracao_vermelha, sonho.mudanca_media,
               sonho.deformacao, sonho.palavra_final);
        printf("pesadelo: pesadelo=%d valencia %+.2f luminancia %.3f "
               "escura %.3f vermelha %.3f mudanca %.3f deformacao "
               "%.2f palavra '%s'\n",
               pesadelo.pesadelo, pesadelo.valencia_media,
               pesadelo.luminancia_media, pesadelo.fracao_escura,
               pesadelo.fracao_vermelha, pesadelo.mudanca_media,
               pesadelo.deformacao, pesadelo.palavra_final);
        printf("resumo sonho: %s\n", sonho.resumo);
        printf("resumo pesadelo: %s\n", pesadelo.resumo);
        printf("aprendizado: %s\n", sonho.aprendizado);
        CHECA(sonho.pesadelo == 0 && pesadelo.pesadelo == 1,
              "valencia negativa devia virar pesadelo");
        CHECA(pesadelo.luminancia_media < sonho.luminancia_media,
              "pesadelo devia ser mais escuro (%.3f x %.3f)",
              pesadelo.luminancia_media, sonho.luminancia_media);
        CHECA(pesadelo.fracao_escura > sonho.fracao_escura,
              "pesadelo devia ter mais fracao escura");
        CHECA(pesadelo.deformacao > sonho.deformacao,
              "pesadelo devia deformar mais");
        CHECA(sonho.mudanca_media > 0.01,
              "quadros do sonho deviam mudar (animacao)");
        frac_letra = fracao_cores(
            sonho.quadros[sonho.n_quadros - 1], cor_letra, 1);
        CHECA(frac_letra > 0.02,
              "quadro final devia formar a palavra (amarelo %.3f)",
              frac_letra);
        CHECA(strcmp(sonho.palavra_final, "gato") == 0,
              "palavra do sonho devia ser o conceito principal");
        /* sem memória vivida conhecida: honesto, não inventa */
        {
            ImagFragmento vazio[1] = {{"dragao roxo voando", -0.5, 0.9}};
            ImagSonho nada;
            CHECA(imaginacao_sonhar(&m, vazio, 1, 8, 1, &nada) == -2,
                  "sonho sem fragmento conhecido devia ser honesto");
        }
        salvar_exemplo(exemplos, "sonho-quadro-inicial",
                       sonho.quadros[0]);
        salvar_exemplo(exemplos, "sonho-quadro-meio",
                       sonho.quadros[sonho.n_quadros / 2]);
        salvar_exemplo(exemplos, "sonho-quadro-final-palavra",
                       sonho.quadros[sonho.n_quadros - 1]);
        salvar_exemplo(exemplos, "pesadelo-quadro-inicial",
                       pesadelo.quadros[0]);
        salvar_exemplo(exemplos, "pesadelo-quadro-meio",
                       pesadelo.quadros[pesadelo.n_quadros / 2]);
        salvar_exemplo(exemplos, "pesadelo-quadro-final-palavra",
                       pesadelo.quadros[pesadelo.n_quadros - 1]);
        if (exemplos) {
            char caminho[512];
            FILE *f;
            snprintf(caminho, sizeof(caminho), "%s/sonho-resumo.txt",
                     exemplos);
            f = fopen(caminho, "w");
            if (f) {
                fprintf(f, "SONHO\n%s\n%s\n\nPESADELO\n%s\n%s\n",
                        sonho.resumo, sonho.aprendizado,
                        pesadelo.resumo, pesadelo.aprendizado);
                fclose(f);
            }
        }
        /* aprende com o sonho: perda cai, imaginação não quebra */
        CHECA(imaginacao_sonho_aprender(&m, &sonho, &perda_antes,
                                        &perda_depois) == 0,
              "aprender com o sonho");
        printf("aprendizado do sonho: perda %.4f -> %.4f\n",
               perda_antes, perda_depois);
        CHECA(perda_depois < perda_antes,
              "perda devia cair ao consolidar o sonho");
        imaginacao_gerar(&m, "gato dia", 0.0, 1, grade);
        {
            int laranja[1] = {7};
            CHECA(fracao_cores(grade, laranja, 1) >= 0.02,
                  "depois de aprender o sonho, gato sumiu");
        }
    }

    /* --- salvar/carregar roundtrip (cópia, nunca o original) --- */
    CHECA(imaginacao_salvar(&m, "/tmp/imag-roundtrip.bin") == 0,
          "salvar roundtrip");
    {
        ModeloImaginacao m2;
        CHECA(imaginacao_carregar(&m2, "/tmp/imag-roundtrip.bin") == 0,
              "carregar roundtrip");
        imaginacao_gerar(&m, "casa arvore dia", 0.0, 1, grade);
        imaginacao_gerar(&m2, "casa arvore dia", 0.0, 1, grade2);
        CHECA(memcmp(grade, grade2, IMAG_CELULAS) == 0,
              "roundtrip devia gerar igual");
        imaginacao_liberar(&m2);
    }

    imaginacao_liberar(&m);
    printf("teste_modelo_imaginacao: %d checagens, %d falhas\n",
           checagens, falhas);
    return falhas ? 1 : 0;
}

/* ABR — Assistente Bioinspirado Reativo
 * visao/tags.c — Ciclo de acerto de tags (ver visao/tags.h).
 *
 * Dataset em arquivos .tags.txt + imagens PPM/PGM na pasta;
 * ensino por co-ocorrência na VM; prova com visão sozinha;
 * correção adaptativa por erro (só imagem errada é corrigida,
 * imagem dominada não é reensinada); incorporação de dataset
 * novo com dedup por hash. Sem modelo externo: o próprio ABR
 * é o modelo, as tags são do vocabulário clássico do órgão.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "visao/tags.h"
#include "visao/movimento.h"

/* ---------------- utilidades ---------------- */

static int juntar_caminho(char *out, size_t out_size,
                          const char *pasta, const char *nome)
{
    int n = snprintf(out, out_size, "%s/%s", pasta, nome);
    return (n > 0 && (size_t)n < out_size) ? 0 : -1;
}

/* mkdir -p simples (componente a componente). */
static int criar_pasta(const char *pasta)
{
    char buf[512];
    size_t i, n;
    if (!pasta || !*pasta || strlen(pasta) >= sizeof(buf))
        return -1;
    snprintf(buf, sizeof(buf), "%s", pasta);
    n = strlen(buf);
    for (i = 1; i <= n; i++) {
        if (buf[i] == '/' || buf[i] == '\0') {
            char guarda = buf[i];
            buf[i] = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST)
                return -1;
            buf[i] = guarda;
        }
    }
    return 0;
}

static int termina_com(const char *nome, const char *sufixo)
{
    size_t n = strlen(nome), s = strlen(sufixo);
    return n > s && strcmp(nome + n - s, sufixo) == 0;
}

static int cmp_nome(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

/* FNV-1a 64 sobre os bytes de um arquivo (continua um hash). */
static uint64_t hash_arquivo(uint64_t h, const char *path)
{
    FILE *f = fopen(path, "rb");
    unsigned char buf[4096];
    size_t lido;
    if (!f) {
        /* Arquivo ausente entra pelo nome: hash muda quando o
         * arquivo aparecer, e o manifesto é reincorporado. */
        const unsigned char *p = (const unsigned char *)path;
        while (*p) {
            h ^= *p++;
            h *= 1099511628211ULL;
        }
        return h;
    }
    while ((lido = fread(buf, 1, sizeof(buf), f)) > 0) {
        size_t i;
        for (i = 0; i < lido; i++) {
            h ^= buf[i];
            h *= 1099511628211ULL;
        }
    }
    fclose(f);
    return h;
}

/* ---------------- dataset inicial gerado ---------------- */

typedef struct {
    const char *nome;         /* base do arquivo, sem extensão */
    const char *tags;         /* gabarito (espaço separa) */
    int movimento;            /* 1 = par antes>depois */
} CenaTags;

/* Gabarito derivado das propriedades conhecidas da cena (o que
 * o órgão clássico calcula dela): cor dominante, brilho,
 * contraste, borda/orientação, metade clara, movimento. */
static const CenaTags cenas[] = {
    { "vermelho",           "vermelho escuro liso",            0 },
    { "verde",              "verde claro liso",                0 },
    { "azul",               "azul escuro liso",                0 },
    { "amarelo",            "amarelo claro liso",              0 },
    { "branco",             "claro cinza liso",                0 },
    { "preto",              "escuro cinza liso",               0 },
    { "xadrez",             "bordas contraste cinza",          0 },
    { "listras-verticais",  "borda-vertical contraste bordas", 0 },
    { "listras-horizontais","borda-horizontal contraste bordas",0 },
    { "claro-direita",      "claro-direita contraste cinza",   0 },
    { "claro-esquerda",     "claro-esquerda contraste cinza",  0 },
    { "claro-cima",         "claro-cima contraste cinza",      0 },
    { "claro-baixo",        "claro-baixo contraste cinza",     0 },
    { "movimento-direita",  "movimento movimento-direita apareceu", 1 },
    { "movimento-esquerda", "movimento movimento-esquerda apareceu",1 },
    { "movimento-baixo",    "movimento movimento-baixo apareceu",   1 },
    { "movimento-cima",     "movimento movimento-cima apareceu",    1 },
};
#define N_CENAS (sizeof(cenas) / sizeof(cenas[0]))

static int nova_imagem(VisaoImagem *img, int w, int h)
{
    img->largura = w;
    img->altura = h;
    img->rgb = (unsigned char *)malloc((size_t)w * (size_t)h * 3);
    return img->rgb ? 0 : -1;
}

static void por_pixel(VisaoImagem *img, int x, int y,
                      int r, int g, int b)
{
    unsigned char *px =
        img->rgb + ((size_t)y * (size_t)img->largura + (size_t)x) * 3;
    px[0] = (unsigned char)r;
    px[1] = (unsigned char)g;
    px[2] = (unsigned char)b;
}

static void preencher(VisaoImagem *img, int r, int g, int b)
{
    int x, y;
    for (y = 0; y < img->altura; y++)
        for (x = 0; x < img->largura; x++)
            por_pixel(img, x, y, r, g, b);
}

/* Cena estática; `var` = variação de teste (outro tom, tamanho
 * ou posição — nunca idêntica à de treino). */
static int gerar_cena_estatica(const char *nome, int var,
                               VisaoImagem *img)
{
    int x, y;
    if (strcmp(nome, "vermelho") == 0) {
        if (nova_imagem(img, var ? 48 : 64, var ? 48 : 64) != 0)
            return -1;
        if (var) preencher(img, 190, 45, 35);
        else     preencher(img, 215, 30, 30);
    } else if (strcmp(nome, "verde") == 0) {
        if (nova_imagem(img, var ? 56 : 64, var ? 40 : 64) != 0)
            return -1;
        if (var) preencher(img, 35, 180, 55);
        else     preencher(img, 30, 200, 60);
    } else if (strcmp(nome, "azul") == 0) {
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        if (var) preencher(img, 40, 70, 205);
        else     preencher(img, 30, 60, 220);
    } else if (strcmp(nome, "amarelo") == 0) {
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        if (var) preencher(img, 225, 195, 45);
        else     preencher(img, 235, 215, 35);
    } else if (strcmp(nome, "branco") == 0) {
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        if (var) preencher(img, 238, 238, 232);
        else     preencher(img, 250, 250, 250);
    } else if (strcmp(nome, "preto") == 0) {
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        if (var) preencher(img, 18, 18, 22);
        else     preencher(img, 5, 5, 5);
    } else if (strcmp(nome, "xadrez") == 0) {
        int celula = var ? 10 : 8;
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        for (y = 0; y < 64; y++)
            for (x = 0; x < 64; x++) {
                int claro = ((x / celula) + (y / celula)) % 2;
                int v = claro ? 240 : 15;
                por_pixel(img, x, y, v, v, v);
            }
    } else if (strcmp(nome, "listras-verticais") == 0) {
        int faixa = var ? 7 : 8;
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        for (y = 0; y < 64; y++)
            for (x = 0; x < 64; x++) {
                int v = (x / faixa) % 2 ? 240 : 15;
                por_pixel(img, x, y, v, v, v);
            }
    } else if (strcmp(nome, "listras-horizontais") == 0) {
        int faixa = var ? 9 : 8;
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        for (y = 0; y < 64; y++)
            for (x = 0; x < 64; x++) {
                int v = (y / faixa) % 2 ? 240 : 15;
                por_pixel(img, x, y, v, v, v);
            }
    } else if (strcmp(nome, "claro-direita") == 0 ||
               strcmp(nome, "claro-esquerda") == 0 ||
               strcmp(nome, "claro-cima") == 0 ||
               strcmp(nome, "claro-baixo") == 0) {
        int corte;
        if (nova_imagem(img, 64, 64) != 0)
            return -1;
        if (strcmp(nome, "claro-direita") == 0)
            corte = var ? 36 : 32;
        else if (strcmp(nome, "claro-esquerda") == 0)
            corte = var ? 28 : 32;
        else if (strcmp(nome, "claro-cima") == 0)
            corte = var ? 36 : 32;
        else
            corte = var ? 28 : 32;
        for (y = 0; y < 64; y++)
            for (x = 0; x < 64; x++) {
                int claro;
                if (strcmp(nome, "claro-direita") == 0)
                    claro = x >= corte;
                else if (strcmp(nome, "claro-esquerda") == 0)
                    claro = x < corte;
                else if (strcmp(nome, "claro-cima") == 0)
                    claro = y < corte;
                else
                    claro = y >= corte;
                int v = claro ? 245 : 10;
                por_pixel(img, x, y, v, v, v);
            }
    } else {
        return -1;
    }
    return 0;
}

/* Quadro de movimento: quadrado claro andando sobre fundo
 * escuro; `depois` desloca na direção da cena. */
static int gerar_quadro_movimento(const char *nome, int var,
                                  int depois, VisaoImagem *img)
{
    int lado = var ? 18 : 20;
    int x0 = 22, y0 = 22, x, y;
    if (strcmp(nome, "movimento-direita") == 0) {
        x0 = depois ? (var ? 30 : 28) : 8;
        y0 = var && depois ? 20 : 22;
    } else if (strcmp(nome, "movimento-esquerda") == 0) {
        x0 = depois ? (var ? 14 : 16) : 36;
        y0 = var && depois ? 20 : 22;
    } else if (strcmp(nome, "movimento-baixo") == 0) {
        y0 = depois ? (var ? 30 : 28) : 8;
        x0 = var && depois ? 20 : 22;
    } else if (strcmp(nome, "movimento-cima") == 0) {
        y0 = depois ? (var ? 14 : 16) : 36;
        x0 = var && depois ? 20 : 22;
    } else {
        return -1;
    }
    if (nova_imagem(img, 64, 64) != 0)
        return -1;
    preencher(img, 10, 10, 10);
    for (y = y0; y < y0 + lado && y < 64; y++)
        for (x = x0; x < x0 + lado && x < 64; x++)
            por_pixel(img, x, y, 245, 245, 245);
    return 0;
}

static int salvar_cena(const char *pasta, const CenaTags *cena,
                       int var)
{
    VisaoImagem img;
    char nome[256], caminho[768];
    int r;
    if (!cena->movimento) {
        snprintf(nome, sizeof(nome), "%s%s.ppm", cena->nome,
                 var ? "-var" : "");
        if (gerar_cena_estatica(cena->nome, var, &img) != 0)
            return -1;
        r = juntar_caminho(caminho, sizeof(caminho), pasta, nome);
        if (r == 0)
            r = visao_salvar_ppm(caminho, &img);
        visao_liberar(&img);
        return r;
    }
    {
        int depois;
        for (depois = 0; depois < 2; depois++) {
            snprintf(nome, sizeof(nome), "%s%s-%s.ppm", cena->nome,
                     var ? "-var" : "",
                     depois ? "depois" : "antes");
            if (gerar_quadro_movimento(cena->nome, var, depois,
                                       &img) != 0)
                return -1;
            r = juntar_caminho(caminho, sizeof(caminho), pasta,
                               nome);
            if (r == 0)
                r = visao_salvar_ppm(caminho, &img);
            visao_liberar(&img);
            if (r != 0)
                return r;
        }
    }
    return 0;
}

static int escrever_manifesto(const char *pasta, const char *arquivo,
                              int var)
{
    char caminho[768];
    FILE *f;
    size_t i;
    if (juntar_caminho(caminho, sizeof(caminho), pasta,
                       arquivo) != 0)
        return -1;
    f = fopen(caminho, "w");
    if (!f)
        return -1;
    fprintf(f, "# Dataset de tags do ABR — %s\n",
            var ? "teste (variações)" : "treino");
    fprintf(f, "# Formato: conjunto imagem.ppm tag1 tag2 ...\n");
    fprintf(f, "# Movimento: conjunto antes.ppm>depois.ppm "
               "tag1 tag2 ...\n");
    fprintf(f, "# Edite à vontade: o ciclo lê só destes "
               "arquivos.\n");
    for (i = 0; i < N_CENAS; i++) {
        const CenaTags *c = &cenas[i];
        if (c->movimento)
            fprintf(f, "%s %s%s-antes.ppm>%s%s-depois.ppm %s\n",
                    var ? "teste" : "treino", c->nome,
                    var ? "-var" : "", c->nome,
                    var ? "-var" : "", c->tags);
        else
            fprintf(f, "%s %s%s.ppm %s\n",
                    var ? "teste" : "treino", c->nome,
                    var ? "-var" : "", c->tags);
    }
    return fclose(f) == 0 ? 0 : -1;
}

static int escrever_readme_dataset(const char *pasta)
{
    char caminho[768];
    FILE *f;
    if (juntar_caminho(caminho, sizeof(caminho), pasta,
                       "README.md") != 0)
        return -1;
    f = fopen(caminho, "w");
    if (!f)
        return -1;
    fprintf(f,
        "# Dataset de tags do ABR\n\n"
        "Cada manifesto `*.tags.txt` desta pasta liga imagem a\n"
        "tags certas, uma por linha:\n\n"
        "    treino vermelho.ppm vermelho escuro liso\n"
        "    teste  vermelho-var.ppm vermelho escuro liso\n"
        "    treino antes.ppm>depois.ppm movimento "
        "movimento-direita\n\n"
        "- `treino` ensina; `teste` só mede (variação não\n"
        "  idêntica: outro tom, tamanho ou posição).\n"
        "- Imagens são PPM/PGM nesta mesma pasta (caminho\n"
        "  relativo). O par `antes>depois` é para movimento.\n"
        "- Tags são palavras sem espaço do vocabulário clássico\n"
        "  do órgão de visão (cor, claro/escuro, contraste,\n"
        "  bordas, borda-vertical/horizontal, claro-direita\n"
        "  etc., movimento e direção) — ou palavra nova sua:\n"
        "  o cérebro aprende a associação do mesmo jeito.\n"
        "- Linha começando com `#` é comentário.\n\n"
        "## Ensinar tag nova (adaptativo)\n\n"
        "1. Ponha as imagens PPM/PGM nesta pasta.\n"
        "2. Crie um arquivo novo, ex. `minhas.tags.txt`, com as\n"
        "   linhas `treino ...` (e `teste ...` se quiser medir).\n"
        "3. Rode `./abr tags-treinar` — só o manifesto novo (ou\n"
        "   editado) é incorporado, por dedup de hash; o que já\n"
        "   foi incorporado não retreina.\n"
        "4. Confira com `./abr tags-provar`.\n\n"
        "O ensino é adaptativo: imagem que ele erra volta nas\n"
        "rodadas de correção; a que ele domina não é reensinada.\n"
        "Limite honesto: tag clássica não é reconhecer objeto;\n"
        "foto de câmera (luz/ruído) acerta menos que imagem\n"
        "gerada.\n");
    return fclose(f) == 0 ? 0 : -1;
}

int tags_dataset_gerar_inicial(const char *pasta)
{
    DIR *d;
    struct dirent *ent;
    size_t i;
    int var;
    if (!pasta || !*pasta)
        return -1;
    if (criar_pasta(pasta) != 0)
        return -1;
    d = opendir(pasta);
    if (!d)
        return -1;
    while ((ent = readdir(d)) != NULL) {
        if (termina_com(ent->d_name, ".tags.txt")) {
            closedir(d);
            return 1; /* já tem dataset: nunca sobrescreve */
        }
    }
    closedir(d);
    for (var = 0; var < 2; var++)
        for (i = 0; i < N_CENAS; i++)
            if (salvar_cena(pasta, &cenas[i], var) != 0)
                return -1;
    if (escrever_manifesto(pasta, "treino.tags.txt", 0) != 0 ||
        escrever_manifesto(pasta, "teste.tags.txt", 1) != 0 ||
        escrever_readme_dataset(pasta) != 0)
        return -1;
    return 0;
}

/* ---------------- leitura do dataset ---------------- */

static int ler_manifesto(TagsDataset *ds, int idx_manifesto,
                         const char *nome_arquivo)
{
    char caminho[768], linha[1024];
    FILE *f;
    uint64_t h = 1469598103934665603ULL;
    int antes = ds->n;
    if (juntar_caminho(caminho, sizeof(caminho), ds->pasta,
                       nome_arquivo) != 0)
        return -1;
    f = fopen(caminho, "r");
    if (!f)
        return -1;
    while (fgets(linha, sizeof(linha), f) != NULL) {
        char *save = NULL, *tok;
        TagsExemplo *ex;
        /* Remove comentário e quebra de linha. */
        char *hash = strchr(linha, '#');
        if (hash)
            *hash = '\0';
        tok = strtok_r(linha, " \t\r\n", &save);
        if (!tok)
            continue;
        if (ds->n >= TAGS_MAX_EXEMPLOS) {
            ds->linhas_invalidas++;
            continue;
        }
        ex = &ds->exemplos[ds->n];
        memset(ex, 0, sizeof(*ex));
        ex->manifesto = idx_manifesto;
        if (strcmp(tok, "treino") == 0)
            ex->conjunto = TAGS_TREINO;
        else if (strcmp(tok, "teste") == 0)
            ex->conjunto = TAGS_TESTE;
        else {
            ds->linhas_invalidas++;
            continue;
        }
        tok = strtok_r(NULL, " \t\r\n", &save);
        if (!tok || strlen(tok) >= sizeof(ex->imagem) * 2) {
            ds->linhas_invalidas++;
            continue;
        }
        {
            char *seta = strchr(tok, '>');
            if (seta) {
                *seta = '\0';
                if (strlen(tok) >= sizeof(ex->imagem) ||
                    strlen(seta + 1) >= sizeof(ex->imagem2) ||
                    !*tok || !*(seta + 1)) {
                    ds->linhas_invalidas++;
                    continue;
                }
                snprintf(ex->imagem, sizeof(ex->imagem), "%s", tok);
                snprintf(ex->imagem2, sizeof(ex->imagem2), "%s",
                         seta + 1);
            } else {
                if (strlen(tok) >= sizeof(ex->imagem)) {
                    ds->linhas_invalidas++;
                    continue;
                }
                snprintf(ex->imagem, sizeof(ex->imagem), "%s", tok);
            }
        }
        while ((tok = strtok_r(NULL, " \t\r\n", &save)) != NULL) {
            if (ex->n_tags >= TAGS_MAX_TAGS ||
                strlen(tok) >= VM_NOME_MAX) {
                ds->linhas_invalidas++;
                ex->n_tags = 0;
                break;
            }
            snprintf(ex->tags[ex->n_tags], VM_NOME_MAX, "%s", tok);
            ex->n_tags++;
        }
        if (ex->n_tags == 0) {
            ds->linhas_invalidas++;
            continue;
        }
        ds->n++;
    }
    fclose(f);
    /* Hash do manifesto + imagens referenciadas: editar a
     * imagem (mesmo sem tocar no .txt) também reincorpora. */
    h = hash_arquivo(h, caminho);
    {
        int i;
        for (i = antes; i < ds->n; i++) {
            char img[768];
            if (juntar_caminho(img, sizeof(img), ds->pasta,
                               ds->exemplos[i].imagem) == 0)
                h = hash_arquivo(h, img);
            if (ds->exemplos[i].imagem2[0] &&
                juntar_caminho(img, sizeof(img), ds->pasta,
                               ds->exemplos[i].imagem2) == 0)
                h = hash_arquivo(h, img);
        }
    }
    ds->manifestos[idx_manifesto].hash = h;
    ds->manifestos[idx_manifesto].n_exemplos = ds->n - antes;
    return 0;
}

int tags_dataset_carregar(const char *pasta, TagsDataset *ds)
{
    DIR *d;
    struct dirent *ent;
    char nomes[TAGS_MAX_MANIFESTOS][128];
    int n_nomes = 0, i;
    if (!pasta || !*pasta || !ds ||
        strlen(pasta) >= sizeof(ds->pasta))
        return -1;
    memset(ds, 0, sizeof(*ds));
    snprintf(ds->pasta, sizeof(ds->pasta), "%s", pasta);
    d = opendir(pasta);
    if (!d)
        return -1;
    while ((ent = readdir(d)) != NULL) {
        if (!termina_com(ent->d_name, ".tags.txt"))
            continue;
        if (strlen(ent->d_name) >= sizeof(nomes[0]) ||
            n_nomes >= TAGS_MAX_MANIFESTOS)
            continue;
        snprintf(nomes[n_nomes], sizeof(nomes[0]), "%s",
                 ent->d_name);
        n_nomes++;
    }
    closedir(d);
    qsort(nomes, (size_t)n_nomes, sizeof(nomes[0]), cmp_nome);
    for (i = 0; i < n_nomes; i++) {
        int idx = ds->n_manifestos;
        memcpy(ds->manifestos[idx].nome, nomes[i],
               sizeof(ds->manifestos[idx].nome));
        if (ler_manifesto(ds, idx, nomes[i]) == 0)
            ds->n_manifestos++;
    }
    return 0;
}

/* ---------------- plugins do ciclo ---------------- */

static int plugar_ou_replugar(Vm *vm, const char *nome, int porta,
                              const char *const *declaradas,
                              size_t n_declaradas)
{
    int i;
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        VmPlugin *p = &vm->plugins[i];
        if (!p->usado || p->porta != porta ||
            strcmp(p->nome, nome) != 0)
            continue;
        if (p->estado == VM_PLUGIN_QUARENTENA)
            vm_reabrir(vm, p->id);
        if (p->estado == VM_PLUGIN_DESPLUGADO &&
            vm_replugar(vm, p->id) != 0)
            return -1;
        return p->id;
    }
    {
        VmManifesto m;
        memset(&m, 0, sizeof(m));
        m.nome = nome;
        m.versao = "1.0";
        m.porta = porta;
        m.esquema = VM_ESQUEMA;
        m.orcamento.sinais_por_tick = 4;
        m.orcamento.features_por_sinal = VM_MAX_FEATURES_SINAL;
        m.caracteristicas = declaradas;
        m.n_caracteristicas = n_declaradas;
        return vm_plugar(vm, &m);
    }
}

int tags_plugar(Vm *vm, int *visao_id, int *lingua_id)
{
    int v, l;
    if (!vm || !visao_id || !lingua_id)
        return -1;
    v = plugar_ou_replugar(vm, "visao-tags", VM_VISAO,
                           visao_caracteristicas,
                           visao_n_caracteristicas);
    l = plugar_ou_replugar(vm, "linguagem-tags", VM_LINGUAGEM,
                           NULL, 0);
    if (v < 0 || l < 0)
        return -1;
    /* Cirurgia vale na fronteira do tick: um tick ativa os
     * dois plugins para ensino/prova poderem mandar sinal. */
    vm_tick(vm, NULL);
    *visao_id = v;
    *lingua_id = l;
    return 0;
}

/* ---------------- características / ensino / prova ---------------- */

int tags_caracteristicas(const TagsDataset *ds,
                         const TagsExemplo *ex,
                         VmFeature *out, int max,
                         double *saliencia_out)
{
    char caminho[768];
    VisaoImagem img, img2;
    VmFeature todas[VM_MAX_FEATURES_SINAL];
    double saliencia = 0.5;
    int n, i, m = 0;
    if (!ds || !ex || !out || max <= 0)
        return -1;
    if (ex->imagem2[0]) {
        /* Movimento: clássicas do quadro "depois" + mudança
         * antes->depois (mesmo espírito do fluxo da fase 4). */
        VisaoMovimento mov;
        if (juntar_caminho(caminho, sizeof(caminho), ds->pasta,
                           ex->imagem) != 0 ||
            visao_carregar(caminho, &img) != 0)
            return -1;
        if (juntar_caminho(caminho, sizeof(caminho), ds->pasta,
                           ex->imagem2) != 0 ||
            visao_carregar(caminho, &img2) != 0) {
            visao_liberar(&img);
            return -1;
        }
        n = visao_extrair(&img2, todas, VM_MAX_FEATURES_SINAL,
                          &saliencia);
        if (visao_movimento(&img, &img2, &mov) == 0)
            n = visao_movimento_features(&mov, todas, n,
                                         VM_MAX_FEATURES_SINAL);
        visao_liberar(&img);
        visao_liberar(&img2);
    } else {
        if (juntar_caminho(caminho, sizeof(caminho), ds->pasta,
                           ex->imagem) != 0 ||
            visao_carregar(caminho, &img) != 0)
            return -1;
        n = visao_extrair(&img, todas, VM_MAX_FEATURES_SINAL,
                          &saliencia);
        visao_liberar(&img);
    }
    for (i = 0; i < n && m < max; i++) {
        if (todas[i].intensidade < TAGS_LIMIAR_FEATURE)
            continue; /* característica fraca é ruído aqui */
        out[m++] = todas[i];
    }
    if (saliencia_out)
        *saliencia_out = saliencia;
    return m;
}

int tags_ensinar(Vm *vm, int visao_id, int lingua_id,
                 const TagsDataset *ds, TagsExemplo *ex)
{
    VmFeature feats[VM_MAX_FEATURES_SINAL];
    VmFeature palavras[TAGS_MAX_TAGS];
    double saliencia = 0.5;
    int n, i;
    if (!vm || !ds || !ex)
        return -1;
    n = tags_caracteristicas(ds, ex, feats,
                             VM_MAX_FEATURES_SINAL, &saliencia);
    if (n < 0)
        return -1;
    memset(palavras, 0, sizeof(palavras));
    for (i = 0; i < ex->n_tags; i++) {
        snprintf(palavras[i].nome, VM_NOME_MAX, "%s", ex->tags[i]);
        palavras[i].intensidade = 1.0;
    }
    if (vm_enviar(vm, visao_id, feats, (size_t)n, saliencia) != 0 ||
        vm_enviar(vm, lingua_id, palavras, (size_t)ex->n_tags,
                  0.5) != 0)
        return -1;
    vm_tick(vm, NULL);
    ex->vezes_ensinado++;
    return 0;
}

/* Prova interna: devolve também as características presentes
 * (a correção precisa saber quem votou). */
static int prova_interna(Vm *vm, int visao_id,
                         const TagsDataset *ds,
                         const TagsExemplo *ex,
                         VmFeature *feats_out, int *n_feats_out,
                         TagsRecordada *out, int max)
{
    VmFeature feats[VM_MAX_FEATURES_SINAL];
    double saliencia = 0.5;
    int n, i, n_rec = 0;
    n = tags_caracteristicas(ds, ex, feats,
                             VM_MAX_FEATURES_SINAL, &saliencia);
    if (n < 0)
        return -1;
    if (vm_enviar(vm, visao_id, feats, (size_t)n, saliencia) != 0)
        return -1;
    vm_tick(vm, NULL); /* visão sozinha: nenhuma palavra entra */
    for (i = 0; i < n; i++) {
        char nomes[TAGS_MAX_RECORDADAS][VM_NOME_MAX];
        double pesos[TAGS_MAX_RECORDADAS];
        int k, j;
        k = vm_recordar(vm, feats[i].nome, nomes, pesos,
                        TAGS_MAX_RECORDADAS);
        for (j = 0; j < k; j++) {
            int t;
            double voto = feats[i].intensidade * pesos[j];
            if (voto <= 0.0)
                continue;
            for (t = 0; t < n_rec; t++)
                if (strcmp(out[t].nome, nomes[j]) == 0)
                    break;
            if (t == n_rec) {
                if (n_rec >= max)
                    continue;
                memcpy(out[n_rec].nome, nomes[j], VM_NOME_MAX);
                out[n_rec].nota = 0.0;
                n_rec++;
            }
            out[t].nota += voto;
        }
    }
    /* Ordena por nota (desempate pelo nome: determinístico). */
    for (i = 0; i < n_rec; i++) {
        int j, melhor = i;
        for (j = i + 1; j < n_rec; j++) {
            if (out[j].nota > out[melhor].nota ||
                (out[j].nota == out[melhor].nota &&
                 strcmp(out[j].nome, out[melhor].nome) < 0))
                melhor = j;
        }
        if (melhor != i) {
            TagsRecordada tmp = out[i];
            out[i] = out[melhor];
            out[melhor] = tmp;
        }
    }
    if (feats_out && n_feats_out) {
        memcpy(feats_out, feats, sizeof(VmFeature) * (size_t)n);
        *n_feats_out = n;
    }
    return n_rec;
}

int tags_recordar(Vm *vm, int visao_id, const TagsDataset *ds,
                  const TagsExemplo *ex, TagsRecordada *out,
                  int max)
{
    if (!vm || !ds || !ex || !out || max <= 0)
        return -1;
    return prova_interna(vm, visao_id, ds, ex, NULL, NULL,
                         out, max);
}

static int tag_no_gabarito(const TagsExemplo *ex, const char *tag)
{
    int i;
    for (i = 0; i < ex->n_tags; i++)
        if (strcmp(ex->tags[i], tag) == 0)
            return 1;
    return 0;
}

int tags_avaliar(Vm *vm, int visao_id, const TagsDataset *ds,
                 int conjunto, int manifesto_filtro,
                 TagsMetricas *out)
{
    int i, top1_acertos = 0;
    if (!vm || !ds || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < ds->n; i++) {
        const TagsExemplo *ex = &ds->exemplos[i];
        TagsRecordada rec[TAGS_MAX_RECORDADAS];
        int n_rec, j, t;
        if (ex->conjunto != conjunto)
            continue;
        if (manifesto_filtro >= 0 &&
            ex->manifesto != manifesto_filtro)
            continue;
        n_rec = tags_recordar(vm, visao_id, ds, ex, rec,
                              TAGS_MAX_RECORDADAS);
        if (n_rec < 0)
            return -1;
        out->imagens++;
        if (n_rec > 0 && tag_no_gabarito(ex, rec[0].nome))
            top1_acertos++;
        for (j = 0; j < n_rec; j++) {
            if (rec[j].nota < TAGS_LIMIAR_RECALL)
                continue;
            if (tag_no_gabarito(ex, rec[j].nome))
                out->tp++;
            else
                out->fp++;
        }
        for (t = 0; t < ex->n_tags; t++) {
            int achou = 0;
            for (j = 0; j < n_rec; j++)
                if (rec[j].nota >= TAGS_LIMIAR_RECALL &&
                    strcmp(rec[j].nome, ex->tags[t]) == 0)
                    achou = 1;
            if (!achou)
                out->fn++;
        }
    }
    out->precisao = (out->tp + out->fp) > 0
        ? (double)out->tp / (double)(out->tp + out->fp) : 0.0;
    out->revocacao = (out->tp + out->fn) > 0
        ? (double)out->tp / (double)(out->tp + out->fn) : 0.0;
    out->top1 = out->imagens > 0
        ? (double)top1_acertos / (double)out->imagens : 0.0;
    out->f1 = (out->precisao + out->revocacao) > 0.0
        ? 2.0 * out->precisao * out->revocacao /
              (out->precisao + out->revocacao)
        : 0.0;
    return 0;
}

int tags_corrigir_rodada(Vm *vm, int visao_id, TagsDataset *ds,
                         int manifesto_filtro)
{
    int i, total_erros = 0;
    if (!vm || !ds)
        return -1;
    for (i = 0; i < ds->n; i++) {
        TagsExemplo *ex = &ds->exemplos[i];
        VmFeature feats[VM_MAX_FEATURES_SINAL];
        TagsRecordada rec[TAGS_MAX_RECORDADAS];
        int n_feats = 0, n_rec, j, t, erros = 0;
        if (ex->conjunto != TAGS_TREINO)
            continue;
        if (manifesto_filtro >= 0 &&
            ex->manifesto != manifesto_filtro)
            continue;
        n_rec = prova_interna(vm, visao_id, ds, ex, feats,
                              &n_feats, rec,
                              TAGS_MAX_RECORDADAS);
        if (n_rec < 0)
            return -1;
        /* Tag errada recordada: enfraquece quem votou nela. */
        for (j = 0; j < n_rec; j++) {
            if (rec[j].nota < TAGS_LIMIAR_RECALL ||
                tag_no_gabarito(ex, rec[j].nome))
                continue;
            erros++;
            for (t = 0; t < n_feats; t++)
                vm_ajustar_associacao(vm, VM_VISAO, feats[t].nome,
                                      rec[j].nome,
                                      -TAGS_CORRECAO_LR *
                                          feats[t].intensidade);
        }
        /* Tag certa esquecida: reforça as características
         * presentes em direção a ela. */
        for (t = 0; t < ex->n_tags; t++) {
            int achou = 0;
            for (j = 0; j < n_rec; j++)
                if (rec[j].nota >= TAGS_LIMIAR_RECALL &&
                    strcmp(rec[j].nome, ex->tags[t]) == 0)
                    achou = 1;
            if (achou)
                continue;
            erros++;
            for (j = 0; j < n_feats; j++)
                vm_ajustar_associacao(vm, VM_VISAO, feats[j].nome,
                                      ex->tags[t],
                                      TAGS_CORRECAO_LR *
                                          feats[j].intensidade);
        }
        ex->erros_ultima_prova = erros;
        if (erros > 0)
            ex->correcoes++;
        total_erros += erros;
    }
    /* Correção marca dopamina/saliência: erro de previsão é o
     * sinal de "presta atenção" dos neuromoduladores. */
    if (total_erros > 0 && vm->ch)
        ch_observar_turno(vm->ch, 0.5, 0.5, 1, 0);
    return total_erros;
}

int tags_treinar_adaptativo(Vm *vm, int visao_id, int lingua_id,
                            TagsDataset *ds, int manifesto_filtro,
                            int repeticoes_ensino,
                            int rodadas_max,
                            TagsMetricas *curva_treino,
                            TagsMetricas *curva_teste,
                            int curva_max,
                            TagsTreinoResultado *res)
{
    TagsMetricas m_treino, m_teste;
    VmAssociacao *melhor_assoc = NULL;
    int pontos = 0, r, sem_melhora = 0, i;
    if (!vm || !ds || rodadas_max < 0 ||
        repeticoes_ensino < 1)
        return -1;
    if (res)
        memset(res, 0, sizeof(*res));
    melhor_assoc = (VmAssociacao *)malloc(sizeof(vm->assoc));
    if (!melhor_assoc)
        return -1;

#define REGISTRA_CURVA() do { \
        if (curva_treino && pontos < curva_max) \
            curva_treino[pontos] = m_treino; \
        if (curva_teste && pontos < curva_max) \
            curva_teste[pontos] = m_teste; \
        pontos++; \
    } while (0)

    /* Ponto 0: antes de qualquer ensino. */
    if (tags_avaliar(vm, visao_id, ds, TAGS_TREINO,
                     -1, &m_treino) != 0 ||
        tags_avaliar(vm, visao_id, ds, TAGS_TESTE, -1,
                     &m_teste) != 0) {
        free(melhor_assoc);
        return -1;
    }
    REGISTRA_CURVA();

    /* Ensino: cada imagem de treino do manifesto filtrado com
     * as tags, `repeticoes_ensino` apresentações. O antigo já
     * incorporado não é reensinado — ele só volta pela
     * correção adaptativa se o novo o quebrar (replay). */
    for (i = 0; i < ds->n; i++) {
        TagsExemplo *ex = &ds->exemplos[i];
        if (ex->conjunto != TAGS_TREINO)
            continue;
        if (manifesto_filtro >= 0 &&
            ex->manifesto != manifesto_filtro)
            continue;
        {
            int rep, repeticoes = repeticoes_ensino;
            for (rep = 0; rep < repeticoes; rep++) {
                if (tags_ensinar(vm, visao_id, lingua_id, ds,
                                 ex) != 0) {
                    free(melhor_assoc);
                    return -1;
                }
                if (res)
                    res->ensinos_total++;
            }
        }
    }
    if (tags_avaliar(vm, visao_id, ds, TAGS_TREINO,
                     -1, &m_treino) != 0 ||
        tags_avaliar(vm, visao_id, ds, TAGS_TESTE, -1,
                     &m_teste) != 0) {
        free(melhor_assoc);
        return -1;
    }
    REGISTRA_CURVA();
    memcpy(melhor_assoc, vm->assoc, sizeof(vm->assoc));
    if (res) {
        res->melhor_f1_treino = m_treino.f1;
        res->rodada_melhor = pontos - 1;
    }

    /* Rodadas de correção adaptativa: só imagem errada mexe, e
     * a prova é sobre TODO o treino da pasta (replay): aprender
     * dataset novo sem esquecer o antigo — se o novo quebrar
     * uma imagem velha, ela volta a ser corrigida. Parada e
     * melhor ponto pelo F1 de TREINO; o teste é só medido
     * (nunca decide), para não vazar gabarito. */
    for (r = 1; r <= rodadas_max; r++) {
        int erros = tags_corrigir_rodada(vm, visao_id, ds,
                                         -1);
        if (erros < 0) {
            free(melhor_assoc);
            return -1;
        }
        if (res) {
            res->rodadas_correcao = r;
            res->correcoes_total += erros;
        }
        if (tags_avaliar(vm, visao_id, ds, TAGS_TREINO,
                         -1, &m_treino) != 0 ||
            tags_avaliar(vm, visao_id, ds, TAGS_TESTE, -1,
                         &m_teste) != 0) {
            free(melhor_assoc);
            return -1;
        }
        REGISTRA_CURVA();
        if (res && m_treino.f1 > res->melhor_f1_treino + 1e-9) {
            res->melhor_f1_treino = m_treino.f1;
            res->rodada_melhor = pontos - 1;
            memcpy(melhor_assoc, vm->assoc, sizeof(vm->assoc));
            sem_melhora = 0;
        } else {
            sem_melhora++;
        }
        if (erros == 0 || sem_melhora >= 3)
            break;
    }
#undef REGISTRA_CURVA

    /* Restaura o melhor ponto de treino: correção demais
     * oscila, e o cérebro fica com o melhor estado medido. */
    memcpy(vm->assoc, melhor_assoc, sizeof(vm->assoc));
    free(melhor_assoc);

    if (res) {
        for (i = 0; i < ds->n; i++) {
            TagsExemplo *ex = &ds->exemplos[i];
            TagsRecordada rec[TAGS_MAX_RECORDADAS];
            int n_rec, j, t, erros = 0;
            if (ex->conjunto != TAGS_TREINO)
                continue;
            if (ex->correcoes > 0)
                res->exemplos_corrigidos++;
            n_rec = tags_recordar(vm, visao_id, ds, ex, rec,
                                  TAGS_MAX_RECORDADAS);
            if (n_rec < 0)
                return -1;
            for (j = 0; j < n_rec; j++)
                if (rec[j].nota >= TAGS_LIMIAR_RECALL &&
                    !tag_no_gabarito(ex, rec[j].nome))
                    erros++;
            for (t = 0; t < ex->n_tags; t++) {
                int achou = 0;
                for (j = 0; j < n_rec; j++)
                    if (rec[j].nota >= TAGS_LIMIAR_RECALL &&
                        strcmp(rec[j].nome, ex->tags[t]) == 0)
                        achou = 1;
                if (!achou)
                    erros++;
            }
            ex->erros_ultima_prova = erros;
            if (erros == 0)
                res->exemplos_dominados++;
        }
    }
    return pontos;
}

/* ---------------- dedup de incorporação ---------------- */

int tags_ja_incorporado(const char *path_incorporados,
                        uint64_t hash)
{
    FILE *f;
    char linha[512];
    if (!path_incorporados)
        return 0;
    f = fopen(path_incorporados, "r");
    if (!f)
        return 0;
    while (fgets(linha, sizeof(linha), f) != NULL) {
        unsigned long long h = 0;
        if (sscanf(linha, "%llx", &h) == 1 &&
            (uint64_t)h == hash) {
            fclose(f);
            return 1;
        }
    }
    fclose(f);
    return 0;
}

int tags_marcar_incorporado(const char *path_incorporados,
                            const TagsManifesto *manifesto)
{
    FILE *f;
    if (!path_incorporados || !manifesto)
        return -1;
    if (tags_ja_incorporado(path_incorporados, manifesto->hash))
        return 0;
    f = fopen(path_incorporados, "a");
    if (!f)
        return -1;
    fprintf(f, "%016llx %s %d\n",
            (unsigned long long)manifesto->hash, manifesto->nome,
            manifesto->n_exemplos);
    return fclose(f) == 0 ? 0 : -1;
}

/* ABR — ligação dos quatro modelos pequenos: ver modelos_ligacao.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cognition/modelos_ligacao.h"

int modelos_env_ligado(void)
{
    const char *v = getenv("ABR_MODELOS");
    if (!v || !*v)
        return 1;
    if (strcmp(v, "0") == 0 || strcmp(v, "off") == 0 ||
        strcmp(v, "sem") == 0 || strcmp(v, "nao") == 0 ||
        strcmp(v, "não") == 0)
        return 0;
    return 1; /* 1/on/com/sim e qualquer outro: ligado */
}

/* Candidatos para um .bin, em ordem: pasta do modelo, cwd,
 * pasta extra. Devolve quantos caminhos distintos montou. */
static int candidatos(const char *model_path, const char *pasta_extra,
                      const char *nome, char caminhos[][512], int max)
{
    int n = 0, i;
    const char *barra = model_path ? strrchr(model_path, '/') : NULL;
    if (barra && n < max) {
        size_t pasta_len = (size_t)(barra - model_path);
        if (pasta_len == 0)
            snprintf(caminhos[n], 512, "/%s", nome);
        else
            snprintf(caminhos[n], 512, "%.*s/%s",
                     (int)pasta_len, model_path, nome);
        n++;
    }
    if (n < max) {
        snprintf(caminhos[n], 512, "%s", nome);
        n++;
    }
    if (pasta_extra && *pasta_extra && n < max) {
        size_t len = strlen(pasta_extra);
        if (len > 0 && pasta_extra[len - 1] == '/')
            snprintf(caminhos[n], 512, "%s%s", pasta_extra, nome);
        else
            snprintf(caminhos[n], 512, "%s/%s", pasta_extra, nome);
        n++;
    }
    /* remove duplicados mantendo a ordem */
    for (i = 0; i < n; i++) {
        int j;
        for (j = i + 1; j < n; j++) {
            if (strcmp(caminhos[i], caminhos[j]) == 0) {
                memmove(caminhos[j], caminhos[j + 1],
                        (size_t)(n - j - 1) * sizeof(caminhos[0]));
                n--;
                j--;
            }
        }
    }
    return n;
}

static int arquivo_existe(const char *caminho)
{
    FILE *f = fopen(caminho, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* Primeiro candidato que existe ("" se nenhum). O primeiro que
 * existe manda: corrompido ali desliga com aviso, em vez de
 * mascarar com uma cópia velha de outra pasta. */
static const char *primeiro_existente(char caminhos[][512], int n,
                                      char *escolhido)
{
    int i;
    escolhido[0] = '\0';
    for (i = 0; i < n; i++) {
        if (arquivo_existe(caminhos[i])) {
            snprintf(escolhido, 512, "%s", caminhos[i]);
            break;
        }
    }
    return escolhido;
}

static int carregar(ModelosPecas *p, const char *model_path,
                    const char *pasta_extra, int silencioso,
                    int respeitar_env)
{
    char caminhos[3][512];
    char escolhido[512];
    int n, ligadas = 0;
    if (!p)
        return 0;
    memset(p, 0, sizeof(*p));
    if (respeitar_env && !modelos_env_ligado()) {
        p->desligado_por_env = 1;
        if (!silencioso)
            printf("modelos pequenos: desligados por ABR_MODELOS=0 "
                   "(pensamento/cálculo/imaginação fora do turno).\n");
        return 0;
    }

    n = candidatos(model_path, pasta_extra, "pensamento.bin",
                   caminhos, 3);
    primeiro_existente(caminhos, n, escolhido);
    if (escolhido[0] &&
        mp_carregar(&p->pensamento, escolhido) == 0) {
        p->pensamento_ligado = 1;
        snprintf(p->pensamento_path, sizeof(p->pensamento_path),
                 "%s", escolhido);
        ligadas++;
    } else if (escolhido[0] && !silencioso) {
        printf("aviso: '%s' corrompido ou incompatível — "
               "pensamento desligado.\n", escolhido);
    }

    n = candidatos(model_path, pasta_extra, "calculo.bin",
                   caminhos, 3);
    primeiro_existente(caminhos, n, escolhido);
    if (escolhido[0]) {
        McErro erro = MC_ERRO_NENHUM;
        p->calculo = mc_carregar(escolhido, &erro);
        if (p->calculo) {
            snprintf(p->calculo_path, sizeof(p->calculo_path),
                     "%s", escolhido);
            ligadas++;
        } else if (!silencioso) {
            printf("aviso: '%s' corrompido ou incompatível — "
                   "cálculo desligado.\n", escolhido);
        }
    }

    n = candidatos(model_path, pasta_extra, "imaginacao.bin",
                   caminhos, 3);
    primeiro_existente(caminhos, n, escolhido);
    if (escolhido[0] &&
        imaginacao_carregar(&p->imaginacao, escolhido) == 0) {
        p->imaginacao_ligado = 1;
        snprintf(p->imaginacao_path, sizeof(p->imaginacao_path),
                 "%s", escolhido);
        ligadas++;
    } else if (escolhido[0] && !silencioso) {
        printf("aviso: '%s' corrompido ou incompatível — "
               "imaginação desligada.\n", escolhido);
    }

    if (!silencioso)
        printf("modelos pequenos no turno: pensamento %s · "
               "cálculo %s · imaginação %s.\n",
               p->pensamento_ligado ? p->pensamento_path
                                    : "desligado (sem pensamento.bin)",
               p->calculo ? p->calculo_path
                          : "desligado (sem calculo.bin)",
               p->imaginacao_ligado ? p->imaginacao_path
                                    : "desligada (sem imaginacao.bin)");
    return ligadas;
}

int modelos_carregar_ex(ModelosPecas *p, const char *model_path,
                        const char *pasta_extra, int silencioso)
{
    return carregar(p, model_path, pasta_extra, silencioso, 1);
}

int modelos_carregar_forcado_ex(ModelosPecas *p,
                                const char *model_path,
                                const char *pasta_extra,
                                int silencioso)
{
    return carregar(p, model_path, pasta_extra, silencioso, 0);
}

int modelos_carregar(ModelosPecas *p, const char *model_path,
                     int silencioso)
{
    return modelos_carregar_ex(p, model_path, NULL, silencioso);
}

void modelos_ligar(ModelosPecas *p, CogEngine *eng)
{
    if (!eng)
        return;
    cog_usar_pensamento(eng,
                        (p && p->pensamento_ligado)
                            ? &p->pensamento : NULL);
    cog_usar_calculo(eng, p ? p->calculo : NULL);
    cog_usar_imaginacao(eng,
                        (p && p->imaginacao_ligado)
                            ? &p->imaginacao : NULL);
}

void modelos_liberar(ModelosPecas *p)
{
    if (!p)
        return;
    if (p->pensamento_ligado)
        mp_liberar(&p->pensamento);
    mc_liberar(p->calculo);
    if (p->imaginacao_ligado)
        imaginacao_liberar(&p->imaginacao);
    memset(p, 0, sizeof(*p));
}

int modelos_grade_ascii(const uint8_t grade[IMAG_CELULAS],
                        char *out, size_t out_size)
{
    static const char simbolos[IMAG_PALETA_N] = {
        ' ', '.', 'b', 'c', 'g', 'G', 'Y', 'O',
        'R', 'p', 'x', 'm', '+', '#', 'a', '-'
    };
    size_t o = 0;
    int x, y;
    if (!grade || !out || out_size == 0)
        return -1;
    for (y = 0; y < IMAG_GRADE; y++) {
        for (x = 0; x < IMAG_GRADE; x++) {
            if (o + 2 > out_size)
                return -1;
            out[o++] = simbolos[grade[y * IMAG_GRADE + x] %
                                IMAG_PALETA_N];
        }
        if (o + 2 > out_size)
            return -1;
        out[o++] = '\n';
    }
    out[o] = '\0';
    return 0;
}

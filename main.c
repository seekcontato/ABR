/* ABR novo — interface mínima. O cérebro está em cerebro.c;
 * aqui só se conversa com ele, alimenta e deixa dormir. */
#define _POSIX_C_SOURCE 200809L
#include "cerebro.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define TETO_PADRAO 5000000u
#define MAX_LINHA 4096
#define MAX_TOK 1024

static Cerebro *abrir(const char *caminho, int *novo) {
    Cerebro *c = cerebro_carregar(caminho);
    *novo = 0;
    if (!c) {
        c = cerebro_novo(TETO_PADRAO, 42);
        *novo = 1;
    }
    return c;
}

static void imprimir_tokens(const uint8_t *tok, int n, int ritmo) {
    for (int i = 0; i < n; i++) {
        fputs(cerebro_token_texto(tok[i]), stdout);
        fflush(stdout);
        if (ritmo) { struct timespec ts = {0, 50000000}; nanosleep(&ts, NULL); }
    }
}

static int contem(const char *texto, const char *trecho) {
    return strstr(texto, trecho) != NULL;
}

static int cmd_conversar(const char *caminho) {
    int novo;
    Cerebro *c = abrir(caminho, &novo);
    CerebroStats st;
    cerebro_stats(c, &st);
    int tty = isatty(STDOUT_FILENO);
    printf("╭───────────────────────────────────────────────\n");
    printf("│  ABR novo · cérebro de neurônios que disparam\n");
    printf("│  %u neurônios · %u sinapses · teto %u%s\n",
           st.neuronios, st.sinapses, st.teto, novo ? " · recém-semeado" : "");
    printf("╰───────────────────────────────────────────────\n");
    printf("comandos: /dormir /sair\n");

    char linha[MAX_LINHA];
    uint8_t fala[MAX_TOK], resp[MAX_TOK], anterior[MAX_TOK];
    int n_anterior = 0, esperando_ensino = 0;
    for (;;) {
        printf("\nvocê › ");
        fflush(stdout);
        if (!fgets(linha, sizeof(linha), stdin)) break;
        linha[strcspn(linha, "\r\n")] = 0;
        if (strcmp(linha, "/sair") == 0) break;
        if (strcmp(linha, "/dormir") == 0) {
            int replay, podadas;
            cerebro_dormir(c, &replay, &podadas);
            printf("  ┌ dormindo\n  ├ replay de %d episódio(s)\n"
                   "  └ %d sinapse(s) fraca(s) podada(s)\n", replay, podadas);
            continue;
        }
        int n_fala = cerebro_codificar(linha, fala, MAX_TOK);
        if (n_fala == 0) continue;

        if (esperando_ensino) {
            /* Ensino por experiência: a explicação vira padrão nos neurônios. */
            cerebro_ensinar(c, anterior, n_anterior, fala, n_fala);
            cerebro_stats(c, &st);
            printf("  ┌ aprendendo com a experiência\n"
                   "  ├ padrão gravado · %u neurônios · %llu nascidos no total\n"
                   "  └\nABR › aprendi, senhor.\n",
                   st.neuronios, (unsigned long long)st.nascidos);
            esperando_ensino = 0;
            continue;
        }
        if ((contem(linha, "não é isso") || contem(linha, "nao e isso") ||
             contem(linha, "errado")) && n_anterior > 0) {
            printf("ABR › não sei, senhor. me ensina?\n");
            esperando_ensino = 1;
            continue;
        }

        PassoInfo resumo;
        int honesto = 0;
        int n_resp = cerebro_gerar_resposta(c, fala, n_fala, resp, MAX_TOK,
                                            &resumo, &honesto);
        printf("  ┌ pensando\n");
        printf("  ├ fileira ativa: %d disparo(s) de associação/memória, %d no total\n",
               resumo.fileira, resumo.disparos);
        if (honesto) {
            printf("  ├ nenhum padrão completou: atividade fraca na saída\n");
            printf("  └\nABR › não sei, senhor. me ensina?\n");
            memcpy(anterior, fala, (size_t)n_fala);
            n_anterior = n_fala;
            esperando_ensino = 1;
        } else {
            printf("  ├ força média da geração: %.2f\n", resumo.prob);
            printf("  └\nABR › ");
            imprimir_tokens(resp, n_resp, tty);
            printf("\n");
            memcpy(anterior, fala, (size_t)n_fala);
            n_anterior = n_fala;
            /* Aprende conversando: uma passagem pelo que acabou de viver.
             * A surpresa da própria rede modula quanto muda. */
            cerebro_treinar_par(c, fala, n_fala, resp, n_resp, 1, NULL);
        }
    }
    if (cerebro_salvar(c, caminho) != 0)
        fprintf(stderr, "aviso: não consegui salvar %s\n", caminho);
    cerebro_liberar(c);
    return 0;
}

typedef struct { uint8_t *tok; int n; } Linha;

static int cmd_treinar(const char *arquivo, int epocas, const char *caminho) {
    FILE *f = fopen(arquivo, "r");
    if (!f) { fprintf(stderr, "não abri %s\n", arquivo); return 1; }
    Linha *linhas = NULL;
    int n_linhas = 0, cap = 0;
    char buf[MAX_LINHA];
    while (fgets(buf, sizeof(buf), f)) {
        buf[strcspn(buf, "\r\n")] = 0;
        if (buf[0] == 0) continue;
        if (n_linhas == cap) {
            cap = cap ? cap * 2 : 1024;
            linhas = realloc(linhas, (size_t)cap * sizeof(Linha));
        }
        linhas[n_linhas].tok = malloc(MAX_TOK);
        linhas[n_linhas].n = cerebro_codificar(buf, linhas[n_linhas].tok, MAX_TOK);
        if (linhas[n_linhas].n > 0) n_linhas++;
        else free(linhas[n_linhas].tok);
    }
    fclose(f);
    int pares = n_linhas / 2;
    if (pares == 0) { fprintf(stderr, "nenhum par fala/resposta em %s\n", arquivo); return 1; }

    int novo;
    Cerebro *c = abrir(caminho, &novo);
    printf("alimentando gradual: %d pares, %d épocas%s\n", pares, epocas,
           novo ? " (cérebro recém-semeado)" : "");
    int *ordem = malloc((size_t)pares * sizeof(int));
    for (int i = 0; i < pares; i++) ordem[i] = i;
    uint32_t rng = 987654321u;
    for (int ep = 0; ep < epocas; ep++) {
        for (int i = pares - 1; i > 0; i--) { /* embaralha: SGD nao ve blocos */
            rng = rng * 1664525u + 1013904223u;
            int j = (int)((rng >> 16) % (uint32_t)(i + 1));
            int tmp = ordem[i]; ordem[i] = ordem[j]; ordem[j] = tmp;
        }
        double soma_acc = 0;
        for (int k = 0; k < pares; k++) {
            int i = ordem[k];
            float acc = 0;
            cerebro_treinar_par(c, linhas[2 * i].tok, linhas[2 * i].n,
                                linhas[2 * i + 1].tok, linhas[2 * i + 1].n,
                                1, &acc);
            soma_acc += acc;
        }
        CerebroStats st;
        cerebro_stats(c, &st);
        printf("época %d/%d · acerto na resposta %.3f · %u neurônios · %u sinapses\n",
               ep + 1, epocas, soma_acc / pares, st.neuronios, st.sinapses);
        fflush(stdout);
    }
    if (cerebro_salvar(c, caminho) != 0) {
        fprintf(stderr, "não consegui salvar %s\n", caminho);
        return 1;
    }
    cerebro_liberar(c);
    free(ordem);
    for (int i = 0; i < n_linhas; i++) free(linhas[i].tok);
    free(linhas);
    return 0;
}

static int cmd_gerar(const char *texto, int n, const char *caminho) {
    int novo;
    Cerebro *c = abrir(caminho, &novo);
    uint8_t tok[MAX_TOK];
    int n_tok = cerebro_codificar(texto, tok, MAX_TOK);
    cerebro_reset_contexto(c);
    for (int i = 0; i < 12; i++) cerebro_passo(c, TOK_BOS, -1, 0, NULL);
    int previsto = TOK_BOS;
    for (int i = 0; i < n_tok; i++) previsto = cerebro_passo(c, tok[i], -1, 0, NULL);
    fputs(texto, stdout);
    for (int i = 0; i < n && previsto != TOK_FIM; i++) {
        fputs(cerebro_token_texto(previsto), stdout);
        previsto = cerebro_passo(c, previsto, -1, 0, NULL);
    }
    printf("\n");
    cerebro_liberar(c);
    return 0;
}

static int cmd_info(const char *caminho) {
    int novo;
    Cerebro *c = abrir(caminho, &novo);
    CerebroStats st;
    cerebro_stats(c, &st);
    printf("neurônios: %u (entrada %u, associação %u, memória %u, saída %u)\n",
           st.neuronios, st.por_regiao[REG_ENTRADA], st.por_regiao[REG_ASSOCIACAO],
           st.por_regiao[REG_MEMORIA], st.por_regiao[REG_SAIDA]);
    printf("sinapses: %u · teto: %u · nascidos: %llu · substituídos: %llu\n",
           st.sinapses, st.teto, (unsigned long long)st.nascidos,
           (unsigned long long)st.substituidos);
    printf("passos: %llu · disparos: %llu · episódios guardados: %d%s\n",
           (unsigned long long)st.passos, (unsigned long long)st.disparos,
           st.episodios, novo ? " · (recém-semeado, ainda não salvo)" : "");
    cerebro_liberar(c);
    return 0;
}

static int cmd_dormir(const char *caminho) {
    int novo;
    Cerebro *c = abrir(caminho, &novo);
    int replay, podadas;
    cerebro_dormir(c, &replay, &podadas);
    printf("dormiu: replay de %d episódio(s), %d sinapse(s) podada(s)\n",
           replay, podadas);
    int rc = cerebro_salvar(c, caminho);
    cerebro_liberar(c);
    return rc == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("uso:\n"
               "  %s conversar [cerebro.bin]\n"
               "  %s treinar <pares.txt> [epocas] [cerebro.bin]\n"
               "  %s gerar \"texto\" [n] [cerebro.bin]\n"
               "  %s info [cerebro.bin]\n"
               "  %s dormir [cerebro.bin]\n",
               argv[0], argv[0], argv[0], argv[0], argv[0]);
        return 0;
    }
    if (strcmp(argv[1], "conversar") == 0)
        return cmd_conversar(argc > 2 ? argv[2] : "cerebro.bin");
    if (strcmp(argv[1], "treinar") == 0 && argc > 2)
        return cmd_treinar(argv[2], argc > 3 ? atoi(argv[3]) : 10,
                           argc > 4 ? argv[4] : "cerebro.bin");
    if (strcmp(argv[1], "gerar") == 0 && argc > 2)
        return cmd_gerar(argv[2], argc > 3 ? atoi(argv[3]) : 40,
                         argc > 4 ? argv[4] : "cerebro.bin");
    if (strcmp(argv[1], "info") == 0)
        return cmd_info(argc > 2 ? argv[2] : "cerebro.bin");
    if (strcmp(argv[1], "dormir") == 0)
        return cmd_dormir(argc > 2 ? argv[2] : "cerebro.bin");
    fprintf(stderr, "comando desconhecido: %s\n", argv[1]);
    return 1;
}

/* Teste standalone + ferramenta do modelo de pensamento.
 * Não entra no Makefile (frente paralela); compilar à mão:
 *   gcc -std=c11 -O2 -Wall -Wextra -I. tests/teste_modelo_pensamento.c \
 *       cognition/modelo_pensamento.c network/atencao.c \
 *       language/tokenizer.c language/vocabulary.c -lm -o /tmp/teste_mp
 * Modos:
 *   (sem args)                       testes de unidade
 *   treinar <dataset> <epocas> <saida.bin> [lr] [continuar.bin]
 *   avaliar <pensamento.bin> <prova.txt> [limite]
 *   sondas  <pensamento.bin> <sondas-pensamento.txt>
 *   pensar  <pensamento.bin> "<fala>" [contexto]
 *   perda   <pensamento.bin> <dataset>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cognition/modelo_pensamento.h"

static int falhas = 0, total = 0;
#define CHECA(cond, nome) do { \
    total++; \
    if (!(cond)) { falhas++; printf("FALHOU: %s\n", nome); } \
    else printf("ok: %s\n", nome); \
} while (0)

static int testes_unidade(void)
{
    MpSinal s;
    ModeloPensamento mp;
    MpVocabulario v;
    char buf[512];
    FILE *fh;

    /* fallback honesto sem modelo */
    CHECA(mp_pensar(NULL, NULL, "oi", &s) == 1 && !s.disponivel &&
          s.rota == MP_ROTA_DESCONHECIDA, "fallback sem modelo é honesto");
    CHECA(strstr(s.plano, "sem modelo") != NULL, "fallback declara o motivo");

    /* parse de sinal válido e inválido */
    CHECA(mp_parse_sinal("rota: conta. estilo: tecnico. plano: somar.",
                         &s) == 0 && s.rota == MP_ROTA_CONTA &&
          s.estilo == MP_ESTILO_TECNICO &&
          strcmp(s.plano, "somar") == 0, "parse rota/estilo/plano");
    CHECA(mp_parse_sinal("rota: magia. estilo: normal. plano: x.",
                         &s) != 0, "rota fora da lista é ilegível");
    CHECA(mp_parse_sinal("rota: fato. estilo: medieval. plano: x.",
                         &s) != 0, "estilo fora da lista é ilegível");
    CHECA(mp_parse_sinal("lixo sem campos", &s) != 0, "lixo é ilegível");

    /* checkpoint: ausente, roundtrip, corrompido */
    CHECA(mp_carregar(&mp, "/tmp/mp_inexistente.bin") == 1 &&
          !mp.carregado, "checkpoint ausente desliga honesto");
    CHECA(mp_init_novo(&mp) == 0 && mp.carregado, "rede nova init");
    printf("params: %zu  bytes pesos: %zu\n", mp.net.n_params,
           atn_bytes_pesos(&mp.net));
    CHECA(mp_salvar(&mp, "/tmp/mp_teste.bin") == 0, "salvar checkpoint");
    {
        ModeloPensamento mp2;
        CHECA(mp_carregar(&mp2, "/tmp/mp_teste.bin") == 0 &&
              mp2.net.n_params == mp.net.n_params &&
              memcmp(mp2.net.params, mp.net.params,
                     mp.net.n_params * sizeof(float)) == 0,
              "roundtrip checkpoint idêntico");
        mp_liberar(&mp2);
    }
    fh = fopen("/tmp/mp_teste.bin", "r+b");
    fseek(fh, -8, SEEK_END);
    fputc(0xFF, fh);
    fclose(fh);
    {
        ModeloPensamento mp3;
        CHECA(mp_carregar(&mp3, "/tmp/mp_teste.bin") == -1 &&
              !mp3.carregado, "checkpoint corrompido desliga, não derruba");
        CHECA(mp_pensar(&mp3, NULL, "oi", &s) == 1 && !s.disponivel,
              "pensar sem pesos válidos cai no fallback");
    }

    /* treino curto: perda desce num lote pequeno repetido */
    fh = fopen("/tmp/mp_mini.txt", "w");
    {
        int i;
        for (i = 0; i < 60; i++)
            fprintf(fh, "<|FALA|> quanto é %d + %d?\n<|PENSAMENTO|> "
                    "rota: conta. estilo: normal. plano: somar direto.\n"
                    "<|FIM|>\n\n", i, i + 1);
    }
    fclose(fh);
    {
        double antes = mp_perda_arquivo(&mp, "/tmp/mp_mini.txt");
        double depois = mp_treinar_arquivo(&mp, "/tmp/mp_mini.txt", 3, 0.003);
        printf("perda mini: %.4f -> %.4f\n", antes, depois);
        CHECA(antes > 0 && depois > 0 && depois < antes,
              "treino curto baixa a perda");
    }
    mp_liberar(&mp);

    /* palavra inventada: gate, origem, explicação, persistência */
    memset(&v, 0, sizeof(v));
    CHECA(mp_vocab_registrar(&v, "luarento", "brilho da lua na janela",
                             "inventada", "elegante-1988", 42) == 0,
          "palavra inventada entra com origem");
    CHECA(mp_vocab_registrar(&v, "luarento", "outra coisa",
                             "inventada", "normal", 43) == 1,
          "palavra repetida não duplica");
    CHECA(mp_vocab_registrar(&v, "x9z", "lixo", "inventada",
                             "normal", 44) == -1,
          "gate barra palavra com dígito");
    CHECA(mp_vocab_registrar(&v, "bcdfg", "sem vogal", "inventada",
                             "normal", 45) == -1,
          "gate barra palavra sem vogal");
    CHECA(mp_vocab_explicar(&v, "luarento", buf, sizeof(buf)) == 0 &&
          strstr(buf, "inventei essa palavra") != NULL &&
          strstr(buf, "origem: inventada") != NULL,
          "explicação declara origem inventada");
    CHECA(mp_vocab_salvar(&v, "/tmp/mp_vocab.txt") == 0, "vocab salva");
    {
        MpVocabulario v2;
        CHECA(mp_vocab_carregar(&v2, "/tmp/mp_vocab.txt") == 0 &&
              v2.n == 1 && mp_vocab_buscar(&v2, "luarento") != NULL &&
              mp_vocab_buscar(&v2, "luarento")->turno == 42,
              "vocab recarrega com origem e turno");
    }

    printf("%d/%d testes\n", total - falhas, total);
    return falhas ? 1 : 0;
}

static int modo_treinar(int argc, char **argv)
{
    ModeloPensamento mp;
    int epocas = atoi(argv[3]);
    double lr = argc > 5 ? atof(argv[5]) : 0.003;
    double perda;
    clock_t t0 = clock();
    if (argc > 6) {
        if (mp_carregar(&mp, argv[6]) != 0) {
            printf("não carregou %s para continuar\n", argv[6]);
            return 1;
        }
        printf("continuando de %s\n", argv[6]);
    } else if (mp_init_novo(&mp) != 0) {
        return 1;
    }
    printf("params %zu, dataset %s, %d épocas, lr %g\n",
           mp.net.n_params, argv[2], epocas, lr);
    fflush(stdout);
    /* época a época salvando: treino longo não se perde se cair */
    perda = -1.0;
    {
        int ep;
        for (ep = 1; ep <= epocas; ep++) {
            double lr_ep = lr * (ep == 1 ? 1.0 : ep == 2 ? 0.8 :
                                 ep == 3 ? 0.6 : ep == 4 ? 0.45 : 0.3);
            perda = mp_treinar_arquivo(&mp, argv[2], 1, lr_ep);
            printf("época %d/%d lr %g perda %.4f (%.1fs)\n", ep, epocas,
                   lr_ep, perda, (double)(clock() - t0) / CLOCKS_PER_SEC);
            fflush(stdout);
            if (perda < 0 || mp_salvar(&mp, argv[4]) != 0) break;
        }
    }
    if (perda < 0 || mp_salvar(&mp, argv[4]) != 0) {
        printf("erro ao treinar/salvar\n");
        return 1;
    }
    printf("salvo em %s\n", argv[4]);
    mp_liberar(&mp);
    return 0;
}

/* prova: blocos com "# rota-esperada: X estilo-esperado: Y" + bloco */
static int modo_avaliar(int argc, char **argv)
{
    ModeloPensamento mp;
    FILE *fh;
    char linha[1024], ctx[512] = "", fala[512] = "";
    char rota_esp[32] = "", estilo_esp[32] = "";
    int limite = argc > 4 ? atoi(argv[4]) : 100000;
    int n = 0, rota_ok = 0, estilo_ok = 0, ilegivel = 0;
    int por_rota_n[9] = {0}, por_rota_ok[9] = {0};
    clock_t t0;
    if (mp_carregar(&mp, argv[2]) != 0) {
        printf("não carregou %s\n", argv[2]);
        return 1;
    }
    fh = fopen(argv[3], "r");
    if (!fh) { printf("não abriu %s\n", argv[3]); return 1; }
    t0 = clock();
    while (fgets(linha, sizeof(linha), fh) && n < limite) {
        linha[strcspn(linha, "\n")] = '\0';
        if (sscanf(linha, "# rota-esperada: %31s estilo-esperado: %31s",
                   rota_esp, estilo_esp) == 2) {
            ctx[0] = fala[0] = '\0';
        } else if (strncmp(linha, "<|EMOCAO|>", 10) == 0 ||
                   strncmp(linha, "<|MEMORIA|>", 11) == 0 ||
                   strncmp(linha, "<|HISTORICO|>", 13) == 0 ||
                   strncmp(linha, "<|VISAO|>", 9) == 0) {
            snprintf(ctx, sizeof(ctx), "%.500s", linha);
        } else if (strncmp(linha, "<|FALA|> ", 9) == 0) {
            MpSinal s;
            int rc;
            snprintf(fala, sizeof(fala), "%.500s", linha + 9);
            rc = mp_pensar(&mp, ctx[0] ? ctx : NULL, fala, &s);
            n++;
            por_rota_n[mp_rota_de_texto(rota_esp)]++;
            if (rc != 0) ilegivel++;
            if (strcmp(s.rota_txt, rota_esp) == 0) {
                rota_ok++;
                por_rota_ok[mp_rota_de_texto(rota_esp)]++;
            }
            if (strcmp(s.estilo_txt, estilo_esp) == 0) estilo_ok++;
        }
    }
    fclose(fh);
    printf("prova held-out: %d falas em %.1fs (%.0f ms/fala)\n", n,
           (double)(clock() - t0) / CLOCKS_PER_SEC,
           n ? 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC / n : 0);
    printf("rota certa: %d/%d = %.1f%%   estilo certo: %d/%d = %.1f%%   "
           "sinal ilegível: %d\n", rota_ok, n,
           n ? 100.0 * rota_ok / n : 0, estilo_ok, n,
           n ? 100.0 * estilo_ok / n : 0, ilegivel);
    {
        int i;
        for (i = 0; i < MP_ROTA_DESCONHECIDA; i++)
            if (por_rota_n[i])
                printf("  %-12s %d/%d = %.0f%%\n", mp_rota_nome((MpRota)i),
                       por_rota_ok[i], por_rota_n[i],
                       100.0 * por_rota_ok[i] / por_rota_n[i]);
    }
    mp_liberar(&mp);
    return 0;
}

static int modo_sondas(int argc, char **argv)
{
    ModeloPensamento mp;
    FILE *fh;
    char linha[1024];
    int n = 0, rota_ok = 0, estilo_ok = 0;
    (void)argc;
    if (mp_carregar(&mp, argv[2]) != 0) {
        printf("não carregou %s\n", argv[2]);
        return 1;
    }
    fh = fopen(argv[3], "r");
    if (!fh) return 1;
    while (fgets(linha, sizeof(linha), fh)) {
        char *campos[4], *p = linha;
        int k;
        MpSinal s;
        linha[strcspn(linha, "\n")] = '\0';
        if (!linha[0] || linha[0] == '#') continue;
        for (k = 0; k < 4; k++) {
            campos[k] = p;
            p = strstr(p, " :: ");
            if (p) { *p = '\0'; p += 4; }
        }
        if (k < 4) continue;
        mp_pensar(&mp, campos[0][0] ? campos[0] : NULL, campos[1], &s);
        n++;
        if (strcmp(s.rota_txt, campos[2]) == 0) rota_ok++;
        if (strcmp(s.estilo_txt, campos[3]) == 0) estilo_ok++;
        printf("[%s/%s] esperado %s/%s | %s -> %s\n",
               strcmp(s.rota_txt, campos[2]) == 0 ? "ok" : "X",
               strcmp(s.estilo_txt, campos[3]) == 0 ? "ok" : "X",
               campos[2], campos[3], campos[1], s.sinal);
    }
    fclose(fh);
    printf("sondas: rota %d/%d, estilo %d/%d\n", rota_ok, n, estilo_ok, n);
    mp_liberar(&mp);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) return testes_unidade();
    if (strcmp(argv[1], "treinar") == 0 && argc >= 5)
        return modo_treinar(argc, argv);
    if (strcmp(argv[1], "avaliar") == 0 && argc >= 4)
        return modo_avaliar(argc, argv);
    if (strcmp(argv[1], "sondas") == 0 && argc >= 4)
        return modo_sondas(argc, argv);
    if (strcmp(argv[1], "pensar") == 0 && argc >= 4) {
        ModeloPensamento mp;
        MpSinal s;
        int rc = mp_carregar(&mp, argv[2]);
        if (rc != 0) printf("(checkpoint %s: fallback)\n",
                            rc == 1 ? "ausente" : "corrompido");
        rc = mp_pensar(rc == 0 ? &mp : NULL,
                       argc > 4 ? argv[4] : NULL, argv[3], &s);
        printf("rc=%d disponivel=%d\n%s\n", rc, s.disponivel, s.sinal);
        if (mp.carregado) mp_liberar(&mp);
        return 0;
    }
    if (strcmp(argv[1], "perda") == 0 && argc >= 4) {
        ModeloPensamento mp;
        if (mp_carregar(&mp, argv[2]) != 0) return 1;
        printf("perda em %s: %.4f\n", argv[3],
               mp_perda_arquivo(&mp, argv[3]));
        mp_liberar(&mp);
        return 0;
    }
    printf("uso: %s [treinar|avaliar|sondas|pensar|perda] ...\n", argv[0]);
    return 1;
}

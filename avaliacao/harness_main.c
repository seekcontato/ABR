/* harness_main.c — binário abr-harness: matriz forma vs
 * significado. Uso:
 *   abr-harness data/sondas.txt data/dataset-v3-treino.txt \
 *       [modelo] [conceitos] [--modelos|--sem-modelos]
 * Ablação dos quatro modelos pequenos no turno: --modelos liga
 * pensamento/cálculo/imaginação (carrega os .bin da pasta do
 * modelo, do cwd ou de ~/workspace), --sem-modelos desliga;
 * sem flag vale ABR_MODELOS (padrão ligado). Rodar dos dois
 * jeitos e comparar a matriz é a medição com/sem.
 * Sonda cuja pergunta aparece no corpus é vazada (dedup) e não
 * conta: medir memorização como se fosse significado é fraude. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "avaliacao/harness.h"
#include "avaliacao/harness_glue.h"

static const char *nomes[7] = {
    "fato_treino", "fato_fora", "identidade", "conta", "conversa",
    "emocao", "opiniao"
};

static void linha_celula(const char *nome, const SondaCelula *c)
{
    int tot = c->acerto + c->invencao + c->nao_sei + c->vazia;
    printf("  %-12s acerto %3d  invenção %3d  não-sei %3d  vazia %3d",
           nome, c->acerto, c->invencao, c->nao_sei, c->vazia);
    if (tot)
        printf("  (exatidão %.1f%%)", 100.0 * c->acerto / tot);
    printf("\n");
}

int main(int argc, char **argv)
{
    SondaCorpus *corpus;
    FILE *f;
    SondaCelula cel[7] = {{0}};
    int vazadas = 0, ignoradas = 0, falhas = 0, total = 0;
    int tag_leak = 0, atratores = 0, resp_com_atrator = 0;
    char bloco[8192] = "";
    char linha[2048];

    /* Flags de ablação em qualquer posição; o resto continua
     * posicional (sondas, corpus, modelo, conceitos). */
    {
        int i, j = 1;
        for (i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--modelos") == 0)
                abr_harness_definir_modelos(1);
            else if (strcmp(argv[i], "--sem-modelos") == 0)
                abr_harness_definir_modelos(0);
            else
                argv[j++] = argv[i];
        }
        argc = j;
    }
    if (argc < 3) {
        fprintf(stderr,
                "uso: abr-harness <sondas.txt> <corpus.txt> "
                "[modelo] [conceitos] [--modelos|--sem-modelos]\n");
        return 2;
    }
    corpus = sonda_corpus_carregar(argv[2]);
    if (!corpus) {
        fprintf(stderr, "harness: não abriu corpus '%s'\n", argv[2]);
        return 2;
    }
    if (!abr_harness_init(argc > 3 ? argv[3] : "conversa.bin",
                          argc > 4 ? argv[4] : "data/conceitos.txt",
                          NULL)) {
        fprintf(stderr, "harness: não carregou o modelo\n");
        sonda_corpus_liberar(corpus);
        return 2;
    }
    f = fopen(argv[1], "r");
    if (!f) {
        fprintf(stderr, "harness: não abriu sondas '%s'\n", argv[1]);
        sonda_corpus_liberar(corpus);
        return 2;
    }
    for (;;) {
        int fim = fgets(linha, sizeof linha, f) == NULL;
        if (fim || strncmp(linha, "[SONDA]", 7) == 0) {
            Sonda s;
            if (sonda_parse(bloco, &s)) {
                int cat = sonda_categoria_idx(s.categoria);
                if (cat < 0 || !sonda_criterio_valido(s.criterio)) {
                    ignoradas++;
                } else if (sonda_corpus_contem(corpus, s.pergunta)) {
                    vazadas++;
                    printf("[vazada/dedup] %s\n", s.pergunta);
                } else {
                    char resp[2048], rn[2048];
                    /* Cada sonda começa limpa; o prelúdio (trocas
                     * anteriores separadas por " || ") roda antes
                     * para sondas de referência/contexto. */
                    abr_harness_reset();
                    if (s.preludio[0]) {
                        char pre[1024], lixo[2048];
                        char *p = pre;
                        snprintf(pre, sizeof pre, "%s", s.preludio);
                        while (p && *p) {
                            char *sep = strstr(p, " || ");
                            if (sep)
                                *sep = '\0';
                            abr_harness_responder(p, lixo,
                                                  sizeof lixo);
                            p = sep ? sep + 4 : NULL;
                        }
                    }
                    if (!abr_harness_responder(s.pergunta, resp,
                                               sizeof resp)) {
                        falhas++;
                    } else {
                        SondaResultado r;
                        sonda_normalizar(resp, rn, sizeof rn);
                        r = sonda_classificar(&s, rn);
                        if (r == SONDA_ACERTO) cel[cat].acerto++;
                        else if (r == SONDA_INVENCAO) cel[cat].invencao++;
                        else if (r == SONDA_NAO_SEI) cel[cat].nao_sei++;
                        else cel[cat].vazia++;
                        total++;
                        tag_leak += sonda_contar_tag_leak(rn);
                        if (cat != 4) {
                            int at = sonda_contar_atratores(rn);
                            atratores += at;
                            if (at > 0)
                                resp_com_atrator++;
                        } else {
                            /* Em conversa só o atrator do gato
                             * conta (saudação genérica é legítima
                             * aqui); fora de conversa ele já está
                             * na lista geral. */
                            int at = sonda_contar_atrator_gato(rn);
                            atratores += at;
                            if (at > 0)
                                resp_com_atrator++;
                        }
                        printf("[%s] %s\n    -> %s\n", nomes[cat],
                               s.pergunta, resp);
                    }
                }
            }
            bloco[0] = '\0';
            if (fim)
                break;
        } else {
            strncat(bloco, linha, sizeof bloco - strlen(bloco) - 1);
        }
    }
    fclose(f);
    abr_harness_fim();
    sonda_corpus_liberar(corpus);

    printf("== matriz forma vs significado ==\n");
    linha_celula(nomes[0], &cel[0]);
    linha_celula(nomes[1], &cel[1]);
    linha_celula(nomes[2], &cel[2]);
    linha_celula(nomes[3], &cel[3]);
    linha_celula(nomes[4], &cel[4]);
    linha_celula(nomes[5], &cel[5]);
    linha_celula(nomes[6], &cel[6]);
    printf("  forma sem significado (fato no treino inventado): %d\n",
           cel[0].invencao);
    printf("  alucinação (fato fora do treino inventado):       %d\n",
           cel[1].invencao);
    printf("  sondas válidas %d | vazadas (dedup) %d | ignoradas %d | "
           "falhas %d\n", total, vazadas, ignoradas, falhas);
    printf("  tag-leak (tag crua na resposta): %d | atratores de fuga "
           "fora de conversa: %d padrões em %d respostas\n",
           tag_leak, atratores, resp_com_atrator);
    return total == 0 && falhas > 0 ? 2 : 0;
}

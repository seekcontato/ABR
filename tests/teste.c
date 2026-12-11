/* Testes do cérebro novo: disparo, fileira, aprendizado, nascimento,
 * substituição, honestidade, persistência, sono. */
#include "../cerebro.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int ok = 0, falhas = 0;
#define CHECA(cond, nome) do { \
    if (cond) { ok++; } \
    else { falhas++; printf("FALHOU: %s (linha %d)\n", nome, __LINE__); } \
} while (0)

static int cod(const char *s, uint8_t *tok) { return cerebro_codificar(s, tok, 1024); }

int main(void) {
    uint8_t fala[1024], resp[1024], saida[1024];

    /* Alfabeto do Sergio: 64 tokens, minúsculas, acentos. */
    int n = cod("Oi, SENHOR! áç", fala);
    CHECA(n == 14, "codificar conta tokens");
    CHECA(strcmp(cerebro_token_texto(fala[0]), "o") == 0, "maiuscula vira minuscula");
    CHECA(strcmp(cerebro_token_texto(fala[12]), "á") == 0, "acento preservado");
    CHECA(cod("a<b>c", fala) == 3, "fora do alfabeto descartado");

    /* Semeadura: 2000 neurônios, regiões, sinapses de verdade. */
    Cerebro *c = cerebro_novo(5000000, 42);
    CerebroStats st;
    cerebro_stats(c, &st);
    CHECA(st.neuronios == 2000, "semeadura de 2000 neuronios");
    CHECA(st.por_regiao[REG_ENTRADA] == 65, "entrada 64 + tonico");
    CHECA(st.por_regiao[REG_SAIDA] == 64, "saida 64");
    CHECA(st.sinapses > 200000, "sinapses semeadas");

    /* Fileira ativa esparsa: poucos disparam por passo. */
    cerebro_reset_contexto(c);
    PassoInfo info;
    int nf = cod("oi, senhor, tudo bem?", fala);
    for (int i = 0; i < nf; i++) cerebro_passo(c, fala[i], -1, 0, &info);
    CHECA(info.fileira <= 24, "fileira ativa esparsa (top-k)");
    CHECA(info.disparos >= info.fileira, "disparos contados");

    /* Honestidade: cérebro recém-semeado não finge que sabe. */
    nf = cod("oi", fala);
    int honesto = 0;
    int nr = cerebro_gerar_resposta(c, fala, nf, saida, 1024, NULL, &honesto);
    CHECA(honesto == 1 && nr == -1, "atividade fraca vira nao sei");

    /* Ensino por experiência: aprende e reproduz. */
    int nresp = cod("oi, senhor.", resp);
    cerebro_ensinar(c, fala, nf, resp, nresp);
    nr = cerebro_gerar_resposta(c, fala, nf, saida, 1024, NULL, &honesto);
    CHECA(honesto == 0 && nr >= 2, "depois de ensinar, responde");
    CHECA(nr >= 2 && strcmp(cerebro_token_texto(saida[0]), "o") == 0 &&
          strcmp(cerebro_token_texto(saida[1]), "i") == 0,
          "resposta ensinada comeca com oi");

    /* Aprendizado de padrão: acerto sobe com épocas. */
    Cerebro *c2 = cerebro_novo(5000000, 7);
    nf = cod("quantos olhos nós temos?", fala);
    nresp = cod("nós temos dois olhos, senhor.", resp);
    float acc1 = 0, acc2 = 0;
    cerebro_treinar_par(c2, fala, nf, resp, nresp, 1, &acc1);
    cerebro_treinar_par(c2, fala, nf, resp, nresp, 60, &acc2);
    CHECA(acc2 > acc1, "acerto sobe com treino");
    CHECA(acc2 > 0.7f, "padrao aprendido com acerto alto");
    cerebro_liberar(c2);

    /* Recrutamento: conteúdo novo faz nascer neurônio de memória. */
    cerebro_stats(c, &st);
    uint32_t antes = st.neuronios;
    const char *pares[][2] = {
        {"o que é um gato?", "um animal pequeno e peludo, senhor."},
        {"quem é você?", "eu sou o abr, senhor."},
        {"tchau", "tchau, senhor, até logo."},
        {"kkk", "kkk é risada, senhor."},
        {"como você funciona?", "eu processo palavras nos neuronios, senhor."},
    };
    for (int i = 0; i < 5; i++) {
        nf = cod(pares[i][0], fala);
        nresp = cod(pares[i][1], resp);
        cerebro_treinar_par(c, fala, nf, resp, nresp, 5, NULL);
    }
    cerebro_stats(c, &st);
    CHECA(st.neuronios > antes && st.nascidos > 0, "neuronios nascem com conteudo novo");
    CHECA(st.por_regiao[REG_MEMORIA] > 0, "regiao de memoria povoada");

    /* Substituição com herança no teto: população não passa do teto. */
    Cerebro *c3 = cerebro_novo(2000, 99);
    uint32_t rng = 12345;
    for (int passo = 0; passo < 4000; passo++) {
        rng = rng * 1664525u + 1013904223u;
        int tok = 2 + (int)((rng >> 16) % 62);
        rng = rng * 1664525u + 1013904223u;
        int alvo = 2 + (int)((rng >> 16) % 62);
        cerebro_passo(c3, tok, alvo, 1.0f, NULL);
    }
    cerebro_stats(c3, &st);
    CHECA(st.neuronios == 2000, "teto respeitado");
    CHECA(st.substituidos > 0, "fraco substituido herdando lugar");
    cerebro_liberar(c3);

    /* Persistência: salva, carrega, responde igual. */
    nf = cod("oi", fala);
    int nr1 = cerebro_gerar_resposta(c, fala, nf, saida, 1024, NULL, &honesto);
    uint8_t saida1[1024];
    memcpy(saida1, saida, (size_t)(nr1 > 0 ? nr1 : 0));
    CHECA(cerebro_salvar(c, "/tmp/abr-novo-teste.bin") == 0, "salvar cerebro");
    Cerebro *c4 = cerebro_carregar("/tmp/abr-novo-teste.bin");
    CHECA(c4 != NULL, "carregar cerebro");
    if (c4) {
        CerebroStats st4;
        cerebro_stats(c4, &st4);
        cerebro_stats(c, &st);
        CHECA(st4.neuronios == st.neuronios && st4.sinapses == st.sinapses,
              "populacao e sinapses preservadas");
        int nr2 = cerebro_gerar_resposta(c4, fala, nf, saida, 1024, NULL, &honesto);
        CHECA(nr2 == nr1 && memcmp(saida, saida1, (size_t)(nr1 > 0 ? nr1 : 0)) == 0,
              "resposta identica apos recarregar");
        cerebro_liberar(c4);
    }
    CHECA(cerebro_carregar("/tmp/nao-existe-abr.bin") == NULL, "arquivo ausente nao carrega");

    /* Sono: replay dos episódios e poda, sem quebrar a resposta. */
    int replay = 0, podadas = 0;
    cerebro_dormir(c, &replay, &podadas);
    CHECA(replay > 0, "sono faz replay de episodios");
    CHECA(podadas >= 0, "poda executada");
    nr = cerebro_gerar_resposta(c, fala, nf, saida, 1024, NULL, &honesto);
    CHECA(honesto == 0 && nr >= 2, "continua respondendo depois de dormir");

    cerebro_liberar(c);
    printf("%d ok, %d falhas\n", ok, falhas);
    return falhas ? 1 : 0;
}

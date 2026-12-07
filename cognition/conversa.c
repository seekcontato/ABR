/* ABR — Artificial Brain Runtime
 * cognition/conversa.c — Conversa gerativa (PLANO.md §8 e §5,
 * etapa 11 da v0.8.0)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "conversa.h"
#include "language/tokenizer.h"

/* Monta o prompt da conversa: a fala do usuário, terminada com
 * ponto — o formato do treino sem marcadores de turno
 * (data/conversa-treino.txt, derivado de data/conversa.txt).
 * Sem sinal final (".", "?" ou "!"), põe um "." — sem ele, o
 * contexto fica sem o marcador de fim de frase e a rede cai num
 * beco. Codifica só com palavras do vocabulário do modelo
 * (palavra nova é ignorada); se nenhuma palavra da fala é
 * conhecida, retorna 0. */
static int montar_prompt(const Vocabulary *v, const char *fala,
                         int *out_ids, size_t max_ids)
{
    char texto[1900];
    size_t len;
    snprintf(texto, sizeof(texto), "%.1899s", fala);
    len = strlen(texto);
    while (len > 0 && (texto[len - 1] == ' ' || texto[len - 1] == '\t' ||
                       texto[len - 1] == '\r' || texto[len - 1] == '\n'))
        texto[--len] = '\0';
    if (len == 0)
        return 0;
    if (texto[len - 1] != '.' && texto[len - 1] != '?' &&
        texto[len - 1] != '!') {
        if (len + 1 < sizeof(texto)) {
            texto[len++] = '.';
            texto[len] = '\0';
        }
    }
    return gen_encode_prompt(v, texto, out_ids, max_ids);
}

/* Copia `src` para `dst` (até max-1 bytes) tirando os espaços do
 * fim. */
static void copiar_curto(char *dst, size_t max, const char *src)
{
    size_t len;
    if (max == 0)
        return;
    snprintf(dst, max, "%.*s", (int)(max - 1), src);
    len = strlen(dst);
    while (len > 0 && (dst[len - 1] == ' ' || dst[len - 1] == '\t' ||
                       dst[len - 1] == '\r' || dst[len - 1] == '\n'))
        dst[--len] = '\0';
}

int chat_reply(CogEngine *eng, const char *fala, ChatReply *out)
{
    if (!eng || !fala || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (cog_ask(eng, fala, &out->cog) != 0)
        return -1;

    /* Achou conceito: a resposta é o fato da base. */
    if (out->cog.found) {
        out->from_fact = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 out->cog.answer);
        out->n_steps = 0;
        goto fim;
    }

    /* Não achou: gera palavra por palavra com a rede, quando há
     * uma. Antes, dois casos em que gerar seria inventar:
     * pergunta "o que é / quem é" sem conceito (a rede, com K=4,
     * não vê a palavra perguntada — ela fica fora do contexto
     * e, se é nova, nem está no vocabulário) e fala sem nenhuma
     * palavra conhecida. Nos dois, a resposta honesta é "não
     * sei". Sem rede, fica a resposta honesta do motor cognitivo. */
    out->from_fact = 0;
    if (out->cog.type == COG_O_QUE || out->cog.type == COG_QUEM) {
        char alvo[128];
        const char *o_que = out->cog.target[0] ? out->cog.target : fala;
        copiar_curto(alvo, sizeof(alvo), o_que);
        out->nao_sei = 1;
        if (out->cog.type == COG_O_QUE)
            snprintf(out->answer, sizeof(out->answer),
                     "Não sei o que é '%s', Senhor. Me ensina?", alvo);
        else
            snprintf(out->answer, sizeof(out->answer),
                     "Não sei quem é '%s', Senhor. Me ensina?", alvo);
        goto fim;
    }
    if (eng->net && eng->vocab) {
        int prompt_ids[512];
        int out_ids[CHAT_MAX_TOKENS];
        GenStep steps[CHAT_MAX_STEPS];
        size_t n_steps = 0;
        int n_prompt, n_gerados, i, tem_palavra = 0;
        size_t n_cortados;

        n_prompt = montar_prompt(eng->vocab, fala, prompt_ids, 512);
        if (n_prompt < 0) {
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
            goto fim;
        }
        /* Palavra conhecida de verdade (não só pontuação): sem
         * nenhuma, o ABR não sabe do que se trata. */
        for (i = 0; i < n_prompt; i++) {
            const char *w = vocab_word(eng->vocab, prompt_ids[i]);
            if (w && !tokenizer_is_punct(w)) {
                tem_palavra = 1;
                break;
            }
        }
        if (!tem_palavra) {
            char curta[128];
            copiar_curto(curta, sizeof(curta), fala);
            out->nao_sei = 1;
            snprintf(out->answer, sizeof(out->answer),
                     "Não sei o que é '%s', Senhor.", curta);
            goto fim;
        }
        n_gerados = gen_generate_top3(eng->net, eng->vocab,
                                      prompt_ids, (size_t)n_prompt,
                                      CHAT_MAX_TOKENS, out_ids,
                                      steps, CHAT_MAX_STEPS, &n_steps);
        if (n_gerados <= 0) {
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
            goto fim;
        }
        n_cortados = gen_cut_sentence(eng->vocab, out_ids,
                                      (size_t)n_gerados);
        if (n_cortados == 0) {
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
            goto fim;
        }
        /* Os passos verbosos cobrem só a frase cortada. */
        if (n_steps > n_cortados)
            n_steps = n_cortados;
        memcpy(out->steps, steps, n_steps * sizeof(GenStep));
        out->n_steps = n_steps;
        {
            char texto[CHAT_ANSWER_MAX];
            if (tokenizer_decode(eng->vocab, out_ids, n_cortados,
                                 texto, sizeof(texto)) != 0) {
                snprintf(out->answer, sizeof(out->answer), "%s",
                         CHAT_FALLBACK);
                out->n_steps = 0;
                goto fim;
            }
            snprintf(out->answer, sizeof(out->answer), "%s", texto);
        }
    } else {
        snprintf(out->answer, sizeof(out->answer), "%s",
                 out->cog.answer);
    }

fim:
    /* A resposta vira episódio na memória, para a troca ficar
     * registrada (a pergunta já virou estímulo/episódio no
     * cog_ask). */
    if (eng->mem) {
        char episodio[2048];
        snprintf(episodio, sizeof(episodio), "abr disse: %.2030s",
                 out->answer);
        mem_episode(eng->mem, episodio);
    }
    return 0;
}

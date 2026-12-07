/* ABR — Artificial Brain Runtime
 * cognition/conversa.c — Conversa gerativa (PLANO.md §8 e §5,
 * etapa 11 da v0.8.0)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "conversa.h"
#include "language/giria.h"
#include "language/tokenizer.h"

/* ---------------- expansão e fim de frase ---------------- */

/* 1 se a fala (dobrada, sem espaços nas pontas) parece uma
 * pergunta: começa com palavra de pergunta ou tem '?'. Uma
 * pergunta sem sinal final ganha "?" no prompt, não ".": sem
 * ele, "como vai" vira "como vai." e o modelo cai no padrão de
 * começo de frase ("vou dormir") em vez do padrão de pergunta
 * ("vou bem") — foi o que aconteceu no telefone com
 * "eai como vai". */
static int parece_pergunta(const char *texto)
{
    static const char *prefixos[] = {
        "como", "o que", "qual", "quem", "onde", "por", "quanto",
        "cadê", "eai", "e aí", "e ", "você", "tá", "ta", "está",
        "sabe", "quer", "pode", "tem", "vai", "é ", "são ",
        NULL
    };
    int i;
    if (strchr(texto, '?') != NULL)
        return 1;
    for (i = 0; prefixos[i]; i++) {
        size_t pl = strlen(prefixos[i]);
        if (strncmp(texto, prefixos[i], pl) == 0 &&
            (texto[pl] == ' ' || texto[pl] == '\0' ||
             prefixos[i][pl - 1] == ' '))
            return 1;
    }
    return 0;
}

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2). */
static void dobrar_local(char *s)
{
    size_t i, len = strlen(s);
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < len) {
            unsigned char c2 = (unsigned char)s[i + 1];
            if (c2 >= 0x80 && c2 <= 0x9E && c2 != 0x97) {
                s[i + 1] = (char)(c2 + 0x20);
                i++;
                continue;
            }
        }
        if (c >= 'A' && c <= 'Z')
            s[i] = (char)(c - 'A' + 'a');
    }
}

/* Prepara a fala para o prompt: expande as gírias e põe o sinal
 * final — "?" se parece pergunta, "." se não parece. A decisão é
 * da fala (o começo dela), não do texto combinado com o contexto:
 * o contexto vem antes e esconderia o começo da fala — "Sofá casa
 * e aí como vai" ganhava "." em vez de "?", e a rede gerava "?"
 * (v0.9.1). Se a fala é longa demais, fica só o fim. Devolve 0
 * ou -1. */
static int preparar_fala(const char *fala, char *out, size_t out_size)
{
    char expandido[8192];
    char dobrado[4096];
    const char *fonte = fala;
    size_t len;
    if (!fala || !out || out_size < 2)
        return -1;
    if (giria_expandir(fala, expandido, sizeof(expandido)) == 0)
        fonte = expandido;
    if (strlen(fonte) >= out_size - 1) {
        const char *corte = fonte + strlen(fonte) - (out_size - 2);
        while (*corte && *corte != ' ')
            corte++;
        fonte = *corte ? corte + 1 : corte;
    }
    snprintf(out, out_size, "%s", fonte);
    len = strlen(out);
    while (len > 0 && (out[len - 1] == ' ' || out[len - 1] == '\t' ||
                       out[len - 1] == '\r' || out[len - 1] == '\n'))
        out[--len] = '\0';
    if (len == 0)
        return -1;
    if (out[len - 1] != '.' && out[len - 1] != '?' &&
        out[len - 1] != '!') {
        char term = '.';
        snprintf(dobrado, sizeof(dobrado), "%s", out);
        dobrar_local(dobrado);
        if (parece_pergunta(dobrado))
            term = '?';
        if (len + 1 < out_size) {
            out[len++] = term;
            out[len] = '\0';
        }
    }
    return 0;
}

/* Monta o prompt da conversa: a fala do usuário preparada
 * (gírias expandidas, sinal final) — o formato do treino sem
 * marcadores de turno (data/conversa-treino.txt, derivado de
 * data/conversa.txt). Codifica só com palavras do vocabulário do
 * modelo (palavra nova é ignorada); se nenhuma palavra da fala é
 * conhecida, retorna 0. */
static int montar_prompt(const Vocabulary *v, const char *fala,
                         int *out_ids, size_t max_ids)
{
    char texto[4096];
    if (preparar_fala(fala, texto, sizeof(texto)) != 0)
        return 0;
    return gen_encode_prompt(v, texto, out_ids, max_ids);
}

/* ---------------- contexto da conversa ---------------- */

/* 1 se a palavra dobrada é "senhor" (não carrega tópico: está
 * em quase toda resposta). */
static int eh_senhor(const char *palavra)
{
    return strcmp(palavra, "senhor") == 0;
}

/* Palavras sem tópico próprio: não servem de contexto. "e você"
 * não diz do que se fala; "durma bem" diz. */
static const char *CHAT_CTX_FRACAS[] = {
    "o", "a", "os", "as", "um", "uma", "de", "do", "da", "dos",
    "das", "e", "em", "no", "na", "nos", "nas", "por", "para",
    "com", "que", "ao", "aos", "ou", "mas", "já", "há", "lhe",
    "me", "te", "se", "você", "voce", "eu", "ele", "ela", "é",
    "sao", "são", "está", "esta", "tá", "ta", "sim", "não",
    "nao", "este", "esta", "isto", "isso", "esse", "essa",
    "também", "tbm", "tmb", NULL
};

/* 1 se a palavra dobrada é só enchimento (não carrega tópico). */
static int eh_palavra_fraca(const char *palavra)
{
    int i;
    for (i = 0; CHAT_CTX_FRACAS[i]; i++) {
        if (strcmp(palavra, CHAT_CTX_FRACAS[i]) == 0)
            return 1;
    }
    return 0;
}

/* Última palavra de conteúdo da última resposta do ABR na
 * memória episódica ("abr disse: ..."): sem "senhor", sem
 * enchimento e sem dígito solto, para usar como contexto da
 * geração (MODELO.md §19.2). Escreve em `out` e devolve 1, ou 0
 * quando não há resposta anterior.
 *
 * É UMA palavra só, e só vale para pergunta (a fala termina com
 * "?"): com K=4, duas palavras de contexto deslocam a fala curta
 * ("tchau." virava ", senhor." — o padrão forte perdia a janela)
 * e dígito não carrega tópico ("3 + 5 = 8" não diz do que se
 * fala). A fala curta sem "?" (saudação, despedida, afirmação)
 * responde sozinha, com o padrão dela. */
static int ultimo_contexto(const Memory *mem, char *out, size_t out_size)
{
    size_t n_ep, i;
    const char *prefixo = "abr disse: ";
    size_t plen = strlen(prefixo);
    if (!mem || !out || out_size == 0)
        return 0;
    out[0] = '\0';
    n_ep = mem_count(mem, MEM_EPISODICA);
    for (i = n_ep; i > 0; i--) {
        const MemEpisode *ep = mem_episode_get(mem, i - 1);
        const char *texto;
        char ultima[64];
        size_t n_pal = 0, pos = 0;
        if (!ep || !ep->text)
            continue;
        if (strncmp(ep->text, prefixo, plen) != 0)
            continue;
        texto = ep->text + plen;
        /* A última palavra de conteúdo, em ordem. */
        while (texto[pos] != '\0') {
            unsigned char c = (unsigned char)texto[pos];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c >= 0x80) {
                size_t inicio = pos, len = 0;
                char dobrada[64];
                int so_digitos = 1;
                size_t k;
                while (texto[pos] != '\0') {
                    unsigned char d = (unsigned char)texto[pos];
                    if (!((d >= 'a' && d <= 'z') ||
                          (d >= 'A' && d <= 'Z') ||
                          (d >= '0' && d <= '9') || d >= 0x80))
                        break;
                    pos++;
                    len++;
                }
                if (len == 0 || len >= sizeof(dobrada))
                    continue;
                memcpy(dobrada, texto + inicio, len);
                dobrada[len] = '\0';
                dobrar_local(dobrada);
                if (eh_senhor(dobrada) || eh_palavra_fraca(dobrada))
                    continue;
                for (k = 0; k < len; k++) {
                    if (dobrada[k] < '0' || dobrada[k] > '9') {
                        so_digitos = 0;
                        break;
                    }
                }
                if (so_digitos)
                    continue;
                memcpy(ultima, texto + inicio, len);
                ultima[len] = '\0';
                n_pal++;
            } else {
                pos++;
            }
        }
        if (n_pal == 0)
            return 0;
        snprintf(out, out_size, "%s", ultima);
        return 1;
    }
    return 0;
}

/* Monta o prompt com o contexto da conversa: a última palavra de
 * conteúdo da resposta anterior do ABR + a fala atual (MODELO.md
 * §19.2). O contexto só entra quando a fala é uma pergunta
 * (termina com "?"): seguimento ("dormir pq?", "pq?") é pergunta;
 * saudação, despedida e afirmação ("tchau.", "oi.", "vou
 * dormir.") têm padrão próprio forte e o contexto deslocaria a
 * janela K=4. O sinal final é o da fala (preparada antes de
 * juntar o contexto). Sem resposta anterior, é o prompt da fala
 * sozinha. Devolve os ids codificados (ou -1 em erro). */
static int montar_prompt_contexto(const Vocabulary *v, const Memory *mem,
                                  const char *fala, int *out_ids,
                                  size_t max_ids)
{
    char ctx[160];
    char pronta[4096];
    size_t plen;
    if (preparar_fala(fala, pronta, sizeof(pronta)) != 0)
        return 0;
    plen = strlen(pronta);
    if (plen > 0 && pronta[plen - 1] == '?' && mem &&
        ultimo_contexto(mem, ctx, sizeof(ctx))) {
        char combinado[4352];
        snprintf(combinado, sizeof(combinado), "%s %s", ctx, pronta);
        return gen_encode_prompt(v, combinado, out_ids, max_ids);
    }
    return gen_encode_prompt(v, pronta, out_ids, max_ids);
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

/* Palavras que sozinhas não dizem do que a fala trata ("o", "a",
 * "e", "de", "que"...): uma fala só com elas — e nenhuma palavra
 * conhecida de conteúdo — não é assunto, é "não sei". Sem isso,
 * "e o morango?" gerava qualquer coisa só porque "e" e "o" estão
 * no vocabulário. */
static const char *CHAT_STOPWORDS[] = {
    "o", "a", "os", "as", "um", "uma", "de", "do", "da", "dos",
    "das", "e", "é", "em", "no", "na", "nos", "nas", "por",
    "para", "com", "se", "que", "ao", "aos", "ou", "mas", "já",
    "há", "lhe", "me", "te", "este", "esta", "isto", "isso",
    "esse", "essa", NULL
};

/* 1 se a palavra dobrada é só enchimento (stopword). */
static int eh_stopword(const char *palavra)
{
    int i;
    char dobrada[64];
    size_t len = strlen(palavra);
    if (len == 0 || len >= sizeof(dobrada))
        return 0;
    memcpy(dobrada, palavra, len + 1);
    dobrar_local(dobrada);
    for (i = 0; CHAT_STOPWORDS[i]; i++) {
        if (strcmp(dobrada, CHAT_STOPWORDS[i]) == 0)
            return 1;
    }
    return 0;
}

/* 1 se o alvo da pergunta é o próprio ABR ("você") ou está vazio:
 * não é um conceito para procurar na base — a resposta está no
 * corpus de conversa ("o que é você?" -> "eu sou um cérebro
 * artificial, Senhor."), então a fala segue para a geração em
 * vez do "não sei". */
static int alvo_eh_voce(const char *alvo)
{
    char copia[128];
    size_t len;
    if (!alvo)
        return 1;
    snprintf(copia, sizeof(copia), "%s", alvo);
    len = strlen(copia);
    while (len > 0 && (copia[len - 1] == '?' || copia[len - 1] == ' ' ||
                       copia[len - 1] == '.' || copia[len - 1] == '!'))
        copia[--len] = '\0';
    if (len == 0)
        return 1;
    dobrar_local(copia);
    return strcmp(copia, "você") == 0 || strcmp(copia, "voce") == 0;
}

int chat_reply(CogEngine *eng, const char *fala, ChatReply *out)
{
    if (!eng || !fala || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (cog_ask(eng, fala, &out->cog) != 0)
        return -1;

    /* Conta calculada pela regra: a resposta é o cálculo, não um
     * fato da base nem geração (MODELO.md §19.3). */
    if (out->cog.conta) {
        out->from_fact = 1;
        out->conta = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 out->cog.answer);
        out->n_steps = 0;
        goto fim;
    }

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
     * palavra conhecida de conteúdo. Nos dois, a resposta honesta
     * é "não sei". A exceção é o alvo "você" (ou vazio): não é um
     * conceito para procurar — a resposta está no corpus de
     * conversa ("o que é você?"), então segue para a geração.
     * Sem rede, fica a resposta honesta do motor cognitivo. */
    out->from_fact = 0;
    if ((out->cog.type == COG_O_QUE || out->cog.type == COG_QUEM) &&
        !alvo_eh_voce(out->cog.target)) {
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

        /* A checagem é na fala sozinha (sem o contexto): as
         * palavras do contexto não podem fingir que a fala tem
         * assunto. Só conta palavra conhecida de conteúdo — não
         * só pontuação nem só enchimento ("e", "o", "de"). */
        n_prompt = montar_prompt(eng->vocab, fala, prompt_ids, 512);
        if (n_prompt < 0) {
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
            goto fim;
        }
        for (i = 0; i < n_prompt; i++) {
            const char *w = vocab_word(eng->vocab, prompt_ids[i]);
            if (w && !tokenizer_is_punct(w) && !eh_stopword(w)) {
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
        /* A geração usa o contexto da conversa (as últimas
         * palavras da resposta anterior — MODELO.md §19.2). */
        n_prompt = montar_prompt_contexto(eng->vocab, eng->mem, fala,
                                          prompt_ids, 512);
        if (n_prompt <= 0) {
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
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

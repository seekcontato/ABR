/* ABR — Artificial Brain Runtime
 * cognition/conversa.c — Conversa gerativa (PLANO.md §8 e §5,
 * etapa 11 da v0.8.0)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "conversa.h"
#include "core/cerebro_geracao.h"
#include "core/nucleo5.h"
#include "language/giria.h"
#include "language/tokenizer.h"
#include "network/tags_abr.h"
#include "training/autonomo.h"
#include "cognition/copia_cabeca.h"
#include "cognition/lexico_conhecido.h"

/* Codifica o prompt no modo do modelo: palavras (gen_encode_prompt)
 * ou caracteres (tokenizer_encode_char, quando o vocabulário é o
 * fixo de 129 do modo caracteres — vocab_is_fixed). O resto do chat
 * (reforço de conhecimento, reconstrução, avaliação) trabalha com
 * ids e não distingue os modos. */

/* Cabeça de cópia treinada (peça opcional): carrega copia.bin
 * (ABR_COPIA_BIN ou ./copia.bin) uma vez; ausente = desligada.
 * ABR_COPIA_CABECA=0 desliga (ablação); ABR_COPIA_GATE escala o
 * gate aprendido (varredura). */
typedef struct {
    CopiaCabeca *cc;
    const int *fonte;
    size_t n_fonte;
} CopiaCtx;

static int copia_dist_cb(void *ctx, const int *gerados,
                         size_t n_gerados, float *dist, int vocab,
                         float *gate)
{
    CopiaCtx *c = (CopiaCtx *)ctx;
    return copia_cabeca_dist(c->cc, c->fonte, c->n_fonte, gerados,
                             n_gerados, dist, vocab, gate);
}

static CopiaCabeca *copia_cabeca_global(void)
{
    static CopiaCabeca *cc = NULL;
    static int tentou = 0;
    const char *env;
    if (tentou)
        return cc;
    tentou = 1;
    env = getenv("ABR_COPIA_CABECA");
    if (env && (strcmp(env, "0") == 0 || strcmp(env, "off") == 0))
        return NULL;
    env = getenv("ABR_COPIA_BIN");
    cc = copia_cabeca_carregar(env ? env : "copia.bin");
    return cc;
}

static int codificar_prompt_modo(const Vocabulary *v, const char *texto,
                                 int *out_ids, size_t max_ids)
{
    if (vocab_is_fixed(v))
        return tokenizer_encode_char(texto, out_ids, max_ids);
    return gen_encode_prompt(v, texto, out_ids, max_ids);
}

/* Decodifica a resposta no modo do modelo: palavras (com espaços)
 * ou caracteres (só concatenação — o espaço já é um token). */
static int decodificar_resposta_modo(const Vocabulary *v, const int *ids,
                                     size_t n_ids, char *out, size_t out_size)
{
    if (vocab_is_fixed(v))
        return tokenizer_decode_char(v, ids, n_ids, out, out_size);
    return tokenizer_decode(v, ids, n_ids, out, out_size);
}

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
    if (strstr(texto, "tudo bem") != NULL ||
        strstr(texto, "como vai") != NULL ||
        strstr(texto, "como está") != NULL ||
        strstr(texto, "como esta") != NULL)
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

/* 1 se a fala (dobrada) é saudação: ganha "!" no prompt, não ".".
 * "oi." caía no padrão de fim de frase do corpus e o modelo gerava
 * uma pergunta ("o que é um anúncio?") em vez de cumprimentar —
 * visto no telefone e no dataset v2 (2026-12-13). O diálogo de
 * treino tem "oi!"/"olá!" seguidos de saudação. */
static int eh_saudacao(const char *texto)
{
    static const char *prefixos[] = {
        "oi", "olá", "ola", "opa", "eai", "e aí", "eae", "hey",
        "salve", "bom dia", "boa tarde", "boa noite", "fala aí",
        "fala ai", NULL
    };
    int i;
    for (i = 0; prefixos[i]; i++) {
        size_t pl = strlen(prefixos[i]);
        if (strncmp(texto, prefixos[i], pl) == 0 &&
            (texto[pl] == ' ' || texto[pl] == ',' ||
             texto[pl] == '\0'))
            return 1;
    }
    return 0;
}

/* Prepara a fala para o prompt: expande as gírias e põe o sinal
 * final — "?" se parece pergunta, "!" se é saudação, "." se não
 * parece. A decisão é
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
        else if (eh_saudacao(dobrado))
            term = '!';
        if (len + 1 < out_size) {
            out[len++] = term;
            out[len] = '\0';
        }
    }
    return 0;
}


/* Separa pensamento e resposta de uma geração no formato com
 * tags (dataset v3): o modelo gera " pensamento\n<|ABR|> resposta
 * \n<|FIM|>" a partir do prompt "<|PROMPT|> fala\n<|THINK|>".
 * Pensamento = antes de <|ABR|>; resposta = depois, até <|FIM|>
 * ou quebra de linha. Sem <|ABR|>, tudo é resposta (cortada em
 * <|FIM|>/quebra) e o pensamento fica vazio — pensamento nunca
 * vaza para a resposta. Retorna 0 ou -1 (resposta vazia). */
/* Busca uma tag sem distinguir caixa: o alfabeto de 129 não
 * tem maiúsculas, então o modelo gera <|abr|>/<|fim|> mesmo
 * treinando com <|ABR|>/<|FIM|> escritos no dataset. */
static const char *buscar_tag(const char *texto, const char *tag)
{
    size_t lt = strlen(tag), i;
    const char *p;
    for (p = texto; *p; p++) {
        for (i = 0; i < lt; i++) {
            char a = p[i], b = tag[i];
            if (a >= 'A' && a <= 'Z')
                a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z')
                b = (char)(b - 'A' + 'a');
            if (a != b)
                break;
        }
        if (i == lt)
            return p;
    }
    return NULL;
}

/* Remove qualquer tag de papel crua do texto exibido (tag-leak
 * medido no teste ao vivo de 2026-12-14: <|fim|>/<|prompt|>/
 * <|think|> vazaram no pensamento mostrado). Pensamento e
 * resposta nunca exibem tag, mesmo se a geração bagunçar a
 * estrutura. Colapsa espaços que a remoção deixar. */
static void limpar_tags(char *texto)
{
    static const char *const tags[] = {
        "<|PROMPT|>", "<|THINK|>", "<|ABR|>", "<|FIM|>",
        "<|VISAO|>", "<|TEXTO|>", "<|CONTINUA|>",
        "<|HISTORICO|>", "<|MEMORIA|>", "<|EMOCAO|>", "<|OPINIAO|>",
        "<|FALA|>", "<|PENSAMENTO|>", NULL
    };
    size_t i;
    for (i = 0; tags[i]; i++) {
        const char *achou;
        while ((achou = buscar_tag(texto, tags[i])) != NULL) {
            size_t pos = (size_t)(achou - texto);
            size_t lt = strlen(tags[i]);
            memmove(texto + pos, texto + pos + lt,
                    strlen(texto + pos + lt) + 1);
        }
    }
    /* Colapsa espaços/quebras repetidos e apara as pontas. */
    {
        size_t r = 0, w = 0;
        int espaco = 1;
        while (texto[r]) {
            char c = texto[r++];
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
                if (!espaco)
                    texto[w++] = ' ';
                espaco = 1;
            } else {
                texto[w++] = c;
                espaco = 0;
            }
        }
        while (w > 0 && texto[w - 1] == ' ')
            w--;
        texto[w] = '\0';
    }
}

static int separar_tags(const char *gerado, char *pensamento,
                        size_t pensamento_size, char *resposta,
                        size_t resposta_size)
{
    const char *abr, *ini, *fim, *corte;
    size_t n;
    if (!gerado || !pensamento || !resposta)
        return -1;
    pensamento[0] = '\0';
    resposta[0] = '\0';
    abr = buscar_tag(gerado, "<|ABR|>");
    if (abr) {
        ini = gerado;
        while (*ini == ' ' || *ini == '\n' || *ini == '\r' ||
               *ini == '\t')
            ini++;
        fim = abr;
        /* Pensamento é só o primeiro trecho: se a geração fechou
         * o bloco e inventou a próxima pergunta antes do <|ABR|>,
         * corta no <|FIM|>/<|PROMPT|> em vez de exibir a bagunça. */
        corte = buscar_tag(ini, "<|FIM|>");
        if (corte && corte < fim)
            fim = corte;
        corte = buscar_tag(ini, "<|PROMPT|>");
        if (corte && corte < fim)
            fim = corte;
        corte = buscar_tag(ini, "<|FALA|>");
        if (corte && corte < fim)
            fim = corte;
        while (fim > ini && (fim[-1] == ' ' || fim[-1] == '\n' ||
                             fim[-1] == '\r' || fim[-1] == '\t'))
            fim--;
        n = (size_t)(fim - ini);
        if (n >= pensamento_size)
            n = pensamento_size - 1;
        memcpy(pensamento, ini, n);
        pensamento[n] = '\0';
        limpar_tags(pensamento);
        ini = abr + 7; /* strlen("<|ABR|>") */
    } else {
        ini = gerado;
    }
    while (*ini == ' ' || *ini == '\n' || *ini == '\r' ||
           *ini == '\t')
        ini++;
    fim = ini;
    while (*fim && *fim != '\n' &&
           buscar_tag(fim, "<|FIM|>") != fim &&
           buscar_tag(fim, "<|PROMPT|>") != fim &&
           buscar_tag(fim, "<|THINK|>") != fim &&
           buscar_tag(fim, "<|FALA|>") != fim &&
           buscar_tag(fim, "<|PENSAMENTO|>") != fim &&
           buscar_tag(fim, "<|ABR|>") != fim &&
           buscar_tag(fim, "<|VISAO|>") != fim &&
           buscar_tag(fim, "<|EMOCAO|>") != fim &&
           buscar_tag(fim, "<|OPINIAO|>") != fim)
        fim++;
    while (fim > ini && (fim[-1] == ' ' || fim[-1] == '\r' ||
                         fim[-1] == '\t'))
        fim--;
    n = (size_t)(fim - ini);
    if (n == 0)
        return -1;
    if (n >= resposta_size)
        n = resposta_size - 1;
    memcpy(resposta, ini, n);
    resposta[n] = '\0';
    limpar_tags(resposta);
    if (resposta[0] == '\0')
        return -1;
    return 0;
}


/* ---------------- histórico e memória no prompt ----------------
 * Contexto de memória maior (pedido do Sergio, 2026-12-14: "ele é
 * um cérebro, não é para ter limitações de memórias"). Três
 * camadas, todas com orçamento medido: a janela de atenção
 * (expandível, ver atn_expandir_contexto), as últimas trocas da
 * conversa como <|HISTORICO|> e um episódio recuperado do
 * hipocampo como <|MEMORIA|> quando a fala pede lembrança. O
 * formato é o mesmo do lote de treino multiturno (dataset v6):
 * o modelo aprende a usar o histórico, não só a vê-lo. */

static void limpar_para_contexto(const char *src, char *dst, size_t cap)
{
    size_t i;
    snprintf(dst, cap, "%s", src ? src : "");
    limpar_tags(dst);
    for (i = 0; dst[i]; i++)
        if (dst[i] == '\n' || dst[i] == '\r' || dst[i] == '|')
            dst[i] = ' ';
}

/* Episódio do hipocampo por ordem cronológica (0 = mais velho
 * guardado). O anel guarda em eps[proximo] o próximo a sair. */
static const ChEpisodio *hip_cronologico(const CerebroHumano *ch,
                                         size_t ordem)
{
    size_t idx;
    if (!ch || ordem >= ch->hip.n)
        return NULL;
    if (ch->hip.n < CH_MAX_EPISODIOS)
        idx = ordem;
    else
        idx = (ch->hip.proximo + ordem) % CH_MAX_EPISODIOS;
    return &ch->hip.eps[idx];
}

/* Monta "<|HISTORICO|> senhor: ... abr: ... | senhor: ... abr: ..."
 * com as últimas trocas que couberem no orçamento (recentes
 * primeiro; no máximo 3). Devolve quantas trocas entraram. */
static int montar_historico(const CogEngine *eng, int formato,
                            size_t orcamento,
                            char *out, size_t out_size)
{
    char trechos[3][1024];
    int n_trechos = 0, usados = 0;
    size_t total, k;
    out[0] = '\0';
    if (!eng || orcamento < 60 || out_size < 64)
        return 0;
    for (k = 0; k < 3 && k < eng->ch.hip.n; k++) {
        const ChEpisodio *ep =
            hip_cronologico(&eng->ch, eng->ch.hip.n - 1 - k);
        char fala[160], resp[128]; /* truncado: a fala do Senhor
                                     * importa mais que a resposta
                                     * longa do conceito */
        if (!ep || !ep->fala[0] || !ep->resposta[0])
            continue;
        limpar_para_contexto(ep->fala, fala, sizeof(fala));
        limpar_para_contexto(ep->resposta, resp, sizeof(resp));
        snprintf(trechos[n_trechos], sizeof(trechos[0]),
                 "senhor: %s abr: %s", fala, resp);
        n_trechos++;
    }
    total = strlen(abr_tag_passado(formato)) + 1;
    /* Entra do mais recente para trás enquanto couber; a ordem no
     * texto é cronológica. */
    while (usados < n_trechos &&
           total + strlen(trechos[usados]) + 3 <= orcamento) {
        total += strlen(trechos[usados]) + 3;
        usados++;
    }
    if (usados == 0)
        return 0;
    snprintf(out, out_size, "%s ", abr_tag_passado(formato));
    for (k = (size_t)usados; k > 0; k--) {
        if (k < (size_t)usados)
            strncat(out, " | ", out_size - strlen(out) - 1);
        strncat(out, trechos[k - 1], out_size - strlen(out) - 1);
    }
    strncat(out, "\n", out_size - strlen(out) - 1);
    return usados;
}

/* 1 se a fala pede lembrança/referência ao passado (aí o episódio
 * recuperado entra como <|MEMORIA|>). */
static int pede_memoria(const char *fala)
{
    static const char *const marcas[] = {
        "lembra", "lembrar", "ontem", "antes", "você disse",
        "vc disse", "falamos", "conversamos", "naquela", "aquele dia",
        "outra vez", "de novo aquilo", NULL
    };
    char dobrada[1024];
    size_t i;
    snprintf(dobrada, sizeof(dobrada), "%s", fala ? fala : "");
    dobrar_local(dobrada);
    for (i = 0; marcas[i]; i++)
        if (strstr(dobrada, marcas[i]))
            return 1;
    return 0;
}

/* 1 se a palavra dobrada aparece como palavra inteira no texto
 * dobrado. */
static int palavra_no_texto(const char *texto, const char *palavra)
{
    size_t lp = strlen(palavra);
    const char *p = texto;
    while ((p = strstr(p, palavra)) != NULL) {
        unsigned char antes = p == texto ? ' ' : (unsigned char)p[-1];
        unsigned char depois = (unsigned char)p[lp];
        int antes_palavra = (antes >= 'a' && antes <= 'z') ||
                            antes >= 0x80;
        int depois_palavra = (depois >= 'a' && depois <= 'z') ||
                             depois >= 0x80;
        if (!antes_palavra && !depois_palavra)
            return 1;
        p++;
    }
    return 0;
}

/* Histórico só entra quando a fala pede referência ou é
 * continuação clara (correção pós-telefone v6, 2026-12-14:
 * "oi" com histórico de gato virou "o pipoca deve estar bem...
 * dormindo na janela" — o histórico injetado em toda fala
 * ensinou o modelo a responder qualquer coisa com o episódio).
 * Saudação e pergunta nova de outro assunto NÃO recebem
 * histórico. Entra quando: pede lembrança, tem pronome/elipse
 * de seguimento, ou repete palavra de conteúdo de uma troca
 * recente (o assunto continua). */
static int fala_pede_historico(const CogEngine *eng, const char *fala)
{
    static const char *const marcadores[] = {
        "ele", "ela", "eles", "elas", "isso", "esse", "essa",
        "esses", "essas", "aquele", "aquela", "aquilo", "nele",
        "nela", "aonde", "depois", "então", "entao", "dele", "dela",
        "nisso", "mesmo", "também", "tambem", "outro", "outra",
        "aí", "ai", "lá", "la", "continua", NULL
    };
    static const char *const fracas[] = {
        "para", "como", "qual", "quem", "onde", "quando",
        "porque", "você", "voce", "sobre", "senhor", "abr",
        "está", "esta", "tudo", "bem", "muito", "mais", NULL
    };
    char dobrada[1024];
    size_t i, k;
    if (!eng || eng->ch.hip.n == 0)
        return 0;
    snprintf(dobrada, sizeof(dobrada), "%s", fala ? fala : "");
    dobrar_local(dobrada);
    if (pede_memoria(fala))
        return 1;
    /* Saudação abre conversa nova: sem histórico, mesmo que uma
     * palavra coincida com episódio antigo. */
    {
        const char *ini = dobrada;
        while (*ini == ' ')
            ini++;
        if (eh_saudacao(ini))
            return 0;
    }
    /* Elipse curta de seguimento ("q?", "certo", "e amanhã?",
     * "por quê?"): fala sem assunto próprio continua o assunto
     * anterior — sem histórico ela cai em atrator (medido no
     * telefone: "q?" -> "dá 20, senhor."). */
    {
        int palavras = 0;
        const char *q = dobrada;
        while (*q) {
            while (*q && !((*q >= 'a' && *q <= 'z') ||
                           (unsigned char)*q >= 0x80))
                q++;
            if (!*q) break;
            palavras++;
            while (*q && ((*q >= 'a' && *q <= 'z') ||
                          (unsigned char)*q >= 0x80))
                q++;
        }
        if (palavras > 0 && palavras <= 3)
            return 1;
    }
    for (i = 0; marcadores[i]; i++)
        if (palavra_no_texto(dobrada, marcadores[i]))
            return 1;
    /* Overlap de assunto: palavra de conteúdo da fala presente
     * numa das trocas recentes ("já arrumou a bicicleta?"). */
    {
        char copia[1024];
        char *p;
        snprintf(copia, sizeof(copia), "%s", dobrada);
        p = copia;
        while (*p) {
            char *tok;
            while (*p && !((*p >= 'a' && *p <= 'z') ||
                           (unsigned char)*p >= 0x80))
                p++;
            if (!*p)
                break;
            tok = p;
            while (*p && ((*p >= 'a' && *p <= 'z') ||
                          (unsigned char)*p >= 0x80))
                p++;
            if (*p)
                *p++ = '\0';
            if (strlen(tok) < 4)
                continue;
            for (i = 0; fracas[i]; i++)
                if (strcmp(tok, fracas[i]) == 0)
                    break;
            if (fracas[i])
                continue;
            for (k = 0; k < 3 && k < eng->ch.hip.n; k++) {
                const ChEpisodio *ep = hip_cronologico(
                    &eng->ch, eng->ch.hip.n - 1 - k);
                char ep_txt[2048];
                if (!ep)
                    continue;
                snprintf(ep_txt, sizeof(ep_txt), "%s", ep->fala);
                dobrar_local(ep_txt);
                if (palavra_no_texto(ep_txt, tok))
                    return 1;
            }
        }
    }
    return 0;
}

/* ---------------- emoção nomeada no prompt ----------------
 * Peça 6 do quebra-cabeça: o estado interno ganha nome da
 * lista de 29 do Sergio (emocao.c) e entra como <|EMOCAO|>
 * só quando a fala pede o estado ou a intensidade é forte —
 * mesma lição do histórico: injetar em toda fala ensina o
 * modelo a responder qualquer coisa com o estado. O bloco
 * carrega nome + intensidade + motivo; a frase continua
 * gerada pelos neurônios (lote v9 ensina a verbalizar). */

static void sinais_do_motor(const CogEngine *eng, const char *fala,
                            EmocaoSinais *s)
{
    memset(s, 0, sizeof(*s));
    s->dopamina = eng->ch.mod.dopamina;
    s->acetilcolina = eng->ch.mod.acetilcolina;
    s->noradrenalina = eng->ch.mod.noradrenalina;
    s->serotonina = eng->ch.mod.serotonina;
    s->saliencia = eng->ch.mod.saliencia;
    s->energia = eng->ch.hom.energia;
    s->necessidade_sono = eng->ch.hom.necessidade_sono;
    s->turnos = eng->ch.hom.turnos;
    s->elogio = emocao_fala_tem_elogio(fala);
    s->fala_triste = emocao_fala_triste(fala);
}

/* Gate de ancoragem de entidade (correção v6): 1 se pensamento
 * ou resposta nomeia entidade/frase-atrator que NÃO está na
 * fala nem no contexto injetado — "o pipoca deve estar bem...
 * dormindo na janela" para um "oi". Quem chama retenta a
 * geração; o gate mental rejeita se persistir. Sem template:
 * só barra o que não tem âncora. */
static int geracao_sem_ancora(const char *pensamento,
                              const char *resposta,
                              const char *contexto)
{
    static const char *const atratores[] = {
        "dormindo na janela", "lembro do gato",
        "deve estar bem, senhor, dormindo", NULL
    };
    static const char *const prefixos_entidade[] = {
        "seu gato ", "seu cachorro ", "o gato ", NULL
    };
    char texto[4096], ctx[8192];
    size_t i;
    snprintf(texto, sizeof(texto), "%s %s",
             pensamento ? pensamento : "",
             resposta ? resposta : "");
    dobrar_local(texto);
    snprintf(ctx, sizeof(ctx), "%s", contexto ? contexto : "");
    dobrar_local(ctx);
    for (i = 0; atratores[i]; i++)
        if (strstr(texto, atratores[i]) &&
            !strstr(ctx, atratores[i]) &&
            !palavra_no_texto(ctx, "gato") &&
            !palavra_no_texto(ctx, "janela"))
            return 1;
    /* "seu gato <nome>": o nome tem que estar no contexto. */
    for (i = 0; prefixos_entidade[i]; i++) {
        const char *p = strstr(texto, prefixos_entidade[i]);
        char nome[64];
        size_t n = 0;
        if (!p)
            continue;
        p += strlen(prefixos_entidade[i]);
        while (p[n] && ((p[n] >= 'a' && p[n] <= 'z') ||
                        (unsigned char)p[n] >= 0x80) &&
               n + 1 < sizeof(nome)) {
            nome[n] = p[n];
            n++;
        }
        nome[n] = '\0';
        if (n >= 3 && !palavra_no_texto(ctx, nome))
            return 1;
    }
    return 0;
}


/* Gate anti-eco do histórico (telefone 2026-12-17: "q?" ecoou
 * a transcrição em loop "abr: então... abr: então..."). O
 * histórico injetado tem marcadores "senhor:/abr:" em texto puro
 * e o modelo continua a transcrição; o critério de entidade é
 * maximamente satisfeito pelo eco. Barra: (a) marcador de turno
 * vazado; (b) shingle de 4 palavras repetido; (c) 6-grama
 * literal do histórico. Entidade legítima compartilha 1-2
 * palavras, não 6 consecutivas. Conta/sinal isentos no chamador. */
static int eco_tokenizar(char *texto, char **pal, int max)
{
    int n = 0;
    char *p = texto;
    while (*p && n < max) {
        while (*p && !((*p >= 'a' && *p <= 'z') ||
                       (*p >= '0' && *p <= '9') ||
                       (unsigned char)*p >= 0x80))
            p++;
        if (!*p) break;
        pal[n++] = p;
        while (*p && ((*p >= 'a' && *p <= 'z') ||
                      (*p >= '0' && *p <= '9') ||
                      (unsigned char)*p >= 0x80))
            p++;
        if (*p) *p++ = '\0';
    }
    return n;
}
static int eco_shingle_igual(char **a, char **b, int k)
{
    int i;
    for (i = 0; i < k; i++)
        if (strcmp(a[i], b[i]) != 0) return 0;
    return 1;
}
static int resposta_eco_historico(const char *resposta,
                                  const char *historico)
{
    char resp[4096], hist[8192];
    char *pr[256], *ph[512];
    int nr, nh, i, j;
    if (!resposta || !resposta[0]) return 0;
    snprintf(resp, sizeof(resp), "%s", resposta);
    dobrar_local(resp);
    if (strstr(resp, "abr:") || strstr(resp, "| senhor:") ||
        strncmp(resp, "senhor:", 7) == 0)
        return 1;
    nr = eco_tokenizar(resp, pr, 256);
    for (i = 0; i + 4 <= nr; i++)
        for (j = i + 1; j + 4 <= nr; j++)
            if (eco_shingle_igual(pr + i, pr + j, 4))
                return 1;
    if (!historico || !historico[0] || nr < 6) return 0;
    snprintf(hist, sizeof(hist), "%s", historico);
    dobrar_local(hist);
    nh = eco_tokenizar(hist, ph, 512);
    for (i = 0; i + 6 <= nr; i++)
        for (j = 0; j + 6 <= nh; j++)
            if (eco_shingle_igual(pr + i, ph + j, 6))
                return 1;
    return 0;
}

/* Gate anti-sopa (frente coerência, 2026-12-17): a conversa
 * livre passava no gate mental com nota fixa 0.90 mesmo sendo
 * sopa ("de filme, senhor. e o mia de rata calor do sergio."
 * para "muito bem abr"; "senhor, diária." para "então oq vc
 * vai fazer?"). Score medido nas respostas reais da matriz78/
 * telefone32 (fatia1): frase limpa 0, leve 2 (1 palavra fora
 * do léxico), sopa grave >= 4. Sinais, nenhum texto pronto:
 * palavra inventada (fora do léxico conhecido do corpus e
 * fora do contexto — cópia de entidade do antecedente passa),
 * vazamento de bloco ("fato:", "abr respondeu", template de
 * conta fora de conta), cláusula de 3+ palavras sem verbo,
 * fragmento de até 2 palavras sem verbo nem palavra curta
 * legítima ("oi, senhor!"/"obrigado, senhor." passam; conta
 * é isenta no chamador), repetição interna e frase longa.
 * Quem chama retenta com temperatura menor e fica com a
 * tentativa menos sopa; persistindo grave sem sinal, o gate
 * final vira o "não sei" honesto já existente. */
#define SOPA_GRAVE 4
static int sopa_palavra_conhecida(const char *palavra,
                                  const char *contexto_dobrado)
{
    char agulha[80];
    if (strlen(palavra) < 3)
        return 1;
    snprintf(agulha, sizeof(agulha), " %s ", palavra);
    if (strstr(ABR_LEXICO_CONHECIDO, agulha))
        return 1;
    return contexto_dobrado &&
           palavra_no_texto(contexto_dobrado, palavra);
}
static int sopa_tem_verbo(char **pal, int ini, int fim)
{
    static const char *const verbos[] = {
        "é", "são", "está", "estão", "estou", "vou", "vai",
        "vão", "vamos", "sei", "sabe", "quer", "quero", "gosto",
        "gosta", "dá", "faz", "faço", "pode", "posso", "tem",
        "tenho", "sou", "foi", "era", "fica", "fico", "aprende",
        "conversa", "durmo", "dorme", "lembro", "entendo",
        "entende", "ajuda", "ajudo", "fala", "falo", "diz",
        "digo", "chama", "chamo", "mora", "moro", "vive",
        "vivo", "come", "bebe", "late", "joga", "leio", "lê",
        "escreve", "responde", "respondo", "pergunta",
        "pergunto", "tá", "to", "tô", NULL
    };
    static const char *const sufixos[] = {
        "ando", "endo", "indo", "ado", "ido", "ada", "ida",
        "ou", "ei", "amos", "aram", "eram", "ava", "iam",
        "ar", "er", "ir", NULL
    };
    int i, j;
    for (i = ini; i < fim; i++) {
        size_t lp = strlen(pal[i]);
        for (j = 0; verbos[j]; j++)
            if (strcmp(pal[i], verbos[j]) == 0)
                return 1;
        if (lp >= 5)
            for (j = 0; sufixos[j]; j++) {
                size_t ls = strlen(sufixos[j]);
                if (lp > ls &&
                    strcmp(pal[i] + lp - ls, sufixos[j]) == 0)
                    return 1;
            }
    }
    return 0;
}
int chat_resposta_sopa(const char *resposta, const char *contexto)
{
    static const char *const vazamentos[] = {
        "fato:", "senhor disse", "abr respondeu", "<|",
        "de forma simples", NULL
    };
    static const char *const curtas[] = {
        "oi", "olá", "obrigado", "obrigada", "tchau", "certo",
        "sim", "não", "valeu", "bom", "boa", "noite", "dia",
        "tarde", "entendi", "beleza", "perfeito", "legal",
        "gostei", "parabéns", NULL
    };
    char resp[4096], ctx[8192];
    char *pal[256];
    int n, i, j, score = 0;
    if (!resposta || !resposta[0])
        return 0;
    snprintf(resp, sizeof(resp), "%s", resposta);
    dobrar_local(resp);
    if (strstr(resp, "não sei") && strlen(resp) <= 12)
        return 0; /* honesto curto não é sopa */
    snprintf(ctx, sizeof(ctx), "%s", contexto ? contexto : "");
    dobrar_local(ctx);
    for (i = 0; vazamentos[i]; i++)
        if (strstr(resp, vazamentos[i]))
            score += 3;
    /* Template de conta fora de conta ("senhor, dá -0." para
     * emoção): conta de verdade é isenta no chamador. */
    {
        const char *p = resp;
        while ((p = strstr(p, "dá ")) != NULL) {
            const char *q = p + 4;
            if (*q == '-')
                q++;
            if (*q >= '0' && *q <= '9') {
                score += 4;
                break;
            }
            p += 4;
        }
    }
    /* Cláusulas por pontuação, antes de tokenizar (o
     * tokenizador apaga a pontuação). */
    {
        char clausulas[4096];
        char *p;
        snprintf(clausulas, sizeof(clausulas), "%s", resp);
        p = clausulas;
        for (;;) {
            char *fim = p;
            char *cpal[128];
            int cn;
            while (*fim && *fim != '.' && *fim != '!' &&
                   *fim != '?' && *fim != ';' && *fim != ':')
                fim++;
            if (*fim)
                *fim++ = '\0';
            cn = eco_tokenizar(p, cpal, 128);
            if (cn >= 3 && !sopa_tem_verbo(cpal, 0, cn))
                score += 2;
            if (!*fim)
                break;
            p = fim;
        }
    }
    n = eco_tokenizar(resp, pal, 256);
    if (n == 0)
        return score;
    for (i = 0; i < n; i++)
        if (!sopa_palavra_conhecida(pal[i], ctx))
            score += 2;
    for (i = 0; i < n; i++) {
        int rep = 0;
        if (strlen(pal[i]) < 4)
            continue;
        for (j = 0; j < n; j++)
            if (strcmp(pal[i], pal[j]) == 0)
                rep++;
        if (rep >= 3) {
            score += 2;
            break;
        }
    }
    if (n <= 2 && !sopa_tem_verbo(pal, 0, n)) {
        int curta = 0;
        for (i = 0; i < n; i++)
            for (j = 0; curtas[j]; j++)
                if (strcmp(pal[i], curtas[j]) == 0)
                    curta = 1;
        if (!curta)
            score += 4;
    }
    if (n > 18)
        score += 1;
    return score;
}


/* Gate de ancoragem de conversa SEM fato (hipótese coerência
 * 2026-12-17, atrás de ABR_GATE_ANCORA_CONVERSA=1): conversa
 * livre sem sinal de fato/identidade/conta passava com nota
 * fixa mesmo respondendo sobre outra coisa ("senhor, diária."
 * para "então oq vc vai fazer?"). Barra resposta que não
 * compartilha palavra de conteúdo com a fala — reação social
 * ("obrigado, senhor.", "oi, senhor! tudo bem?") e honesto
 * passam, porque elogio/saudação não pedem âncora de tema.
 * Só barra/retenta; quem fala continuam sendo os neurônios. */
int chat_conversa_sem_ancora(const char *fala, const char *resposta)
{
    static const char *const sociais[] = {
        "obrigado", "obrigada", "que bom", "tudo bem", "oi,",
        "olá", "ola,", "pode perguntar", "estou aqui", "entendi",
        "valeu", "beleza", "perfeito", "legal", "gostei",
        "parabéns", "bom dia", "boa tarde", "boa noite", NULL
    };
    static const char *const enchimento[] = {
        "para", "como", "qual", "quem", "onde", "quando",
        "porque", "você", "voce", "isso", "esse", "essa",
        "este", "esta", "sobre", "então", "entao", "muito",
        "bem", "abr", "senhor", "fazer", "quero", "queria",
        "pode", "posso", "está", "esta", "estou", "agora",
        "hoje", "aqui", "ainda", "também", "tambem", NULL
    };
    char f[1024], r[4096];
    char *pal[128];
    int n, i, j, tem_conteudo = 0;
    if (!fala || !resposta || !resposta[0])
        return 0;
    snprintf(r, sizeof(r), "%s", resposta);
    dobrar_local(r);
    if (strstr(r, "não sei") || strstr(r, "nao sei") ||
        strstr(r, "não entendi") || strstr(r, "não conheço"))
        return 0;
    for (i = 0; sociais[i]; i++)
        if (strstr(r, sociais[i]))
            return 0;
    snprintf(f, sizeof(f), "%s", fala);
    dobrar_local(f);
    n = eco_tokenizar(f, pal, 128);
    for (i = 0; i < n; i++) {
        int pula = 0;
        if (strlen(pal[i]) < 4)
            continue;
        for (j = 0; enchimento[j]; j++)
            if (strcmp(pal[i], enchimento[j]) == 0)
                pula = 1;
        if (pula)
            continue;
        tem_conteudo = 1;
        if (palavra_no_texto(r, pal[i]))
            return 0;
    }
    return tem_conteudo;
}
static int gate_ancora_conversa_ligado(void)
{
    const char *e = getenv("ABR_GATE_ANCORA_CONVERSA");
    return e && (strcmp(e, "1") == 0 || strcmp(e, "2") == 0);
}
static int gate_ancora_conversa_final(void)
{
    const char *e = getenv("ABR_GATE_ANCORA_CONVERSA");
    return e && strcmp(e, "1") == 0; /* =2: só retenta */
}

/* Gate P0 atrator de opinião fora de rota (telefone
 * 2026-12-17: "oi" gerou pensamento de opinião e respondeu
 * "não gosto de calor da terra"). Frase de posição/preferência
 * sem pergunta de opinião é atrator: retenta; persistindo, o
 * Só retry: rejeição final medida derrubou conversa 16->10. */
static int atrator_opiniao_fora_rota(const char *pensamento,
                                     const char *resposta,
                                     const char *contexto)
{
    /* Marcadores fortes do template de opinião: sempre atrator
     * fora de rota. Polaridade solta ("gosto de X") só é atrator
     * se o tema X não está ancorado na fala/contexto — opinião
     * espontânea sobre o assunto da conversa é legítima, e
     * temas de identidade ("gosto de aprender/conversar") passam. */
    static const char *const frases[] = {
        "leio minha preferência", "digo minha posição",
        "o que vivi em contraste", "por fatos digo o que acho",
        "minha preferência aprendida", "sou neutro sobre",
        "sou neutro em", "ainda não tenho opinião", NULL
    };
    static const char *const temas_identidade[] = {
        "aprender", "conversar", "português", "portugues", NULL
    };
    char texto[4096], ctx[8192], tema[PREF_TEMA_MAX];
    size_t i;
    snprintf(texto, sizeof(texto), "%s %s",
             pensamento ? pensamento : "",
             resposta ? resposta : "");
    dobrar_local(texto);
    for (i = 0; frases[i]; i++)
        if (strstr(texto, frases[i]))
            return 1;
    if (pref_posicao_declarada(texto, tema, sizeof(tema), NULL)) {
        snprintf(ctx, sizeof(ctx), "%s", contexto ? contexto : "");
        dobrar_local(ctx);
        for (i = 0; temas_identidade[i]; i++)
            if (strcmp(tema, temas_identidade[i]) == 0)
                return 0;
        if (!palavra_no_texto(ctx, tema))
            return 1;
    }
    return 0;
}

/* Gate de ancoragem emocional: com <|EMOCAO|> no prompt, a
 * geração tem que nomear O estado injetado — copiar nome raro
 * é o gargalo medido (cand-e: injetado calma, respondeu
 * "estou alegria"). Sem o nome, ou com outro nome da lista,
 * retenta a amostragem; a última tentativa segue pro gate
 * mental. Sem template: só barra estado trocado/ausente. */
static int emocao_sem_ancora(const char *pensamento,
                             const char *resposta,
                             const char *estado)
{
    static const char *const nomes[] = {
        "admiração", "alívio", "anseio", "ansiedade", "calma",
        "confusão", "constrangimento", "desejo", "alegria",
        "dor empática", "espanto", "estranhamento", "excitação",
        "interesse", "medo", "nostalgia", "satisfação",
        "surpresa", "tédio", "tristeza", NULL
    };
    char texto[4096];
    size_t i;
    if (!estado || !estado[0])
        return 0;
    snprintf(texto, sizeof(texto), "%s %s",
             pensamento ? pensamento : "",
             resposta ? resposta : "");
    dobrar_local(texto);
    if (strstr(texto, estado))
        return 0;
    for (i = 0; nomes[i]; i++)
        if (strstr(texto, nomes[i]))
            return 1; /* nomeou outro estado */
    return 1; /* não nomeou estado nenhum */
}


/* Gate de polaridade da opinião (peça 7): com <|OPINIAO|> no
 * prompt, a geração tem que verbalizar A posição injetada —
 * gosto não pode sair "não gosto", e sem experiência a frase
 * tem que ser o honesto "ainda não tenho opinião", nunca um
 * gosto inventado. Contradição/ausência retenta a amostragem;
 * a simulação mental rejeita se persistir. Sem template. */
static int opiniao_sem_ancora(const char *pensamento,
                              const char *resposta, int posicao)
{
    char texto[4096];
    int pol;
    snprintf(texto, sizeof(texto), "%s %s",
             pensamento ? pensamento : "",
             resposta ? resposta : "");
    if (posicao == PREF_SEM_OPINIAO)
        return !pref_texto_sem_opiniao(texto);
    if (pref_texto_sem_opiniao(texto))
        return 1; /* tem posição e disse que não tem */
    pol = pref_polaridade_texto(texto);
    if (posicao == PREF_GOSTO)
        return pol != 1;
    if (posicao == PREF_NAO_GOSTO)
        return pol != -1;
    /* Neutro: qualquer polaridade clara contradiz. */
    return pol != 0;
}

/* Episódio real do hipocampo sobre o tema (o "porquê" da
 * opinião): fala guardada mais recente que menciona o tema. */
static int episodio_do_tema(const CogEngine *eng, const char *tema,
                            char *out, size_t cap)
{
    size_t k;
    out[0] = '\0';
    for (k = 0; k < eng->ch.hip.n; k++) {
        const ChEpisodio *ep =
            hip_cronologico(&eng->ch, eng->ch.hip.n - 1 - k);
        char dobrada[1024];
        if (!ep || !ep->fala[0])
            continue;
        snprintf(dobrada, sizeof(dobrada), "%s", ep->fala);
        dobrar_local(dobrada);
        if (palavra_no_texto(dobrada, tema)) {
            char limpa[160];
            limpar_para_contexto(ep->fala, limpa, sizeof(limpa));
            dobrar_local(limpa);
            snprintf(out, cap, "%.110s", limpa);
            return 1;
        }
    }
    return 0;
}

/* Monta o prompt da conversa: a fala do usuário preparada
 * (gírias expandidas, sinal final) — o formato do treino sem
 * marcadores de turno (data/dataset-v1-treino.txt, convertido
 * de data/dataset-v1.txt por tools/converter_dataset.py). Codifica só com palavras do vocabulário do
 * modelo (palavra nova é ignorada); se nenhuma palavra da fala é
 * conhecida, retorna 0. */
static int montar_prompt(const Vocabulary *v, const char *fala,
                         int *out_ids, size_t max_ids)
{
    char texto[4096];
    if (preparar_fala(fala, texto, sizeof(texto)) != 0)
        return 0;
    return codificar_prompt_modo(v, texto, out_ids, max_ids);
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
        return codificar_prompt_modo(v, combinado, out_ids, max_ids);
    }
    return codificar_prompt_modo(v, pronta, out_ids, max_ids);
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
    "esse", "essa", "seu", "sua", "seus", "suas", "meu", "minha",
    "meus", "minhas", "teu", "tua", "nosso", "nossa", NULL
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

/* ---------------- geração fundamentada no conhecimento ----------------
 *
 * Antes de gerar, o modelo BUSCA no próprio conhecimento (v1.0.0):
 * as palavras de conteúdo da fala (e do contexto da conversa, que
 * já vem no prompt) procuram conceitos na base — por palavra e por
 * relação — e lembranças na memória (itens, associações e episódios
 * recentes). As palavras encontradas viram o conjunto de reforço
 * da geração (GEN_KNOWLEDGE_BOOST por passo): o top-3 passa a
 * refletir o conhecimento, não só a frequência da tabela.
 *
 * O reforço nunca inventa fato: só reordena palavras que o modelo
 * já conhece. Fatos continuam vindo só da base (o caminho do
 * "achou conceito" nem chega à geração). E o reforço não muda o
 * "não sei" honesto: pergunta "o que é / quem é" sem conceito e
 * fala sem palavra conhecida voltam antes de gerar.
 *
 * Limite honesto: os neurônios do núcleo ainda NÃO entram aqui —
 * um neurônio carrega só especialização (geral/entrada/saída/
 * memória) e região, sem nenhuma palavra associada, e o `conversar`
 * nem instancia o núcleo. A ponte núcleo → palavras é trabalho da
 * unificação total (um único modo); o que entra agora é o
 * conhecimento com palavras: conceitos + memória. */

/* 1 se o id já está no conjunto. */
static int id_no_conjunto(const int *ids, size_t n, int id)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (ids[i] == id)
            return 1;
    }
    return 0;
}

/* Junta os ids de conteúdo de `texto` ao conjunto (só palavras do
 * vocabulário: sem pontuação, sem enchimento, sem "senhor"/"abr").
 * Devolve o novo tamanho do conjunto. */
static size_t juntar_ids_texto(const Vocabulary *v, const char *texto,
                               int *ids, size_t n_ids, size_t max_ids)
{
    int tmp[512];
    int n, i;
    if (!v || !texto || !ids)
        return n_ids;
    n = codificar_prompt_modo(v, texto, tmp, 512);
    if (n <= 0)
        return n_ids;
    for (i = 0; i < n; i++) {
        const char *w = vocab_word(v, tmp[i]);
        if (!w || tokenizer_is_punct(w) || eh_stopword(w) ||
            eh_senhor(w) || strcmp(w, "abr") == 0)
            continue;
        if (id_no_conjunto(ids, n_ids, tmp[i]))
            continue;
        if (n_ids >= max_ids)
            break;
        ids[n_ids++] = tmp[i];
    }
    return n_ids;
}

/* 1 se o nome já está na lista "A, B, C" (comparação por nome
 * inteiro, não por substring: "Gato" não casa com "Gatos"). */
static int nome_ja_listado(const char *nomes, const char *nome)
{
    size_t nl = strlen(nome);
    const char *p = nomes;
    if (!nomes || !*nomes)
        return 0;
    while ((p = strstr(p, nome)) != NULL) {
        int antes_ok = (p == nomes) ||
                       (p >= nomes + 2 && p[-1] == ' ' && p[-2] == ',');
        int depois_ok = (p[nl] == '\0') || (p[nl] == ',');
        if (antes_ok && depois_ok)
            return 1;
        p += nl;
    }
    return 0;
}

/* Acrescenta o nome à lista (sem duplicata, sem estourar). */
static void juntar_nome(char *nomes, size_t nomes_size, const char *nome)
{
    size_t len;
    if (!nomes || nomes_size == 0 || !nome || !*nome)
        return;
    if (nome_ja_listado(nomes, nome))
        return;
    len = strlen(nomes);
    if (len + strlen(nome) + 3 > nomes_size)
        return;
    if (len > 0)
        strcat(nomes, ", ");
    strcat(nomes, nome);
}

/* As palavras de um conceito entram no reforço: nome, definição,
 * propriedades e relações. O nome vai também para a lista de
 * conceitos consultados (o que a tela mostra). */
static size_t coletar_conceito(const Vocabulary *v, const Concept *c,
                               int *ids, size_t n_ids, size_t max_ids,
                               char *nomes, size_t nomes_size)
{
    size_t i;
    if (!v || !c)
        return n_ids;
    if (c->name)
        juntar_nome(nomes, nomes_size, c->name);
    if (c->name)
        n_ids = juntar_ids_texto(v, c->name, ids, n_ids, max_ids);
    if (c->definition)
        n_ids = juntar_ids_texto(v, c->definition, ids, n_ids, max_ids);
    for (i = 0; i < c->n_properties; i++)
        n_ids = juntar_ids_texto(v, c->properties[i], ids, n_ids, max_ids);
    for (i = 0; i < c->n_relations; i++)
        n_ids = juntar_ids_texto(v, c->relations[i], ids, n_ids, max_ids);
    return n_ids;
}

/* 1 se o texto dobrado contém a palavra (substring, sem
 * diferenciar maiúsculas/minúsculas nem acentos). */
static int contem_palavra(const char *texto, const char *palavra)
{
    char dobrado[2048];
    char alvo[64];
    size_t len;
    if (!texto || !palavra)
        return 0;
    len = strlen(texto);
    if (len >= sizeof(dobrado))
        len = sizeof(dobrado) - 1;
    memcpy(dobrado, texto, len);
    dobrado[len] = '\0';
    dobrar_local(dobrado);
    snprintf(alvo, sizeof(alvo), "%s", palavra);
    dobrar_local(alvo);
    return strstr(dobrado, alvo) != NULL;
}

/* Monta o conjunto de reforço para a fala: conceitos relevantes
 * (por palavra e por relação), o conceito identificado pelo motor
 * (quando há) e o que a memória lembra (itens, associações e os
 * últimos episódios). Escreve os nomes dos conceitos consultados
 * em `nomes` e devolve quantos ids de reforço juntou (0 = nada
 * relevante — a geração segue só com a tabela). */
static size_t coletar_conhecimento(CogEngine *eng,
                                   const Concept *conceito,
                                   const int *prompt_ids, size_t n_prompt,
                                   int *boost_ids, size_t max_boost,
                                   char *nomes, size_t nomes_size)
{
    size_t n_ids = 0, i, j;
    if (nomes && nomes_size > 0)
        nomes[0] = '\0';
    if (!eng || !eng->vocab || !prompt_ids)
        return 0;

    /* O conceito identificado pelo motor (quando há). */
    if (conceito)
        n_ids = coletar_conceito(eng->vocab, conceito, boost_ids, n_ids,
                                 max_boost, nomes, nomes_size);

    /* Cada palavra de conteúdo da fala (e do contexto): busca
     * conceitos por palavra e por relação, e lembranças. Palavra
     * curta demais (< 3 bytes) não identifica nada — mesma regra
     * do motor cognitivo ("oi" não casa com "noite"). */
    for (i = 0; i < n_prompt; i++) {
        const char *w = vocab_word(eng->vocab, prompt_ids[i]);
        const Concept *achados[8];
        const MemItem *itens[4];
        const MemAssoc *assocs[4];
        size_t n_ach, n_it, n_as;
        if (!w || tokenizer_is_punct(w) || eh_stopword(w) ||
            eh_senhor(w) || strcmp(w, "abr") == 0)
            continue;
        if (strlen(w) < 3)
            continue;
        if (eng->kb) {
            n_ach = kb_search(eng->kb, w, achados, 8);
            for (j = 0; j < n_ach; j++)
                n_ids = coletar_conceito(eng->vocab, achados[j],
                                         boost_ids, n_ids, max_boost,
                                         nomes, nomes_size);
            /* Conceitos que se relacionam com a palavra (a relação
             * não é procurada por kb_search: "casa" acha o Gato). */
            n_ach = kb_related_to(eng->kb, w, achados, 8);
            for (j = 0; j < n_ach; j++)
                n_ids = coletar_conceito(eng->vocab, achados[j],
                                         boost_ids, n_ids, max_boost,
                                         nomes, nomes_size);
        }
        if (eng->mem) {
            /* Relembrar fortalece (mem_recall soma +1 uso, como
             * no motor cognitivo). */
            n_it = mem_recall(eng->mem, w, itens, 4);
            for (j = 0; j < n_it; j++)
                n_ids = juntar_ids_texto(eng->vocab, itens[j]->text,
                                         boost_ids, n_ids, max_boost);
            n_as = mem_recall_assoc(eng->mem, w, assocs, 4);
            for (j = 0; j < n_as; j++)
                n_ids = juntar_ids_texto(eng->vocab, assocs[j]->to,
                                         boost_ids, n_ids, max_boost);
        }
        if (n_ids >= max_boost)
            break;
    }

    /* Episódios recentes que mencionam uma palavra de conteúdo:
     * a conversa passada também é conhecimento. Só os 16 últimos
     * (a memória episódica guarda 64). */
    if (eng->mem) {
        size_t n_ep = mem_count(eng->mem, MEM_EPISODICA);
        size_t inicio = n_ep > 16 ? n_ep - 16 : 0;
        for (i = inicio; i < n_ep && n_ids < max_boost; i++) {
            const MemEpisode *ep = mem_episode_get(eng->mem, i);
            size_t k;
            int toca = 0;
            if (!ep || !ep->text)
                continue;
            for (k = 0; k < n_prompt; k++) {
                const char *w = vocab_word(eng->vocab, prompt_ids[k]);
                if (!w || tokenizer_is_punct(w) || eh_stopword(w) ||
                    eh_senhor(w) || strcmp(w, "abr") == 0)
                    continue;
                if (strlen(w) < 3)
                    continue;
                if (contem_palavra(ep->text, w)) {
                    toca = 1;
                    break;
                }
            }
            if (toca)
                n_ids = juntar_ids_texto(eng->vocab, ep->text,
                                         boost_ids, n_ids, max_boost);
        }
    }
    return n_ids;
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

/* 1 se todas as palavras de conteúdo do alvo estão no vocabulário
 * do modelo: o dataset de treino ensinou esse assunto, então a
 * pergunta de definição segue para a geração (o ambiente mental
 * continua testando a hipótese). Alvo com palavra desconhecida
 * continua no "não sei" honesto — gerar seria inventar. */
static int alvo_conhecido(const CogEngine *eng, const char *alvo)
{
    char copia[128];
    size_t i = 0;
    int conteudo = 0;
    if (!eng || !eng->net || !eng->vocab || !alvo || !*alvo)
        return 0;
    snprintf(copia, sizeof(copia), "%s", alvo);
    dobrar_local(copia);
    while (copia[i]) {
        char palavra[64];
        size_t len = 0;
        while (copia[i] && !((copia[i] >= 'a' && copia[i] <= 'z') ||
                             (copia[i] >= '0' && copia[i] <= '9') ||
                             (unsigned char)copia[i] >= 0x80))
            i++;
        while (copia[i] && ((copia[i] >= 'a' && copia[i] <= 'z') ||
                            (copia[i] >= '0' && copia[i] <= '9') ||
                            (unsigned char)copia[i] >= 0x80)) {
            if (len + 1 < sizeof(palavra))
                palavra[len++] = copia[i];
            i++;
        }
        palavra[len] = '\0';
        if (len == 0 || eh_stopword(palavra))
            continue;
        conteudo = 1;
        /* Modo caracteres: o vocabulário é o alfabeto — toda
         * palavra é "conhecida" como sequência de letras e o
         * conhecimento está nos pesos (dataset). Quem barra
         * geração ruim é a avaliação mental, não este portão. */
        if (!eng->net->char_mode &&
            vocab_id(eng->vocab, palavra) < 0)
            return 0;
    }
    return conteudo;
}

/* ---------------- quatro modelos pequenos no turno ----------------
 *
 * Ligação (2026-12-16): pensamento sempre ativo antes da
 * geração, cálculo confere a resposta gerada no fim, imaginação
 * dispara pela rota. A rota vira CÓDIGO aqui — o sinal do
 * pensamento NÃO entra no prompt da linguagem: o conversa.bin
 * v9 não treinou com esse bloco e injetá-lo (pior ainda o
 * fallback) degradaria a geração medida. Se um dia o dataset da
 * linguagem treinar com o sinal, a injeção volta por medição,
 * não por fé. Peça NULL = desligada com fallback honesto
 * declarado no ChatReply; nada é fingido. */

/* ---------------- antecedente (manter conversa) ----------------
 * Fala curta/elíptica ("e ele?", "dele mesmo?", "q?") não tem
 * assunto próprio: o assunto é o das falas recentes do Senhor.
 * Resolver ANTES da rota do pensamento e do cog_ask (medido
 * 2026-12-17: sem isso, 0/25 sondas de antecedente e 14
 * invenções — o antecedente não chegava em quem decide). A fala
 * ORIGINAL continua sendo a da conta, da identidade e do
 * registro: o antecedente é contexto, nunca substitui a fala
 * (substituir reextraía a conta anterior e quebrava identidade).
 * Saudação e assunto novo não resolvem antecedente
 * (fala_pede_historico já barra). Devolve 1 se resolveu. */
static int antecedente_cobre_alvo(const char *antecedente,
                                  const char *alvo);

/* 1 se a fala referencia o antecedente de verdade: pronome/
 * elipse ("dele mesmo?", "e ele?"), fala curtíssima sem assunto
 * ("q?") ou lembrança pedida. Fala curta COM assunto próprio
 * ("quem é você?", "e a casa?") não é elipse — tratá-la como
 * tal fazia o gate de entidade punir identidade/conversa nova
 * (suíte 2026-12-17). Overlap de assunto é checado à parte. */
static int fala_referencia_antecedente(const char *fala)
{
    static const char *const marcadores[] = {
        "ele", "ela", "eles", "elas", "isso", "esse", "essa",
        "esses", "essas", "aquele", "aquela", "aquilo", "nele",
        "nela", "dele", "dela", "nisso", "mesmo", "mesma",
        "lá", "la", "aí", "ai", "continua", NULL
    };
    char dobrada[1024];
    size_t i;
    int palavras = 0;
    const char *q;
    if (pede_memoria(fala))
        return 1;
    snprintf(dobrada, sizeof(dobrada), "%s", fala ? fala : "");
    dobrar_local(dobrada);
    for (i = 0; marcadores[i]; i++)
        if (palavra_no_texto(dobrada, marcadores[i]))
            return 1;
    q = dobrada;
    while (*q) {
        while (*q && !((*q >= 'a' && *q <= 'z') ||
                       (unsigned char)*q >= 0x80))
            q++;
        if (!*q)
            break;
        palavras++;
        while (*q && ((*q >= 'a' && *q <= 'z') ||
                      (unsigned char)*q >= 0x80))
            q++;
    }
    return palavras > 0 && palavras <= 2;
}

static int resolver_antecedente(const CogEngine *eng,
                                const char *fala,
                                char *out, size_t out_size)
{
    char falas[3][160];
    int n = 0, i;
    size_t k;
    out[0] = '\0';
    if (!eng || !fala_pede_historico(eng, fala))
        return 0;
    for (k = 0; k < 3 && k < eng->ch.hip.n; k++) {
        const ChEpisodio *ep =
            hip_cronologico(&eng->ch, eng->ch.hip.n - 1 - k);
        if (!ep || !ep->fala[0])
            continue;
        limpar_para_contexto(ep->fala, falas[n], sizeof(falas[0]));
        n++;
    }
    if (n == 0)
        return 0;
    for (i = n - 1; i >= 0; i--) { /* cronológico */
        size_t len = strlen(out);
        if (len > 0 && len + 3 < out_size)
            strncat(out, " | ", out_size - len - 1);
        strncat(out, falas[i], out_size - strlen(out) - 1);
    }
    if (out[0] == '\0')
        return 0;
    /* Sem referência nem overlap de assunto, a fala tem assunto
     * próprio: histórico pode entrar no prompt (regra antiga),
     * mas antecedente não resolve — rota e gate seguem a fala. */
    if (!fala_referencia_antecedente(fala) &&
        !antecedente_cobre_alvo(out, fala)) {
        out[0] = '\0';
        return 0;
    }
    return 1;
}

/* 1 se a resposta carrega alguma palavra-entidade do
 * antecedente: palavra de conteúdo (>=5 bytes, não stopword)
 * dita pelo Senhor nas falas recentes e AUSENTE da fala atual
 * (nome/cor/cidade que só existe no histórico). Sem candidata,
 * nada a exigir (1). É o critério que faltava: antes bastava
 * qualquer palavra do histórico ("gato") e o nome ("torrada")
 * nunca era exigido — nem no retry, nem no gate final. */
static int resposta_tem_entidade_historico(const char *antecedente,
                                           const char *fala,
                                           const char *resposta)
{
    char ant[1024], f[1024], r[2048];
    char *p;
    int candidatas = 0;
    if (!antecedente || !antecedente[0])
        return 1;
    snprintf(ant, sizeof(ant), "%s", antecedente);
    snprintf(f, sizeof(f), "%s", fala ? fala : "");
    snprintf(r, sizeof(r), "%s", resposta ? resposta : "");
    dobrar_local(ant);
    dobrar_local(f);
    dobrar_local(r);
    p = ant;
    while (*p) {
        char *ini;
        size_t len;
        while (*p && !((*p >= 'a' && *p <= 'z') ||
                       (unsigned char)*p >= 0x80))
            p++;
        if (!*p)
            break;
        ini = p;
        while (*p && ((*p >= 'a' && *p <= 'z') ||
                      (unsigned char)*p >= 0x80))
            p++;
        len = (size_t)(p - ini);
        if (*p)
            *p++ = '\0';
        /* Candidata >=3 bytes ("mel" é entidade) fora de
         * verbos-moldura: antes a única candidata de "minha
         * gata se chama mel" era "chama" e a resposta certa
         * reprovava (auditoria antecedente 2026-12-18). */
        if (len < 3 || eh_stopword(ini) ||
            strcmp(ini, "senhor") == 0 || strcmp(ini, "abr") == 0 ||
            strcmp(ini, "você") == 0 || strcmp(ini, "voce") == 0 ||
            strcmp(ini, "quem") == 0 || strcmp(ini, "qual") == 0 ||
            strcmp(ini, "como") == 0 || strcmp(ini, "onde") == 0 ||
            strcmp(ini, "quando") == 0 ||
            strcmp(ini, "porque") == 0 ||
            strcmp(ini, "está") == 0 || strcmp(ini, "esta") == 0 ||
            strcmp(ini, "chama") == 0 || strcmp(ini, "mora") == 0 ||
            strcmp(ini, "fica") == 0 || strcmp(ini, "dorme") == 0 ||
            strcmp(ini, "hoje") == 0 || strcmp(ini, "agora") == 0 ||
            strcmp(ini, "ainda") == 0 || strcmp(ini, "muito") == 0 ||
            strcmp(ini, "bem") == 0 || strcmp(ini, "meu") == 0 ||
            strcmp(ini, "minha") == 0 || strcmp(ini, "seu") == 0 ||
            strcmp(ini, "sua") == 0 || strcmp(ini, "vou") == 0 ||
            strcmp(ini, "vai") == 0 || strcmp(ini, "quer") == 0 ||
            strcmp(ini, "quero") == 0 || strcmp(ini, "tava") == 0 ||
            strcmp(ini, "estou") == 0)
            continue;
        if (palavra_no_texto(f, ini))
            continue; /* já está na fala: não é entidade nova */
        candidatas++;
        if (palavra_no_texto(r, ini))
            return 1;
    }
    return candidatas == 0;
}

/* 1 se alguma palavra de conteúdo do alvo do cog_ask aparece no
 * antecedente: o "não conheço X" é falso quando X foi dito pelo
 * Senhor dois turnos atrás — o assunto é da conversa, não da
 * base, e quem responde é a geração com histórico + cópia. */
static int antecedente_cobre_alvo(const char *antecedente,
                                  const char *alvo)
{
    char ant[1024], a[256];
    char *p;
    if (!antecedente || !antecedente[0] || !alvo || !alvo[0])
        return 0;
    snprintf(ant, sizeof(ant), "%s", antecedente);
    snprintf(a, sizeof(a), "%s", alvo);
    dobrar_local(ant);
    dobrar_local(a);
    p = a;
    while (*p) {
        char *ini;
        size_t len;
        while (*p && !((*p >= 'a' && *p <= 'z') ||
                       (unsigned char)*p >= 0x80))
            p++;
        if (!*p)
            break;
        ini = p;
        while (*p && ((*p >= 'a' && *p <= 'z') ||
                      (unsigned char)*p >= 0x80))
            p++;
        len = (size_t)(p - ini);
        if (*p)
            *p++ = '\0';
        /* Interrogativo/pronome não é assunto: "quem é você?"
         * não vira elipse só porque "você" apareceu antes. */
        if (len >= 4 && !eh_stopword(ini) &&
            strcmp(ini, "você") != 0 && strcmp(ini, "voce") != 0 &&
            strcmp(ini, "quem") != 0 && strcmp(ini, "qual") != 0 &&
            strcmp(ini, "como") != 0 && strcmp(ini, "onde") != 0 &&
            strcmp(ini, "quando") != 0 &&
            strcmp(ini, "porque") != 0 &&
            strcmp(ini, "está") != 0 && strcmp(ini, "esta") != 0 &&
            palavra_no_texto(ant, ini))
            return 1;
    }
    return 0;
}

/* Rascunho de conversa p/ a cabeça de cópia (2ª chance): as
 * falas recentes do Senhor (até 3, cronológico), truncadas em
 * fronteira de palavra para a fonte caber no l_max da cabeça
 * (96; fonte maior era rejeitada em silêncio e o viés zerava —
 * a entidade de 2 turnos atrás nunca era copiável). Orçamento
 * dividido entre as falas: a entidade da 1ª fala e o atributo
 * da 2ª cabem juntos. Quem gera continua sendo a rede. */
static void montar_rascunho_historico(const CogEngine *eng,
                                      char *out, size_t out_size)
{
    char falas[3][160];
    int n = 0, i;
    size_t k, por_fala;
    out[0] = '\0';
    if (!eng)
        return;
    for (k = 0; k < 3 && k < eng->ch.hip.n; k++) {
        const ChEpisodio *ep =
            hip_cronologico(&eng->ch, eng->ch.hip.n - 1 - k);
        if (!ep || !ep->fala[0])
            continue;
        limpar_para_contexto(ep->fala, falas[n], sizeof(falas[0]));
        n++;
    }
    if (n == 0)
        return;
    por_fala = 88 / (size_t)n;
    for (i = n - 1; i >= 0; i--) {
        char trecho[160];
        size_t len;
        snprintf(trecho, sizeof(trecho), "%s", falas[i]);
        if (strlen(trecho) > por_fala) {
            char *espaco;
            trecho[por_fala] = '\0';
            espaco = strrchr(trecho, ' ');
            if (espaco && espaco != trecho)
                *espaco = '\0';
        }
        len = strlen(out);
        if (len > 0 && len + 2 < out_size)
            strncat(out, ". ", out_size - len - 1);
        strncat(out, trecho, out_size - strlen(out) - 1);
    }
    if (strlen(out) > 90)
        out[90] = '\0';
}


/* Rascunho-entidade (2026-12-18): fonte da cabeça de cópia =
 * UMA fala-entidade curta (<=57 chars, distribuição de treino
 * da cabeça), não 3 falas truncadas a 29 bytes cada — o nome
 * mora no fim da fala e era cortado ("minha bicicleta se
 * chama" sem "flecha"). No turno em que a entidade é dita, a
 * fonte é a FALA ATUAL (antes ela nunca estava na fonte e a
 * verbalização era 0/51). ABR_RASCUNHO_ENTIDADE=0 = antigo. */
static int fala_tem_candidata(const char *texto, const char *fala)
{
    char t[512], f[1024];
    char *p;
    snprintf(t, sizeof(t), "%s", texto ? texto : "");
    snprintf(f, sizeof(f), "%s", fala ? fala : "");
    dobrar_local(t);
    dobrar_local(f);
    p = t;
    while (*p) {
        char *ini;
        size_t len;
        while (*p && !((*p >= 'a' && *p <= 'z') ||
                       (unsigned char)*p >= 0x80))
            p++;
        if (!*p)
            break;
        ini = p;
        while (*p && ((*p >= 'a' && *p <= 'z') ||
                      (unsigned char)*p >= 0x80))
            p++;
        len = (size_t)(p - ini);
        if (*p)
            *p++ = '\0';
        if (len >= 4 && !eh_stopword(ini) &&
            strcmp(ini, "chama") != 0 && strcmp(ini, "mora") != 0 &&
            strcmp(ini, "fica") != 0 && strcmp(ini, "dorme") != 0 &&
            strcmp(ini, "senhor") != 0 && strcmp(ini, "abr") != 0 &&
            strcmp(ini, "hoje") != 0 && strcmp(ini, "agora") != 0 &&
            strcmp(ini, "minha") != 0 && strcmp(ini, "meu") != 0 &&
            !palavra_no_texto(f, ini))
            return 1;
    }
    return 0;
}

static void janela_entidade(const char *fonte, char *out,
                            size_t out_size)
{
    size_t len = strlen(fonte);
    if (len <= 57) {
        snprintf(out, out_size, "%s", fonte);
        return;
    }
    /* Janela de 57 centrada no fim (nome/atributo moram no
     * fim da fala-entidade), cortando em fronteira de palavra. */
    {
        const char *ini = fonte + (len - 57);
        const char *esp = strchr(ini, ' ');
        if (esp && esp - ini < 20)
            ini = esp + 1;
        snprintf(out, out_size, "%s", ini);
    }
}

static void montar_rascunho_entidade(const CogEngine *eng,
                                     const char *fala,
                                     char *out, size_t out_size)
{
    char dobrada[1024];
    size_t k;
    out[0] = '\0';
    if (!eng)
        return;
    if (getenv("ABR_RASCUNHO_ENTIDADE") &&
        strcmp(getenv("ABR_RASCUNHO_ENTIDADE"), "0") == 0) {
        montar_rascunho_historico(eng, out, out_size);
        return;
    }
    snprintf(dobrada, sizeof(dobrada), "%s", fala ? fala : "");
    dobrar_local(dobrada);
    /* Entidade introduzida agora: fonte é a fala atual. */
    if (strstr(dobrada, "se chama") ||
        strncmp(dobrada, "meu ", 4) == 0 ||
        strncmp(dobrada, "minha ", 6) == 0) {
        char limpa[256];
        limpar_para_contexto(fala, limpa, sizeof(limpa));
        janela_entidade(limpa, out, out_size);
        return;
    }
    /* Referência: primeiro a fala que nomeou a entidade
     * ("se chama X"), depois a recente com candidata nova. */
    for (k = 0; k < 3 && k < eng->ch.hip.n; k++) {
        const ChEpisodio *ep =
            hip_cronologico(&eng->ch, eng->ch.hip.n - 1 - k);
        char limpa[256], dob[256];
        if (!ep || !ep->fala[0])
            continue;
        limpar_para_contexto(ep->fala, limpa, sizeof(limpa));
        snprintf(dob, sizeof(dob), "%s", limpa);
        dobrar_local(dob);
        if (strstr(dob, "se chama")) {
            janela_entidade(limpa, out, out_size);
            return;
        }
    }
    for (k = 0; k < 3 && k < eng->ch.hip.n; k++) {
        const ChEpisodio *ep =
            hip_cronologico(&eng->ch, eng->ch.hip.n - 1 - k);
        char limpa[256];
        if (!ep || !ep->fala[0])
            continue;
        limpar_para_contexto(ep->fala, limpa, sizeof(limpa));
        if (fala_tem_candidata(limpa, fala)) {
            janela_entidade(limpa, out, out_size);
            return;
        }
    }
    montar_rascunho_historico(eng, out, out_size);
}

/* Contexto das peças para o pensamento, só quando a fala pede
 * (mesma lição do histórico/emoção no prompt: contexto em toda
 * fala desloca a distribuição que a peça aprendeu). Fala
 * elíptica leva o antecedente resolvido como <|HISTORICO|> —
 * antes o pensamento só via emoção ou o último episódio em
 * pede_memoria, e roteava "e ele?" sem assunto. */
static void montar_contexto_pensamento(const CogEngine *eng,
                                       const char *fala,
                                       const char *antecedente,
                                       char *out, size_t out_size)
{
    out[0] = '\0';
    if (emocao_fala_pede_estado(fala)) {
        snprintf(out, out_size, "<|EMOCAO|> estado: %s",
                 emocao_nome(eng->emocao.atual.nome));
    } else if (antecedente && antecedente[0]) {
        snprintf(out, out_size, "<|HISTORICO|> senhor: %.170s",
                 antecedente);
    } else if (pede_memoria(fala) && eng->ch.hip.n > 0) {
        const ChEpisodio *ep =
            hip_cronologico(&eng->ch, eng->ch.hip.n - 1);
        if (ep)
            snprintf(out, out_size,
                     "<|MEMORIA|> senhor disse: %.180s; "
                     "abr respondeu: %.180s",
                     ep->fala, ep->resposta);
    }
}

/* Rota imaginação: gera a grade agora (antes da linguagem) e
 * guarda no ChatReply; o host salva/exibe imaginacao.txt.
 * Conceito fora do vocabulário é declarado, nunca desenhado
 * como se soubesse. */
static void disparar_imaginacao(CogEngine *eng, const char *fala,
                                ChatReply *out)
{
    int ids[IMAG_CONCEITOS_N];
    int desconhecidas = 0, n, i, rc;
    if (!eng->imaginacao) {
        snprintf(out->imaginacao_aviso,
                 sizeof(out->imaginacao_aviso),
                 "peça de imaginação desligada (sem imaginacao.bin); "
                 "não consigo imaginar agora");
        return;
    }
    rc = imaginacao_gerar(eng->imaginacao, fala, 0.0, 42,
                          out->imaginacao_grade);
    if (rc == 0) {
        out->imaginacao_gerou = 1;
        n = imaginacao_parse_conceitos(fala, ids,
                                       IMAG_CONCEITOS_N,
                                       &desconhecidas);
        out->imaginacao_conceitos[0] = '\0';
        for (i = 0; i < n; i++) {
            const char *nome = imaginacao_conceito_nome(ids[i]);
            size_t len = strlen(out->imaginacao_conceitos);
            if (!nome ||
                len + strlen(nome) + 3 >
                    sizeof(out->imaginacao_conceitos))
                break;
            if (len > 0)
                strcat(out->imaginacao_conceitos, ", ");
            strcat(out->imaginacao_conceitos, nome);
        }
    } else if (rc == -2) {
        out->imaginacao_desconhecido = 1;
        snprintf(out->imaginacao_aviso,
                 sizeof(out->imaginacao_aviso),
                 "conceito fora do vocabulário da imaginação; "
                 "não sei imaginar isso");
    } else {
        snprintf(out->imaginacao_aviso,
                 sizeof(out->imaginacao_aviso),
                 "peça de imaginação sem pesos válidos; "
                 "não consigo imaginar agora");
    }
}

/* O pensamento roda em TODO turno, antes de cog_ask/geração, e
 * o sinal (ou o fallback honesto) fica no ChatReply para o host
 * exibir. Rota imaginação dispara a grade já aqui. */
static void pensar_turno(CogEngine *eng, const char *fala,
                         const char *antecedente,
                         ChatReply *out, MpSinal *sinal)
{
    char contexto[512];
    montar_contexto_pensamento(eng, fala, antecedente, contexto,
                               sizeof(contexto));
    mp_pensar(eng->pensamento, contexto[0] ? contexto : NULL,
              fala, sinal);
    out->pensamento_disponivel = sinal->disponivel;
    snprintf(out->pensamento_rota, sizeof(out->pensamento_rota),
             "%s", sinal->rota_txt);
    snprintf(out->pensamento_estilo, sizeof(out->pensamento_estilo),
             "%s", sinal->estilo_txt);
    snprintf(out->pensamento_plano, sizeof(out->pensamento_plano),
             "%s", sinal->plano);
    snprintf(out->pensamento_sinal, sizeof(out->pensamento_sinal),
             "%s", sinal->sinal);
    out->calculo_veredito = -1;
    if (!sinal->disponivel)
        return; /* fallback: nenhuma rota é fingida */
    if (sinal->rota == MP_ROTA_IMAGINACAO)
        disparar_imaginacao(eng, fala, out);
    if (sinal->rota == MP_ROTA_CONTA && !eng->calculo)
        snprintf(out->calculo_explicacao,
                 sizeof(out->calculo_explicacao),
                 "rota conta, mas a peça de cálculo está desligada "
                 "(sem calculo.bin); segue o caminho de hoje");
}

/* 1 se a fala pede imaginação de verdade (âncora lexical). A
 * rota do pensamento acerta ~3/4: sozinha, ela dispara a grade
 * (canal lateral, sem dano), mas NÃO sequestra a resposta com
 * o "não conheço esse conceito" — medido no harness: "me conta
 * como anda seu humor" roteou imaginação e a emoção perdeu a
 * resposta. Conta já tem âncora equivalente (conta extraível
 * na fala); imaginação desconhecida ganha a dela. */
static int fala_pede_imaginacao(const char *fala)
{
    static const char *const marcas[] = {
        "imagina", "imaginar", "desenha", "desenhar", "desenho",
        "visualiza", "como seria", "pinta", "pintar", "imagem",
        NULL
    };
    char dobrada[1024];
    size_t i;
    snprintf(dobrada, sizeof(dobrada), "%s", fala ? fala : "");
    dobrar_local(dobrada);
    for (i = 0; marcas[i]; i++)
        if (strstr(dobrada, marcas[i]))
            return 1;
    return 0;
}

static const char *simbolo_conta(McOperacao op)
{
    switch (op) {
    case MC_OP_SOMA: return "+";
    case MC_OP_SUB: return "-";
    case MC_OP_MUL: return "x";
    case MC_OP_DIV: return "/";
    }
    return "?";
}


static int texto_honesto(const char *texto)
{
    char dobrada[2048];
    snprintf(dobrada, sizeof(dobrada), "%s", texto ? texto : "");
    dobrar_local(dobrada);
    return strstr(dobrada, "não sei") || strstr(dobrada, "nao sei") ||
           strstr(dobrada, "não conheço") ||
           strstr(dobrada, "nao conheco") ||
           strstr(dobrada, "não entendi") ||
           strstr(dobrada, "pode reformular");
}

/* Ocorrência numérica na resposta com escopo de negação
 * (2026-12-18, gate conta número negado): presença global de
 * "não" não basta — "não é 12" nega o certo e passava;
 * "não 86" nega o alegado errado e reprovava como estranho.
 * O gate só barra/retenta: nenhum número é trocado no texto. */
typedef struct {
    double valor;
    int negada;
} NumeroOcorrencia;

static int palavra_marcador_negacao(const char *w)
{
    static const char *const marcadores[] = {
        "não", "nao", "nunca", "jamais", "errado", "incorreto",
        "errou", "falso", NULL
    };
    int i;
    for (i = 0; marcadores[i]; i++)
        if (strcmp(w, marcadores[i]) == 0)
            return 1;
    return 0;
}

static int palavra_marcador_erro(const char *w)
{
    return strcmp(w, "errado") == 0 ||
           strcmp(w, "incorreto") == 0 ||
           strcmp(w, "errou") == 0 || strcmp(w, "falso") == 0;
}

/* Tokeniza a resposta dobrada em palavras/números e marca cada
 * número como negado se há marcador de negação até 4 palavras
 * antes na mesma cláusula, ou "N não/errado" logo depois.
 * "não errou"/"não está errado" é confirmação, não negação. */
static int numeros_da_resposta(const char *resposta,
                               NumeroOcorrencia *out, int max_out)
{
    char dobrada[2048];
    char *palavras[128];
    int n_pal = 0, n_num = 0, i;
    char *p;
    snprintf(dobrada, sizeof(dobrada), "%s", resposta ? resposta : "");
    dobrar_local(dobrada);
    p = dobrada;
    while (*p && n_pal < 128) {
        char *ini;
        while (*p && !((*p >= 'a' && *p <= 'z') ||
                       (unsigned char)*p >= 0x80 ||
                       (*p >= '0' && *p <= '9') ||
                       (*p == '-' && p[1] >= '0' && p[1] <= '9')))
            p++;
        if (!*p)
            break;
        ini = p;
        if (*p == '-')
            p++;
        while (*p && ((*p >= 'a' && *p <= 'z') ||
                      (unsigned char)*p >= 0x80 ||
                      (*p >= '0' && *p <= '9') ||
                      ((*p == ',' || *p == '.') &&
                       p[1] >= '0' && p[1] <= '9' &&
                       ini[0] >= '0' && ini[0] <= '9')))
            p++;
        if (*p)
            *p++ = '\0';
        palavras[n_pal++] = ini;
    }
    for (i = 0; i < n_pal && n_num < max_out; i++) {
        const char *w = palavras[i];
        const char *q = w;
        int j, negada = 0;
        if (*q == '-')
            q++;
        if (!(*q >= '0' && *q <= '9'))
            continue;
        /* decimal com vírgula vira ponto p/ strtod */
        {
            char num[64];
            size_t k;
            snprintf(num, sizeof(num), "%s", w);
            for (k = 0; num[k]; k++)
                if (num[k] == ',')
                    num[k] = '.';
            out[n_num].valor = strtod(num, NULL);
        }
        for (j = i - 1; j >= 0 && j >= i - 4; j--) {
            if (palavra_marcador_erro(palavras[j]) &&
                j - 1 >= 0 &&
                (strcmp(palavras[j - 1], "não") == 0 ||
                 strcmp(palavras[j - 1], "nao") == 0 ||
                 (j - 2 >= 0 &&
                  (strcmp(palavras[j - 2], "não") == 0 ||
                   strcmp(palavras[j - 2], "nao") == 0))))
                break; /* dupla negação: confirma */
            if (palavra_marcador_negacao(palavras[j])) {
                negada = 1;
                break;
            }
        }
        if (!negada && i + 1 < n_pal &&
            palavra_marcador_negacao(palavras[i + 1]))
            negada = 1; /* "85 não", "86 está errado" (errado
                         * a 2 palavras também conta abaixo) */
        if (!negada && i + 2 < n_pal &&
            palavra_marcador_erro(palavras[i + 2]))
            negada = 1;
        out[n_num].negada = negada;
        n_num++;
    }
    return n_num;
}

static int valor_perto(double a, double b)
{
    double d = a - b;
    if (d < 0)
        d = -d;
    return d < 1e-9;
}

/* A geração verbalizou o resultado DO MODELO de cálculo?
 * Certo afirmado e nunca negado (qualquer conta); alegado
 * errado nunca afirmado e negado nominalmente ou com marcador
 * de correção sem número negado; alegado certo nunca negado. */
static int conta_verbalizada_ok(const char *resposta,
                                long long resultado, long long resto,
                                int afirmada, int afirmada_errada,
                                long long operando_a, long long operando_b,
                                long long alegado, int alegado_decimal,
                                double alegado_valor)
{
    NumeroOcorrencia nums[32];
    int n = numeros_da_resposta(resposta, nums, 32);
    int i, certo_afirmado = 0, resto_afirmado = resto == 0;
    int alegado_negado = 0, algum_negado = 0;
    double alegado_v = alegado_decimal ? alegado_valor
                                       : (double)alegado;
    for (i = 0; i < n; i++) {
        double v = nums[i].valor;
        int eh_resultado = valor_perto(v, (double)resultado);
        int eh_resto = resto != 0 && valor_perto(v, (double)resto);
        int eh_alegado = afirmada && valor_perto(v, alegado_v);
        /* Quociente decimal afirmado (10/4 -> "2,5") verbaliza
         * resultado+resto de uma vez. */
        int eh_decimal_quot = resto != 0 && v > (double)resultado &&
                              v < (double)resultado + 1.0;
        if (nums[i].negada) {
            algum_negado = 1;
            if (eh_resultado || eh_resto || eh_decimal_quot)
                return 0; /* negou o certo: nunca passa */
            if (eh_alegado)
                alegado_negado = 1;
        } else {
            if (eh_resultado || eh_decimal_quot)
                certo_afirmado = 1;
            if (eh_resto || eh_decimal_quot)
                resto_afirmado = 1;
            if (afirmada && afirmada_errada && eh_alegado &&
                !eh_resultado)
                return 0; /* reafirmou o errado */
        }
        /* Número fora do conjunto: estranho. Alegado negado é
         * permitido (nomear o errado p/ negar é a correção
         * clara); 0 só entra se for resultado/resto/operando. */
        if (!eh_resultado && !eh_resto && !eh_decimal_quot &&
            !valor_perto(v, (double)operando_a) &&
            !valor_perto(v, (double)operando_b) &&
            !(eh_alegado && nums[i].negada))
            return 0;
    }
    if (!certo_afirmado || !resto_afirmado)
        return 0;
    if (afirmada && afirmada_errada && !alegado_negado) {
        /* Sem nomear o alegado, exige marcador de correção e
         * nenhum número negado ("Não, senhor: 85." passa;
         * "Senão eu erro: 85" e negar terceiro número, não). */
        char dobrada[2048];
        int marcador = 0;
        char *pal[64];
        int n_pal = 0;
        char *q;
        if (algum_negado)
            return 0;
        snprintf(dobrada, sizeof(dobrada), "%s",
                 resposta ? resposta : "");
        dobrar_local(dobrada);
        q = dobrada;
        while (*q && n_pal < 64) {
            char *ini;
            while (*q && !((*q >= 'a' && *q <= 'z') ||
                           (unsigned char)*q >= 0x80))
                q++;
            if (!*q)
                break;
            ini = q;
            while (*q && ((*q >= 'a' && *q <= 'z') ||
                          (unsigned char)*q >= 0x80))
                q++;
            if (*q)
                *q++ = '\0';
            pal[n_pal++] = ini;
        }
        for (i = 0; i < n_pal; i++)
            if (palavra_marcador_negacao(pal[i]) &&
                !(palavra_marcador_erro(pal[i]) && i > 0 &&
                  (strcmp(pal[i - 1], "não") == 0 ||
                   strcmp(pal[i - 1], "nao") == 0)))
                marcador = 1;
        if (!marcador)
            return 0;
    }
    if (afirmada && !afirmada_errada && alegado_negado)
        return 0; /* negou a afirmação certa */
    return 1;
}

/* Geração ancorada no sinal interno: alguma palavra de conteúdo
 * do sinal (fato/identidade/memória) aparece na resposta. Sem
 * isso, ou é recusa apesar de haver sinal, ou é invenção sobre
 * outra coisa — retenta em temperatura menor. */
static int sinal_ancorado(const char *sinal, const char *resposta)
{
    char s[4096], r[2048];
    char *p;
    if (!sinal || !sinal[0])
        return 1;
    if (texto_honesto(resposta))
        return 0;
    snprintf(s, sizeof(s), "%s", sinal);
    snprintf(r, sizeof(r), "%s", resposta ? resposta : "");
    dobrar_local(s);
    dobrar_local(r);
    p = s;
    while (*p) {
        char *ini;
        size_t len;
        while (*p && !((*p >= 'a' && *p <= 'z') ||
                       (unsigned char)*p >= 0x80))
            p++;
        if (!*p)
            break;
        ini = p;
        while (*p && ((*p >= 'a' && *p <= 'z') ||
                      (unsigned char)*p >= 0x80))
            p++;
        len = (size_t)(p - ini);
        if (*p)
            *p++ = '\0';
        if (len < 4 || eh_stopword(ini) ||
            strcmp(ini, "memoria") == 0 ||
            strcmp(ini, "senhor") == 0 ||
            strcmp(ini, "abr") == 0)
            continue;
        if (strstr(r, ini))
            return 1;
    }
    return 0;
}

/* Fim do turno, ANTES de registrar memória: o MODELO de cálculo
 * confere a resposta gerada. O conferente exato é só freio
 * interno declarado: se a rede não calculou ou divergiu dele,
 * nenhuma resposta numérica sai — vira "não sei" do gate, nunca
 * o resultado da regra. CORRIGE só troca o número dentro do
 * texto que os neurônios geraram, e só quando rede e conferente
 * concordam. */
static void conferir_calculo_fim(CogEngine *eng, ChatReply *out)
{
    McVerificacao v;
    McVeredito veredito;
    McContaExtraida extraida;
    if (out->nao_sei)
        return;
    if (!eng->calculo) {
        if (mc_extrair_conta(out->answer, &extraida) &&
            extraida.tem_alegado) {
            out->calculo_rejeitou = 1;
            out->nao_sei = 1;
            snprintf(out->calculo_explicacao,
                     sizeof(out->calculo_explicacao),
                     "peça de cálculo desligada (sem calculo.bin); "
                     "número afirmado sem o modelo não sai");
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
        } else if (out->calculo_explicacao[0] == '\0') {
            snprintf(out->calculo_explicacao,
                     sizeof(out->calculo_explicacao),
                     "peça de cálculo desligada (sem calculo.bin); "
                     "resposta gerada sem conferência");
        }
        return;
    }
    veredito = mc_verificar_resposta(eng->calculo, out->answer, &v);
    if (veredito == MC_VEREDITO_SEM_CONTA)
        return;
    out->calculo_conferiu = 1;
    out->calculo_veredito = (int)veredito;
    snprintf(out->calculo_explicacao,
             sizeof(out->calculo_explicacao), "%s", v.explicacao);
    if (!v.rede_calculou || !v.rede_concordou) {
        out->calculo_rejeitou = 1;
        out->nao_sei = 1;
        out->calculo_veredito = MC_VEREDITO_NAO_SEI;
        snprintf(out->calculo_explicacao,
                 sizeof(out->calculo_explicacao),
                 "modelo de cálculo não fechou com o conferente "
                 "interno; número não sai pela regra");
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    } else if (veredito == MC_VEREDITO_CORRIGE) {
        snprintf(out->answer, sizeof(out->answer), "%s",
                 v.texto_corrigido);
        out->calculo_corrigiu = 1;
    } else if (veredito == MC_VEREDITO_NAO_SEI) {
        out->calculo_rejeitou = 1;
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    }
}

/* ---------------- aprendizado por experiência ----------------
 *
 * Quando o modelo diz que não conhece algo ("Não sei o que é
 * 'Python', Senhor. Me ensina?"), a explicação seguinte do
 * usuário é o ensino: vira conceito na base e episódio na
 * memória. Na próxima vez, a pergunta encontra o conceito e a
 * resposta é o fato ensinado — o modelo aprendeu com a
 * experiência, não decorou uma resposta pronta (o conceito é
 * conhecimento guardado, como qualquer outro da base). */

int chat_ensinar(CogEngine *eng, const char *alvo,
                 const char *explicacao)
{
    Concept c;
    char alvo_limpo[128];
    char expl_limpa[1024];
    int rc;
    if (!eng || !eng->kb || !alvo || !explicacao)
        return -1;
    copiar_curto(alvo_limpo, sizeof(alvo_limpo), alvo);
    copiar_curto(expl_limpa, sizeof(expl_limpa), explicacao);
    if (alvo_limpo[0] == '\0' || expl_limpa[0] == '\0')
        return -1;
    /* Alvo só de enchimento ("seu", "o que") não é conceito: sem
     * esta trava, qualquer input virava fato e vazava depois
     * (bug de 2026-12-13). Ensino de verdade tem palavra de
     * conteúdo no alvo. */
    {
        char copia[128];
        char *p = copia;
        int tem_conteudo = 0;
        snprintf(copia, sizeof(copia), "%s", alvo_limpo);
        while (*p && !tem_conteudo) {
            char *ini;
            while (*p == ' ' || *p == '\t' || *p == '?' ||
                   *p == '.' || *p == ',' || *p == '!')
                p++;
            if (!*p)
                break;
            ini = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '?' &&
                   *p != '.' && *p != ',' && *p != '!')
                p++;
            if (*p)
                *p++ = '\0';
            if (!eh_stopword(ini))
                tem_conteudo = 1;
        }
        if (!tem_conteudo)
            return -1;
    }
    /* Explicação de uma palavra só ("abr", "oi") não é ensino:
     * era assim que qualquer input virava fato (bug de
     * 2026-12-13). Ensino de verdade é uma frase. */
    if (!strchr(expl_limpa, ' '))
        return -1;
    /* A explicação vira a definição do conceito. Os campos
     * apontam para a pilha — o kb_add copia (novo) ou duplica
     * (atualização), nunca toma posse deles. */
    concept_init(&c);
    c.name = alvo_limpo;
    c.definition = expl_limpa;
    rc = kb_add(eng->kb, &c);
    if (rc < 0)
        return -1;
    /* A troca fica registrada: o ensino é um episódio da
     * conversa (a memória de episódios alimenta a geração e o
     * reforço de conhecimento). */
    if (eng->mem) {
        char episodio[1200];
        snprintf(episodio, sizeof(episodio),
                 "usuário ensinou o que é '%s': %s",
                 alvo_limpo, expl_limpa);
        mem_episode(eng->mem, episodio);
    }
    return rc;
}

void chat_registro_adia(CogEngine *eng, int adia)
{
    if (eng)
        eng->registro_adiado = adia ? 1 : 0;
}

/* Confirma o turno pendente com a resposta FINAL do gate:
 * episódio do hipocampo (fala + resposta que passou, ou o
 * "não sei" honesto) e memória (estímulo + pergunta + abr
 * disse), uma vez só. Sem pendente, no-op. resposta_final NULL
 * usa a resposta gerada guardada (pendente esquecido pelo host
 * é confirmado no próximo turno, sem perder nem duplicar). */
void chat_confirmar_registro(CogEngine *eng,
                             const char *resposta_final)
{
    const char *resp;
    if (!eng || !eng->registro_pendente)
        return;
    eng->registro_pendente = 0;
    resp = resposta_final ? resposta_final : eng->pend_resposta;
    ch_hip_registrar(&eng->ch, eng->nucleo5, eng->pend_fala, resp,
                     eng->pend_saliencia);
    if (eng->mem) {
        char episodio[2048];
        mem_stimulus(eng->mem, eng->pend_fala);
        snprintf(episodio, sizeof(episodio), "pergunta: %.500s",
                 eng->pend_fala);
        mem_episode(eng->mem, episodio);
        snprintf(episodio, sizeof(episodio), "abr disse: %.2030s",
                 resp);
        mem_episode(eng->mem, episodio);
    }
}

int chat_reply(CogEngine *eng, const char *fala, ChatReply *out)
{
    char memoria_fala[256] = "";
    char memoria_resp[512] = "";
    double memoria_sim = 0.0;
    int rec_ids[REC_MAX_PALAVRAS];
    size_t n_rec = 0;
    RecResultado rec;
    MpSinal sinal_modelo;
    /* Sinal interno das peças (fato/identidade/memória/conta do
     * modelo): entra no contexto da geração. NUNCA é copiado
     * para a resposta — quem fala são os neurônios. */
    char sinal_contexto[4096] = "";
    char historico_rascunho[256] = "";
    int conta_do_modelo = 0;
    long long conta_resultado = 0, conta_resto = 0;
    long long conta_a = 0, conta_b = 0;
    int conta_op = 0;
    int conta_afirmada = 0, conta_afirmada_errada = 0;
    long long conta_alegado = 0;
    int conta_alegado_decimal = 0;
    double conta_alegado_valor = 0.0;
    int limite_conhecido = 0;
    /* Antecedente resolvido (manter conversa): assunto das falas
     * recentes quando a fala atual é curta/elíptica. Contexto
     * para rota/conceito/geração — a fala original segue sendo
     * a da conta, da identidade e do registro. */
    char antecedente[384] = "";
    int antecedente_usado = 0;
    if (!eng || !fala || !out)
        return -1;
    memset(out, 0, sizeof(*out));
    memset(&rec, 0, sizeof(rec));
    memset(&sinal_modelo, 0, sizeof(sinal_modelo));
    /* Turno pendente esquecido pelo host (gate não confirmou):
     * confirma com a resposta guardada antes de começar outro —
     * episódio não se perde nem duplica. */
    chat_confirmar_registro(eng, NULL);
    antecedente_usado = resolver_antecedente(eng, fala, antecedente,
                                             sizeof(antecedente));
    out->antecedente_usado = antecedente_usado;
    snprintf(out->antecedente, sizeof(out->antecedente), "%s",
             antecedente);
    /* Pensamento sempre ativo, antes de tudo: sinal rota/estilo/
     * plano no ChatReply (exibido pelo host) e rota imaginação
     * já dispara a grade. Sem a peça, fallback honesto e o turno
     * segue exatamente como hoje. A fala elíptica leva o
     * antecedente no contexto da rota. */
    pensar_turno(eng, fala, antecedente_usado ? antecedente : NULL,
                 out, &sinal_modelo);
    if (cog_ask(eng, fala, &out->cog) != 0)
        return -1;

    /* RECONSTRUÇÃO (modo único): antes de responder — fato, "não
     * sei" ou geração — o modelo analisa a fala dentro dos
     * neurônios. As palavras de conteúdo da fala estimulam a
     * fileira (cada uma acorda e rotula o seu neurônio), a fileira
     * processa por REC_PASSOS passos, e os neurônios que mais
     * dispararam devolvem suas palavras. Sem núcleo (o motor não
     * tem um) ou sem palavra conhecida, não há reconstrução e o
     * traço fica zerado — a resposta segue o caminho de sempre.
     * As palavras reconstruídas entram no reforço da geração
     * junto com as do conhecimento (ver abaixo): a resposta é
     * construída a partir do que o núcleo encontrou, não só da
     * tabela. Resposta instantânea não existe mais quando há
     * núcleo: toda resposta passa por esta fase. */
    if (eng->brain && eng->vocab) {
        int prompt_rec[512];
        int palavras_rec[512];
        int n_pr, i;
        size_t n_pal = 0;
        n_pr = montar_prompt(eng->vocab, fala, prompt_rec, 512);
        for (i = 0; i < n_pr; i++) {
            const char *w = vocab_word(eng->vocab, prompt_rec[i]);
            if (!w || tokenizer_is_punct(w) || eh_stopword(w) ||
                eh_senhor(w) || strcmp(w, "abr") == 0)
                continue;
            if (id_no_conjunto(palavras_rec, n_pal, prompt_rec[i]))
                continue;
            if (n_pal >= 512)
                break;
            palavras_rec[n_pal++] = prompt_rec[i];
        }
        if (n_pal > 0) {
            /* Acetilcolina (novidade) aprofunda o processamento:
             * mais passos de fileira quando o assunto é novo. */
            int passos_rec = REC_PASSOS +
                (eng->ch.mod.acetilcolina > 0.55 ? 2 : 0);
            rec_reconstruir(eng->brain, palavras_rec, n_pal,
                            passos_rec, &rec);
            if (rec.estimulados > 0) {
                size_t k;
                out->usou_reconstrucao = 1;
                out->n_passos_reconstrucao = passos_rec;
                out->n_neuronios_ativos = rec.ativos;
                out->n_disparos_reconstrucao = rec.disparos;
                out->n_palavras_reconstruidas = rec.n_palavras;
                out->palavras_reconstruidas[0] = '\0';
                for (k = 0; k < rec.n_palavras; k++) {
                    const char *w =
                        vocab_word(eng->vocab, rec.palavras[k]);
                    size_t len;
                    if (!w)
                        continue;
                    len = strlen(out->palavras_reconstruidas);
                    if (len + strlen(w) + 3 >
                        sizeof(out->palavras_reconstruidas))
                        break;
                    if (len > 0)
                        strcat(out->palavras_reconstruidas, ", ");
                    strcat(out->palavras_reconstruidas, w);
                    if (n_rec < REC_MAX_PALAVRAS)
                        rec_ids[n_rec++] = rec.palavras[k];
                }
            }
        }
    }

    /* RECONSTRUÇÃO COMPACTA (núcleo 5M, INT8): as mesmas palavras
     * de conteúdo passam também pelo núcleo compacto — entram
     * pelos neurônios de Tokens, atravessam Ativação e Memória
     * pelas pontes e voltam como palavras. As que voltam entram
     * no reforço da geração junto com as do núcleo float (o
     * mesmo conjunto rec_ids): a resposta é construída a partir
     * do que os DOIS núcleos encontraram. Sem núcleo compacto
     * ligado, nada muda. */
    if (eng->nucleo5 && eng->vocab && n_rec < REC_MAX_PALAVRAS) {
        int prompt_rec2[512];
        int palavras_rec2[512];
        size_t n_pal2 = 0;
        int n_pr2 = montar_prompt(eng->vocab, fala, prompt_rec2, 512);
        int i2;
        N5Rec rec5;
        for (i2 = 0; i2 < n_pr2; i2++) {
            const char *w = vocab_word(eng->vocab, prompt_rec2[i2]);
            if (!w || tokenizer_is_punct(w) || eh_stopword(w) ||
                eh_senhor(w) || strcmp(w, "abr") == 0)
                continue;
            if (id_no_conjunto(palavras_rec2, n_pal2, prompt_rec2[i2]))
                continue;
            if (n_pal2 >= 512)
                break;
            palavras_rec2[n_pal2++] = prompt_rec2[i2];
        }
        if (n_pal2 > 0) {
            size_t k;
            memset(&rec5, 0, sizeof rec5);
            n5_reconstruir(eng->nucleo5, palavras_rec2, n_pal2,
                           REC_PASSOS, &rec5);
            if (rec5.estimulados > 0) {
                out->usou_nucleo5 = 1;
                out->n_palavras_n5 = rec5.n_palavras;
                out->palavras_n5[0] = '\0';
                for (k = 0; k < 3; k++)
                    out->disp_n5[k] = rec5.disp_regiao[k];
                for (k = 0; k < rec5.n_palavras; k++) {
                    const char *w =
                        vocab_word(eng->vocab, rec5.palavras[k]);
                    size_t len;
                    if (!w)
                        continue;
                    len = strlen(out->palavras_n5);
                    if (len + strlen(w) + 3 > sizeof(out->palavras_n5))
                        break;
                    if (len > 0)
                        strcat(out->palavras_n5, ", ");
                    strcat(out->palavras_n5, w);
                    if (n_rec < REC_MAX_PALAVRAS &&
                        !id_no_conjunto(rec_ids, n_rec, rec5.palavras[k]))
                        rec_ids[n_rec++] = rec5.palavras[k];
                }
            }
        }
    }

    /* SEM PRÉ-PROGRAMADO (ordem do Sergio, 2026-12-16): fato,
     * identidade, autobiografia, conta e limite conhecido viram
     * SINAL interno no contexto; quem responde são os neurônios
     * da linguagem. Nenhuma rota de regra copia texto pronto
     * para out->answer. */
    int referencia_emocao = emocao_fala_pede_estado(fala);
    char opiniao_tema[PREF_TEMA_MAX] = "";
    char opiniao_tema2[PREF_TEMA_MAX] = "";
    int referencia_opiniao = pref_pergunta_opiniao(
        fala, opiniao_tema, sizeof(opiniao_tema),
        opiniao_tema2, sizeof(opiniao_tema2));
    int referencia_memoria = pede_memoria(fala) && eng->ch.hip.n > 0 &&
        !strstr(fala, "lembra de mim") &&
        !strstr(fala, "o que você lembra") &&
        !strstr(fala, "o que vc lembra");
    /* Elogio/saudação não é pergunta de fato (telefone
     * 2026-12-17): "muito bem abr" casava o conceito ABR e
     * injetava o sinal de fato da definição; a geração não
     * ancorava e virava "não sei"/sopa, e a rota do pensamento
     * caía em imaginação. Elogio/saudação conversa livre, sem
     * sinal de fato/identidade — quem responde são os
     * neurônios, sem texto pronto. Pergunta de identidade de
     * verdade ("quem é você?") não é elogio nem saudação e
     * segue com sinal. */
    int fala_elogio = emocao_fala_tem_elogio(fala);
    (void)fala_elogio; /* intenção de fato decide a injeção;
                         * elogio/saudação não bloqueiam mais */
    int fala_saudacao = 0;
    {
        char dobrada[512];
        snprintf(dobrada, sizeof(dobrada), "%s", fala);
        dobrar_local(dobrada);
        fala_saudacao = eh_saudacao(dobrada);
        (void)fala_saudacao;
    }

    if (out->cog.identidade || (out->cog.bio && !referencia_memoria)) {
        out->from_identity = out->cog.identidade;
        out->bio = out->cog.bio;
        snprintf(sinal_contexto, sizeof(sinal_contexto),
                 "<|MEMORIA|> %s: %.1800s\n",
                 out->cog.identidade ? "identidade" : "autobiografia",
                 out->cog.sinal);
    } else if (out->cog.nao_conhece && !referencia_opiniao &&
               !antecedente_cobre_alvo(antecedente,
                                       out->cog.target)) {
        limite_conhecido = 1;
        snprintf(sinal_contexto, sizeof(sinal_contexto),
                 "<|MEMORIA|> limite: não conheço %.120s\n",
                 out->cog.target);
    } else if (out->cog.found && out->cog.pergunta_fato &&
               !referencia_opiniao) {
        /* Intenção positiva de fato (2026-12-18): menção em
         * conversa comum não injeta definição nem cobra
         * ancoragem; elogio/saudação antes da pergunta real
         * ("oi, o que é fotossíntese?") não bloqueia mais. */
        out->from_fact = 1; /* sinal de fato usado, não resposta */
        /* SINAL CURTO DE FATO (2026-12-17): só a primeira frase
         * (a definição) entra no contexto. Propriedades, relações
         * e "possível inferência" alongavam o sinal, diluíam a
         * cópia e alimentavam invenção; o pensamento completo
         * continua na árvore. ABR_SINAL_FATO_LONGO=1 = ablação
         * com o sinal longo antigo. Quem fala são os neurônios. */
        if (getenv("ABR_SINAL_FATO_LONGO") &&
            strcmp(getenv("ABR_SINAL_FATO_LONGO"), "1") == 0) {
            snprintf(sinal_contexto, sizeof(sinal_contexto),
                     "<|MEMORIA|> fato: %.1800s\n", out->cog.sinal);
        } else {
            char curto[512];
            const char *ponto;
            snprintf(curto, sizeof(curto), "%.500s", out->cog.sinal);
            ponto = strstr(curto, ". ");
            if (ponto)
                curto[(size_t)(ponto - curto) + 1] = '\0';
            snprintf(sinal_contexto, sizeof(sinal_contexto),
                     "<|MEMORIA|> fato: %.500s\n", curto);
        }
    }

    /* Conta: quem calcula é o MODELO de cálculo, dígito a
     * dígito. O conferente exato só valida internamente; se a
     * rede não calculou ou divergiu, o sinal é limite honesto e
     * nenhum número da regra entra no contexto nem na resposta.
     * O resultado do modelo vira sinal para a linguagem
     * verbalizar; o gate no fim exige o número na geração. */
    {
        McContaExtraida extraida;
        if (mc_extrair_conta(fala, &extraida)) {
            McResultado rede;
            long long exato = 0, resto_exato = 0;
            int exato_ok;
            out->conta = 1;
            conta_afirmada = extraida.tem_alegado;
            exato_ok = mc_conferir_exato(extraida.a, extraida.op,
                                         extraida.b, &exato,
                                         &resto_exato);
            if (eng->calculo &&
                mc_calcular_op(eng->calculo, extraida.a,
                               extraida.op, extraida.b, &rede) &&
                exato_ok && rede.resultado == exato &&
                rede.resto == resto_exato) {
                conta_do_modelo = 1;
                conta_a = extraida.a;
                conta_b = extraida.b;
                conta_op = extraida.op;
                conta_resultado = rede.resultado;
                conta_resto = rede.resto;
                conta_alegado = extraida.alegado;
                conta_alegado_decimal = extraida.alegado_decimal;
                conta_alegado_valor = extraida.alegado_valor;
                /* Decimal certo (10/4=2,5) e quociente certo sem
                 * resto (100/7=14, incompleto) NÃO são "errado":
                 * errada é só alegado que difere do resultado do
                 * modelo além da tolerância da última casa. */
                if (!conta_afirmada)
                    conta_afirmada_errada = 0;
                else if (extraida.alegado_decimal) {
                    double esperado = (double)rede.resultado +
                        (extraida.b != 0
                         ? (double)rede.resto / (double)extraida.b
                         : 0.0);
                    double tol = 0.5;
                    int casas;
                    double dif = extraida.alegado_valor - esperado;
                    for (casas = 0; casas < extraida.alegado_casas;
                         casas++)
                        tol /= 10.0;
                    if (dif < 0)
                        dif = -dif;
                    conta_afirmada_errada = dif > tol + 1e-9;
                } else
                    conta_afirmada_errada =
                        extraida.alegado != rede.resultado;
                out->calculo_conferiu = 1;
                out->calculo_veredito = conta_afirmada_errada
                    ? MC_VEREDITO_CORRIGE : MC_VEREDITO_CONFERE;
                out->calculo_corrigiu = conta_afirmada_errada;
                snprintf(out->calculo_explicacao,
                         sizeof(out->calculo_explicacao),
                         "modelo de cálculo calculou dígito a "
                         "dígito; conferente exato interno "
                         "concordou (só freio, não resposta)");
                if (rede.resto != 0)
                    snprintf(sinal_contexto,
                             sizeof(sinal_contexto),
                             "<|MEMORIA|> calculo do modelo: "
                             "%lld %s %lld = %lld resto %lld%s\n",
                             extraida.a,
                             simbolo_conta(extraida.op),
                             extraida.b, rede.resultado,
                             rede.resto,
                             conta_afirmada
                             ? (conta_afirmada_errada
                                ? "; alegado errado"
                                : "; alegado certo")
                             : "");
                else
                    snprintf(sinal_contexto,
                             sizeof(sinal_contexto),
                             "<|MEMORIA|> calculo do modelo: "
                             "%lld %s %lld = %lld%s\n",
                             extraida.a,
                             simbolo_conta(extraida.op),
                             extraida.b, rede.resultado,
                             conta_afirmada
                             ? (conta_afirmada_errada
                                ? "; alegado errado"
                                : "; alegado certo")
                             : "");
            } else {
                limite_conhecido = 1;
                out->calculo_rejeitou = 1;
                out->calculo_veredito = MC_VEREDITO_NAO_SEI;
                snprintf(out->calculo_explicacao,
                         sizeof(out->calculo_explicacao),
                         "%s",
                         !eng->calculo
                             ? "sem calculo.bin: conta não é "
                               "respondida pela regra"
                             : "modelo de cálculo fora do alcance "
                               "ou divergiu do conferente interno; "
                               "número da regra não sai");
                snprintf(sinal_contexto, sizeof(sinal_contexto),
                         "<|MEMORIA|> limite: não sei conferir "
                         "essa conta\n");
            }
        }
    }

    /* Sinal de antecedente (2026-12-18): fala elíptica sem
     * outro sinal leva a fala-entidade curta no molde treinado
     * de memória ("senhor disse: X; abr respondeu: anotado"),
     * para a linguagem verbalizar a entidade já na 1ª tentativa
     * e o gate de ancoragem cobrar palavra dela. Quem fala
     * continuam sendo os neurônios. ABR_SINAL_ANTECEDENTE=0
     * desliga (ablação). */
    if (antecedente_usado && !sinal_contexto[0] &&
        !(getenv("ABR_SINAL_ANTECEDENTE") &&
          strcmp(getenv("ABR_SINAL_ANTECEDENTE"), "0") == 0)) {
        char rascunho_ent[256] = "";
        montar_rascunho_entidade(eng, fala, rascunho_ent,
                                 sizeof(rascunho_ent));
        if (rascunho_ent[0] &&
            fala_tem_candidata(rascunho_ent, fala))
            snprintf(sinal_contexto, sizeof(sinal_contexto),
                     "<|MEMORIA|> %.200s\n", rascunho_ent);
    }

    /* HIPOCAMPO: completação de padrão — uma pista parcial da
     * fala recupera um episódio inteiro guardado. As palavras da
     * resposta lembrada entram no reforço da geração (modo
     * palavra) e o episódio aparece no raciocínio. */
    {
        ChEpisodio ep;
        double sim = 0.0;
        if (ch_hip_recuperar(&eng->ch, fala, &ep, &sim)) {
            snprintf(memoria_fala, sizeof(memoria_fala), "%s", ep.fala);
            snprintf(memoria_resp, sizeof(memoria_resp), "%s",
                     ep.resposta);
            memoria_sim = sim;
            out->hip_recuperado = 1;
            out->hip_similaridade = sim;
            snprintf(out->hip_episodio, sizeof(out->hip_episodio),
                     "%s", ep.fala);
            if (eng->vocab && !vocab_is_fixed(eng->vocab)) {
                int ids_ep[512];
                int n_ep = montar_prompt(eng->vocab, ep.resposta,
                                         ids_ep, 512);
                int i_ep;
                for (i_ep = 0; i_ep < n_ep &&
                     n_rec < REC_MAX_PALAVRAS; i_ep++) {
                    const char *w =
                        vocab_word(eng->vocab, ids_ep[i_ep]);
                    if (!w || tokenizer_is_punct(w) ||
                        eh_stopword(w) || eh_senhor(w))
                        continue;
                    if (!id_no_conjunto(rec_ids, n_rec, ids_ep[i_ep]))
                        rec_ids[n_rec++] = ids_ep[i_ep];
                }
            }
        }
    }

    /* GÂNGLIOS DA BASE — hábito: resposta repetida e bem-sucedida
     * para esta fala sai pelo caminho rápido, sem gerar. Fato da
     * base e conta já tiveram prioridade acima; o hábito aparece
     * marcado no raciocínio (não é resposta pronta escondida: foi
     * aprendido por recompensa, e correção derruba o valor). */
    {
        char resp_habito[CHAT_ANSWER_MAX];
        if (!referencia_opiniao && !sinal_contexto[0] &&
            ch_gan_habito(&eng->ch, fala, resp_habito,
                          sizeof(resp_habito))) {
            /* Hábito não é replay: vira sinal de memória e a
             * linguagem gera de novo. */
            out->habito = 1;
            snprintf(sinal_contexto, sizeof(sinal_contexto),
                     "<|MEMORIA|> habito aprendido: %.1800s\n",
                     resp_habito);
        }
    }

    if (sinal_modelo.disponivel &&
        sinal_modelo.rota == MP_ROTA_IMAGINACAO &&
        out->imaginacao_desconhecido &&
        fala_pede_imaginacao(fala) && !sinal_contexto[0]) {
        char lista[256] = "";
        int i;
        for (i = 0; i < IMAG_CONCEITOS_N; i++) {
            size_t len = strlen(lista);
            if (len + strlen(imag_conceitos[i]) + 3 > sizeof(lista))
                break;
            if (len > 0)
                strcat(lista, ", ");
            strcat(lista, imag_conceitos[i]);
        }
        limite_conhecido = 1;
        snprintf(sinal_contexto, sizeof(sinal_contexto),
                 "<|VISAO|> limite: conceito desconhecido; "
                 "sei imaginar: %s\n", lista);
    }

    /* Pergunta de definição sem conceito/sinal: limite vira
     * contexto para a geração admitir honestamente; se ela
     * inventar, o gate factual rejeita. Nada de frase pronta. */
    if (!referencia_opiniao && !sinal_contexto[0] &&
        !antecedente_usado &&
        (out->cog.type == COG_O_QUE || out->cog.type == COG_QUEM) &&
        !alvo_eh_voce(out->cog.target) &&
        !alvo_conhecido(eng, out->cog.target)) {
        limite_conhecido = 1;
        snprintf(sinal_contexto, sizeof(sinal_contexto),
                 "<|MEMORIA|> limite: não conheço %.120s\n",
                 out->cog.target[0] ? out->cog.target : fala);
    }
    if (eng->net && eng->vocab) {
        int prompt_ids[1024];
        int out_ids[CHAT_MAX_TOKENS];
        GenStep steps[CHAT_MAX_STEPS];
        size_t n_steps = 0;
        int n_prompt, n_gerados, i, tem_palavra = 0;
        size_t n_cortados;
        /* Fala + contexto injetado: âncora do gate de entidade. */
        char contexto_ancora[8192];
        char prompt_base_tags[8192] = "";
        char emocao_estado[48] = "";
        int opiniao_posicao_local = PREF_SEM_OPINIAO;
        snprintf(contexto_ancora, sizeof(contexto_ancora), "%s",
                 fala);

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
        if (!tem_palavra && !sinal_contexto[0]) {
            out->nao_sei = 1;
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
            goto fim;
        }
        /* A geração usa o contexto da conversa (as últimas
         * palavras da resposta anterior — MODELO.md §19.2).
         * Com atenção, o prompt é a fala preparada + quebra de
         * linha, exatamente o formato do dataset de treino
         * (pergunta, \n, resposta): a palavra de contexto
         * deslocaria o formato que os neurônios aprenderam. */
        if (eng->net->attn) {
            char pronta[8192];
            size_t lp;
            if (preparar_fala(fala, pronta, sizeof(pronta)) != 0) {
                snprintf(out->answer, sizeof(out->answer), "%s",
                         CHAT_FALLBACK);
                goto fim;
            }
            /* O dataset treina pergunta com maiúscula inicial;
             * prompt minúsculo é fora da distribuição para um
             * modelo de caracteres (medido: a geração desaba).
             * Capitaliza a primeira letra (ASCII e acentuada). */
            if (pronta[0] >= 'a' && pronta[0] <= 'z')
                pronta[0] = (char)(pronta[0] - 'a' + 'A');
            else if ((unsigned char)pronta[0] == 0xC3 &&
                     (unsigned char)pronta[1] >= 0xA0 &&
                     (unsigned char)pronta[1] <= 0xBE &&
                     (unsigned char)pronta[1] != 0xB7)
                pronta[1] = (char)((unsigned char)pronta[1] - 0x20);
            if (eng->net->formato_tags) {
                /* Dataset v3+: prompt com tags de papel; o modelo
                 * gera pensamento, <|ABR|>, resposta, <|FIM|>.
                 * Contexto maior (v6): <|MEMORIA|> (episódio do
                 * hipocampo, quando a fala pede lembrança e a
                 * recuperação foi forte) e <|HISTORICO|> (últimas
                 * trocas) entram antes, dentro do orçamento da
                 * janela — reserva ~110 caracteres para pensamento
                 * + resposta. Sem histórico, o prompt é o de
                 * sempre (harness de sonda única não muda). */
                char com_tags[8192];
                char historico[3072];
                char memoria[1024];
                size_t janela = eng->net->attn
                    ? (size_t)eng->net->attn->contexto : 224;
                size_t reserva = strlen(pronta) + 100;
                size_t orcamento = janela > reserva
                    ? janela - reserva : 0;
                /* JANELA PROTEGIDA (2026-12-17): o orçamento é
                 * deduzido bloco a bloco e o total nunca passa da
                 * janela — antes o histórico não era deduzido,
                 * opinião/emoção entravam estourando e o sinal
                 * expandia p/ 320; prompt > janela fazia a atenção
                 * descartar a metade antiga (sinal/histórico
                 * sumiam). Ordem: histórico protegido primeiro
                 * (reservando espaço p/ o sinal), depois memória,
                 * opinião, emoção e sinal com o que sobrar. */
                historico[0] = '\0';
                {
                    size_t reserva_sinal = sinal_contexto[0]
                        ? (orcamento / 2 < 170 ? orcamento / 2 : 170)
                        : 0;
                    size_t orc_hist = orcamento > reserva_sinal
                        ? orcamento - reserva_sinal : 0;
                    out->n_historico = fala_pede_historico(eng, fala)
                        ? montar_historico(eng,
                                           eng->net->formato_tags,
                                           orc_hist, historico,
                                           sizeof(historico))
                        : 0;
                    if (strlen(historico) <= orcamento)
                        orcamento -= strlen(historico);
                    else
                        orcamento = 0;
                }
                memoria[0] = '\0';
                if (memoria_fala[0] && memoria_sim >= 0.35 &&
                    pede_memoria(fala) && orcamento > 80) {
                    char mf[320], mr[512];
                    limpar_para_contexto(memoria_fala, mf, sizeof(mf));
                    limpar_para_contexto(memoria_resp, mr, sizeof(mr));
                    snprintf(memoria, sizeof(memoria),
                             "%s senhor disse: %s; "
                             "abr respondeu: %s\n",
                             abr_tag_lembranca(eng->net->formato_tags),
                             mf, mr);
                    if (strlen(memoria) > orcamento) {
                        memoria[0] = '\0';
                    } else {
                        orcamento -= strlen(memoria);
                        out->usou_memoria_episodica = 1;
                    }
                }
                /* Opinião (peça 7): posição aprendida do tema
                 * (+ episódio real + emoção nomeada) entra como
                 * <|OPINIAO|> só na pergunta de opinião. Sem
                 * experiência/confiança, a posição injetada é o
                 * honesto "ainda não tenho opinião" — nunca um
                 * gosto inventado. Só no sistema de tags
                 * próprio; modelo antigo segue sem a peça. */
                char opiniao_bloco[768] = "";
                {
                    const char *tag_opi =
                        abr_tag_opiniao(eng->net->formato_tags);
                    if (referencia_opiniao && tag_opi) {
                        const PrefTema *pt =
                            pref_buscar(&eng->preferencias,
                                        opiniao_tema);
                        PrefPosicao pos =
                            pref_posicao(&eng->preferencias,
                                         opiniao_tema);
                        char tema_usado[PREF_TEMA_MAX];
                        char porque[160] = "";
                        EmocaoSinais sinais;
                        EmocaoAtual atual;
                        snprintf(tema_usado, sizeof(tema_usado),
                                 "%s", opiniao_tema);
                        /* "prefere X ou Y": vale o tema com
                         * posição formada de maior valência. */
                        if (opiniao_tema2[0]) {
                            const PrefTema *pt2 = pref_buscar(
                                &eng->preferencias, opiniao_tema2);
                            PrefPosicao pos2 = pref_posicao(
                                &eng->preferencias, opiniao_tema2);
                            double v1 = pt ? pt->valencia : -2.0;
                            double v2 = pt2 ? pt2->valencia : -2.0;
                            if (pos2 != PREF_SEM_OPINIAO &&
                                (pos == PREF_SEM_OPINIAO || v2 > v1)) {
                                pt = pt2;
                                pos = pos2;
                                snprintf(tema_usado,
                                         sizeof(tema_usado), "%s",
                                         opiniao_tema2);
                            }
                        }
                        sinais_do_motor(eng, fala, &sinais);
                        sinais.lembranca = memoria_fala[0] != '\0';
                        atual = emocao_nomear(&eng->emocao, &sinais);
                        episodio_do_tema(eng, tema_usado, porque,
                                         sizeof(porque));
                        snprintf(opiniao_bloco, sizeof(opiniao_bloco),
                                 "%s tema: %s; posicao: %s; "
                                 "emocao: %s%s%s%s%s\n",
                                 tag_opi, tema_usado,
                                 pref_posicao_nome(pos),
                                 emocao_nome(atual.nome),
                                 porque[0] ? "; porque: " : "",
                                 porque,
                                 (pt && pt->posicao_sergio != 0 &&
                                  ((pos == PREF_GOSTO &&
                                    pt->posicao_sergio < 0) ||
                                   (pos == PREF_NAO_GOSTO &&
                                    pt->posicao_sergio > 0)))
                                     ? (pt->posicao_sergio > 0
                                            ? "; senhor: gosto"
                                            : "; senhor: não gosto")
                                     : "",
                                 "");
                        opiniao_posicao_local = (int)pos;
                        snprintf(out->opiniao_tema,
                                 sizeof(out->opiniao_tema), "%s",
                                 tema_usado);
                        out->opiniao_posicao = (int)pos;
                        out->opiniao_valencia =
                            pt ? pt->valencia : 0.0;
                        out->opiniao_confianca =
                            pt ? pt->confianca : 0.0;
                        if (strlen(opiniao_bloco) <= orcamento) {
                            orcamento -= strlen(opiniao_bloco);
                            out->usou_opiniao = 1;
                        } else
                            opiniao_bloco[0] = '\0';
                    }
                }
                /* Emoção nomeada: estado atual do motor (turno
                 * anterior + sinais desta fala) entra quando a
                 * fala pede o estado ou a intensidade é forte.
                 * Só no sistema de tags próprio. */
                char emocao_bloco[512] = "";
                {
                    const char *tag_emo =
                        abr_tag_emocao(eng->net->formato_tags);
                    if (tag_emo) {
                        EmocaoSinais sinais;
                        EmocaoAtual atual;
                        sinais_do_motor(eng, fala, &sinais);
                        sinais.lembranca = memoria_fala[0] != '\0';
                        atual = emocao_nomear(&eng->emocao, &sinais);
                        if (referencia_emocao ||
                            atual.intensidade >= 0.75) {
                            /* Bloco curto de propósito: nome
                             * perto da resposta copia melhor
                             * (motivo/intensidade vão na árvore
                             * e no histórico, não no prompt). */
                            snprintf(emocao_bloco,
                                     sizeof(emocao_bloco),
                                     "%s estado: %s\n",
                                     tag_emo,
                                     emocao_nome(atual.nome));
                            if (strlen(emocao_bloco) > orcamento)
                                emocao_bloco[0] = '\0';
                            else {
                                orcamento -= strlen(emocao_bloco);
                                out->usou_emocao = 1;
                                snprintf(emocao_estado,
                                         sizeof(emocao_estado), "%s",
                                         emocao_nome(atual.nome));
                            }
                        }
                    }
                }
                /* Sinal interno das peças entra como contexto
                 * (truncado ao orçamento da janela): fato,
                 * identidade, conta do modelo, hábito ou limite.
                 * A resposta continua sendo gerada. */
                char sinal_curto[1024] = "";
                if (sinal_contexto[0]) {
                    /* -55: o invólucro do bloco também conta
                     * na janela. */
                    size_t max_sinal = orcamento > 55
                        ? orcamento - 55 : 0;
                    if (max_sinal >= sizeof(sinal_curto))
                        max_sinal = sizeof(sinal_curto) - 1;
                    {
                        char conteudo[1024];
                        const char *ini = strstr(sinal_contexto, "> ");
                        ini = ini ? ini + 2 : sinal_contexto;
                        snprintf(conteudo, sizeof(conteudo),
                                 "%.*s", (int)max_sinal, ini);
                        /* Sem o '\n' final do sinal: o formato
                         * treinado fecha o bloco com "; abr
                         * respondeu" na mesma linha. Com a quebra,
                         * o prompt saía da distribuição e a rede
                         * não verbalizava o sinal (medido). */
                        {
                            size_t lc = strlen(conteudo);
                            while (lc > 0 &&
                                   (conteudo[lc - 1] == '\n' ||
                                    conteudo[lc - 1] == '\r'))
                                conteudo[--lc] = '\0';
                        }
                        snprintf(sinal_curto, sizeof(sinal_curto),
                                 "<|MEMORIA|> senhor disse: %.900s; "
                                 "abr respondeu: anotado, Senhor.\n",
                                 conteudo);
                    }
                    if (!strchr(sinal_curto, '\n'))
                        strncat(sinal_curto, "\n",
                                sizeof(sinal_curto) -
                                strlen(sinal_curto) - 1);
                }
                snprintf(contexto_ancora, sizeof(contexto_ancora),
                         "%s %s %s %s %s %s", fala, sinal_curto,
                         memoria, historico, opiniao_bloco,
                         emocao_bloco);
                snprintf(out->contexto_ancora,
                         sizeof(out->contexto_ancora),
                         "%s %s", memoria, historico);
                {
                    /* Rascunho = fala-entidade curta (atual ou
                     * recente), fonte <=57 na distribuição da
                     * cabeça de cópia. */
                    montar_rascunho_entidade(eng, fala,
                        historico_rascunho,
                        sizeof(historico_rascunho));
                    snprintf(out->rascunho, sizeof(out->rascunho),
                             "%s", historico_rascunho);
                }
                snprintf(com_tags, sizeof(com_tags),
                         "%s%s%s%s%s%s %s\n%s",
                         sinal_curto, memoria, historico,
                         opiniao_bloco, emocao_bloco,
                         abr_tag_fala(eng->net->formato_tags), pronta,
                         abr_tag_pensamento(eng->net->formato_tags));
                snprintf(pronta, sizeof(pronta), "%s", com_tags);
                out->tamanho_prompt = (int)strlen(com_tags);
            snprintf(prompt_base_tags, sizeof(prompt_base_tags),
                     "%s", pronta);
            } else {
                lp = strlen(pronta);
                if (lp + 2 < sizeof(pronta)) {
                    pronta[lp] = '\n';
                    pronta[lp + 1] = '\0';
                }
            }
            n_prompt = codificar_prompt_modo(eng->vocab, pronta,
                                             prompt_ids, 1024);
        } else {
            n_prompt = montar_prompt_contexto(eng->vocab, eng->mem, fala,
                                              prompt_ids, 512);
        }
        if (n_prompt <= 0) {
            snprintf(out->answer, sizeof(out->answer), "%s",
                     CHAT_FALLBACK);
            goto fim;
        }
        /* Antes de gerar, o modelo busca no próprio conhecimento:
         * conceitos relevantes à fala e o que a memória lembra
         * viram reforço na pontuação de cada palavra (v1.0.0).
         * Sem nada relevante, o conjunto fica vazio e a geração é
         * a de sempre. O corte ignora marcadores de turno no
         * começo ("abr :"/"senhor :"): quando o modelo "pega o
         * turno" antes de responder, a frase seguinte é a resposta
         * — não um motivo para o "não sei" pronto. `offset` é o
         * primeiro token aproveitado. */
        size_t offset = 0;
        if (eng->net->attn) {
            /* ATENÇÃO CAUSAL: a resposta nasce dos neurônios com
             * ordem (cache KV, temperatura 0,7, top-k 10,
             * penalidade de repetição). Para na quebra de linha
             * (fim da resposta no formato do dataset). O gate
             * mental continua avaliando a hipótese depois. */
            AtencaoPasso passos_atn[CHAT_MAX_STEPS];
            size_t n_passos_atn = 0, pi;
            out->usou_atencao = 1;
            out->usou_conhecimento = 0;
            out->conhecimento[0] = '\0';
            out->n_reforcadas = 0;
            /* Gate de ancoragem de entidade/emoção: geração que nomeia
             * entidade/atrator sem âncora na fala/contexto é
             * retentada (amostragem nova) até 3 vezes; a última
             * tentativa segue para o gate mental, que rejeita se
             * o atrator persistir. */
            int tentativa;
            int semeou_pensamento = 0;
            char pensamento_semeado[256] = "";
            /* Best-of anti-sopa: a tentativa menos sopa fica
             * guardada (resposta+pensamento+passos); se as
             * retentativas piorarem, vale a melhor, não a
             * última. Rank = sopa + 100 se outro gate reprovou. */
            char melhor_answer[CHAT_ANSWER_MAX] = "";
            char melhor_pensamento[512] = "";
            GenStep melhor_steps[CHAT_MAX_STEPS];
            size_t melhor_n_steps = 0;
            int melhor_rank = 1000000;
            int melhor_semeou = 0;
            for (tentativa = 0; tentativa < 4; tentativa++) {
            /* DUAS CHANCES (etapa 7, cópia): a 1ª é a geração
             * livre (temp 0,7 e 0,3). Se o gate reprovou conta/
             * identidade, a 2ª chance encurta a cópia: o
             * pensamento-rascunho carrega o sinal (equação do
             * modelo de cálculo / identidade curta) colado no
             * <|ABR|>, e quem gera a resposta continuam sendo
             * os neurônios — nenhum texto pronto vira resposta. */
            /* Hipótese coerência: ABR_COPIA_PRIMEIRA=1 semeia o
             * antecedente já na 1ª tentativa (só conversa com
             * histórico, sem conta/identidade/fato); se o gate
             * reprovar, a tentativa seguinte volta ao prompt
             * livre — best-of decide, nada é forçado. */
            if (tentativa == 1 && semeou_pensamento &&
                getenv("ABR_COPIA_PRIMEIRA") &&
                strcmp(getenv("ABR_COPIA_PRIMEIRA"), "1") == 0 &&
                historico_rascunho[0] && !conta_do_modelo &&
                !out->from_identity && prompt_base_tags[0]) {
                n_prompt = codificar_prompt_modo(
                    eng->vocab, prompt_base_tags,
                    prompt_ids, 1024);
                semeou_pensamento = 0;
                pensamento_semeado[0] = '\0';
            }
            if (((tentativa == 2) ||
                 (tentativa == 0 && historico_rascunho[0] &&
                  !conta_do_modelo && !out->from_identity &&
                  !sinal_contexto[0] &&
                  getenv("ABR_COPIA_PRIMEIRA") &&
                  strcmp(getenv("ABR_COPIA_PRIMEIRA"), "1") == 0)) &&
                prompt_base_tags[0] &&
                (conta_do_modelo || out->from_identity ||
                 historico_rascunho[0] ||
                 (out->from_fact && getenv("ABR_COPIA_FATO") &&
                  strcmp(getenv("ABR_COPIA_FATO"), "1") == 0))) {
                char com_rascunho[8192];
                if (conta_do_modelo) {
                    if (conta_resto != 0)
                        snprintf(pensamento_semeado,
                                 sizeof(pensamento_semeado),
                                 "%lld %s %lld = %lld resto %lld.",
                                 conta_a, simbolo_conta(conta_op),
                                 conta_b, conta_resultado,
                                 conta_resto);
                    else
                        snprintf(pensamento_semeado,
                                 sizeof(pensamento_semeado),
                                 "%lld %s %lld = %lld.",
                                 conta_a, simbolo_conta(conta_op),
                                 conta_b, conta_resultado);
                } else if (out->from_identity) {
                    snprintf(pensamento_semeado,
                             sizeof(pensamento_semeado),
                             "Sou o ABR, cérebro artificial "
                             "criado pelo Sergio.");
                } else if (historico_rascunho[0]) {
                    /* Conversa: rascunho = falas recentes do
                     * Senhor (entidade do assunto, fonte <=90);
                     * a cabeça de cópia ajuda a rede a copiar o
                     * nome raro, quem gera continua sendo a rede.
                     * Prioridade: conta > identidade > histórico. */
                    snprintf(pensamento_semeado,
                             sizeof(pensamento_semeado),
                             "%.120s", historico_rascunho);
                } else {
                    /* Fato: rascunho = primeira frase da definição
                     * do sinal (curta, cabe na cabeça de cópia). */
                    const char *ini = strstr(sinal_contexto,
                                             "fato: ");
                    ini = ini ? ini + 6 : sinal_contexto;
                    snprintf(pensamento_semeado,
                             sizeof(pensamento_semeado),
                             "%.90s", ini);
                    {
                        char *ponto = strchr(pensamento_semeado,
                                             '.');
                        if (ponto && ponto[1] == ' ')
                            ponto[1] = '\0';
                    }
                }
                snprintf(com_rascunho, sizeof(com_rascunho),
                         "%s %s\n%s", prompt_base_tags,
                         pensamento_semeado,
                         TAG_ABR_RESPOSTA);
                n_prompt = codificar_prompt_modo(
                    eng->vocab, com_rascunho, prompt_ids, 1024);
                if (n_prompt > 0)
                    semeou_pensamento = 1;
            }
            {
                int copia_ids[256];
                size_t n_copia = 0;
                float vies_copia = 0.0f;
                /* ABR_COPIA_PRIMEIRA=2: cabeça ligada já na 1ª
                 * tentativa com antecedente, prompt livre (sem
                 * semear pensamento — semear ecoou identidade
                 * na sessão6). =1 é a variante semeada. */
                int copia_primeira_b =
                    tentativa < 2 && antecedente_usado &&
                    historico_rascunho[0] && !sinal_contexto[0] &&
                    !conta_do_modelo &&
                    getenv("ABR_COPIA_PRIMEIRA") &&
                    strcmp(getenv("ABR_COPIA_PRIMEIRA"), "2") == 0;
                if (semeou_pensamento || copia_primeira_b) {
                    const char *env = getenv("ABR_COPIA_VIES");
                    int nc = codificar_prompt_modo(
                        eng->vocab,
                        semeou_pensamento ? pensamento_semeado
                                          : historico_rascunho,
                        copia_ids, 256);
                    if (nc > 96)
                        nc = 96; /* l_max da cabeça: fonte maior
                                  * era rejeitada em silêncio */
                    if (nc > 0)
                        n_copia = (size_t)nc;
                    vies_copia = env ? (float)atof(env) : 3.0f; /* varredura etapa7: vies 3 = conta 1/6 */
                }
                {
                    CopiaCtx cctx;
                    CopiaCabeca *cc =
                        (semeou_pensamento || copia_primeira_b)
                        ? copia_cabeca_global() : NULL;
                    const char *env_gate = getenv("ABR_COPIA_GATE");
                    cctx.cc = cc;
                    cctx.fonte = copia_ids;
                    cctx.n_fonte = n_copia;
                    n_gerados = atn_gerar_copia_cabeca(
                        eng->net->attn, prompt_ids,
                        (size_t)n_prompt, CHAT_MAX_TOKENS,
                        out_ids, passos_atn, CHAT_MAX_STEPS,
                        &n_passos_atn,
                        tentativa == 0 ? 0.7
                        : tentativa == 1 ? 0.3
                        : tentativa == 2 ? 0.0 : 0.15,
                        10, eng->net->formato_tags ? 2 : 1,
                        copia_ids, n_copia,
                        cc ? 0.0f : vies_copia,
                        cc ? copia_dist_cb : NULL, &cctx,
                        env_gate ? (float)atof(env_gate) : 0.5f
                        /* varredura: conta 3/6. Gate maior só p/
                         * histórico foi medido e rejeitado
                         * (2026-12-17): 0,75/1,0 copiam entidade
                         * no expandido mas derrubam a matriz da
                         * fatia1 40->38 e geram loop na conversa
                         * real; 0,5 mantém matriz/conta e a
                         * fatia1 já copia entidade. */);
                }
            }
            n_steps = n_passos_atn;
            for (pi = 0; pi < n_passos_atn && pi < CHAT_MAX_STEPS; pi++) {
                int ci;
                const char *w = vocab_word(eng->vocab,
                                           passos_atn[pi].token);
                memset(&steps[pi], 0, sizeof(GenStep));
                snprintf(steps[pi].chosen, GEN_WORD_MAX, "%s",
                         w ? w : "?");
                steps[pi].prob_chosen = passos_atn[pi].prob_escolhido;
                steps[pi].n_cand = passos_atn[pi].n_cand;
                for (ci = 0; ci < passos_atn[pi].n_cand && ci < 3; ci++) {
                    const char *cw = vocab_word(eng->vocab,
                                                passos_atn[pi].cand[ci]);
                    snprintf(steps[pi].cand_word[ci], GEN_WORD_MAX,
                             "%s", cw ? cw : "?");
                    steps[pi].cand_prob[ci] =
                        passos_atn[pi].cand_prob[ci];
                }
            }
            if (eng->net->formato_tags && n_gerados > 0) {
                /* Parse das tags: pensamento separado, resposta
                 * limpa (sem <|FIM|>, sem pensamento vazado). */
                char gerado[CHAT_ANSWER_MAX];
                if (decodificar_resposta_modo(eng->vocab, out_ids,
                                              (size_t)n_gerados,
                                              gerado,
                                              sizeof(gerado)) != 0 ||
                    separar_tags(gerado, out->pensamento,
                                 sizeof(out->pensamento),
                                 out->answer,
                                 sizeof(out->answer)) != 0) {
                    snprintf(out->answer, sizeof(out->answer), "%s",
                             CHAT_FALLBACK);
                    out->n_steps = 0;
                    goto fim;
                }
                /* Último critério: conversa com antecedente sem
                 * entidade do histórico na resposta retenta até a
                 * 2ª chance com rascunho — inclusive quando a
                 * geração foi honesta ("não sei" gerado não pode
                 * pular a chance de copiar o nome; honesto só é
                 * final depois da 2ª chance, no gate). Sopa grave
                 * (gate anti-sopa) também retenta, com uma 4ª
                 * tentativa a temperatura baixa; conta é isenta
                 * (o template "dá N" é a verbalização dela) e
                 * sinal de fato/identidade só retenta — o gate
                 * final dele continua sendo a ancoragem. */
                {
                    int outros_gates =
                    (geracao_sem_ancora(out->pensamento, out->answer,
                                        contexto_ancora) ||
                     (!referencia_opiniao &&
                      atrator_opiniao_fora_rota(out->pensamento,
                                                out->answer,
                                                contexto_ancora)) ||
                     (referencia_emocao &&
                      emocao_sem_ancora(out->pensamento,
                                        out->answer,
                                        emocao_estado)) ||
                     (out->usou_opiniao &&
                      opiniao_sem_ancora(out->pensamento,
                                         out->answer,
                                         opiniao_posicao_local)) ||
                     (conta_do_modelo &&
                      !conta_verbalizada_ok(out->answer,
                                            conta_resultado,
                                            conta_resto,
                                            conta_afirmada,
                                            conta_afirmada_errada,
                                            conta_a, conta_b,
                                            conta_alegado,
                                            conta_alegado_decimal,
                                            conta_alegado_valor)) ||
                     (limite_conhecido &&
                      !texto_honesto(out->answer)) ||
                     (sinal_contexto[0] && !conta_do_modelo &&
                      !limite_conhecido &&
                      !sinal_ancorado(sinal_contexto,
                                      out->answer)) ||
                     (!conta_do_modelo && !sinal_contexto[0] &&
                      resposta_eco_historico(out->answer,
                                             contexto_ancora)) ||
                     (historico_rascunho[0] &&
                      !sinal_contexto[0] && !conta_do_modelo &&
                      antecedente_usado &&
                      !resposta_tem_entidade_historico(
                          historico_rascunho, "", out->answer)) ||
                     (gate_ancora_conversa_ligado() &&
                      !sinal_contexto[0] && !conta_do_modelo &&
                      chat_conversa_sem_ancora(fala,
                                               out->answer)));
                    int sopa = conta_do_modelo ? 0
                        : chat_resposta_sopa(out->answer,
                                             contexto_ancora);
                    int rank = sopa + (outros_gates ? 100 : 0);
                    if (getenv("ABR_GATE_DEBUG"))
                        fprintf(stderr,
                                "[gate] tentativa %d sopa %d "
                                "outros %d: %s\n",
                                tentativa, sopa, outros_gates,
                                out->answer);
                    if (rank < melhor_rank) {
                        size_t ns = n_steps > CHAT_MAX_STEPS
                            ? CHAT_MAX_STEPS : n_steps;
                        melhor_rank = rank;
                        melhor_semeou = semeou_pensamento;
                        snprintf(melhor_answer,
                                 sizeof(melhor_answer), "%s",
                                 out->answer);
                        snprintf(melhor_pensamento,
                                 sizeof(melhor_pensamento), "%s",
                                 out->pensamento);
                        memcpy(melhor_steps, steps,
                               ns * sizeof(GenStep));
                        melhor_n_steps = ns;
                    }
                    if ((tentativa < 2 && outros_gates) ||
                        (tentativa < 3 && sopa >= SOPA_GRAVE &&
                         !texto_honesto(out->answer)))
                        continue;
                    /* Vale a tentativa menos sopa, não a última. */
                    if (melhor_answer[0] &&
                        strcmp(melhor_answer, out->answer) != 0) {
                        snprintf(out->answer,
                                 sizeof(out->answer), "%s",
                                 melhor_answer);
                        snprintf(out->pensamento,
                                 sizeof(out->pensamento), "%s",
                                 melhor_pensamento);
                        memcpy(steps, melhor_steps,
                               melhor_n_steps * sizeof(GenStep));
                        n_steps = melhor_n_steps;
                        semeou_pensamento = melhor_semeou;
                    }
                }
                if (semeou_pensamento)
                    snprintf(out->pensamento,
                             sizeof(out->pensamento),
                             "%s (rascunho do sinal, 2ª chance)",
                             pensamento_semeado);
                out->usou_tags = 1;
                offset = 0;
                n_cortados = (size_t)n_gerados;
                /* Passos verbosos e resposta já resolvidos: pula
                 * o corte genérico e a decodificação comum. */
                if (n_steps > CHAT_MAX_STEPS)
                    n_steps = CHAT_MAX_STEPS;
                memcpy(out->steps, steps, n_steps * sizeof(GenStep));
                out->n_steps = n_steps;
                goto fim;
            }
            break; /* sem tags: uma geração só */
            }
            n_cortados = (n_gerados > 0)
                             ? gen_cut_sentence_skip(eng->vocab, out_ids,
                                                    (size_t)n_gerados,
                                                    &offset)
                             : 0;
            if (n_gerados <= 0 || n_cortados == 0 ||
                !gen_tem_conteudo(eng->vocab, out_ids + offset,
                                  n_cortados)) {
                snprintf(out->answer, sizeof(out->answer), "%s",
                         CHAT_FALLBACK);
                out->n_steps = 0;
                goto fim;
            }
        } else if (eng->cerebro && eng->net && eng->net->char_mode) {
            /* GERAÇÃO NO CÉREBRO (o modelo mora no núcleo): a
             * resposta nasce da ativação dos neurônios, não da
             * tabela. O reforço de conhecimento não se aplica
             * aqui (os pesos são as sinapses) — as palavras
             * reconstruídas já apareceram no raciocínio. Se o
             * cérebro não gerar nada com conteúdo, cai no "não
             * sei" honesto, SEM consultar a tabela (não há
             * retentativa de tabela aqui). */
            size_t n_steps_cg = 0;
            out->usou_cerebro = 1;
            out->usou_conhecimento = 0;
            out->conhecimento[0] = '\0';
            out->n_reforcadas = 0;
            n_gerados = cg_gerar(eng->cerebro, prompt_ids,
                                 (size_t)n_prompt, CHAT_MAX_TOKENS,
                                 out_ids, steps, CHAT_MAX_STEPS,
                                 &n_steps_cg);
            n_steps = n_steps_cg;
            out->n_passos_cerebro = eng->cerebro->passos;
            out->n_disparos_cerebro = eng->cerebro->disparos;
            out->cerebro_maior_v = eng->cerebro->maior_v;
            out->cerebro_menor_v = eng->cerebro->menor_v;
            out->cerebro_saturados = eng->cerebro->n_saturados;
            n_cortados = (n_gerados > 0)
                             ? gen_cut_sentence_skip(eng->vocab, out_ids,
                                                    (size_t)n_gerados,
                                                    &offset)
                             : 0;
            if (n_gerados <= 0 || n_cortados == 0 ||
                !gen_tem_conteudo(eng->vocab, out_ids + offset,
                                  n_cortados)) {
                snprintf(out->answer, sizeof(out->answer), "%s",
                         CHAT_FALLBACK);
                goto fim;
            }
        } else {
            int boost_ids[GEN_KNOWLEDGE_MAX_WORDS];
            size_t n_boost, n_reforcadas = 0;
            char nomes[256];
            n_boost = coletar_conhecimento(eng, out->cog.concept,
                                           prompt_ids, (size_t)n_prompt,
                                           boost_ids,
                                           GEN_KNOWLEDGE_MAX_WORDS,
                                           nomes, sizeof(nomes));
            out->usou_conhecimento = (n_boost > 0);
            snprintf(out->conhecimento, sizeof(out->conhecimento),
                     "%s", nomes);
            out->n_reforcadas = 0;
            /* As palavras reconstruídas pelo núcleo entram no
             * reforço junto com as do conhecimento: a geração
             * escolhe entre as palavras que o núcleo encontrou
             * ao processar a fala — a melhor palavra, não a
             * mesma palavra da tabela. */
            {
                size_t m;
                for (m = 0; m < n_rec; m++) {
                    if (id_no_conjunto(boost_ids, n_boost, rec_ids[m]))
                        continue;
                    if (n_boost >= GEN_KNOWLEDGE_MAX_WORDS)
                        break;
                    boost_ids[n_boost++] = rec_ids[m];
                }
            }
            /* TÁLAMO: o portão de atenção deixa passar poucos
             * sinais de reforço por vez (conhecimento primeiro,
             * depois reconstrução/hipocampo). */
            out->talamo_limite = ch_talamo_limite(&eng->ch);
            if (n_boost > (size_t)out->talamo_limite)
                n_boost = (size_t)out->talamo_limite;
            n_gerados = gen_generate_top3_knowledge(
                            eng->net, eng->vocab,
                            prompt_ids, (size_t)n_prompt,
                            CHAT_MAX_TOKENS, out_ids,
                            steps, CHAT_MAX_STEPS, &n_steps,
                            boost_ids, n_boost, &n_reforcadas);
            out->n_reforcadas = n_reforcadas;
            n_cortados = (n_gerados > 0)
                             ? gen_cut_sentence_skip(eng->vocab, out_ids,
                                                    (size_t)n_gerados,
                                                    &offset)
                             : 0;
            /* Geração vazia também cai aqui: quando o corte só tem
             * pontuação ("?" sozinho, caso real do 2º "oi" no
             * modelo dim 96 — confiança 1.00, nota 0.60,
             * "rejeitada: vazia"), não há o que dizer. Sem este
             * teste, a hipótese "?" ia para a avaliação, era
             * rejeitada como vazia e virava o "não sei" pronto —
             * mesmo com o modelo sabendo responder. */
            if (n_gerados <= 0 || n_cortados == 0 ||
                !gen_tem_conteudo(eng->vocab, out_ids + offset,
                                  n_cortados)) {
                /* Segunda tentativa: a geração gulosa caiu num beco
                 * sem saída e nem o descarte do marcador salvou.
                 * Em vez do "não sei" pronto, o modelo tenta de novo
                 * com temperatura 1.3 (o sorteio entre as 3
                 * candidatas é determinístico: a semente é o hash do
                 * prompt, então a mesma fala sempre tenta o mesmo
                 * desvio). O reforço de conhecimento vale também
                 * aqui. A retentativa usa a variante que exige
                 * conteúdo no primeiro token: temperatura sozinha
                 * não escapa quando o modelo saturou numa pontuação
                 * ("?" com prob 1.00 depois do treino autônomo de
                 * "??" — o sorteio devolveria o mesmo "?"). Só se a
                 * segunda tentativa também não render nada é que
                 * vale o fallback. É UMA retentativa, sem loop. */
                unsigned int semente = 2166136261u;
                int j;
                n_steps = 0;
                offset = 0;
                n_reforcadas = 0;
                for (j = 0; j < n_prompt; j++) {
                    semente ^= (unsigned int)(prompt_ids[j] + 0x9e3779b9u);
                    semente *= 16777619u;
                }
                n_gerados = gen_generate_top3_temp_knowledge_retry(
                                eng->net, eng->vocab,
                                prompt_ids,
                                (size_t)n_prompt,
                                CHAT_MAX_TOKENS, out_ids,
                                steps, CHAT_MAX_STEPS,
                                &n_steps, 1.3f, semente,
                                boost_ids, n_boost, &n_reforcadas);
                out->n_reforcadas = n_reforcadas;
                n_cortados = (n_gerados > 0)
                                 ? gen_cut_sentence_skip(eng->vocab, out_ids,
                                                        (size_t)n_gerados,
                                                        &offset)
                                 : 0;
                if (n_gerados <= 0 || n_cortados == 0 ||
                    !gen_tem_conteudo(eng->vocab, out_ids + offset,
                                      n_cortados)) {
                    snprintf(out->answer, sizeof(out->answer), "%s",
                             CHAT_FALLBACK);
                    goto fim;
                }
            }
        }
        /* Os passos verbosos cobrem só a frase cortada, a partir
         * do primeiro token aproveitado — o marcador de turno
         * descartado não aparece na tela. */
        if (n_steps > offset + n_cortados)
            n_steps = offset + n_cortados;
        if (n_steps > offset) {
            memcpy(out->steps, steps + offset,
                   (n_steps - offset) * sizeof(GenStep));
            out->n_steps = n_steps - offset;
        } else {
            out->n_steps = 0;
        }
        /* Quantas palavras escolhidas vieram da fileira: a medida
         * de quanto a reconstrução pesou na resposta (a palavra
         * reconstruída competiu com a tabela e ganhou). */
        {
            size_t k;
            out->n_reforcadas_reconstrucao = 0;
            for (k = 0; k < out->n_steps; k++) {
                int id = vocab_id(eng->vocab, out->steps[k].chosen);
                size_t m;
                if (id < 0)
                    continue;
                for (m = 0; m < n_rec; m++) {
                    if (rec_ids[m] == id) {
                        out->n_reforcadas_reconstrucao++;
                        break;
                    }
                }
            }
        }
        {
            char texto[CHAT_ANSWER_MAX];
            if (decodificar_resposta_modo(eng->vocab, out_ids + offset,
                                          n_cortados,
                                          texto, sizeof(texto)) != 0) {
                snprintf(out->answer, sizeof(out->answer), "%s",
                         CHAT_FALLBACK);
                out->n_steps = 0;
                goto fim;
            }
            snprintf(out->answer, sizeof(out->answer), "%s", texto);
        }
    } else {
        /* Sem rede de linguagem não há quem fale: o sinal interno
         * nunca vira resposta pronta. */
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    }

fim:;
    /* Contexto do gate anti-sopa final: fala + memória/
     * histórico — palavra copiada da fala/antecedente não é
     * palavra inventada. */
    char contexto_sopa[8192];
    snprintf(contexto_sopa, sizeof(contexto_sopa), "%s %s", fala,
             out->contexto_ancora);
    /* Gate final do sinal: geração que não verbalizou a conta
     * do modelo, inventou apesar do limite conhecido, ou não
     * ancorou no fato/identidade/memória vira "não sei" — nunca
     * o texto pronto da peça. */
    if (!out->nao_sei && conta_do_modelo &&
        !conta_verbalizada_ok(out->answer, conta_resultado,
                              conta_resto, conta_afirmada,
                              conta_afirmada_errada,
                              conta_a, conta_b, conta_alegado,
                              conta_alegado_decimal,
                              conta_alegado_valor)) {
        out->calculo_rejeitou = 1;
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    } else if (!out->nao_sei && limite_conhecido &&
               !texto_honesto(out->answer)) {
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    } else if (!out->nao_sei && sinal_contexto[0] &&
               !conta_do_modelo && !limite_conhecido &&
               !sinal_ancorado(sinal_contexto, out->answer)) {
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    } else if (!out->nao_sei && !conta_do_modelo &&
               !sinal_contexto[0] &&
               !texto_honesto(out->answer) &&
               resposta_eco_historico(out->answer,
                                      out->contexto_ancora)) {
        /* Eco do histórico persistiu até a 2ª chance: honesto,
         * nunca a transcrição repetida. */
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    } else if (!out->nao_sei && !conta_do_modelo &&
               !sinal_contexto[0] &&
               gate_ancora_conversa_final() &&
               chat_conversa_sem_ancora(fala, out->answer)) {
        /* Âncora de conversa persistiu sem tema da fala em
         * todas as tentativas: honesto, nunca a frase solta. */
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    } else if (!out->nao_sei && !conta_do_modelo &&
               !sinal_contexto[0] &&
               eng->net && eng->net->attn &&
               eng->net->formato_tags &&
               !texto_honesto(out->answer) &&
               chat_resposta_sopa(out->answer, contexto_sopa) >=
                   SOPA_GRAVE) {
        /* Sopa grave persistiu em todas as tentativas (a
         * melhor delas): honesto, nunca a frase quebrada.
         * Só modelo de caracteres com tags: o de palavras tem
         * vocabulário fechado, palavra inventada não existe
         * nele e o léxico do corpus não é o vocabulário dele.
         * Conta e sinal de fato/identidade são isentos aqui —
         * o gate deles é a verbalização/ancoragem acima, e
         * rejeitar identidade ancorada derrubaria a medição
         * sem deixar a conversa mais coerente. */
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    } else if (!out->nao_sei && antecedente_usado &&
               !sinal_contexto[0] && !conta_do_modelo &&
               !texto_honesto(out->answer) &&
               !resposta_tem_entidade_historico(
                   historico_rascunho[0] ? historico_rascunho
                                         : antecedente,
                   historico_rascunho[0] ? "" : fala,
                   out->answer)) {
        /* Gate final de entidade (manter conversa): pergunta
         * elíptica cuja resposta não carrega nenhuma entidade do
         * histórico é invenção sobre outra coisa — vira honesto,
         * nunca o nome inventado. Conta/identidade/fato têm o
         * sinal próprio e não passam por aqui. */
        out->nao_sei = 1;
        snprintf(out->answer, sizeof(out->answer), "%s",
                 CHAT_FALLBACK);
    }
    if (texto_honesto(out->answer))
        out->nao_sei = 1;
    /* Cálculo confere a resposta gerada ANTES de qualquer
     * registro de memória (hipocampo, episódio, emoção): número
     * corrigido é o que fica guardado; NAO_SEI vira admissão
     * honesta e o gate mental rejeita sem segunda chance. */
    conferir_calculo_fim(eng, out);
    /* SISTEMAS DO CÉREBRO HUMANO fecham o turno: os
     * neuromoduladores leem novidade/surpresa da troca, a
     * amígdala marca a saliência, o hipocampo grava o episódio
     * em uma exposição e a homeostase cobra o custo. A força do
     * treino autônomo desta troca sai da saliência (quem chama
     * lê com ch_forca_treino). */
    {
        double novidade, surpresa;
        if (out->conta || out->from_fact)
            novidade = 0.1;
        else if (out->nao_sei)
            novidade = 0.85;
        else if (out->cog.target[0] != '\0' && !out->cog.found)
            novidade = 0.6;
        else
            novidade = 0.3;
        if (out->n_steps > 0) {
            double soma = 0.0;
            size_t i2;
            for (i2 = 0; i2 < out->n_steps; i2++)
                soma += (double)out->steps[i2].prob_chosen;
            surpresa = 1.0 - soma / (double)out->n_steps;
        } else if (out->nao_sei) {
            surpresa = 0.8;
        } else if (out->conta || out->from_fact || out->habito) {
            surpresa = 0.05;
        } else {
            surpresa = 0.6;
        }
        /* Familiaridade: se o hipocampo reconheceu a fala, ela
         * não é novidade — a acetilcolina não satura repetindo
         * "oi" e a rotina treina fraco (anti-deriva). */
        if (out->hip_recuperado)
            novidade *= 0.25;
        out->saliencia = ch_observar_turno(&eng->ch, novidade,
                                           surpresa, 0, 0);
        out->dopamina = eng->ch.mod.dopamina;
        out->acetilcolina = eng->ch.mod.acetilcolina;
        out->noradrenalina = eng->ch.mod.noradrenalina;
        out->serotonina = eng->ch.mod.serotonina;
        if (!out->talamo_limite)
            out->talamo_limite = ch_talamo_limite(&eng->ch);
        /* Peça da opinião fecha o turno: esta fala julga a
         * troca anterior (correção/elogio/validação), declara
         * posição dele sem mover a valência, ou volta a um tema
         * conhecido por vontade própria. Antes de registrar o
         * episódio atual: o anterior ainda é o último. */
        {
            const ChEpisodio *anterior = eng->ch.hip.n > 0
                ? hip_cronologico(&eng->ch, eng->ch.hip.n - 1)
                : NULL;
            pref_sinais_troca(
                &eng->preferencias,
                anterior ? anterior->fala : NULL,
                anterior ? anterior->resposta : NULL,
                fala, auto_eh_correcao(fala),
                emocao_fala_tem_elogio(fala), out->saliencia);
        }
        if (eng->registro_adiado) {
            /* Gate mental ainda vai julgar: episódio fica
             * pendente e só grava na confirmação, com a resposta
             * final — inventado/rejeitado não vira histórico. */
            snprintf(eng->pend_fala, sizeof(eng->pend_fala),
                     "%s", fala);
            snprintf(eng->pend_resposta,
                     sizeof(eng->pend_resposta), "%s",
                     out->answer);
            eng->pend_saliencia = out->saliencia;
            eng->registro_pendente = 1;
        } else
            ch_hip_registrar(&eng->ch, eng->nucleo5, fala,
                             out->answer, out->saliencia);
        ch_homeostase_turno(&eng->ch,
                            out->n_steps > 0
                                ? (double)out->n_steps / 40.0
                                : 0.1);
        out->energia = eng->ch.hom.energia;
        out->precisa_dormir = ch_precisa_dormir(&eng->ch);
        /* Peça das emoções fecha o turno: nomeia o estado com
         * os moduladores já atualizados + resultado da troca e
         * registra no histórico curto (emocao.bin). */
        {
            EmocaoSinais sinais;
            EmocaoAtual atual;
            sinais_do_motor(eng, fala, &sinais);
            sinais.novidade = novidade;
            sinais.surpresa = surpresa;
            sinais.nao_sei = out->nao_sei;
            sinais.sucesso = out->conta || out->from_fact ||
                             out->habito;
            sinais.lembranca = out->hip_recuperado;
            atual = emocao_registrar(&eng->emocao, &sinais);
            snprintf(out->emocao_nome, sizeof(out->emocao_nome),
                     "%s", emocao_nome(atual.nome));
            out->emocao_intensidade = atual.intensidade;
            snprintf(out->emocao_motivo, sizeof(out->emocao_motivo),
                     "%s", atual.motivo);
        }
    }
    /* A resposta vira episódio na memória, para a troca ficar
     * registrada (a pergunta já virou estímulo/episódio no
     * cog_ask). Com registro adiado, quem grava é a confirmação
     * pós-gate, com a resposta final. */
    if (eng->mem && !eng->registro_adiado) {
        char episodio[2048];
        snprintf(episodio, sizeof(episodio), "abr disse: %.2030s",
                 out->answer);
        mem_episode(eng->mem, episodio);
    }
    return 0;
}

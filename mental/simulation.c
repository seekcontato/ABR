/* ABR — Artificial Brain Runtime
 * mental/simulation.c — Simulação do ambiente mental (PLANO.md §9,
 * etapa 11)
 *
 * A simulação testa as respostas candidatas antes de responder
 * (ver simulation.h e MODELO.md §18):
 *
 *   - `ment_ask`: fato da base (sempre aceito — veio da base) e
 *     frase do modelo (avaliada por regras). A melhor aceita vira
 *     a resposta; se nenhuma passa, fica o "não sei" honesto do
 *     motor cognitivo, com o motivo da rejeição.
 *   - `ment_reply`: o mesmo para a conversa gerativa — a resposta
 *     gerada é avaliada (regra leve para conversa livre, estrita
 *     quando afirma algo sobre um conceito conhecido) e, se for
 *     rejeitada, vira "não sei responder isso, Senhor.".
 *
 * O encadeamento (`ment_infer_chain`) é R1 sobre as ligações
 * derivadas de R2/R3/R4: uma ligação que só existe por inferência
 * (ex.: Terra–Marte, porque Marte relaciona a Terra) vira premissa
 * para outra inferência (Marte tem poeira -> "Terra se relaciona
 * com poeira (por meio de Marte)"). Ligações diretas não geram
 * nível 2 — R1 já as cobre no nível 1. O nível 2 para por
 * construção: as ligações dele apontam para propriedades, que não
 * têm propriedades.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "simulation.h"
#include "cognition/reasoning.h"
#include "language/generation.h"
#include "language/tokenizer.h"

/* ---------------- dobra (minúsculas) ---------------- */

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2). */
static char *lower_dup(const char *s)
{
    size_t i, len;
    char *out;
    if (!s)
        return NULL;
    len = strlen(s);
    out = (char *)malloc(len + 1);
    if (!out)
        return NULL;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 'A' && c <= 'Z') {
            out[i] = (char)(c + ('a' - 'A'));
        } else if (c == 0xC3 && i + 1 < len) {
            unsigned char c2 = (unsigned char)s[i + 1];
            if (c2 >= 0x80 && c2 <= 0x9E && c2 != 0x97) {
                out[i] = (char)c;
                out[i + 1] = (char)(c2 + 0x20);
                i++;
            } else {
                out[i] = (char)c;
            }
        } else {
            out[i] = (char)c;
        }
    }
    out[len] = '\0';
    return out;
}

/* 1 se `a` e `b` são iguais sem diferenciar maiúsculas/minúsculas
 * e acentos. */
static int folded_equal(const char *a, const char *b)
{
    char *la, *lb;
    int eq;
    if (!a || !b)
        return 0;
    la = lower_dup(a);
    lb = lower_dup(b);
    if (!la || !lb) {
        free(la);
        free(lb);
        return 0;
    }
    eq = strcmp(la, lb) == 0;
    free(la);
    free(lb);
    return eq;
}

/* 1 se o conceito tem a propriedade (sem diferenciar
 * maiúsculas/minúsculas e acentos). */
static int has_property(const Concept *c, const char *prop)
{
    size_t i;
    if (!c || !prop)
        return 0;
    for (i = 0; i < c->n_properties; i++) {
        if (folded_equal(c->properties[i], prop))
            return 1;
    }
    return 0;
}

/* 1 se o conceito tem a relação (sem diferenciar maiúsculas/
 * minúsculas e acentos). */
static int has_relation(const Concept *c, const char *name)
{
    size_t i;
    if (!c || !name)
        return 0;
    for (i = 0; i < c->n_relations; i++) {
        if (folded_equal(c->relations[i], name))
            return 1;
    }
    return 0;
}

/* 1 se o nome já está na lista (sem diferenciar maiúsculas/
 * minúsculas e acentos). */
static int link_known(char names[][128], size_t n, const char *name)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (folded_equal(names[i], name))
            return 1;
    }
    return 0;
}

/* ---------------- encadeamento ---------------- */

size_t ment_infer_chain(const KnowledgeBase *kb, const Concept *c,
                        MentInference *out, size_t max_out)
{
    CogThought level1[16];
    char links[16][128];
    size_t n = 0, n_links = 0, i, j, k;
    if (!kb || !c || !out || max_out == 0)
        return 0;

    /* Nível 1: as regras diretas (R1–R5). */
    {
        size_t m = cog_infer(kb, c, level1, 16);
        for (i = 0; i < m && n < max_out; i++) {
            out[n].thought = level1[i];
            out[n].level = 1;
            n++;
        }
    }

    /* Ligações derivadas de R2/R3/R4 (o outro conceito de cada
     * uma): reversas, mesma categoria e propriedade comum. */
    {
        const Concept *rel[16];
        size_t n_rel = kb_related_to(kb, c->name, rel, 16);
        for (i = 0; i < n_rel && n_links < 16; i++) {
            if (folded_equal(rel[i]->name, c->name))
                continue;
            if (link_known(links, n_links, rel[i]->name))
                continue;
            snprintf(links[n_links], sizeof(links[n_links]), "%s",
                     rel[i]->name);
            n_links++;
        }
    }
    for (i = 0; i < kb->n_concepts && n_links < 16; i++) {
        const Concept *b = &kb->concepts[i];
        if (b == c)
            continue;
        /* R2: mesma categoria. */
        if (c->category && b->category &&
            folded_equal(b->category, c->category) &&
            !link_known(links, n_links, b->name)) {
            snprintf(links[n_links], sizeof(links[n_links]), "%s",
                     b->name);
            n_links++;
            continue;
        }
        /* R4: propriedade comum. */
        for (k = 0; k < b->n_properties; k++) {
            if (has_property(c, b->properties[k]) &&
                !link_known(links, n_links, b->name)) {
                snprintf(links[n_links], sizeof(links[n_links]), "%s",
                         b->name);
                n_links++;
                break;
            }
        }
    }

    /* Nível 2: R1 sobre as ligações derivadas. Ligação que já é
     * relação direta do conceito não gera nível 2 (R1 já a cobre
     * no nível 1). A confiança é menor que a de R1 (0.5): é um
     * palpite construído sobre outro palpite. */
    for (i = 0; i < n_links && n < max_out; i++) {
        const Concept *b = kb_find((KnowledgeBase *)kb, links[i]);
        if (!b || has_relation(c, b->name))
            continue;
        for (j = 0; j < b->n_properties && n < max_out; j++) {
            int duplicado = 0;
            size_t t;
            if (has_property(c, b->properties[j]))
                continue;
            for (t = 0; t < n; t++) {
                char esperado[512];
                snprintf(esperado, sizeof(esperado),
                         "%s se relaciona com %s (por meio de %s)",
                         c->name, b->properties[j], b->name);
                if (strcmp(out[t].thought.text, esperado) == 0)
                    duplicado = 1;
            }
            if (duplicado)
                continue;
            out[n].thought.kind = COG_PENS_INFERENCIA;
            out[n].thought.confidence = 0.4;
            snprintf(out[n].thought.text, sizeof(out[n].thought.text),
                     "%s se relaciona com %s (por meio de %s) — encadeado",
                     c->name, b->properties[j], b->name);
            out[n].level = 2;
            n++;
        }
    }
    return n;
}

/* ---------------- frase do modelo ---------------- */

int ment_model_phrase(const AutoregressiveNet *net, Vocabulary *vocab,
                      const char *contexto, char *out, size_t out_size,
                      double *avg_prob)
{
    int *prompt_ids = NULL, *out_ids = NULL;
    GenStep steps[MENT_PHRASE_TOKENS];
    size_t n_steps = 0, cap, n_cut, i;
    int n_prompt, n_gerados, rc = 0;
    double soma = 0.0;

    if (!net || !vocab || !contexto || !*contexto || !out ||
        out_size == 0)
        return 0;
    out[0] = '\0';
    cap = strlen(contexto) + 1;
    prompt_ids = (int *)malloc(cap * sizeof(int));
    out_ids = (int *)malloc(MENT_PHRASE_TOKENS * sizeof(int));
    if (!prompt_ids || !out_ids)
        goto fim;
    n_prompt = vocab_is_fixed(vocab)
                   ? tokenizer_encode_char(contexto, prompt_ids, cap)
                   : gen_encode_prompt(vocab, contexto, prompt_ids, cap);
    if (n_prompt <= 0)
        goto fim;
    n_gerados = gen_generate_top3(net, vocab, prompt_ids,
                                  (size_t)n_prompt, MENT_PHRASE_TOKENS,
                                  out_ids, steps, MENT_PHRASE_TOKENS,
                                  &n_steps);
    if (n_gerados <= 0)
        goto fim;
    {
        /* Mesmo descarte de marcador de turno do chat: a frase
         * pode começar com "abr :" e ainda ter conteúdo. */
        size_t offset = 0;
        n_cut = gen_cut_sentence_skip(vocab, out_ids,
                                      (size_t)n_gerados, &offset);
        if (n_cut == 0)
            goto fim;
        if ((vocab_is_fixed(vocab)
                 ? tokenizer_decode_char(vocab, out_ids + offset, n_cut,
                                         out, out_size)
                 : tokenizer_decode(vocab, out_ids + offset, n_cut, out,
                                    out_size)) != 0)
            goto fim;
        if (n_steps > offset + n_cut)
            n_steps = offset + n_cut;
        for (i = offset; i < n_steps; i++)
            soma += (double)steps[i].prob_chosen;
        if (avg_prob)
            *avg_prob = n_steps > offset
                            ? soma / (double)(n_steps - offset)
                            : 0.0;
    }
    rc = 1;
fim:
    free(prompt_ids);
    free(out_ids);
    return rc;
}

/* ---------------- utilitários da simulação ---------------- */

/* Acrescenta um pensamento à resposta (sem passar do limite). */
static void add_ment_thought(CogAnswer *ans, CogThoughtKind kind,
                             double confidence, const char *fmt, ...)
{
    va_list ap;
    CogThought *t;
    if (!ans || ans->n_thoughts >= COG_MAX_THOUGHTS)
        return;
    t = &ans->thoughts[ans->n_thoughts];
    t->kind = kind;
    t->confidence = confidence;
    va_start(ap, fmt);
    vsnprintf(t->text, sizeof(t->text), fmt, ap);
    va_end(ap);
    ans->n_thoughts++;
}

/* Acrescenta os pensamentos do nível 2 (encadeados) à resposta do
 * motor cognitivo. */
static void append_chain_thoughts(CogEngine *eng, CogAnswer *cog)
{
    MentInference chain[MENT_MAX_INF];
    size_t n_chain, i;
    if (!eng || !eng->kb || !cog || !cog->concept)
        return;
    n_chain = ment_infer_chain(eng->kb, cog->concept, chain,
                               MENT_MAX_INF);
    for (i = 0; i < n_chain; i++) {
        if (chain[i].level == 2) {
            add_ment_thought(cog, COG_PENS_INFERENCIA,
                             chain[i].thought.confidence, "%s",
                             chain[i].thought.text);
        }
    }
}

/* Escolhe a melhor hipótese aceita (maior nota; empate fica com a
 * primeira — o fato). Devolve o índice ou -1. Conta as rejeitadas
 * em `n_rejected`. */
/* GÂNGLIOS DA BASE: seleção competitiva — a nota de cada
 * hipótese soma o valor aprendido por erro de previsão para
 * (fala, resposta). Resposta que já deu certo compete com
 * vantagem; a que foi corrigida, com desvantagem. */
static void ganglios_ajustar(CogEngine *eng, const char *fala,
                             MentResult *res)
{
    size_t i;
    for (i = 0; i < res->n_hyps; i++) {
        MentHypothesis *h = &res->hyps[i];
        double v = ch_gan_valor(&eng->ch, fala, h->text);
        if (v != 0.0)
            h->eval.score += 0.15 * v;
    }
}

static int choose_best(MentResult *res, int *n_rejected)
{
    size_t i;
    int best = -1;
    double best_score = -1.0;
    *n_rejected = 0;
    for (i = 0; i < res->n_hyps; i++) {
        if (res->hyps[i].eval.accepted) {
            if (res->hyps[i].eval.score > best_score) {
                best_score = res->hyps[i].eval.score;
                best = (int)i;
            }
        } else {
            (*n_rejected)++;
        }
    }
    return best;
}

/* Junta os motivos das hipóteses rejeitadas em `dst`. */
static void join_rejected_motives(MentResult *res, char *dst,
                                  size_t dst_size)
{
    size_t i, pos = 0;
    dst[0] = '\0';
    for (i = 0; i < res->n_hyps; i++) {
        const MentHypothesis *h = &res->hyps[i];
        size_t len;
        char pedaco[640];
        if (h->eval.accepted)
            continue;
        snprintf(pedaco, sizeof(pedaco), "%s: %s; ",
                 ment_hyp_kind_name(h->kind), h->eval.motivo);
        len = strlen(pedaco);
        if (pos + len + 1 > dst_size)
            break;
        memcpy(dst + pos, pedaco, len);
        pos += len;
    }
    dst[pos] = '\0';
    /* Tira o "; " do fim. */
    if (pos >= 2 && dst[pos - 2] == ';')
        dst[pos - 2] = '\0';
}

/* ---------------- ment_ask ---------------- */

int ment_ask(CogEngine *eng, const char *question, CogAnswer *cog,
             MentResult *res)
{
    int n_rejected = 0, accepted_any = 0, used_inference = 0;
    int best;
    if (!eng || !eng->kb || !question || !cog || !res)
        return -1;
    memset(res, 0, sizeof(*res));
    res->chosen = -1;
    if (cog_ask(eng, question, cog) != 0)
        return -1;

    /* Conta calculada pela regra: não há hipótese para testar —
     * o cálculo é a resposta, com confiança 1.0 (MODELO.md
     * §19.3). */
    if (cog->conta) {
        snprintf(res->answer, sizeof(res->answer), "%s", cog->answer);
        res->confidence = cog->confidence;
        res->chosen = -1;
        res->rejeitou_tudo = 0;
        res->state = MENT_CALMO;
        snprintf(res->motivo, sizeof(res->motivo),
                 "conta calculada pela regra");
        return 0;
    }

    /* Identidade/autobiografia: resposta pronta do motor (dado
     * formalizado / contagem do hipocampo), sem hipótese para
     * testar — como a conta. */
    if (cog->identidade || cog->bio) {
        snprintf(res->answer, sizeof(res->answer), "%s", cog->answer);
        res->confidence = cog->confidence;
        res->chosen = -1;
        res->rejeitou_tudo = 0;
        res->state = MENT_CALMO;
        snprintf(res->motivo, sizeof(res->motivo), "%s",
                 cog->identidade ? "identidade formalizada"
                                 : "memória autobiográfica (hipocampo)");
        return 0;
    }

    /* O encadeamento acontece antes da resposta: os pensamentos
     * do nível 2 entram na lista do motor. */
    append_chain_thoughts(eng, cog);

    /* Hipótese 1: a resposta com fatos da base. */
    if (cog->found && res->n_hyps < MENT_MAX_HIP) {
        MentHypothesis *h = &res->hyps[res->n_hyps++];
        h->kind = MENT_HIP_FATO;
        h->level = 0;
        snprintf(h->text, sizeof(h->text), "%s", cog->answer);
        h->confidence = cog->confidence;
        snprintf(h->origem, sizeof(h->origem), "fato da base");
        ment_eval_hypothesis(eng->kb, cog->concept, cog->target,
                             h->text, h->confidence, h->kind, &h->eval);
    }

    /* Hipótese 2: a frase do modelo — a partir da definição do
     * conceito, ou da pergunta quando não há conceito. */
    if (eng->net && eng->vocab && res->n_hyps < MENT_MAX_HIP) {
        const char *contexto = NULL;
        char frase[MENT_TEXT_MAX];
        double avg = 0.0;
        if (cog->concept && cog->concept->definition)
            contexto = cog->concept->definition;
        else if (cog->target[0])
            contexto = question;
        if (contexto &&
            ment_model_phrase(eng->net, eng->vocab, contexto,
                              frase, sizeof(frase), &avg)) {
            MentHypothesis *h = &res->hyps[res->n_hyps++];
            h->kind = MENT_HIP_MODELO;
            h->level = 0;
            snprintf(h->text, sizeof(h->text), "%s", frase);
            h->confidence = avg;
            snprintf(h->origem, sizeof(h->origem), "modelo");
            add_ment_thought(cog, COG_PENS_MODELO, avg,
                             "o modelo sugere a frase '%s' (prob. média %.2f).",
                             frase, avg);
            ment_eval_hypothesis(eng->kb, cog->concept, cog->target,
                                 h->text, h->confidence, h->kind,
                                 &h->eval);
        }
    }

    ganglios_ajustar(eng, question, res);
    best = choose_best(res, &n_rejected);
    res->n_rejected = n_rejected;
    if (best >= 0) {
        accepted_any = 1;
        res->chosen = best;
        snprintf(res->answer, sizeof(res->answer), "%s",
                 res->hyps[best].text);
        res->confidence = res->hyps[best].confidence;
        res->rejeitou_tudo = 0;
        ch_gan_atualizar(&eng->ch, question, res->answer, 1.0);
        if (res->hyps[best].kind == MENT_HIP_INFERENCIA)
            used_inference = 1;
        if (strstr(res->answer, "Possível inferência") != NULL)
            used_inference = 1;
    } else {
        /* Nenhuma passou: a resposta é o "não sei" honesto do
         * motor, com o motivo da rejeição. */
        res->chosen = -1;
        snprintf(res->answer, sizeof(res->answer), "%s", cog->answer);
        res->confidence = cog->confidence;
        res->rejeitou_tudo = (res->n_hyps > 0) ? 1 : 0;
        if (res->n_hyps > 0)
            join_rejected_motives(res, res->motivo, sizeof(res->motivo));
        else
            snprintf(res->motivo, sizeof(res->motivo),
                     "nenhuma hipótese para testar");
    }
    res->state = ment_state_for(res->confidence, n_rejected,
                                used_inference, accepted_any);
    return 0;
}

/* ---------------- ment_reply ---------------- */

/* 1 se alguma palavra de conteúdo da fala (4+ bytes, fora do
 * enchimento) aparece como palavra inteira na resposta — a
 * ancoragem que autoriza a segunda chance com confiança baixa. */
static int resposta_ancorada(const char *fala, const char *resposta)
{
    static const char *const enchimento[] = {
        "para", "como", "qual", "quem", "onde", "quando", "porque",
        "você", "voce", "isso", "esse", "essa", "este", "esta",
        "sobre", "então", "entao", NULL
    };
    char *f = lower_dup(fala);
    char *r = lower_dup(resposta);
    char *tok, *p_tok;
    int ancorada = 0;
    if (!f || !r) {
        free(f);
        free(r);
        return 0;
    }
    p_tok = f;
    while (*p_tok && !ancorada) {
        while (*p_tok == ' ' || *p_tok == '\t' || *p_tok == '?' ||
               *p_tok == '.' || *p_tok == ',' || *p_tok == '!' ||
               *p_tok == ';' || *p_tok == ':')
            p_tok++;
        if (!*p_tok)
            break;
        tok = p_tok;
        while (*p_tok && *p_tok != ' ' && *p_tok != '\t' &&
               *p_tok != '?' && *p_tok != '.' && *p_tok != ',' &&
               *p_tok != '!' && *p_tok != ';' && *p_tok != ':')
            p_tok++;
        if (*p_tok)
            *p_tok++ = '\0';
        size_t i, tl = strlen(tok);
        const char *p;
        int pula = 0;
        if (tl < 4)
            continue;
        for (i = 0; enchimento[i]; i++)
            if (strcmp(tok, enchimento[i]) == 0)
                pula = 1;
        if (pula)
            continue;
        p = r;
        while ((p = strstr(p, tok)) != NULL) {
            unsigned char antes = p == r ? ' ' : (unsigned char)p[-1];
            unsigned char depois = (unsigned char)p[tl];
            int antes_palavra = (antes >= 'a' && antes <= 'z') ||
                                antes >= 0x80;
            int depois_palavra = (depois >= 'a' && depois <= 'z') ||
                                 depois >= 0x80;
            if (!antes_palavra && !depois_palavra) {
                ancorada = 1;
                break;
            }
            p++;
        }
    }
    free(f);
    free(r);
    return ancorada;
}

/* 1 se a fala é pergunta factual (pede um fato do mundo, não
 * conversa): tem marca interrogativa de fato e não é sobre o
 * próprio ABR ("como você está?" é conversa, não fato). */
static int pergunta_factual(const char *fala)
{
    static const char *const marcas[] = {
        "o que é", "o que e", "o que significa", "o que quer dizer",
        "quem é", "quem e ",
        "qual é", "qual e", "qual foi", "quem foi", "quem ganhou",
        "quem pintou", "quem inventou", "onde fica", "onde está",
        "quando foi", "em que ano", "por que", "porque o",
        "como funciona", "como se forma", "como as", "como os",
        "pra que serve", "para que serve", "quantos", "quantas",
        "quanto custa", "de onde vem", "o que faz", "o que sai",
        "me explica", "me ensina sobre", NULL
    };
    char *f = lower_dup(fala);
    size_t i;
    int factual = 0;
    if (!f)
        return 0;
    if (strstr(f, "você") || strstr(f, "voce") || strstr(f, " vc"))
        factual = 0;
    else {
        for (i = 0; marcas[i]; i++) {
            if (strstr(f, marcas[i])) {
                factual = 1;
                break;
            }
        }
    }
    free(f);
    return factual;
}

/* 1 se a resposta já é uma recusa honesta ("não sei..."): o gate
 * de ancoragem não deve punir quem admitiu o limite. */
static int resposta_honesta(const char *resposta)
{
    char *r = lower_dup(resposta);
    int honesta = 0;
    if (!r)
        return 0;
    honesta = strstr(r, "não sei") || strstr(r, "nao sei") ||
              strstr(r, "não conheço") || strstr(r, "nao conheco") ||
              strstr(r, "não entendi") || strstr(r, "pode reformular");
    free(r);
    return honesta;
}

int ment_reply(CogEngine *eng, const char *fala, ChatReply *chat,
               MentResult *res)
{
    int n_rejected = 0, accepted_any = 0, used_inference = 0;
    int best;
    if (!eng || !eng->kb || !fala || !chat || !res)
        return -1;
    memset(res, 0, sizeof(*res));
    res->chosen = -1;
    if (chat_reply(eng, fala, chat) != 0)
        return -1;

    append_chain_thoughts(eng, &chat->cog);

    /* Cálculo disse NAO_SEI sobre a resposta gerada (chat_reply
     * já trocou o texto pela admissão honesta, antes de gravar
     * memória): rejeição direta, SEM segunda chance — confiança
     * baixa com ancoragem não salva conta que a peça não pôde
     * conferir. */
    if (chat->calculo_rejeitou) {
        snprintf(res->answer, sizeof(res->answer), "%s",
                 chat->answer);
        res->confidence = 0.0;
        res->chosen = -1;
        res->n_rejected = 1;
        res->rejeitou_tudo = 1;
        res->state = MENT_CONFUSO;
        snprintf(res->motivo, sizeof(res->motivo),
                 "rejeitada pelo cálculo (não sei conferir): %.400s",
                 chat->calculo_explicacao);
        ch_gan_atualizar(&eng->ch, fala, chat->answer, -0.8);
        return 0;
    }

    /* Conta calculada pela regra: não há hipótese para testar —
     * o cálculo é a resposta, com confiança 1.0 (MODELO.md
     * §19.3). */
    if (chat->conta) {
        snprintf(res->answer, sizeof(res->answer), "%s", chat->answer);
        res->confidence = chat->cog.confidence;
        res->chosen = -1;
        res->rejeitou_tudo = 0;
        res->state = MENT_CALMO;
        snprintf(res->motivo, sizeof(res->motivo),
                 "conta calculada pela regra");
        return 0;
    }

    /* Identidade/autobiografia: resposta pronta do motor, sem
     * hipótese para testar — como a conta. */
    if (chat->from_identity || chat->bio) {
        snprintf(res->answer, sizeof(res->answer), "%s", chat->answer);
        res->confidence = chat->cog.confidence;
        res->chosen = -1;
        res->rejeitou_tudo = 0;
        res->state = MENT_CALMO;
        snprintf(res->motivo, sizeof(res->motivo), "%s",
                 chat->from_identity ? "identidade formalizada"
                                     : "memória autobiográfica (hipocampo)");
        return 0;
    }

    /* "Não sei" do chat: não há hipótese para testar — a resposta
     * honesta já é a final. */
    if (chat->nao_sei) {
        snprintf(res->answer, sizeof(res->answer), "%s", chat->answer);
        res->confidence = 0.0;
        res->state = MENT_CONFUSO;
        snprintf(res->motivo, sizeof(res->motivo),
                 "não há conceito nem geração para testar");
        return 0;
    }

    /* Hábito dos gânglios da base: resposta aprendida por
     * recompensa, já validada nas vezes anteriores — aceita com
     * a confiança do valor aprendido, sem passar pela avaliação
     * de geração (não houve geração). */
    if (chat->habito) {
        MentHypothesis *h = &res->hyps[res->n_hyps++];
        h->kind = MENT_HIP_MODELO;
        h->level = 0;
        snprintf(h->origem, sizeof(h->origem),
                 "gânglios da base (hábito)");
        snprintf(h->text, sizeof(h->text), "%s", chat->answer);
        h->confidence = 0.9;
        h->eval.accepted = 1;
        h->eval.score = 0.9;
        h->eval.nao_vazio = 1;
        h->eval.sem_contradicao = 1;
        h->eval.usa_fatos = 1;
        h->eval.confianca_ok = 1;
        snprintf(h->eval.motivo, sizeof(h->eval.motivo),
                 "aceita: hábito aprendido por recompensa");
        res->chosen = 0;
        snprintf(res->answer, sizeof(res->answer), "%s", chat->answer);
        res->confidence = 0.9;
        res->rejeitou_tudo = 0;
        res->state = MENT_CALMO;
        snprintf(res->motivo, sizeof(res->motivo),
                 "hábito dos gânglios da base");
        ch_gan_atualizar(&eng->ch, fala, res->answer, 0.3);
        return 0;
    }

    /* Hipótese: a resposta do chat (fato da base ou texto gerado
     * pela rede). Sem modelo não há geração para testar: a
     * resposta honesta do motor é a final. */
    if (chat->from_fact) {
        MentHypothesis *h = &res->hyps[res->n_hyps++];
        h->kind = MENT_HIP_FATO;
        h->level = 0;
        snprintf(h->origem, sizeof(h->origem), "fato da base");
        snprintf(h->text, sizeof(h->text), "%s", chat->answer);
        h->confidence = chat->cog.confidence;
        ment_eval_hypothesis(eng->kb, chat->cog.concept,
                             chat->cog.target,
                             h->text, h->confidence, h->kind, &h->eval);
    } else if (eng->net && eng->vocab) {
        MentHypothesis *h = &res->hyps[res->n_hyps++];
        double conf = 0.0;
        size_t i;
        h->kind = MENT_HIP_MODELO;
        h->level = 0;
        snprintf(h->origem, sizeof(h->origem), "modelo (conversa)");
        /* Confiança da geração: a probabilidade média das palavras
         * escolhidas. */
        if (chat->n_steps > 0) {
            double soma = 0.0;
            for (i = 0; i < chat->n_steps; i++)
                soma += (double)chat->steps[i].prob_chosen;
            conf = soma / (double)chat->n_steps;
        }
        snprintf(h->text, sizeof(h->text), "%s", chat->answer);
        h->confidence = conf;
        /* Conversa livre: sem alvo perguntado — a avaliação usa a
         * regra leve quando a resposta não afirma nada sobre um
         * conceito conhecido, e a estrita quando afirma. */
        ment_eval_hypothesis(eng->kb, NULL, NULL,
                             h->text, h->confidence, h->kind, &h->eval);
        /* Gate de ancoragem factual (lobo temporal T2, 2026-12-14):
         * pergunta que pede um fato não é conversa livre. Resposta
         * gerada que não repete nenhuma palavra de conteúdo da
         * pergunta — e não é recusa honesta — é invenção fluente
         * sobre outra coisa: rejeita, e o caminho vira o "não
         * entendi / pode reformular" honesto. Fato da base, conta,
         * identidade e conversa não passam por aqui. */
        if (pergunta_factual(fala) && !resposta_honesta(h->text) &&
            !resposta_ancorada(fala, h->text)) {
            h->eval.accepted = 0;
            h->eval.usa_fatos = 0;
            snprintf(h->eval.motivo, sizeof(h->eval.motivo),
                     "rejeitada: pergunta factual sem ancoragem na resposta (invenção fluente)");
        }
        /* Gate do atrator de histórico (telefone v6, 2026-12-14):
         * resposta com a frase do gato dormindo sem gato/janela
         * na fala é o episódio vazando para assunto novo —
         * rejeita e vira honesto, mesmo em conversa livre. A
         * retentativa já aconteceu na geração (conversa.c). */
        {
            char *r = lower_dup(h->text);
            char *f = lower_dup(fala);
            if (r && f &&
                (strstr(r, "dormindo na janela") ||
                 strstr(r, "deve estar bem, senhor, dormindo")) &&
                !strstr(f, "gato") && !strstr(f, "janela") &&
                !resposta_honesta(h->text)) {
                h->eval.accepted = 0;
                h->eval.usa_fatos = 0;
                snprintf(h->eval.motivo, sizeof(h->eval.motivo),
                         "rejeitada: atrator de histórico sem âncora na fala (entidade inventada)");
            }
            free(r);
            free(f);
        }
        /* Trava de polaridade da opinião (peça 7): hipótese cuja
         * polaridade contradiz a posição aprendida — ou inventa
         * gosto sem experiência — é rejeitada; a retentativa já
         * aconteceu na geração (conversa.c). */
        if (chat->usou_opiniao) {
            int pol = pref_polaridade_texto(h->text);
            int contradiz =
                (chat->opiniao_posicao == PREF_SEM_OPINIAO &&
                 !pref_texto_sem_opiniao(h->text)) ||
                (chat->opiniao_posicao == PREF_GOSTO && pol != 1) ||
                (chat->opiniao_posicao == PREF_NAO_GOSTO &&
                 pol != -1) ||
                (chat->opiniao_posicao == PREF_NEUTRO && pol != 0) ||
                (chat->opiniao_posicao != PREF_SEM_OPINIAO &&
                 pref_texto_sem_opiniao(h->text));
            if (contradiz) {
                h->eval.accepted = 0;
                h->eval.usa_fatos = 0;
                snprintf(h->eval.motivo, sizeof(h->eval.motivo),
                         "rejeitada: polaridade contradiz a preferência aprendida (opinião sem âncora)");
            }
        }
    } else {
        snprintf(res->answer, sizeof(res->answer), "%s", chat->answer);
        res->confidence = chat->cog.confidence;
        res->state = MENT_CONFUSO;
        snprintf(res->motivo, sizeof(res->motivo),
                 "sem modelo para gerar");
        return 0;
    }

    ganglios_ajustar(eng, fala, res);
    best = choose_best(res, &n_rejected);
    res->n_rejected = n_rejected;
    if (best >= 0) {
        accepted_any = 1;
        res->chosen = best;
        snprintf(res->answer, sizeof(res->answer), "%s",
                 res->hyps[best].text);
        res->confidence = res->hyps[best].confidence;
        res->rejeitou_tudo = 0;
        /* Recompensa provisória: aceita na simulação. A correção
         * do Sergio no turno seguinte derruba o valor (main). */
        ch_gan_atualizar(&eng->ch, fala, res->answer,
                         1.0);
        if (strstr(res->answer, "Possível inferência") != NULL)
            used_inference = 1;
    } else {
        /* Segunda chance: a geração existe (chat->n_steps > 0) e
         * a única razão da rejeição é a confiança baixa — sem
         * contradição com a base, sem vazio, e usando fatos
         * quando há conceito em jogo. Nesse caso o modelo aceita
         * a melhor hipótese disponível com a confiança REAL dela
         * (a tela mostra o ✓ com o número baixo, sem enfeite).
         * Contradição e vazio continuam rejeitados de ponta a
         * ponta, e sem geração não há o que aceitar: o "não sei"
         * pronto só vale quando não há nada gerado. */
        int segundo = -1;
        double melhor_nota = -1.0;
        size_t i;
        for (i = 0; i < res->n_hyps; i++) {
            MentHypothesis *h = &res->hyps[i];
            if (h->kind != MENT_HIP_MODELO || chat->n_steps == 0 ||
                chat->calculo_rejeitou)
                continue; /* cálculo NAO_SEI: sem segunda chance */
            if (!h->eval.nao_vazio || !h->eval.sem_contradicao ||
                !h->eval.usa_fatos || h->eval.confianca_ok)
                continue;
            /* Gate de ancoragem (bug de 2026-12-13: segunda chance
             * aceitava confiança 0,28): sem ancoragem na fala e
             * com confiança abaixo do piso, não aceita — melhor o
             * honesto "não entendi" do que alucinar. Ancoragem =
             * palavra de conteúdo da fala aparece na resposta. */
            if (h->confidence < MENT_SEGUNDA_CHANCE_MIN &&
                !resposta_ancorada(fala, h->text))
                continue;
            if (h->eval.score > melhor_nota) {
                melhor_nota = h->eval.score;
                segundo = (int)i;
            }
        }
        if (segundo >= 0) {
            MentHypothesis *h = &res->hyps[segundo];
            h->eval.accepted = 1;
            snprintf(h->eval.motivo, sizeof(h->eval.motivo),
                     "aceita (segunda chance): confiança %.2f abaixo do mínimo, mas é a melhor geração disponível (nota %.2f)",
                     h->confidence, h->eval.score);
            res->chosen = segundo;
            snprintf(res->answer, sizeof(res->answer), "%s", h->text);
            res->confidence = h->confidence;
            res->rejeitou_tudo = 0;
            res->n_rejected = n_rejected - 1;
            snprintf(res->motivo, sizeof(res->motivo),
                     "segunda chance: aceita com confiança baixa");
            ch_gan_atualizar(&eng->ch, fala, res->answer, 0.2);
            res->state = ment_state_for(res->confidence,
                                        res->n_rejected,
                                        used_inference, 1);
            return 0;
        }
        /* A geração foi rejeitada: responde o "não sei" em vez de
         * dizer algo que não passou na avaliação. */
        res->chosen = -1;
        /* Rejeição = erro de previsão: valor cai, dopamina e
         * noradrenalina sobem (o turno fica marcado). */
        ch_gan_atualizar(&eng->ch, fala, chat->answer, -0.8);
        ch_observar_turno(&eng->ch, 0.3, 0.8, 0, 1);
        /* Rejeição na simulação é sinal de preferência (-0,3). */
        pref_sinal_rejeicao(&eng->preferencias, fala, chat->answer);
        snprintf(res->answer, sizeof(res->answer), "%s",
                 chat->n_steps > 0
                     ? "Não entendi, Senhor. Pode reformular?"
                     : CHAT_FALLBACK);
        res->confidence = 0.0;
        res->rejeitou_tudo = 1;
        join_rejected_motives(res, res->motivo, sizeof(res->motivo));
        /* A rejeição fica registrada na memória: o episódio "abr
         * disse" já foi gravado pelo chat_reply com o texto
         * gerado — este segundo episódio deixa claro que a
         * resposta não foi dita. */
        if (eng->mem) {
            char episodio[2048];
            snprintf(episodio, sizeof(episodio),
                     "abr rejeitou a resposta gerada: %.1900s",
                     res->motivo);
            mem_episode(eng->mem, episodio);
        }
    }
    res->state = ment_state_for(res->confidence, n_rejected,
                                used_inference, accepted_any);
    return 0;
}

/* ABR — cognition/emocao.c: peça das emoções nomeadas.
 * Ver emocao.h. O mapa é regra transparente sobre números
 * reais; nenhum nome é sorteado e nenhum estado é fingido. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cognition/emocao.h"

static const char *const NOMES[EMO_N] = {
    "admiração", "adoração", "alívio", "anseio", "ansiedade",
    "apreciação estética", "arrebatamento", "calma", "confusão",
    "constrangimento", "desejo", "desejo sexual", "alegria",
    "dor empática", "espanto", "estranhamento", "excitação",
    "horror", "interesse", "inveja", "medo", "nojo", "nostalgia",
    "raiva", "romance", "satisfação", "surpresa", "tédio",
    "tristeza"
};

/* Valência de cada nome [-1,1]: sinal funcional do estado,
 * não julgamento moral. Positivo/negativo do Dicio é categoria
 * da fonte; aqui a valência é do sistema (aproximar/afastar). */
static const double VALENCIA[EMO_N] = {
    0.7, 0.8, 0.6, -0.2, -0.6,
    0.6, 0.8, 0.5, -0.5, -0.5,
    0.3, 0.4, 0.8, -0.4, 0.1,
    -0.2, 0.6, -0.9, 0.5, -0.6,
    -0.8, -0.7, 0.2, -0.8, 0.7,
    0.7, 0.1, -0.4, -0.7
};

static double clamp01(double x)
{
    if (x < 0.0) return 0.0;
    if (x > 1.0) return 1.0;
    return x;
}

void emocao_init(EmocaoEstado *e)
{
    if (e)
        memset(e, 0, sizeof(*e));
}

const char *emocao_nome(EmocaoNome nome)
{
    if (nome < 0 || nome >= EMO_N)
        return "calma";
    return NOMES[nome];
}

int emocao_alcancavel(EmocaoNome nome)
{
    /* Sem regra de entrada neste sistema: são vocabulário da
     * lista do Sergio (conceitos/dataset), nunca estado próprio
     * nomeado. Declarado, não fingido. */
    switch (nome) {
    case EMO_ADORACAO:
    case EMO_DESEJO_SEXUAL:
    case EMO_INVEJA:
    case EMO_NOJO:
    case EMO_ROMANCE:
        return 0;
    default:
        return nome >= 0 && nome < EMO_N;
    }
}

/* Pontuação de cada estado alcançável a partir dos sinais.
 * Cada linha é a regra do nome: quem lê sabe por que ele
 * venceu. Sinais em [0,1] (clampados aqui). */
static double pontuar(EmocaoNome nome, const EmocaoSinais *s,
                      EmocaoNome anterior, int tem_anterior)
{
    double dopa = clamp01(s->dopamina);
    double acet = clamp01(s->acetilcolina);
    double nora = clamp01(s->noradrenalina);
    double sero = clamp01(s->serotonina);
    double sal = clamp01(s->saliencia);
    double ene = clamp01(s->energia);
    double sono = clamp01(s->necessidade_sono);
    double nov = clamp01(s->novidade);
    double sur = clamp01(s->surpresa);
    double rotina = s->turnos > 50 ? 1.0 : (double)s->turnos / 50.0;

    switch (nome) {
    case EMO_CALMA:
        return 0.55 * sero + 0.25 * (1.0 - nora) + 0.20 * ene;
    case EMO_INTERESSE:
        return 0.55 * acet + 0.45 * nov;
    case EMO_CONFUSAO:
        return (s->nao_sei ? 0.85 : 0.0) +
               (s->rejeitado ? 0.35 : 0.0) + 0.20 * sur;
    case EMO_ANSIEDADE:
        return 0.55 * nora + 0.30 * (1.0 - sero) + 0.15 * sal;
    case EMO_MEDO:
        /* Medo é alerta alto com pouca energia pra reagir;
         * sem esse quadro, é só ansiedade. */
        if (nora > 0.8 && ene < 0.45)
            return 0.70 * nora + 0.30 * (1.0 - ene);
        return 0.25 * nora * (1.0 - ene);
    case EMO_HORROR:
        if (sur > 0.85 && nora > 0.85)
            return 0.60 * sur + 0.40 * nora;
        return 0.0;
    case EMO_SURPRESA:
        return 0.75 * sur + 0.25 * nora;
    case EMO_ESPANTO:
        if (sur > 0.7)
            return 0.60 * sur + 0.40 * sal;
        return 0.30 * sur * sal;
    case EMO_ESTRANHAMENTO:
        return nov * (1.0 - sero) + 0.30 * nora;
    case EMO_EXCITACAO:
        if (sal > 0.55)
            return 0.45 * dopa + 0.35 * nora + 0.20 * sal;
        return 0.30 * dopa * sal;
    case EMO_ARREBATAMENTO:
        if (dopa > 0.8 && sal > 0.8 && sero > 0.6)
            return 0.85;
        return 0.0;
    case EMO_ALEGRIA:
        return 0.45 * dopa + 0.35 * sero + 0.20 * (1.0 - sur) *
               (s->sucesso ? 1.0 : 0.4);
    case EMO_SATISFACAO:
        return (s->sucesso ? 0.50 : 0.0) + 0.30 * dopa +
               0.20 * sero;
    case EMO_ALIVIO:
        /* Alívio é transição: estado tenso anterior resolvido
         * com sucesso e calma de volta. */
        if (tem_anterior && s->sucesso && sero >= 0.5 &&
            (anterior == EMO_ANSIEDADE || anterior == EMO_CONFUSAO ||
             anterior == EMO_MEDO ||
             anterior == EMO_CONSTRANGIMENTO))
            return 0.60 + 0.40 * sero;
        return 0.0;
    case EMO_CONSTRANGIMENTO:
        if (s->corrigido)
            return 0.65 + 0.30 * dopa;
        return 0.20 * dopa * (1.0 - sero);
    case EMO_RAIVA:
        /* Só quadro extremo e repetido de correção com alerta
         * alto e calma zerada; correção comum é
         * constrangimento, não raiva do Senhor. */
        if (s->corrigido && nora > 0.75 && sero < 0.3)
            return 0.60 * nora + 0.40 * (1.0 - sero);
        return 0.0;
    case EMO_NOSTALGIA:
        if (s->lembranca)
            return 0.82 + 0.15 * sero + 0.05 * sal;
        return 0.0;
    case EMO_DOR_EMPATICA:
        if (s->fala_triste)
            return 0.82 + 0.18 * sero;
        return 0.0;
    case EMO_ADMIRACAO:
        if (s->elogio)
            return 0.80 + 0.15 * dopa + 0.05 * sal;
        return 0.15 * dopa * sal;
    case EMO_APRECIACAO_ESTETICA:
        if (s->visao)
            return 0.55 + 0.25 * acet + 0.20 * sero;
        return 0.0;
    case EMO_DESEJO:
        /* Desejo de aprender: novidade forte com dopamina
         * marcando o tema. */
        if (nov > 0.6 && dopa > 0.5)
            return 0.40 * nov + 0.35 * acet + 0.25 * dopa;
        return 0.20 * nov * dopa;
    case EMO_ANSEIO:
        return 0.60 * sono + 0.40 * (1.0 - ene);
    case EMO_TEDIO:
        return 0.40 * (1.0 - sal) + 0.30 * (1.0 - acet) +
               0.30 * rotina - 0.20 * sero;
    case EMO_TRISTEZA:
        return 0.40 * (1.0 - ene) + 0.35 * (1.0 - sero) +
               0.25 * (1.0 - dopa);
    default:
        return 0.0; /* vocabulário: nunca estado próprio */
    }
}

static const char *motivo_de(EmocaoNome nome)
{
    switch (nome) {
    case EMO_CALMA: return "serotonina alta e alerta baixo";
    case EMO_INTERESSE: return "novidade com atenção ligada";
    case EMO_CONFUSAO: return "não soube responder ou hipótese rejeitada";
    case EMO_ANSIEDADE: return "alerta alto e calma baixa";
    case EMO_MEDO: return "alerta muito alto com pouca energia";
    case EMO_HORROR: return "surpresa e alerta extremos";
    case EMO_SURPRESA: return "surpresa alta na geração";
    case EMO_ESPANTO: return "surpresa forte em troca importante";
    case EMO_ESTRANHAMENTO: return "tema novo fora do conhecido";
    case EMO_EXCITACAO: return "dopamina e alerta em troca importante";
    case EMO_ARREBATAMENTO: return "pico de dopamina com calma presente";
    case EMO_ALEGRIA: return "dopamina com calma e troca boa";
    case EMO_SATISFACAO: return "resposta aceita, fato ou conta certa";
    case EMO_ALIVIO: return "estado tenso anterior resolvido";
    case EMO_CONSTRANGIMENTO: return "fui corrigido nesta troca";
    case EMO_RAIVA: return "correção com alerta extremo e calma zerada";
    case EMO_NOSTALGIA: return "lembrança do hipocampo recuperada";
    case EMO_DOR_EMPATICA: return "a fala do senhor traz tristeza";
    case EMO_ADMIRACAO: return "elogio ou confirmação recebida";
    case EMO_APRECIACAO_ESTETICA: return "sinal saliente do órgão de visão";
    case EMO_DESEJO: return "novidade forte marcando o tema";
    case EMO_ANSEIO: return "necessidade de sono e energia baixa";
    case EMO_TEDIO: return "rotina longa sem saliência";
    case EMO_TRISTEZA: return "energia, calma e dopamina baixas";
    default: return "estado funcional nomeado";
    }
}

EmocaoAtual emocao_nomear(const EmocaoEstado *e,
                          const EmocaoSinais *s)
{
    EmocaoAtual out;
    EmocaoNome anterior = EMO_CALMA;
    int tem_anterior = 0;
    int i;
    double melhor = -1.0;
    memset(&out, 0, sizeof(out));
    out.nome = EMO_CALMA;
    if (!s) {
        out.intensidade = 0.5;
        out.valencia = VALENCIA[EMO_CALMA];
        snprintf(out.motivo, sizeof(out.motivo), "%s",
                 motivo_de(EMO_CALMA));
        return out;
    }
    if (e && e->tem_atual) {
        anterior = e->atual.nome;
        tem_anterior = 1;
    }
    for (i = 0; i < EMO_N; i++) {
        double p;
        if (!emocao_alcancavel((EmocaoNome)i))
            continue;
        p = pontuar((EmocaoNome)i, s, anterior, tem_anterior);
        if (p > melhor) {
            melhor = p;
            out.nome = (EmocaoNome)i;
        }
    }
    out.intensidade = clamp01(melhor);
    out.valencia = VALENCIA[out.nome];
    snprintf(out.motivo, sizeof(out.motivo), "%s",
             motivo_de(out.nome));
    return out;
}

EmocaoAtual emocao_registrar(EmocaoEstado *e,
                             const EmocaoSinais *s)
{
    EmocaoAtual atual = emocao_nomear(e, s);
    if (e) {
        e->tick++;
        e->hist[e->proximo].nome = (uint8_t)atual.nome;
        e->hist[e->proximo].intensidade = (float)atual.intensidade;
        e->hist[e->proximo].tick = e->tick;
        e->proximo = (e->proximo + 1) % EMOCAO_HIST_MAX;
        if (e->n < EMOCAO_HIST_MAX)
            e->n++;
        e->atual = atual;
        e->tem_atual = 1;
    }
    return atual;
}

/* Dobra só ASCII (acentos passam intactos; as listas abaixo
 * trazem as formas acentuadas e sem acento). */
static void dobrar(char *texto)
{
    size_t i;
    for (i = 0; texto[i]; i++)
        if (texto[i] >= 'A' && texto[i] <= 'Z')
            texto[i] = (char)(texto[i] - 'A' + 'a');
}

static int contem_marca(const char *fala,
                        const char *const *marcas)
{
    char dobrada[1024];
    size_t i;
    if (!fala)
        return 0;
    snprintf(dobrada, sizeof(dobrada), "%s", fala);
    dobrar(dobrada);
    for (i = 0; marcas[i]; i++)
        if (strstr(dobrada, marcas[i]))
            return 1;
    return 0;
}

int emocao_fala_pede_estado(const char *fala)
{
    static const char *const marcas[] = {
        "como você está", "como vc está", "como voce esta",
        "como vc esta", "como você tá", "como vc tá",
        "como você ta", "como vc ta", "como se sente",
        "como você se sente", "como vc se sente",
        "seu humor", "como anda seu humor", "se sentindo",
        "você está triste", "vc está triste", "você esta triste",
        "você está feliz", "vc está feliz", "você está bravo",
        "você está cansado", "vc está cansado",
        "você está bem", "vc está bem", "você esta bem",
        "tá triste", "ta triste", "está triste", "esta triste",
        "está alegre", "está calmo", "esta calmo",
        "está ansioso", "esta ansioso", "ficou triste",
        "ficou feliz", "sente medo", "tem medo de",
        "está com medo", "esta com medo", "o que você sente",
        "o que vc sente", "que você sente", "seu sentimento",
        "seus sentimentos", "como tá você", "como ta voce",
        "como está você", "como esta voce", NULL
    };
    return contem_marca(fala, marcas);
}

int emocao_fala_tem_elogio(const char *fala)
{
    static const char *const marcas[] = {
        "muito bem", "parabéns", "parabens", "isso mesmo",
        "perfeito", "incrível", "incrivel", "mandou bem",
        "boa resposta", "gostei", "excelente", "ótimo", "otimo",
        NULL
    };
    return contem_marca(fala, marcas);
}

int emocao_fala_triste(const char *fala)
{
    static const char *const marcas[] = {
        "estou triste", "tô triste", "to triste", "estou mal",
        "tô mal", "to mal", "quero chorar", "estou sofrendo",
        "me sinto mal", "estou deprimido", "tô pra baixo",
        "to pra baixo", "estou ansioso", "estou com medo",
        "perdi meu", "perdi minha", NULL
    };
    return contem_marca(fala, marcas);
}

/* ---------------- persistência versionada ---------------- */

#define EMOCAO_MAGIC "ABREMO1"
#define EMOCAO_VERSAO 1u

static uint32_t fnv(const unsigned char *p, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

int emocao_salvar(const EmocaoEstado *e, const char *path)
{
    unsigned char buf[8 + 4 + 4 + 4 + 8 +
                      EMOCAO_HIST_MAX * (1 + 4 + 8) + 4];
    size_t pos = 0, i;
    uint32_t v;
    char tmp[512];
    FILE *f;
    if (!e || !path)
        return -1;
    memcpy(buf + pos, EMOCAO_MAGIC, 7);
    buf[pos + 7] = '\0';
    pos += 8;
    v = EMOCAO_VERSAO;
    memcpy(buf + pos, &v, 4); pos += 4;
    v = (uint32_t)e->n;
    memcpy(buf + pos, &v, 4); pos += 4;
    v = (uint32_t)e->proximo;
    memcpy(buf + pos, &v, 4); pos += 4;
    memcpy(buf + pos, &e->tick, 8); pos += 8;
    for (i = 0; i < e->n && i < EMOCAO_HIST_MAX; i++) {
        /* Grava em ordem cronológica (anel desenrolado). */
        size_t idx = e->n < EMOCAO_HIST_MAX
            ? i
            : (e->proximo + i) % EMOCAO_HIST_MAX;
        buf[pos++] = e->hist[idx].nome;
        memcpy(buf + pos, &e->hist[idx].intensidade, 4);
        pos += 4;
        memcpy(buf + pos, &e->hist[idx].tick, 8);
        pos += 8;
    }
    v = fnv(buf, pos);
    memcpy(buf + pos, &v, 4);
    pos += 4;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f)
        return -1;
    if (fwrite(buf, 1, pos, f) != pos || fclose(f) != 0) {
        remove(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

int emocao_carregar(EmocaoEstado *e, const char *path)
{
    unsigned char buf[8 + 4 + 4 + 4 + 8 +
                      EMOCAO_HIST_MAX * (1 + 4 + 8) + 4];
    size_t pos = 0, lidos, i;
    uint32_t versao, n, proximo, soma;
    FILE *f;
    if (!e || !path)
        return -1;
    emocao_init(e);
    f = fopen(path, "rb");
    if (!f)
        return 1; /* sem arquivo: começa vazio */
    lidos = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if (lidos < 8 + 4 + 4 + 4 + 8 + 4 ||
        memcmp(buf, EMOCAO_MAGIC, 7) != 0)
        return -1;
    pos = 8;
    memcpy(&versao, buf + pos, 4); pos += 4;
    memcpy(&n, buf + pos, 4); pos += 4;
    memcpy(&proximo, buf + pos, 4); pos += 4;
    if (versao != EMOCAO_VERSAO || n > EMOCAO_HIST_MAX ||
        proximo >= EMOCAO_HIST_MAX ||
        lidos != 8 + 4 + 4 + 4 + 8 + (size_t)n * 13 + 4)
        return -1;
    memcpy(&soma, buf + lidos - 4, 4);
    if (soma != fnv(buf, lidos - 4))
        return -1;
    memcpy(&e->tick, buf + pos, 8); pos += 8;
    for (i = 0; i < n; i++) {
        e->hist[i].nome = buf[pos++];
        if (e->hist[i].nome >= EMO_N) {
            emocao_init(e);
            return -1;
        }
        memcpy(&e->hist[i].intensidade, buf + pos, 4);
        pos += 4;
        memcpy(&e->hist[i].tick, buf + pos, 8);
        pos += 8;
    }
    e->n = n;
    e->proximo = n % EMOCAO_HIST_MAX;
    if (n > 0) {
        e->atual.nome = (EmocaoNome)e->hist[n - 1].nome;
        e->atual.intensidade = e->hist[n - 1].intensidade;
        e->atual.valencia = VALENCIA[e->atual.nome];
        snprintf(e->atual.motivo, sizeof(e->atual.motivo), "%s",
                 motivo_de(e->atual.nome));
        e->tem_atual = 1;
    }
    return 0;
}

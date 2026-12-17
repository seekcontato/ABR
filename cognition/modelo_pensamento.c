/* ABR — modelo de pensamento: ver modelo_pensamento.h. */
#include "cognition/modelo_pensamento.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "language/tokenizer.h"
#include "network/tags_abr.h"

static const char *ROTAS[] = {"conversa", "fato", "conta", "memoria",
                              "emocao", "identidade", "imaginacao",
                              "opiniao", "desconhecida"};
static const char *ESTILOS[] = {"normal", "elegante-1988", "brincalhao",
                                "tecnico"};

const char *mp_rota_nome(MpRota rota)
{
    if (rota < 0 || rota > MP_ROTA_DESCONHECIDA) return "desconhecida";
    return ROTAS[rota];
}

const char *mp_estilo_nome(MpEstilo estilo)
{
    if (estilo < 0 || estilo > MP_ESTILO_TECNICO) return "normal";
    return ESTILOS[estilo];
}

MpRota mp_rota_de_texto(const char *txt)
{
    int i;
    if (!txt) return MP_ROTA_DESCONHECIDA;
    for (i = 0; i < MP_ROTA_DESCONHECIDA; i++)
        if (strcmp(txt, ROTAS[i]) == 0) return (MpRota)i;
    return MP_ROTA_DESCONHECIDA;
}

MpEstilo mp_estilo_de_texto(const char *txt)
{
    int i;
    if (!txt) return MP_ESTILO_NORMAL;
    for (i = 0; i <= MP_ESTILO_TECNICO; i++)
        if (strcmp(txt, ESTILOS[i]) == 0) return (MpEstilo)i;
    return MP_ESTILO_NORMAL;
}

int mp_init_novo(ModeloPensamento *mp)
{
    if (!mp) return -1;
    memset(mp, 0, sizeof(*mp));
    if (atn_init(&mp->net, MP_VOCAB, MP_CONTEXTO, MP_DIM, MP_CABECAS,
                 MP_CAMADAS, MP_FF) != 0)
        return -1;
    mp->carregado = 1;
    return 0;
}

void mp_liberar(ModeloPensamento *mp)
{
    if (!mp) return;
    atn_free(&mp->net);
    mp->carregado = 0;
}

/* ---- checkpoint pensamento.bin ---- */
#define MP_MAGIC "ABRPENS1"
#define MP_VERSAO 1u

static uint32_t checksum_fnv(const float *params, size_t n)
{
    const unsigned char *p = (const unsigned char *)params;
    size_t i, total = n * sizeof(float);
    uint32_t h = 2166136261u;
    for (i = 0; i < total; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

int mp_salvar(const ModeloPensamento *mp, const char *caminho)
{
    FILE *fh;
    uint32_t campos[7];
    uint64_t n_params;
    uint32_t soma;
    if (!mp || !mp->carregado || !caminho) return -1;
    fh = fopen(caminho, "wb");
    if (!fh) return -1;
    campos[0] = MP_VERSAO;
    campos[1] = (uint32_t)mp->net.vocab;
    campos[2] = (uint32_t)mp->net.contexto;
    campos[3] = (uint32_t)mp->net.dim;
    campos[4] = (uint32_t)mp->net.cabecas;
    campos[5] = (uint32_t)mp->net.camadas;
    campos[6] = (uint32_t)mp->net.ff;
    n_params = (uint64_t)mp->net.n_params;
    soma = checksum_fnv(mp->net.params, mp->net.n_params);
    if (fwrite(MP_MAGIC, 1, 8, fh) != 8 ||
        fwrite(campos, sizeof(uint32_t), 7, fh) != 7 ||
        fwrite(&n_params, sizeof(n_params), 1, fh) != 1 ||
        fwrite(&soma, sizeof(soma), 1, fh) != 1 ||
        fwrite(mp->net.params, sizeof(float), mp->net.n_params, fh) !=
            mp->net.n_params) {
        fclose(fh);
        return -1;
    }
    return fclose(fh) == 0 ? 0 : -1;
}

int mp_carregar(ModeloPensamento *mp, const char *caminho)
{
    FILE *fh;
    char magic[8];
    uint32_t campos[7], soma;
    uint64_t n_params;
    if (!mp || !caminho) return -1;
    memset(mp, 0, sizeof(*mp));
    fh = fopen(caminho, "rb");
    if (!fh) return 1; /* ausente: peça desligada, honesta */
    if (fread(magic, 1, 8, fh) != 8 || memcmp(magic, MP_MAGIC, 8) != 0 ||
        fread(campos, sizeof(uint32_t), 7, fh) != 7 ||
        fread(&n_params, sizeof(n_params), 1, fh) != 1 ||
        fread(&soma, sizeof(soma), 1, fh) != 1 ||
        campos[0] != MP_VERSAO || campos[1] != MP_VOCAB ||
        campos[2] < 32 || campos[2] > 1024 || campos[3] < 16 ||
        campos[3] > 256 || campos[4] < 1 || campos[5] < 1 ||
        campos[5] > 8 || campos[6] < 16 || campos[6] > 1024) {
        fclose(fh);
        return -1;
    }
    if (atn_init(&mp->net, (int)campos[1], (int)campos[2], (int)campos[3],
                 (int)campos[4], (int)campos[5], (int)campos[6]) != 0 ||
        (uint64_t)mp->net.n_params != n_params ||
        fread(mp->net.params, sizeof(float), mp->net.n_params, fh) !=
            mp->net.n_params ||
        checksum_fnv(mp->net.params, mp->net.n_params) != soma) {
        atn_free(&mp->net);
        fclose(fh);
        return -1;
    }
    fclose(fh);
    mp->carregado = 1;
    return 0;
}

/* ---- treino / perda sobre arquivo de texto com tags ---- */
static int *ler_ids(const char *caminho, size_t *n_out)
{
    FILE *fh = fopen(caminho, "rb");
    long tam;
    char *texto;
    int *ids;
    int n;
    if (!fh) return NULL;
    fseek(fh, 0, SEEK_END);
    tam = ftell(fh);
    fseek(fh, 0, SEEK_SET);
    if (tam <= 0) { fclose(fh); return NULL; }
    texto = (char *)malloc((size_t)tam + 1);
    ids = (int *)malloc(((size_t)tam + 2) * sizeof(int));
    if (!texto || !ids || fread(texto, 1, (size_t)tam, fh) != (size_t)tam) {
        free(texto); free(ids); fclose(fh); return NULL;
    }
    fclose(fh);
    texto[tam] = '\0';
    n = tokenizer_encode_char(texto, ids, (size_t)tam + 2);
    free(texto);
    if (n <= 0) { free(ids); return NULL; }
    *n_out = (size_t)n;
    return ids;
}

double mp_treinar_arquivo(ModeloPensamento *mp, const char *dataset,
                          int epocas, double lr)
{
    size_t n = 0;
    int *ids;
    double perda;
    if (!mp || !mp->carregado || !dataset || epocas < 1) return -1.0;
    ids = ler_ids(dataset, &n);
    if (!ids) return -1.0;
    perda = atn_treinar_fluxo(&mp->net, ids, n, epocas, lr);
    free(ids);
    return perda;
}

double mp_perda_arquivo(ModeloPensamento *mp, const char *dataset)
{
    size_t n = 0;
    int *ids;
    double perda;
    if (!mp || !mp->carregado || !dataset) return -1.0;
    ids = ler_ids(dataset, &n);
    if (!ids) return -1.0;
    perda = atn_perda(&mp->net, ids, n);
    free(ids);
    return perda;
}

/* ---- sinal ---- */
static void sinal_fallback(MpSinal *out, const char *motivo)
{
    memset(out, 0, sizeof(*out));
    out->disponivel = 0;
    out->rota = MP_ROTA_DESCONHECIDA;
    out->estilo = MP_ESTILO_NORMAL;
    snprintf(out->rota_txt, sizeof(out->rota_txt), "desconhecida");
    snprintf(out->estilo_txt, sizeof(out->estilo_txt), "normal");
    snprintf(out->plano, sizeof(out->plano),
             "%s; linguagem segue como hoje, pensando e falando", motivo);
    snprintf(out->sinal, sizeof(out->sinal),
             "%s rota: desconhecida. estilo: normal. plano: %s.",
             TAG_PROPRIA_PENSAMENTO, out->plano);
}

static int campo(const char *texto, const char *rotulo, char *out,
                 size_t out_size)
{
    const char *p = strstr(texto, rotulo);
    size_t i = 0;
    if (!p) return -1;
    p += strlen(rotulo);
    while (*p == ' ') p++;
    while (p[i] && p[i] != '.' && p[i] != '\n' && i + 1 < out_size) {
        out[i] = p[i];
        i++;
    }
    while (i > 0 && out[i - 1] == ' ') i--;
    out[i] = '\0';
    return i > 0 ? 0 : -1;
}

int mp_parse_sinal(const char *texto, MpSinal *out)
{
    char rota[24], estilo[24];
    if (!texto || !out) return -1;
    if (campo(texto, "rota:", rota, sizeof(rota)) != 0) return -1;
    if (mp_rota_de_texto(rota) == MP_ROTA_DESCONHECIDA) return -1;
    memset(out, 0, sizeof(*out));
    out->disponivel = 1;
    out->rota = mp_rota_de_texto(rota);
    snprintf(out->rota_txt, sizeof(out->rota_txt), "%s", rota);
    if (campo(texto, "estilo:", estilo, sizeof(estilo)) == 0 &&
        mp_estilo_de_texto(estilo) != MP_ESTILO_NORMAL) {
        out->estilo = mp_estilo_de_texto(estilo);
        snprintf(out->estilo_txt, sizeof(out->estilo_txt), "%s", estilo);
    } else if (campo(texto, "estilo:", estilo, sizeof(estilo)) == 0 &&
               strcmp(estilo, "normal") == 0) {
        out->estilo = MP_ESTILO_NORMAL;
        snprintf(out->estilo_txt, sizeof(out->estilo_txt), "normal");
    } else {
        return -1; /* estilo fora da lista: sinal ilegível, não chuta */
    }
    if (campo(texto, "plano:", out->plano, sizeof(out->plano)) != 0)
        snprintf(out->plano, sizeof(out->plano), "responder direto");
    snprintf(out->sinal, sizeof(out->sinal),
             "%s rota: %s. estilo: %s. plano: %s.",
             TAG_PROPRIA_PENSAMENTO, out->rota_txt, out->estilo_txt,
             out->plano);
    return 0;
}

/* Uma tentativa de gerar o sinal para esta fala. 0 = sinal dos
 * neurônios; 1 = ilegível/sem geração nesta formulação. */
static int mp_pensar_tentativa(ModeloPensamento *mp,
                               const char *contexto,
                               const char *fala, MpSinal *out)
{
    char prompt[1024], gerado[512];
    int prompt_ids[1024], out_ids[160];
    int n_prompt, n_ger, i;
    size_t pos = 0;
    if (contexto && contexto[0])
        snprintf(prompt, sizeof(prompt), "%s\n%s %s\n%s rota:",
                 contexto, TAG_PROPRIA_FALA, fala,
                 TAG_PROPRIA_PENSAMENTO);
    else
        snprintf(prompt, sizeof(prompt), "%s %s\n%s rota:",
                 TAG_PROPRIA_FALA, fala, TAG_PROPRIA_PENSAMENTO);
    n_prompt = tokenizer_encode_char(prompt, prompt_ids, 1024);
    if (n_prompt <= 0)
        return 1;
    /* guloso, para na quebra de linha: sinal é uma linha curta */
    n_ger = atn_gerar(&mp->net, prompt_ids, (size_t)n_prompt, 140,
                      out_ids, NULL, 0, NULL, 0.0, 0, 1);
    if (n_ger <= 0)
        return 1;
    pos = (size_t)snprintf(gerado, sizeof(gerado), "rota:");
    for (i = 0; i < n_ger && pos + 8 < sizeof(gerado); i++) {
        const char *ch;
        if (out_ids[i] < 2) continue;
        ch = tokenizer_char_at(out_ids[i] - 2);
        if (!ch) continue;
        pos += (size_t)snprintf(gerado + pos, sizeof(gerado) - pos,
                                "%s", ch);
    }
    return mp_parse_sinal(gerado, out) == 0 ? 0 : 1;
}

int mp_pensar(ModeloPensamento *mp, const char *contexto,
              const char *fala, MpSinal *out)
{
    if (!fala || !out) return -1;
    if (!mp || !mp->carregado) {
        sinal_fallback(out, "sem modelo de pensamento");
        return 1;
    }
    if (mp_pensar_tentativa(mp, contexto, fala, out) == 0)
        return 0;
    /* Conta afirmada com "=" ("37+48=86, certo?") quebrava o
     * sinal (ilegível) embora a mesma fala com "é" roteie conta
     * — o dataset de pensamento quase não tem "=". Retry único
     * com "=" normalizado para " é ": mesma pergunta, formulação
     * que os neurônios conhecem. Se ainda assim não sair sinal,
     * fallback honesto como antes. */
    if (strchr(fala, '=')) {
        char normalizada[768];
        size_t i, pos = 0;
        for (i = 0; fala[i] && pos + 5 < sizeof(normalizada); i++) {
            if (fala[i] == '=') {
                memcpy(normalizada + pos, " é ", 4);
                pos += 4;
            } else {
                normalizada[pos++] = fala[i];
            }
        }
        normalizada[pos] = '\0';
        if (mp_pensar_tentativa(mp, contexto, normalizada,
                                out) == 0)
            return 0;
    }
    sinal_fallback(out, "sinal do pensamento ilegível");
    return 1;
}

/* ---- vocabulário de palavra inventada ---- */
static int palavra_aceitavel(const char *palavra)
{
    /* gate de forma: letras pt-BR (UTF-8 de 2 bytes p/ acentos),
     * pelo menos uma vogal, sem dígito/símbolo/espaço */
    size_t i, letras = 0;
    int vogal = 0;
    if (!palavra) return 0;
    for (i = 0; palavra[i]; i++) {
        unsigned char c = (unsigned char)palavra[i];
        if (c >= '0' && c <= '9') return 0;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            letras++;
            if (strchr("aeiouAEIOU", c)) vogal = 1;
        } else if (c >= 0xC0) {
            letras++; /* acentuada: conta como letra, vogal provável */
            vogal = 1;
            if (palavra[i + 1]) i++; /* pula continuação UTF-8 */
        } else {
            return 0;
        }
    }
    return letras >= 3 && letras <= 24 && vogal;
}

int mp_vocab_registrar(MpVocabulario *v, const char *palavra,
                       const char *significado, const char *origem,
                       const char *estilo, long turno)
{
    MpPalavra *p;
    if (!v || !significado || !origem) return -1;
    if (!palavra_aceitavel(palavra)) return -1;
    if (mp_vocab_buscar(v, palavra)) return 1;
    if (v->n >= MP_VOCAB_MAX) return -1;
    p = &v->itens[v->n++];
    snprintf(p->palavra, sizeof(p->palavra), "%s", palavra);
    snprintf(p->significado, sizeof(p->significado), "%s", significado);
    snprintf(p->origem, sizeof(p->origem), "%s", origem);
    snprintf(p->estilo, sizeof(p->estilo), "%s",
             estilo ? estilo : "normal");
    p->turno = turno;
    return 0;
}

const MpPalavra *mp_vocab_buscar(const MpVocabulario *v,
                                 const char *palavra)
{
    size_t i;
    if (!v || !palavra) return NULL;
    for (i = 0; i < v->n; i++)
        if (strcmp(v->itens[i].palavra, palavra) == 0) return &v->itens[i];
    return NULL;
}

int mp_vocab_explicar(const MpVocabulario *v, const char *palavra,
                      char *out, size_t out_size)
{
    const MpPalavra *p = mp_vocab_buscar(v, palavra);
    if (!p || !out || out_size == 0) return -1;
    if (strcmp(p->origem, "inventada") == 0)
        snprintf(out, out_size,
                 "inventei essa palavra, Senhor: '%s' quer dizer %s "
                 "(origem: inventada, estilo %s, turno %ld).",
                 p->palavra, p->significado, p->estilo, p->turno);
    else
        snprintf(out, out_size,
                 "'%s' quer dizer %s (origem: %s, turno %ld).",
                 p->palavra, p->significado, p->origem, p->turno);
    return 0;
}

int mp_vocab_salvar(const MpVocabulario *v, const char *caminho)
{
    FILE *fh;
    size_t i;
    if (!v || !caminho) return -1;
    fh = fopen(caminho, "w");
    if (!fh) return -1;
    for (i = 0; i < v->n; i++)
        fprintf(fh, "%s\t%s\t%s\t%s\t%ld\n", v->itens[i].palavra,
                v->itens[i].significado, v->itens[i].origem,
                v->itens[i].estilo, v->itens[i].turno);
    return fclose(fh) == 0 ? 0 : -1;
}

int mp_vocab_carregar(MpVocabulario *v, const char *caminho)
{
    FILE *fh;
    char linha[512];
    if (!v || !caminho) return -1;
    v->n = 0;
    fh = fopen(caminho, "r");
    if (!fh) return 1; /* sem vocabulário ainda: começa vazio */
    while (fgets(linha, sizeof(linha), fh)) {
        char *campos[5], *p = linha;
        int k;
        linha[strcspn(linha, "\n")] = '\0';
        for (k = 0; k < 5; k++) {
            campos[k] = p;
            p = strchr(p, '\t');
            if (p) *p++ = '\0';
            else if (k < 4) break;
        }
        if (k < 4) continue;
        mp_vocab_registrar(v, campos[0], campos[1], campos[2],
                           campos[3], campos[4] ? atol(campos[4]) : 0);
    }
    fclose(fh);
    return 0;
}

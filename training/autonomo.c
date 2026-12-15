/* ABR — Artificial Brain Runtime
 * training/autonomo.c — Treino autônomo (etapa v0.9.3)
 *
 * Ver MODELO.md §21: aprender das conversas (com validação por
 * não-correção) e treinar sozinho com .txt novos numa pasta.
 * Reutiliza o treino contínuo (`cont_train_new_text`): dedup por
 * hash FNV-1a, lr reduzida, checkpoint a cada 10 épocas.
 */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "training/autonomo.h"
#include "training/continuous.h"
#include "network/tags_abr.h"

void auto_init(AutoAprendiz *a)
{
    if (!a)
        return;
    a->fala[0] = '\0';
    a->resposta[0] = '\0';
    a->tem_pendente = 0;
    a->aprendeu_alguma = 0;
    a->forca = 1.0;
}

/* ---------------- detecção de correção ---------------- */

/* Minúsculas, mesma regra do tokenizador (MODELO.md §11.2): A-Z
 * vira a-z e vogal maiúscula acentuada (0xC3 0x80-0x9E, menos
 * 0x97) vira minúscula. "NÃO" vira "não"; "não" fica "não". */
static void dobrar_auto(char *s)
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

/* Marcadores de correção (texto já dobrado). A lista é de frases,
 * não de palavras soltas: "não" sozinho não é correção ("não
 * sei" é ignorância, não correção), e "errei" não está aqui (é o
 * usuário corrigindo a si mesmo, não o ABR). Cada marcador tem a
 * variante sem acento, porque o usuário digita sem acento ("nao
 * e", "ta errado"). */
static const char *AUTO_CORRECAO_MARCADORES[] = {
    "não é", "nao e",
    "não era", "nao era",
    "não foi", "nao foi",
    "não é assim", "nao e assim",
    "não é isso", "nao e isso",
    "não, é", "nao, e",
    "não foi isso", "nao foi isso",
    "não era isso", "nao era isso",
    "errado",
    "errou",
    "você errou", "voce errou",
    "está errado", "esta errado",
    "tá errado", "ta errado",
    "o certo é", "o correto é",
    "na verdade",
    NULL
};

int auto_eh_correcao(const char *fala)
{
    char copia[AUTO_FALA_MAX];
    int i;
    if (!fala || !*fala)
        return 0;
    snprintf(copia, sizeof(copia), "%s", fala);
    dobrar_auto(copia);
    for (i = 0; AUTO_CORRECAO_MARCADORES[i]; i++) {
        if (strstr(copia, AUTO_CORRECAO_MARCADORES[i]) != NULL)
            return 1;
    }
    return 0;
}

/* 1 se a resposta é uma recusa ("não sei..."): o fallback pronto
 * ("não sei responder isso, Senhor."), o "não sei" honesto de
 * conceito sem resposta ("Não sei o que é 'X', Senhor. Me
 * ensina?") ou a geração degenerada ("não sei o que é?"). Uma
 * recusa NÃO pode entrar no treino autônomo como resposta: o
 * modelo aprenderia "pergunta curta -> não sei" e passaria a
 * responder "não sei" até para "oi" — medido em réplica, uma
 * sessão com 3 recusas cortou P('oi' | "oi") de 0,60 para 0,22,
 * e a troca seguinte treinou a própria recusa ("oi" -> "não
 * sei o que é?"), piorando de novo (ciclo vicioso). A recusa
 * honesta não precisa de treino para existir: ela vem da regra
 * do motor cognitivo, não da rede. Só o prefixo conta ("eu
 * leio ... não sei" não é recusa). Sem resposta, também é
 * recusa (nada para aprender dela: treina só a fala). */
int auto_eh_recusa(const char *resposta)
{
    char copia[AUTO_RESPOSTA_MAX];
    const char *p;
    if (!resposta || !*resposta)
        return 1;
    snprintf(copia, sizeof(copia), "%s", resposta);
    dobrar_auto(copia);
    p = copia;
    while (*p == ' ' || *p == '\t')
        p++;
    return strncmp(p, "não sei", 8) == 0 ||
           strncmp(p, "nao sei", 7) == 0 ||
           strncmp(p, "eu não sei", 11) == 0 ||
           strncmp(p, "eu nao sei", 10) == 0;
}

/* ---------------- log e texto da troca ---------------- */

/* Declaração antecipada: definida abaixo, junto com
 * auto_texto_troca. */
static int pontuar(const char *src, char *out, size_t out_size);

/* Copia `src` para `dst` trocando quebra de linha por espaço: o
 * log é uma linha por fala, e a mensagem do navegador pode trazer
 * "\n" (o JSON desfaz o escape). */
static void copiar_sem_quebra(const char *src, char *dst, size_t max)
{
    size_t i, o = 0;
    if (max == 0)
        return;
    for (i = 0; src[i] != '\0' && o + 1 < max; i++) {
        char c = src[i];
        if (c == '\n' || c == '\r')
            c = ' ';
        dst[o++] = c;
    }
    dst[o] = '\0';
    /* Tira os espaços do fim. */
    while (o > 0 && dst[o - 1] == ' ')
        dst[--o] = '\0';
}

int auto_log_troca(const char *log_path, const char *fala,
                   const char *resposta)
{
    FILE *f;
    char fala_limpa[AUTO_FALA_MAX];
    char resp_limpa[AUTO_RESPOSTA_MAX];
    char fala_p[AUTO_FALA_MAX];
    char resp_p[AUTO_RESPOSTA_MAX];
    if (!log_path || !fala || !*fala)
        return -1;
    /* O log é o corpus futuro: as falas vão pontuadas, no formato
     * de diálogo ("Senhor: oi."). */
    copiar_sem_quebra(fala, fala_limpa, sizeof(fala_limpa));
    if (pontuar(fala_limpa, fala_p, sizeof(fala_p)) != 0)
        return -1;
    f = fopen(log_path, "a");
    if (!f)
        return -1;
    fprintf(f, "Senhor: %s\n", fala_p);
    if (resposta && *resposta) {
        copiar_sem_quebra(resposta, resp_limpa, sizeof(resp_limpa));
        if (pontuar(resp_limpa, resp_p, sizeof(resp_p)) == 0)
            fprintf(f, "ABR: %s\n", resp_p);
    }
    fclose(f);
    return 0;
}

/* Copia `src` para `out` garantindo o ponto final: tira os espaços
 * do fim e põe "." quando o último caractere não é ".", "?" ou
 * "!". Retorna 0 ou -1 (vazio ou não cabe). */
static int pontuar(const char *src, char *out, size_t out_size)
{
    size_t len;
    if (!src || !out || out_size < 2)
        return -1;
    snprintf(out, out_size, "%s", src);
    len = strlen(out);
    while (len > 0 && (out[len - 1] == ' ' || out[len - 1] == '\t' ||
                       out[len - 1] == '\r' || out[len - 1] == '\n'))
        out[--len] = '\0';
    if (len == 0)
        return -1;
    if (out[len - 1] != '.' && out[len - 1] != '?' &&
        out[len - 1] != '!') {
        if (len + 1 >= out_size)
            return -1;
        out[len++] = '.';
        out[len] = '\0';
    }
    return 0;
}

int auto_texto_troca(const char *fala, const char *resposta,
                     char *out, size_t out_size)
{
    char fala_p[AUTO_FALA_MAX];
    char resp_p[AUTO_RESPOSTA_MAX];
    if (!fala || !out || out_size < 2)
        return -1;
    if (pontuar(fala, fala_p, sizeof(fala_p)) != 0)
        return -1;
    if (!resposta || !*resposta) {
        snprintf(out, out_size, "%s", fala_p);
        return 0;
    }
    if (pontuar(resposta, resp_p, sizeof(resp_p)) != 0)
        return -1;
    if (strlen(fala_p) + strlen(resp_p) + 2 > out_size)
        return -1;
    snprintf(out, out_size, "%s\n%s", fala_p, resp_p);
    return 0;
}

int auto_texto_troca_tags_formato(int formato, const char *fala,
                                  const char *resposta,
                                  char *out, size_t out_size)
{
    char fala_p[AUTO_FALA_MAX];
    char resp_p[AUTO_RESPOSTA_MAX];
    int n;
    if (!fala || !out || out_size < 2)
        return -1;
    if (pontuar(fala, fala_p, sizeof(fala_p)) != 0)
        return -1;
    if (!resposta || !*resposta) {
        n = snprintf(out, out_size, "%s %s",
                     abr_tag_fala(formato), fala_p);
        return n >= 0 && (size_t)n < out_size ? 0 : -1;
    }
    if (pontuar(resposta, resp_p, sizeof(resp_p)) != 0)
        return -1;
    n = snprintf(out, out_size,
                 "%s %s\n%s Respondo ao Senhor.\n"
                 "<|ABR|> %s\n<|FIM|>",
                 abr_tag_fala(formato), fala_p,
                 abr_tag_pensamento(formato), resp_p);
    return n >= 0 && (size_t)n < out_size ? 0 : -1;
}

int auto_texto_troca_tags(const char *fala, const char *resposta,
                          char *out, size_t out_size)
{
    return auto_texto_troca_tags_formato(ABR_TAGS_ANTIGAS, fala,
                                         resposta, out, out_size);
}

/* ---------------- aprender com a troca ---------------- */

int auto_aprender_troca(AutoregressiveNet *net, Vocabulary *v,
                        const char *log_path, const char *model_path,
                        const char *fala, const char *resposta)
{
    return auto_aprender_troca_forca(net, v, log_path, model_path,
                                     fala, resposta, 1.0);
}

int auto_aprender_troca_forca(AutoregressiveNet *net, Vocabulary *v,
                        const char *log_path, const char *model_path,
                        const char *fala, const char *resposta,
                        double forca)
{
    char texto[AUTO_TEXTO_TROCA_MAX];
    double perda;
    if (!fala || !*fala)
        return -1;
    if ((net && net->formato_tags
             ? auto_texto_troca_tags_formato(net->formato_tags,
                                             fala, resposta, texto,
                                             sizeof(texto))
             : auto_texto_troca(fala, resposta, texto,
                                sizeof(texto))) != 0)
        return -1;
    /* A falha no log não impede o treino: o log é só registro. */
    if (log_path)
        auto_log_troca(log_path, fala, resposta);
    if (!net || !v)
        return 0; /* sem modelo: só logou */
    /* Neuromodulação (três fatores): a saliência da troca escala
     * épocas e lr. Rotina calma treina fraco (é a deriva que se
     * quer frear); correção/novidade treina forte. Nunca zero. */
    {
        int epocas;
        float lr_original = net->lr;
        if (forca < 0.35) forca = 0.35;
        if (forca > 2.2) forca = 2.2;
        epocas = (int)(AUTO_TREINO_EPOCAS * forca + 0.5);
        if (epocas < 1) epocas = 1;
        if (epocas > 2 * AUTO_TREINO_EPOCAS)
            epocas = 2 * AUTO_TREINO_EPOCAS;
        net->lr = lr_original * (float)(0.5 + 0.5 * forca);
        perda = cont_train_new_text(net, v, texto, NULL,
                                    epocas, model_path);
        net->lr = lr_original;
    }
    if (perda == CONT_DUPLICADO)
        return 1;
    if (perda < 0.0)
        return -1;
    /* O cont_train_new_text salva o modelo com a lr reduzida (o
     * checkpoint é salvo durante o treino, antes de restaurar a
     * lr — é o mesmo motivo do segundo ar_save no `continuar`):
     * salva de novo com a lr original, para a lr do arquivo não
     * cair pela metade a cada treino autônomo. O salvamento é
     * atômico: se o processo morrer no meio, o modelo antigo
     * fica intacto. */
    if (model_path && cont_save_atomic(net, v, model_path) != 0)
        return -1;
    return 0;
}

int auto_troca(AutoAprendiz *a, AutoregressiveNet *net, Vocabulary *v,
               const char *log_path, const char *model_path,
               const char *fala, const char *resposta)
{
    int rc = 0;
    if (!a || !fala || !*fala)
        return -1;
    if (a->tem_pendente) {
        int corrigida = auto_eh_correcao(fala);
        int recusa = auto_eh_recusa(a->resposta);
        /* Correção = erro de previsão alto: a fala corrigida
         * treina forte mesmo se a saliência era baixa. */
        double forca = a->forca;
        int r;
        if (corrigida && forca < 1.8)
            forca = 1.8;
        r = auto_aprender_troca_forca(net, v, log_path, model_path,
                                     a->fala,
                                     (corrigida || recusa)
                                         ? NULL : a->resposta,
                                     forca);
        if (r < 0)
            rc = -1;
        else if (r == 0 && net)
            a->aprendeu_alguma = 1;
    }
    snprintf(a->fala, sizeof(a->fala), "%s", fala);
    if (resposta)
        snprintf(a->resposta, sizeof(a->resposta), "%s", resposta);
    else
        a->resposta[0] = '\0';
    a->tem_pendente = 1;
    return rc;
}

int auto_fechar_sessao(AutoAprendiz *a, AutoregressiveNet *net,
                       Vocabulary *v, const char *log_path,
                       const char *model_path)
{
    int r;
    if (!a || !a->tem_pendente)
        return 0;
    /* A última resposta nunca foi validada: treina só a fala. */
    r = auto_aprender_troca_forca(net, v, log_path, model_path,
                                  a->fala, NULL, a->forca);
    a->tem_pendente = 0;
    if (r < 0)
        return -1;
    if (r == 0 && net)
        a->aprendeu_alguma = 1;
    return 0;
}

/* ---------------- observar uma pasta ---------------- */

/* 1 se o nome termina com ".txt" (só minúsculo: os arquivos de
 * treino do ABR são .txt). */
static int termina_txt(const char *nome)
{
    size_t n = strlen(nome);
    if (n < 5)
        return 0;
    return strcmp(nome + n - 4, ".txt") == 0;
}

static int cmp_str(const void *a, const void *b)
{
    const char * const *sa = (const char * const *)a;
    const char * const *sb = (const char * const *)b;
    return strcmp(*sa, *sb);
}

/* Lê um arquivo de texto inteiro (até AUTO_MAX_TEXTO bytes).
 * Retorna o buffer alocado (com '\0' no fim) ou NULL. */
static char *ler_texto_arquivo(const char *path, long *out_len)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long len;
    size_t lido;

    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len < 0 || len > AUTO_MAX_TEXTO) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = (char *)malloc((size_t)len + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    lido = fread(buf, 1, (size_t)len, f);
    fclose(f);
    if ((long)lido != len) {
        free(buf);
        return NULL;
    }
    buf[len] = '\0';
    if (out_len)
        *out_len = len;
    return buf;
}

int auto_observar_pasta(const char *pasta, AutoregressiveNet *net,
                        Vocabulary *v, const char *model_path,
                        int epochs, AutoObsResultado *res)
{
    DIR *d;
    struct dirent *ent;
    char **nomes = NULL;
    size_t n = 0, cap = 0, i;
    char treinados_dir[1024];
    int total = 0;

    if (!pasta || !*pasta || !net || !v || epochs < 1)
        return -1;
    if (epochs > 10000)
        epochs = 10000;
    if (res)
        memset(res, 0, sizeof(*res));
    d = opendir(pasta);
    if (!d)
        return -1;
    /* Coleta os .txt regulares da pasta (ordem de leitura não é
     * garantida: guarda os nomes e ordena, para o resultado ser
     * determinístico). */
    while ((ent = readdir(d)) != NULL) {
        char caminho[1024];
        struct stat st;
        if (strcmp(ent->d_name, ".") == 0 ||
            strcmp(ent->d_name, "..") == 0)
            continue;
        if (!termina_txt(ent->d_name))
            continue;
        snprintf(caminho, sizeof(caminho), "%s/%s", pasta, ent->d_name);
        if (stat(caminho, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        if (n == cap) {
            size_t ncap = cap == 0 ? 16 : cap * 2;
            char **novo = (char **)realloc(nomes, ncap * sizeof(char *));
            if (!novo)
                break;
            nomes = novo;
            cap = ncap;
        }
        nomes[n] = (char *)malloc(strlen(ent->d_name) + 1);
        if (!nomes[n])
            break;
        strcpy(nomes[n], ent->d_name);
        n++;
    }
    closedir(d);
    if (n > 1)
        qsort(nomes, n, sizeof(char *), cmp_str);

    /* A pasta dos processados: cria se não existe. */
    snprintf(treinados_dir, sizeof(treinados_dir), "%s/treinados", pasta);
    if (mkdir(treinados_dir, 0755) != 0 && errno != EEXIST) {
        for (i = 0; i < n; i++)
            free(nomes[i]);
        free(nomes);
        return -1;
    }

    for (i = 0; i < n; i++) {
        char origem[1024];
        char destino[1024];
        char *texto;
        long len = 0;
        double perda;

        total++;
        if (res)
            res->total = total;
        snprintf(origem, sizeof(origem), "%s/%s", pasta, nomes[i]);
        snprintf(destino, sizeof(destino), "%s/treinados/%s",
                 pasta, nomes[i]);
        texto = ler_texto_arquivo(origem, &len);
        if (!texto || len == 0) {
            /* Vazio ou ilegível: fica na pasta, para o usuário ver. */
            free(texto);
            if (res)
                res->ignorados++;
            continue;
        }
        perda = cont_train_new_text(net, v, texto, NULL, epochs,
                                    model_path);
        free(texto);
        if (perda == CONT_DUPLICADO) {
            if (rename(origem, destino) != 0) {
                if (res)
                    res->erros++;
            } else if (res) {
                res->duplicados++;
            }
        } else if (perda < 0.0) {
            /* Erro no treino: fica na pasta, para tentar de novo. */
            if (res)
                res->erros++;
        } else {
            /* Salva de novo com a lr original: o treino contínuo
             * salva o modelo com a lr reduzida (ver
             * auto_aprender_troca) e a lr do arquivo cairia pela
             * metade a cada arquivo observado. O salvamento é
             * atômico: se o processo morrer no meio, o modelo
             * antigo fica intacto. */
            if (model_path && cont_save_atomic(net, v, model_path) != 0) {
                if (res)
                    res->erros++;
                continue;
            }
            if (rename(origem, destino) != 0) {
                if (res)
                    res->erros++;
            } else if (res) {
                res->treinados++;
            }
        }
    }
    for (i = 0; i < n; i++)
        free(nomes[i]);
    free(nomes);
    return total;
}

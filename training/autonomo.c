/* ABR — Artificial Brain Runtime
 * training/autonomo.c — Treino autônomo (etapa v0.9.3)
 *
 * Ver MODELO.md §21: aprender das conversas (com validação por
 * não-correção) e treinar sozinho com .txt novos numa pasta.
 * Reutiliza o treino contínuo (`cont_train_new_text`): dedup por
 * hash FNV-1a, lr reduzida, checkpoint a cada 10 épocas.
 */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "training/autonomo.h"
#include "training/continuous.h"
#include "network/tags_abr.h"

void auto_init(AutoAprendiz *a)
{
    if (!a)
        return;
    memset(a, 0, sizeof(*a));
    a->forca = 1.0;
}

static int auto_vincular_modelo(AutoAprendiz *a, const char *model_path)
{
    const char *path = model_path ? model_path : "";
    size_t n;
    if (!a)
        return -1;
    n = strlen(path);
    if (n >= sizeof(a->modelo_path)) {
        a->persistencia_bloqueada = 1;
        return -1;
    }
    if (a->modelo_vinculado) {
        if (strcmp(a->modelo_path, path) != 0) {
            a->persistencia_bloqueada = 1;
            return AUTO_ESTADO_MODELO_DIFERENTE;
        }
        return 0;
    }
    memcpy(a->modelo_path, path, n + 1);
    a->modelo_vinculado = 1;
    return 0;
}

/* O sidecar é versionado e substituído por rename atômico; o arquivo
 * temporário e o diretório pai são sincronizados para persistir a troca. */
static int auto_estado_caminhos(const char *log_path, char *path,
                                size_t path_size, char *tmp,
                                size_t tmp_size)
{
    int n;
    if (!log_path || !*log_path || !path || !tmp)
        return -1;
    n = snprintf(path, path_size, "%s.pendentes", log_path);
    if (n < 0 || (size_t)n >= path_size)
        return -1;
    n = snprintf(tmp, tmp_size, "%s.tmp.XXXXXX", path);
    return n >= 0 && (size_t)n < tmp_size ? 0 : -1;
}

#ifdef ABR_AUTONOMO_TESTING
static int auto_estado_falha_teste;

void auto_estado_teste_falha(int etapa)
{
    auto_estado_falha_teste = etapa;
}
#endif

static int auto_estado_fsync(int fd)
{
#ifdef ABR_AUTONOMO_TESTING
    if (auto_estado_falha_teste == AUTO_ESTADO_TESTE_FALHA_FSYNC) {
        errno = EIO;
        return -1;
    }
#endif
    return fsync(fd);
}

static int auto_estado_fsync_diretorio_fd(int fd)
{
#ifdef ABR_AUTONOMO_TESTING
    if (auto_estado_falha_teste ==
        AUTO_ESTADO_TESTE_FALHA_FSYNC_DIRETORIO) {
        errno = EIO;
        return -1;
    }
#endif
    return fsync(fd);
}

static int auto_estado_sincronizar_diretorio(const char *path)
{
    char diretorio[1200];
    const char *barra;
    size_t n;
    int fd, rc, erro;
    if (!path)
        return -1;
    barra = strrchr(path, '/');
    if (!barra) {
        diretorio[0] = '.';
        diretorio[1] = '\0';
    } else if (barra == path) {
        diretorio[0] = '/';
        diretorio[1] = '\0';
    } else {
        n = (size_t)(barra - path);
        if (n >= sizeof(diretorio)) {
            errno = ENAMETOOLONG;
            return -1;
        }
        memcpy(diretorio, path, n);
        diretorio[n] = '\0';
    }
    fd = open(diretorio, O_RDONLY);
    if (fd < 0)
        return -1;
    rc = auto_estado_fsync_diretorio_fd(fd);
    erro = errno;
    (void)close(fd);
    errno = erro;
    return rc;
}

static int auto_estado_rename(const char *temporario, const char *destino)
{
#ifdef ABR_AUTONOMO_TESTING
    if (auto_estado_falha_teste == AUTO_ESTADO_TESTE_FALHA_RENAME) {
        errno = EIO;
        return -1;
    }
#endif
    return rename(temporario, destino);
}

static int auto_escrever_u32(FILE *f, uint32_t valor)
{
    unsigned char b[4];
    b[0] = (unsigned char)(valor & 0xffu);
    b[1] = (unsigned char)((valor >> 8) & 0xffu);
    b[2] = (unsigned char)((valor >> 16) & 0xffu);
    b[3] = (unsigned char)((valor >> 24) & 0xffu);
    return fwrite(b, 1, sizeof(b), f) == sizeof(b) ? 0 : -1;
}

static int auto_ler_u32(FILE *f, uint32_t *valor)
{
    unsigned char b[4];
    if (!valor || fread(b, 1, sizeof(b), f) != sizeof(b))
        return -1;
    *valor = (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
             ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return 0;
}

static int auto_escrever_texto(FILE *f, const char *texto, size_t cap)
{
    const char *fim;
    size_t n;
    if (!f || !texto || !(fim = (const char *)memchr(texto, '\0', cap)))
        return -1;
    n = (size_t)(fim - texto);
    if (n > UINT32_MAX || auto_escrever_u32(f, (uint32_t)n) != 0)
        return -1;
    return n == 0 || fwrite(texto, 1, n, f) == n ? 0 : -1;
}

static int auto_ler_texto(FILE *f, char *texto, size_t cap)
{
    uint32_t n;
    if (!f || !texto || cap == 0 || auto_ler_u32(f, &n) != 0 ||
        (size_t)n >= cap)
        return -1;
    if (n && fread(texto, 1, n, f) != n)
        return -1;
    if (n && memchr(texto, '\0', n) != NULL)
        return -1;
    texto[n] = '\0';
    return 0;
}

static int auto_forca_valida(double forca)
{
    return isfinite(forca) && forca > 0.0 && forca <= 100.0;
}

int auto_salvar_estado(const AutoAprendiz *a, const char *log_path,
                       const char *model_path)
{
    static const unsigned char magic[8] = {'A','B','R','A','U','T','0','1'};
    char path[1200], tmp[1220];
    FILE *f = NULL;
    int fd;
    size_t i;
    int ok = 1;
    const char *modelo = model_path ? model_path : "";
    if (!a)
        return -1;
    if (!log_path)
        return 0;
    if (a->persistencia_bloqueada ||
        strlen(modelo) >= AUTO_MODELO_PATH_MAX ||
        (a->modelo_vinculado && strcmp(a->modelo_path, modelo) != 0) ||
        a->n_recuperacao > AUTO_RECUPERACAO_MAX ||
        (a->tem_pendente != 0 && a->tem_pendente != 1) ||
        (a->tem_pendente && !a->fala[0]) ||
        !auto_forca_valida(a->forca) ||
        auto_estado_caminhos(log_path, path, sizeof(path), tmp,
                             sizeof(tmp)) != 0)
        return -1;
    if (!a->tem_pendente && a->n_recuperacao == 0) {
        if (remove(path) != 0) {
            if (errno == ENOENT)
                return 0;
            return -1;
        }
        if (auto_estado_sincronizar_diretorio(path) != 0)
            return AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO;
        return 0;
    }
    fd = mkstemp(tmp);
    if (fd < 0)
        return -1;
    f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        remove(tmp);
        return -1;
    }
    if (fwrite(magic, 1, sizeof(magic), f) != sizeof(magic) ||
        auto_escrever_u32(f, 2) != 0 ||
        auto_escrever_texto(f, modelo, AUTO_MODELO_PATH_MAX) != 0 ||
        auto_escrever_u32(f, (uint32_t)a->tem_pendente) != 0 ||
        auto_escrever_u32(f, (uint32_t)a->n_recuperacao) != 0 ||
        fwrite(&a->forca, sizeof(a->forca), 1, f) != 1)
        ok = 0;
    if (ok && a->tem_pendente &&
        (auto_escrever_texto(f, a->fala, sizeof(a->fala)) != 0 ||
         auto_escrever_texto(f, a->resposta, sizeof(a->resposta)) != 0))
        ok = 0;
    for (i = 0; ok && i < a->n_recuperacao; i++) {
        const AutoTrocaRecuperacao *p = &a->recuperacao[i];
        if (!p->fala[0] || !auto_forca_valida(p->forca) ||
            fwrite(&p->forca, sizeof(p->forca), 1, f) != 1 ||
            auto_escrever_texto(f, p->fala, sizeof(p->fala)) != 0 ||
            auto_escrever_texto(f, p->resposta,
                                sizeof(p->resposta)) != 0) {
            ok = 0;
        }
    }
    if (fflush(f) != 0)
        ok = 0;
    if (ok && auto_estado_fsync(fileno(f)) != 0)
        ok = 0;
    if (fclose(f) != 0)
        ok = 0;
    if (!ok || auto_estado_rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    if (auto_estado_sincronizar_diretorio(path) != 0)
        return AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO;
    return 0;
}

int auto_carregar_estado(AutoAprendiz *a, const char *log_path,
                         const char *model_path)
{
    static const unsigned char magic[8] = {'A','B','R','A','U','T','0','1'};
    unsigned char lido[8];
    char path[1200], tmp[1220];
    AutoAprendiz estado;
    FILE *f = NULL;
    uint32_t versao, tem_pendente, n_recuperacao;
    char modelo_salvo[AUTO_MODELO_PATH_MAX];
    const char *modelo_atual = model_path ? model_path : "";
    size_t i;
    int c;
    if (!a)
        return -1;
    if (a->persistencia_bloqueada ||
        auto_vincular_modelo(a, model_path) != 0)
        return -1;
    if (!log_path)
        return 0;
    if (auto_estado_caminhos(log_path, path, sizeof(path), tmp,
                             sizeof(tmp)) != 0) {
        a->persistencia_bloqueada = 1;
        goto falha;
    }
    f = fopen(path, "rb");
    if (!f) {
        if (errno == ENOENT)
            return 0;
        goto falha;
    }
    auto_init(&estado);
    if (fread(lido, 1, sizeof(lido), f) != sizeof(lido) ||
        memcmp(lido, magic, sizeof(magic)) != 0 ||
        auto_ler_u32(f, &versao) != 0)
        goto falha;
    if (versao == 1) {
        if (fclose(f) != 0) {
            f = NULL;
            goto falha;
        }
        f = NULL;
        a->persistencia_bloqueada = 1;
        return AUTO_ESTADO_MODELO_SEM_VINCULO;
    }
    if (versao != 2 ||
        auto_ler_texto(f, modelo_salvo, sizeof(modelo_salvo)) != 0 ||
        auto_ler_u32(f, &tem_pendente) != 0 || tem_pendente > 1 ||
        auto_ler_u32(f, &n_recuperacao) != 0 ||
        n_recuperacao > AUTO_RECUPERACAO_MAX ||
        fread(&estado.forca, sizeof(estado.forca), 1, f) != 1 ||
        !auto_forca_valida(estado.forca))
        goto falha;
    estado.tem_pendente = (int)tem_pendente;
    estado.n_recuperacao = (size_t)n_recuperacao;
    if (estado.tem_pendente &&
        (auto_ler_texto(f, estado.fala, sizeof(estado.fala)) != 0 ||
         !estado.fala[0] ||
         auto_ler_texto(f, estado.resposta,
                        sizeof(estado.resposta)) != 0))
        goto falha;
    for (i = 0; i < estado.n_recuperacao; i++) {
        AutoTrocaRecuperacao *p = &estado.recuperacao[i];
        if (fread(&p->forca, sizeof(p->forca), 1, f) != 1 ||
            !auto_forca_valida(p->forca) ||
            auto_ler_texto(f, p->fala, sizeof(p->fala)) != 0 ||
            !p->fala[0] ||
            auto_ler_texto(f, p->resposta,
                           sizeof(p->resposta)) != 0)
            goto falha;
    }
    c = fgetc(f);
    if (c != EOF || ferror(f))
        goto falha;
    if (fclose(f) != 0) {
        f = NULL;
        goto falha;
    }
    f = NULL;
    if (strcmp(modelo_salvo, modelo_atual) != 0) {
        snprintf(a->modelo_path, sizeof(a->modelo_path), "%s",
                 modelo_salvo);
        a->modelo_vinculado = 1;
        a->persistencia_bloqueada = 1;
        return AUTO_ESTADO_MODELO_DIFERENTE;
    }
    snprintf(estado.modelo_path, sizeof(estado.modelo_path), "%s",
             modelo_atual);
    estado.modelo_vinculado = 1;
    *a = estado;
    return 0;

falha:
    if (f)
        fclose(f);
    a->persistencia_bloqueada = 1;
    return -1;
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
static int carregar_copia_modelo(const char *path,
                                 AutoregressiveNet *net, Vocabulary *v);
static int auto_guard_caminho(const char *model_path,
                              char *base, size_t base_size);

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

static int auto_aprender_troca_forca_impl(
                        AutoregressiveNet *net, Vocabulary *v,
                        const char *log_path, const char *model_path,
                        const char *fala, const char *resposta,
                        double forca, int registrar_log)
{
    char texto[AUTO_TEXTO_TROCA_MAX];
    char base_path[1200];
    AutoregressiveNet base;
    Vocabulary vb;
    int base_carregada = 0;
    int retorno = -1;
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
    /* O log registra a troca mesmo se o treino falhar; a tentativa
     * posterior usa a fila sem duplicar essa linha. */
    if (registrar_log && log_path)
        auto_log_troca(log_path, fala, resposta);
    if (!net || !v)
        return 0; /* sem modelo: só logou */
    if (ar_hash_has(net, cont_hash(texto, strlen(texto))))
        return 1;
    /* Treina uma cópia: falha de otimização ou de checkpoint não pode
     * deixar pesos/hash parcialmente alterados na rede ativa. */
    if (auto_guard_caminho(model_path, base_path,
                           sizeof(base_path)) != 0)
        return -1;
    if (ar_save(net, v, base_path) == 0) {
        if (carregar_copia_modelo(base_path, &base, &vb) != 0)
            goto fim;
    } else {
        /* Uma rede recém-inicializada ainda não tem matrizes para
         * serializar. Nesse caso específico, a cópia vazia pode ser
         * reconstruída com a mesma arquitetura padrão. */
        if (net->vocab_cap != 0 || net->char_mode || net->formato_tags ||
            net->attn || net->mlp_h != 0 || net->n_text_hashes != 0 ||
            vocab_size(v) > 2)
            goto fim;
        memset(&base, 0, sizeof(base));
        memset(&vb, 0, sizeof(vb));
        if (vocab_init(&vb, 0) != 0)
            goto fim;
        if (ar_init(&base, net->context, net->dim, net->lr) != 0) {
            vocab_free(&vb);
            memset(&vb, 0, sizeof(vb));
            goto fim;
        }
        base.trained_tokens = net->trained_tokens;
        base.epochs = net->epochs;
    }
    base_carregada = 1;
    /* Neuromodulação (três fatores): a saliência da troca escala
     * épocas e lr. Rotina calma treina fraco (é a deriva que se
     * quer frear); correção/novidade treina forte. Nunca zero. */
    {
        int epocas;
        float lr_original = base.lr;
        if (forca < 0.35) forca = 0.35;
        if (forca > 2.2) forca = 2.2;
        epocas = (int)(AUTO_TREINO_EPOCAS * forca + 0.5);
        if (epocas < 1) epocas = 1;
        if (epocas > 2 * AUTO_TREINO_EPOCAS)
            epocas = 2 * AUTO_TREINO_EPOCAS;
        base.lr = lr_original * (float)(0.5 + 0.5 * forca);
        perda = cont_train_new_text(&base, &vb, texto, NULL,
                                    epocas, NULL);
        base.lr = lr_original;
    }
    if (perda == CONT_DUPLICADO) {
        retorno = 1;
        goto fim;
    }
    if (!isfinite(perda) || perda < 0.0)
        goto fim;
    if (model_path && cont_save_atomic(&base, &vb, model_path) != 0)
        goto fim;
    ar_free(net);
    vocab_free(v);
    *net = base;
    *v = vb;
    memset(&base, 0, sizeof(base));
    memset(&vb, 0, sizeof(vb));
    base_carregada = 0;
    retorno = 0;

fim:
    if (base_carregada) {
        ar_free(&base);
        vocab_free(&vb);
    }
    remove(base_path);
    {
        char tmp[1220];
        int n = snprintf(tmp, sizeof(tmp), "%s.tmp", base_path);
        if (n > 0 && (size_t)n < sizeof(tmp))
            remove(tmp);
    }
    return retorno;
}

int auto_aprender_troca_forca(AutoregressiveNet *net, Vocabulary *v,
                        const char *log_path, const char *model_path,
                        const char *fala, const char *resposta,
                        double forca)
{
    return auto_aprender_troca_forca_impl(net, v, log_path, model_path,
                                          fala, resposta, forca, 1);
}

static int auto_enfileirar_recuperacao(AutoAprendiz *a,
                                       const char *fala,
                                       const char *resposta,
                                       double forca)
{
    AutoTrocaRecuperacao *p;
    if (!a || !fala || !*fala ||
        a->n_recuperacao >= AUTO_RECUPERACAO_MAX)
        return -1;
    p = &a->recuperacao[a->n_recuperacao++];
    snprintf(p->fala, sizeof(p->fala), "%s", fala);
    snprintf(p->resposta, sizeof(p->resposta), "%s",
             resposta ? resposta : "");
    p->forca = forca;
    return 0;
}

static void auto_remover_recuperacao(AutoAprendiz *a, size_t indice)
{
    if (!a || indice >= a->n_recuperacao)
        return;
    if (indice + 1 < a->n_recuperacao)
        memmove(&a->recuperacao[indice], &a->recuperacao[indice + 1],
                (a->n_recuperacao - indice - 1) *
                    sizeof(a->recuperacao[0]));
    a->n_recuperacao--;
    memset(&a->recuperacao[a->n_recuperacao], 0,
           sizeof(a->recuperacao[0]));
}

/* Em conversa, tenta no máximo uma troca atrasada por turno; no
 * fechamento tenta todas. Falha mantém a entrada na fila. */
static int auto_tentar_recuperacoes(AutoAprendiz *a,
                                    AutoregressiveNet *net, Vocabulary *v,
                                    const char *log_path,
                                    const char *model_path, int todas)
{
    size_t feitas = 0, limite;
    size_t i = 0;
    int rc = 0;
    if (!a || a->n_recuperacao == 0)
        return 0;
    if (!net || !v)
        return -1;
    limite = todas ? a->n_recuperacao : 1;
    while (i < a->n_recuperacao && feitas < limite) {
        AutoTrocaRecuperacao *p = &a->recuperacao[i];
        int r = auto_aprender_troca_forca_impl(
            net, v, log_path, model_path, p->fala,
            p->resposta[0] ? p->resposta : NULL, p->forca, 0);
        feitas++;
        if (r < 0) {
            rc = -1;
            i++;
        } else {
            if (r == 0)
                a->aprendeu_alguma = 1;
            auto_remover_recuperacao(a, i);
        }
    }
    return rc;
}

int auto_troca(AutoAprendiz *a, AutoregressiveNet *net, Vocabulary *v,
               const char *log_path, const char *model_path,
               const char *fala, const char *resposta)
{
    int rc, persistencia;
    if (!a || !fala || !*fala || a->persistencia_bloqueada ||
        auto_vincular_modelo(a, model_path) != 0)
        return -1;
    rc = auto_tentar_recuperacoes(a, net, v, log_path,
                                  model_path, 0);
    if (a->tem_pendente) {
        int corrigida = auto_eh_correcao(fala);
        int recusa = auto_eh_recusa(a->resposta);
        double forca = a->forca;
        int r;
        if (corrigida && forca < 1.8)
            forca = 1.8;
        r = auto_aprender_troca_forca(
            net, v, log_path, model_path, a->fala,
            (corrigida || recusa) ? NULL : a->resposta, forca);
        if (r < 0) {
            rc = -1;
            if (auto_enfileirar_recuperacao(
                    a, a->fala,
                    (corrigida || recusa) ? NULL : a->resposta,
                    forca) != 0)
                return -1;
        } else if (r == 0 && net) {
            a->aprendeu_alguma = 1;
        }
    }
    snprintf(a->fala, sizeof(a->fala), "%s", fala);
    if (resposta)
        snprintf(a->resposta, sizeof(a->resposta), "%s", resposta);
    else
        a->resposta[0] = '\0';
    a->tem_pendente = 1;
    if (log_path) {
        persistencia = auto_salvar_estado(a, log_path, model_path);
        if (persistencia == AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO)
            rc = persistencia;
        else if (persistencia != 0)
            rc = -1;
    }
    return rc;
}

int auto_fechar_sessao(AutoAprendiz *a, AutoregressiveNet *net,
                       Vocabulary *v, const char *log_path,
                       const char *model_path)
{
    int r, rc, persistencia;
    if (!a)
        return 0;
    if (a->persistencia_bloqueada ||
        auto_vincular_modelo(a, model_path) != 0)
        return -1;
    rc = auto_tentar_recuperacoes(a, net, v, log_path,
                                  model_path, 1);
    if (!a->tem_pendente) {
        if (log_path) {
            persistencia = auto_salvar_estado(a, log_path, model_path);
            if (persistencia != 0)
                return persistencia;
        }
        return rc;
    }
    /* A última resposta nunca foi validada: treina só a fala. */
    r = auto_aprender_troca_forca(net, v, log_path, model_path,
                                  a->fala, NULL, a->forca);
    if (r < 0) {
        if (auto_enfileirar_recuperacao(a, a->fala, NULL,
                                        a->forca) != 0)
            return -1;
        a->tem_pendente = 0;
        if (log_path) {
            persistencia = auto_salvar_estado(a, log_path, model_path);
            if (persistencia != 0)
                return persistencia;
        }
        return -1;
    }
    a->tem_pendente = 0;
    if (r == 0 && net)
        a->aprendeu_alguma = 1;
    if (log_path) {
        persistencia = auto_salvar_estado(a, log_path, model_path);
        if (persistencia == AUTO_ESTADO_FSYNC_DIRETORIO_INCIERTO)
            rc = persistencia;
        else if (persistencia != 0)
            rc = -1;
    }
    return rc;
}


static int carregar_copia_modelo(const char *path,
                                 AutoregressiveNet *net, Vocabulary *v)
{
    memset(net, 0, sizeof(*net));
    memset(v, 0, sizeof(*v));
    if (vocab_init(v, 0) != 0)
        return -1;
    if (ar_init(net, 0, 0, 0.0f) != 0) {
        vocab_free(v);
        return -1;
    }
    if (ar_load(net, v, path) != 0) {
        ar_free(net);
        vocab_free(v);
        return -1;
    }
    return 0;
}

static unsigned long auto_guard_serial;

static int auto_guard_caminho(const char *model_path,
                              char *base, size_t base_size)
{
    long pid = (long)getpid();
    unsigned long serial = ++auto_guard_serial;
    int n;
    if (model_path && *model_path) {
        n = snprintf(base, base_size, "%s.guard-%ld-%lu-base.bin",
                     model_path, pid, serial);
    } else {
        n = snprintf(base, base_size,
                     ".abr-guard-%ld-%lu-base.bin", pid, serial);
    }
    return n >= 0 && (size_t)n < base_size ? 0 : -1;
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

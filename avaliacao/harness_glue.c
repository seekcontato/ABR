/* harness_glue.c — caminho real de conversa, sem contaminação:
 * ment_reply não salva nada; quem treina/salva é o loop do
 * conversar no main.c, que aqui não roda. Memória fresca. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "avaliacao/harness_glue.h"
#include "cognition/modelos_ligacao.h"
#include "mental/simulation.h"
#include "language/vocabulary.h"
#include "identity/identity.h"

static KnowledgeBase kb;
static Memory mem;
static AutoregressiveNet net;
static Vocabulary vocab;
static CogEngine eng;
static Identity identidade;
static ModelosPecas modelos;
static int modelos_ligar_flag = -1; /* -1 = vale ABR_MODELOS */
static int pronto = 0;

void abr_harness_definir_modelos(int ligar)
{
    modelos_ligar_flag = ligar ? 1 : 0;
}

static char *ler_arquivo(const char *caminho)
{
    FILE *f = fopen(caminho, "rb");
    long n;
    char *buf;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    buf = (char *)malloc((size_t)n + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[n] = '\0';
    fclose(f);
    return buf;
}

int abr_harness_init(const char *modelo, const char *conceitos,
                     const char *memoria)
{
    char *txt;
    (void)memoria; /* memória fresca de propósito */
    if (pronto)
        return 1;
    kb_init(&kb);
    txt = ler_arquivo(conceitos);
    if (txt) {
        kb_parse(&kb, txt);
        free(txt);
    }
    mem_init(&mem);
    ar_init(&net, 0, 0, 0);
    vocab_init(&vocab, 0);
    if (ar_load(&net, &vocab, modelo) != 0)
        return 0;
    cog_init(&eng, &kb, &mem, &net, &vocab);
    /* Ablação com/sem os quatro modelos pequenos no turno: a
     * flag (--modelos/--sem-modelos) manda; sem flag, a env
     * ABR_MODELOS; padrão ligado, carregando os .bin da pasta
     * do modelo, do cwd ou de ~/workspace (onde os entregues
     * moram). A linha impressa declara o que ligou. */
    {
        int ligar = modelos_ligar_flag >= 0
                        ? modelos_ligar_flag
                        : modelos_env_ligado();
        if (ligar) {
            char extra[512] = "";
            const char *home = getenv("HOME");
            if (home && *home)
                snprintf(extra, sizeof(extra), "%s/workspace",
                         home);
            /* Flag explícita vence a env. */
            if (modelos_ligar_flag == 1)
                modelos_carregar_forcado_ex(
                    &modelos, modelo, extra[0] ? extra : NULL, 0);
            else
                modelos_carregar_ex(&modelos, modelo,
                                    extra[0] ? extra : NULL, 0);
            modelos_ligar(&modelos, &eng);
        } else {
            printf("modelos pequenos: desligados na ablação "
                   "(--sem-modelos/ABR_MODELOS=0).\n");
        }
    }
    /* Mesmo caminho do conversar: identidade formalizada anexada,
     * senão a sonda de identidade mede um ABR sem identidade que
     * não é o do telefone. */
    id_init_default(&identidade);
    cog_attach_identity(&eng, &identidade);
    pronto = 1;
    return 1;
}

int abr_harness_responder(const char *pergunta, char *resposta,
                          size_t cap)
{
    ChatReply chat;
    MentResult res;
    if (!pronto || !pergunta || !resposta || cap == 0)
        return 0;
    if (ment_reply(&eng, pergunta, &chat, &res) != 0)
        return 0;
    strncpy(resposta, res.answer, cap - 1);
    resposta[cap - 1] = '\0';
    return 1;
}

void abr_harness_reset(void)
{
    if (!pronto)
        return;
    mem_free(&mem);
    mem_init(&mem);
    ch_init(&eng.ch);
    emocao_init(&eng.emocao);
    pref_init(&eng.preferencias);
    cog_attach_identity(&eng, &identidade);
}

void abr_harness_fim(void)
{
    modelos_liberar(&modelos);
    pronto = 0;
}

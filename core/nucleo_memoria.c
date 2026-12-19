/* ABR — Artificial Brain Runtime
 * core/nucleo_memoria.c — Persistência da memória do núcleo (v1.0.0)
 *
 * Ver nucleo_memoria.h para o formato. A escrita é em fluxo com
 * checksum rolante (nunca se materializa o arquivo inteiro em
 * memória); a leitura carrega o payload (proporcional à população
 * viva — uns 500 KB com 2.000 neurônios) e só o interpreta depois
 * de conferir o checksum. A carga é atômica: tudo é montado em
 * estruturas temporárias e só passa para as do chamador quando o
 * arquivo inteiro foi validado.
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nucleo_memoria.h"

#define NUCLEO_MAGIC "ABRNUC01"
#define NUCLEO_CABECALHO_BYTES 64
/* Teto de sanidade do payload: o arquivo de uma população viva
 * nunca chega perto disso (2.000 neurônios ~ 500 KB; 5M cheios
 * seriam ~400 MB — acima do teto, o que é outro problema). */
#define NUCLEO_PAYLOAD_MAX ((uint64_t)1 << 31)

#ifdef ABR_NUCLEO_MEMORIA_TESTING
static int nucleo_falha_teste;

void nucleo_memoria_teste_falha(int etapa)
{
    nucleo_falha_teste = etapa;
}
#endif

static int nucleo_flush(FILE *f)
{
#ifdef ABR_NUCLEO_MEMORIA_TESTING
    if (nucleo_falha_teste == NUCLEO_MEMORIA_TESTE_FALHA_FLUSH) {
        errno = ENOSPC;
        return -1;
    }
#endif
    return fflush(f);
}

static int nucleo_rename(const char *temporario, const char *destino)
{
#ifdef ABR_NUCLEO_MEMORIA_TESTING
    if (nucleo_falha_teste == NUCLEO_MEMORIA_TESTE_FALHA_RENAME) {
        errno = EIO;
        return -1;
    }
#endif
    return rename(temporario, destino);
}

/* --- checksum FNV-1a (32 bits) --- */

static uint32_t nucleo_fnv(const unsigned char *p, size_t n,
                           uint32_t h)
{
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* --- escrita em fluxo --- */

typedef struct {
    FILE *f;
    uint32_t fnv;
    uint64_t n;
    int erro;
} NucleoEscritor;

static void nw_bytes(NucleoEscritor *w, const void *p, size_t n)
{
    if (w->erro)
        return;
    if (n > 0 && fwrite(p, 1, n, w->f) != n) {
        w->erro = 1;
        return;
    }
    w->fnv = nucleo_fnv((const unsigned char *)p, n, w->fnv);
    w->n += (uint64_t)n;
}

static void nw_u32(NucleoEscritor *w, uint32_t v)
{
    nw_bytes(w, &v, sizeof v);
}

static void nw_i32(NucleoEscritor *w, int32_t v)
{
    nw_bytes(w, &v, sizeof v);
}

static void nw_u64(NucleoEscritor *w, uint64_t v)
{
    nw_bytes(w, &v, sizeof v);
}

static void nw_f64(NucleoEscritor *w, double v)
{
    nw_bytes(w, &v, sizeof v);
}

/* --- leitura com cursor e checagem de limites --- */

typedef struct {
    const unsigned char *p;
    size_t n;
    size_t pos;
    int erro;
} NucleoLeitor;

static void nr_bytes(NucleoLeitor *r, void *dst, size_t n)
{
    if (r->erro)
        return;
    if (n > r->n - r->pos) {
        r->erro = 1;
        return;
    }
    memcpy(dst, r->p + r->pos, n);
    r->pos += n;
}

static uint32_t nr_u32(NucleoLeitor *r)
{
    uint32_t v = 0;
    nr_bytes(r, &v, sizeof v);
    return v;
}

static int32_t nr_i32(NucleoLeitor *r)
{
    int32_t v = 0;
    nr_bytes(r, &v, sizeof v);
    return v;
}

static uint64_t nr_u64(NucleoLeitor *r)
{
    uint64_t v = 0;
    nr_bytes(r, &v, sizeof v);
    return v;
}

static double nr_f64(NucleoLeitor *r)
{
    double v = 0.0;
    nr_bytes(r, &v, sizeof v);
    return v;
}

/* --- contagens --- */

size_t nucleo_n_rotulos(const Brain *b)
{
    size_t i, n = 0;
    if (!b)
        return 0;
    for (i = 0; i < b->web.n_neurons; i++)
        if (brain_word_label(b, (int)i) >= 0)
            n++;
    return n;
}

size_t nucleo_n_rotulos_n5(const Nucleo5 *n)
{
    size_t i, c = 0;
    if (!n)
        return 0;
    for (i = 0; i < n->token_cap; i++)
        if (n->token_palavra[i] >= 0)
            c++;
    return c;
}

/* --- seção do núcleo float (Brain + Life) --- */

static void nucleo_salvar_float(NucleoEscritor *w, const Brain *b,
                                const Life *vida)
{
    size_t i;
    uint64_t n_neurons = b ? b->web.n_neurons : 0;
    uint64_t n_synapses = b ? b->web.n_synapses : 0;

    nw_u64(w, b ? b->step_count : 0);
    nw_u64(w, b ? b->total_firings : 0);
    nw_f64(w, b ? b->activity : 0.0);
    /* Contadores de vida (nascimento/substituição). */
    nw_u64(w, vida ? vida->rest_cycles : 0);
    nw_u64(w, vida ? vida->decayed : 0);
    nw_u64(w, vida ? vida->pruned : 0);
    nw_u64(w, vida ? vida->born : 0);
    nw_u64(w, vida ? vida->replaced : 0);
    /* Regiões (nome + id, na ordem). */
    nw_u32(w, b ? (uint32_t)b->web.n_regions : 0);
    for (i = 0; b && i < b->web.n_regions; i++) {
        char nome[WEB_REGION_NAME_LEN];
        /* O nome já é um campo de 32 B com NUL: cópia exata. */
        memcpy(nome, b->web.regions[i].name, sizeof nome);
        nw_bytes(w, nome, sizeof nome);
        nw_i32(w, b->web.regions[i].id);
    }
    /* Neurônios: estado completo + rótulo de palavra. */
    nw_u64(w, n_neurons);
    for (i = 0; b && i < n_neurons; i++) {
        const Neuron *n = &b->web.neurons[i];
        nw_i32(w, n->id);
        nw_f64(w, n->potential);
        nw_f64(w, n->threshold);
        nw_f64(w, n->activation);
        nw_f64(w, n->energy);
        nw_f64(w, n->fatigue);
        nw_i32(w, n->resting);
        nw_i32(w, n->refractory);
        nw_u64(w, n->age);
        nw_u64(w, n->fired_count);
        nw_i32(w, n->specialization);
        nw_i32(w, n->region);
        nw_f64(w, n->input_acc);
        nw_i32(w, brain_word_label(b, (int)i));
    }
    /* Sinapses: estado completo. */
    nw_u64(w, n_synapses);
    for (i = 0; b && i < n_synapses; i++) {
        const Synapse *s = &b->web.synapses[i];
        nw_i32(w, s->from);
        nw_i32(w, s->to);
        nw_f64(w, s->weight);
        nw_f64(w, s->plasticity);
        nw_i32(w, s->direction);
        nw_i32(w, s->active);
        nw_u64(w, s->use_count);
        nw_u64(w, s->last_step);
    }
    /* Fileira de ativação (só os ids — os carimbos renascem no
     * passo seguinte; quem estava ativo volta a ser tocado). */
    nw_u64(w, b ? (uint64_t)b->n_active : 0);
    for (i = 0; b && i < b->n_active; i++)
        nw_i32(w, b->active_list[i]);
}

/* Reconstrói o núcleo float a partir do leitor. O Brain `b` deve
 * estar inicializado e VAZIO (brain_init). Retorna 0 ou -1. */
static int nucleo_carregar_float(NucleoLeitor *r, Brain *b, Life *vida)
{
    uint64_t step_count, total_firings, n_neurons, n_synapses,
        n_active, i;
    double activity;
    uint32_t n_regions, ri;
    Life ltmp;

    step_count = nr_u64(r);
    total_firings = nr_u64(r);
    activity = nr_f64(r);
    ltmp.rest_cycles = nr_u64(r);
    ltmp.decayed = nr_u64(r);
    ltmp.pruned = nr_u64(r);
    ltmp.born = nr_u64(r);
    ltmp.replaced = nr_u64(r);
    if (r->erro)
        return -1;
    n_regions = nr_u32(r);
    if (r->erro || n_regions > 64)
        return -1;
    /* Regiões, na ordem (os ids voltam sequenciais). */
    for (ri = 0; ri < n_regions; ri++) {
        char nome[WEB_REGION_NAME_LEN];
        int32_t id;
        nr_bytes(r, nome, sizeof nome);
        id = nr_i32(r);
        if (r->erro || nome[WEB_REGION_NAME_LEN - 1] != '\0')
            return -1;
        if (brain_add_region(b, nome) != id)
            return -1;
    }
    n_neurons = nr_u64(r);
    if (r->erro || n_neurons > (uint64_t)LIFE_MAX_NEURONS)
        return -1;
    /* Neurônios: cria na ordem (id sequencial) e depois reescreve
     * o estado completo numa segunda passada (não se segura
     * ponteiro durante a criação — o array pode realocar). */
    for (i = 0; i < n_neurons; i++) {
        int32_t id, resting, refractory, spec, region, rotulo;
        double potential, threshold, activation, energy, fatigue,
            input_acc;
        uint64_t age, fired_count;
        Neuron *n;
        id = nr_i32(r);
        potential = nr_f64(r);
        threshold = nr_f64(r);
        activation = nr_f64(r);
        energy = nr_f64(r);
        fatigue = nr_f64(r);
        resting = nr_i32(r);
        refractory = nr_i32(r);
        age = nr_u64(r);
        fired_count = nr_u64(r);
        spec = nr_i32(r);
        region = nr_i32(r);
        input_acc = nr_f64(r);
        rotulo = nr_i32(r);
        if (r->erro)
            return -1;
        if (id != (int32_t)i || region < 0 ||
            (uint32_t)region >= n_regions || spec < 0 || spec > 3)
            return -1;
        if (brain_add_neuron(b, region, spec) != (int)i)
            return -1;
        n = web_neuron(&b->web, (int)i);
        if (!n)
            return -1;
        n->potential = potential;
        n->threshold = threshold;
        /* Estado transiente de passo não persiste: a ativação e a
         * entrada acumulada recomeçam zeradas no próximo passo. */
        n->activation = 0.0;
        n->energy = energy;
        n->fatigue = fatigue;
        n->resting = resting;
        n->refractory = refractory;
        n->age = age;
        n->fired_count = fired_count;
        n->input_acc = 0.0;
        (void)activation;
        (void)input_acc;
        if (rotulo >= 0 && brain_set_word_label(b, (int)i, rotulo) != 0)
            return -1;
    }
    n_synapses = nr_u64(r);
    if (r->erro || n_synapses > ((uint64_t)1 << 26))
        return -1;
    /* Sinapses: conecta na ordem (a adjacência de saída é
     * reconstruída pelo web_connect) e depois reescreve o estado. */
    for (i = 0; i < n_synapses; i++) {
        int32_t from, to, direction, active;
        double weight, plasticity;
        uint64_t use_count, last_step;
        int idx;
        Synapse *s;
        from = nr_i32(r);
        to = nr_i32(r);
        weight = nr_f64(r);
        plasticity = nr_f64(r);
        direction = nr_i32(r);
        active = nr_i32(r);
        use_count = nr_u64(r);
        last_step = nr_u64(r);
        if (r->erro)
            return -1;
        if (from < 0 || to < 0 || from == to ||
            (uint64_t)from >= n_neurons || (uint64_t)to >= n_neurons)
            return -1;
        idx = brain_connect(b, from, to, weight);
        if (idx < 0)
            return -1;
        s = web_synapse(&b->web, (size_t)idx);
        if (!s)
            return -1;
        s->plasticity = plasticity;
        s->direction = direction;
        s->active = active;
        s->use_count = use_count;
        s->last_step = last_step;
    }
    n_active = nr_u64(r);
    if (r->erro || n_active > n_neurons)
        return -1;
    /* Contadores do cérebro (depois da criação: o carimbo da
     * fileira usa step_count). */
    b->step_count = step_count;
    b->total_firings = total_firings;
    b->activity = activity;
    *vida = ltmp;
    for (i = 0; i < n_active; i++) {
        int32_t id = nr_i32(r);
        if (r->erro || id < 0 || (uint64_t)id >= n_neurons)
            return -1;
        brain_touch(b, id);
    }
    return r->erro ? -1 : 0;
}

/* --- seção do núcleo compacto (Nucleo5, INT8) --- */

static void nucleo_salvar_n5(NucleoEscritor *w, const Nucleo5 *n)
{
    int r;
    size_t b, i;
    uint64_t n_neuronios = n ? n5_n_neuronios(n) : 0;

    nw_u64(w, n ? n->passos : 0);
    nw_u64(w, n ? n->disparos : 0);
    for (r = 0; r < N5_N_REGIOES; r++)
        nw_u64(w, n ? n->disp_regiao[r] : 0);
    nw_u64(w, n ? (uint64_t)n->degraus : 0);
    nw_i32(w, n ? n->teto_travado : 0);
    nw_u64(w, n ? n->reciclados : 0);
    nw_u64(w, n ? n->podadas : 0);
    nw_u64(w, n ? (uint64_t)n->ram_max_bytes : 0);
    /* Mapa palavra->token (só Tokens carrega rótulo). */
    nw_u64(w, n ? (uint64_t)n->token_cap : 0);
    for (i = 0; n && i < n->token_cap; i++)
        nw_i32(w, n->token_palavra[i]);
    (void)n_neuronios;
    /* Regiões e blocos: arrays crus (o estado vivo, byte a byte). */
    for (r = 0; r < N5_N_REGIOES; r++) {
        size_t n_blocos = n ? n->regiao[r].n_blocos : 0;
        nw_u64(w, n ? (uint64_t)n->regiao[r].n_neuronios : 0);
        nw_u64(w, (uint64_t)n_blocos);
        for (b = 0; b < n_blocos; b++) {
            const N5Bloco *bl = &n->regiao[r].blocos[b];
            size_t nn = bl->n_neuronios;
            size_t total = nn * (size_t)n5_densidade(r);
            nw_u64(w, (uint64_t)nn);
            nw_bytes(w, bl->v, nn * sizeof(int8_t));
            nw_bytes(w, bl->e, nn * sizeof(uint8_t));
            nw_bytes(w, bl->th, nn * sizeof(int8_t));
            nw_bytes(w, bl->fl, nn * sizeof(uint8_t));
            nw_bytes(w, bl->w, total * sizeof(int8_t));
            nw_bytes(w, bl->tgt, total * sizeof(uint16_t));
            nw_bytes(w, bl->tr, total * sizeof(int8_t));
        }
    }
}

/* Reconstrói o compacto a partir do leitor. O Nucleo5 `n` deve
 * estar inicializado e VAZIO (n5_init). Retorna 0 ou -1. */
static int nucleo_carregar_n5(NucleoLeitor *r, Nucleo5 *n)
{
    uint64_t passos, disparos, disp_regiao[N5_N_REGIOES], degraus,
        reciclados, podadas, ram_max_bytes, token_cap;
    int32_t teto_travado;
    int rr;
    size_t b, i;

    passos = nr_u64(r);
    disparos = nr_u64(r);
    for (rr = 0; rr < N5_N_REGIOES; rr++)
        disp_regiao[rr] = nr_u64(r);
    degraus = nr_u64(r);
    teto_travado = nr_i32(r);
    reciclados = nr_u64(r);
    podadas = nr_u64(r);
    ram_max_bytes = nr_u64(r);
    token_cap = nr_u64(r);
    if (r->erro || degraus > N5_MAX_DEGRAUS ||
        token_cap > (uint64_t)N5_BLOCK * N5_MAX_BLOCOS)
        return -1;
    /* Mapa palavra->token (lido antes das regiões porque o teto
     * dele é o nº de neurônios de Tokens, conferido depois). */
    n->token_palavra = NULL;
    n->token_cap = 0;
    if (token_cap > 0) {
        n->token_palavra =
            (int32_t *)malloc(token_cap * sizeof(int32_t));
        if (!n->token_palavra)
            return -1;
        n->token_cap = (size_t)token_cap;
        for (i = 0; i < token_cap; i++) {
            n->token_palavra[i] = nr_i32(r);
            if (r->erro)
                return -1;
        }
    }
    for (rr = 0; rr < N5_N_REGIOES; rr++) {
        uint64_t n_neuronios, n_blocos, soma = 0;
        int dens = n5_densidade(rr);
        n_neuronios = nr_u64(r);
        n_blocos = nr_u64(r);
        if (r->erro || n_blocos > N5_MAX_BLOCOS ||
            n_neuronios > (uint64_t)N5_BLOCK * N5_MAX_BLOCOS)
            return -1;
        for (b = 0; b < (size_t)n_blocos; b++) {
            uint64_t nn;
            size_t total;
            N5Bloco *bl;
            int idx;
            nn = nr_u64(r);
            if (r->erro || nn == 0 || nn > N5_BLOCK)
                return -1;
            soma += nn;
            idx = n5_reservar_bloco(n, rr, (size_t)nn);
            if (idx < 0)
                return -1;
            bl = &n->regiao[rr].blocos[idx];
            total = (size_t)nn * (size_t)dens;
            nr_bytes(r, bl->v, nn * sizeof(int8_t));
            nr_bytes(r, bl->e, nn * sizeof(uint8_t));
            nr_bytes(r, bl->th, nn * sizeof(int8_t));
            nr_bytes(r, bl->fl, nn * sizeof(uint8_t));
            nr_bytes(r, bl->w, total * sizeof(int8_t));
            nr_bytes(r, bl->tgt, total * sizeof(uint16_t));
            nr_bytes(r, bl->tr, total * sizeof(int8_t));
            if (r->erro)
                return -1;
            /* Estado transiente de passo não persiste: só o
             * histórico de vida (já disparou / já reciclado)
             * sobrevive — disparo, pré, ativo e repouso são do
             * passo que passou. */
            {
                size_t k;
                for (k = 0; k < (size_t)nn; k++)
                    bl->fl[k] &= (uint8_t)(N5_FL_JA_DISPAROU |
                                           N5_FL_RECICLADO);
            }
        }
        if (soma != n_neuronios)
            return -1;
    }
    if (n->regiao[N5_TOKENS].n_neuronios != (size_t)token_cap)
        return -1;
    n->passos = passos;
    n->disparos = disparos;
    for (rr = 0; rr < N5_N_REGIOES; rr++)
        n->disp_regiao[rr] = disp_regiao[rr];
    n->degraus = (size_t)degraus;
    n->teto_travado = teto_travado;
    n->reciclados = reciclados;
    n->podadas = podadas;
    if (ram_max_bytes > 0)
        n->ram_max_bytes = (size_t)ram_max_bytes;
    return r->erro ? -1 : 0;
}

/* --- arquivo --- */

int nucleo_salvar(const char *path, const Brain *b, const Life *vida,
                  const Nucleo5 *n5)
{
    FILE *f = NULL;
    NucleoEscritor w;
    unsigned char cab[NUCLEO_CABECALHO_BYTES];
    uint64_t n_nf, n_sf, n_n5, n_s5;
    size_t path_len;
    char *temporario;
    int fd = -1, temp_criado = 0, rc = -1;

    if (!path || !*path)
        return -1;
    path_len = strlen(path);
    if (path_len > SIZE_MAX - sizeof(".tmp.XXXXXX"))
        return -1;
    temporario = (char *)malloc(path_len + sizeof(".tmp.XXXXXX"));
    if (!temporario)
        return -1;
    memcpy(temporario, path, path_len);
    memcpy(temporario + path_len, ".tmp.XXXXXX",
           sizeof(".tmp.XXXXXX"));

    n_nf = b ? (uint64_t)b->web.n_neurons : 0;
    n_sf = b ? (uint64_t)b->web.n_synapses : 0;
    n_n5 = n5 ? (uint64_t)n5_n_neuronios(n5) : 0;
    n_s5 = n5 ? (uint64_t)n5_n_sinapses(n5) : 0;
    fd = mkstemp(temporario);
    if (fd < 0)
        goto fim;
    temp_criado = 1;
    f = fdopen(fd, "wb");
    if (!f)
        goto falha;
    fd = -1; /* a partir daqui o descritor pertence ao FILE */
    /* Cabeçalho provisório (o checksum e o tamanho do payload só
     * existem depois da escrita): reescrito no fim. */
    memset(cab, 0, sizeof cab);
    if (fwrite(cab, 1, sizeof cab, f) != sizeof cab)
        goto falha;
    w.f = f;
    w.fnv = 2166136261u;
    w.n = 0;
    w.erro = 0;
    nucleo_salvar_float(&w, b, vida);
    nucleo_salvar_n5(&w, n5);
    if (w.erro)
        goto falha;
    /* Reescreve o cabeçalho real no início do arquivo. */
    if (fseek(f, 0, SEEK_SET) != 0)
        goto falha;
    memset(cab, 0, sizeof cab);
    memcpy(cab, NUCLEO_MAGIC, 8);
    {
        uint32_t v = NUCLEO_MEMORIA_VERSION;
        uint32_t zero = 0;
        memcpy(cab + 8, &v, 4);
        memcpy(cab + 12, &zero, 4);
        memcpy(cab + 16, &n_nf, 8);
        memcpy(cab + 24, &n_sf, 8);
        memcpy(cab + 32, &n_n5, 8);
        memcpy(cab + 40, &n_s5, 8);
        memcpy(cab + 48, &w.n, 8);
        memcpy(cab + 56, &w.fnv, 4);
        memcpy(cab + 60, &zero, 4);
    }
    if (fwrite(cab, 1, sizeof cab, f) != sizeof cab ||
        nucleo_flush(f) != 0 || fsync(fileno(f)) != 0)
        goto falha;
    if (fclose(f) != 0) {
        f = NULL;
        goto falha;
    }
    f = NULL;
    if (nucleo_rename(temporario, path) != 0)
        goto falha;
    temp_criado = 0;
    rc = 0;
    goto fim;

falha:
    if (f)
        fclose(f);
    if (fd >= 0)
        close(fd);
    if (temp_criado)
        unlink(temporario);
fim:
    free(temporario);
    return rc;
}

int nucleo_carregar(const char *path, Brain *b, Life *vida, Nucleo5 *n5,
                    int *tem_n5)
{
    FILE *f;
    unsigned char cab[NUCLEO_CABECALHO_BYTES];
    uint64_t n_nf, n_sf, n_n5, n_s5, payload;
    uint32_t versao, checksum;
    unsigned char *buf = NULL;
    NucleoLeitor r;
    Brain tmp_b;
    Life tmp_vida;
    Nucleo5 tmp_n5;
    int rc = -1;

    if (tem_n5)
        *tem_n5 = 0;
    if (!path || !b || !vida || !n5)
        return -1;
    f = fopen(path, "rb");
    if (!f)
        return 1; /* sem arquivo: semeie fresco, sem aviso */
    if (fread(cab, 1, sizeof cab, f) != sizeof cab) {
        fclose(f);
        return -1;
    }
    if (memcmp(cab, NUCLEO_MAGIC, 8) != 0) {
        fclose(f);
        return -1;
    }
    memcpy(&versao, cab + 8, 4);
    if (versao != NUCLEO_MEMORIA_VERSION) {
        fclose(f);
        return -1; /* versão incompatível */
    }
    memcpy(&n_nf, cab + 16, 8);
    memcpy(&n_sf, cab + 24, 8);
    memcpy(&n_n5, cab + 32, 8);
    memcpy(&n_s5, cab + 40, 8);
    memcpy(&payload, cab + 48, 8);
    memcpy(&checksum, cab + 56, 4);
    if (n_nf > (uint64_t)LIFE_MAX_NEURONS ||
        n_sf > ((uint64_t)1 << 26) ||
        n_n5 > (uint64_t)N5_BLOCK * N5_MAX_BLOCOS ||
        n_s5 > ((uint64_t)1 << 28) || payload > NUCLEO_PAYLOAD_MAX) {
        fclose(f);
        return -1;
    }
    if (n_nf == 0) {
        /* Arquivo válido mas sem núcleo float: nada a restaurar. */
        fclose(f);
        return -1;
    }
    buf = (unsigned char *)malloc(payload > 0 ? (size_t)payload : 1);
    if (!buf) {
        fclose(f);
        return -1;
    }
    if (payload > 0 && fread(buf, 1, (size_t)payload, f) != payload) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    if (nucleo_fnv(buf, (size_t)payload, 2166136261u) != checksum) {
        free(buf);
        return -1; /* corrompido */
    }
    /* Monta em estruturas temporárias: só passa para as do
     * chamador quando o arquivo inteiro foi validado. */
    brain_init(&tmp_b);
    life_init(&tmp_vida);
    n5_init(&tmp_n5);
    r.p = buf;
    r.n = (size_t)payload;
    r.pos = 0;
    r.erro = 0;
    if (nucleo_carregar_float(&r, &tmp_b, &tmp_vida) != 0)
        goto fim;
    /* A seção compacta sempre existe no payload (mesmo vazia):
     * interpretá-la sempre, senão sobram bytes e a carga falha. */
    if (nucleo_carregar_n5(&r, &tmp_n5) != 0)
        goto fim;
    if (r.pos != r.n)
        goto fim; /* sobra de bytes: arquivo inconsistente */
    *b = tmp_b;
    *vida = tmp_vida;
    *n5 = tmp_n5;
    if (tem_n5)
        *tem_n5 = n5_n_neuronios(&tmp_n5) > 0 ? 1 : 0;
    rc = 0;
fim:
    if (rc != 0) {
        brain_free(&tmp_b);
        n5_free(&tmp_n5);
    }
    free(buf);
    return rc;
}

int nucleo_info(const char *path, size_t *n_float, size_t *s_float,
                size_t *n_n5, size_t *s_n5, long *bytes)
{
    FILE *f;
    unsigned char cab[NUCLEO_CABECALHO_BYTES];
    uint64_t n_nf, n_sf, nn5, ns5, payload;
    uint32_t versao;
    long fim;

    if (!path)
        return -1;
    f = fopen(path, "rb");
    if (!f)
        return -1;
    if (fread(cab, 1, sizeof cab, f) != sizeof cab) {
        fclose(f);
        return -1;
    }
    if (memcmp(cab, NUCLEO_MAGIC, 8) != 0) {
        fclose(f);
        return -1;
    }
    memcpy(&versao, cab + 8, 4);
    if (versao != NUCLEO_MEMORIA_VERSION) {
        fclose(f);
        return -1;
    }
    memcpy(&n_nf, cab + 16, 8);
    memcpy(&n_sf, cab + 24, 8);
    memcpy(&nn5, cab + 32, 8);
    memcpy(&ns5, cab + 40, 8);
    memcpy(&payload, cab + 48, 8);
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    fim = ftell(f);
    fclose(f);
    if (fim < 0 || (uint64_t)fim !=
                       NUCLEO_CABECALHO_BYTES + payload)
        return -1;
    if (n_float)
        *n_float = (size_t)n_nf;
    if (s_float)
        *s_float = (size_t)n_sf;
    if (n_n5)
        *n_n5 = (size_t)nn5;
    if (s_n5)
        *s_n5 = (size_t)ns5;
    if (bytes)
        *bytes = fim;
    return 0;
}

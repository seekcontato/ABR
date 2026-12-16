/* ABR — Assistente Bioinspirado Reativo
 * vm/vm.c — Máquina virtual do cérebro, fase 1 (ver vm/vm.h e
 * VM-CEREBRO.md). Construída sobre os pontos reais do código:
 * n5_injetar (gancho de entrada do núcleo compacto), pontes entre
 * regiões no n5_passo, portão do tálamo e hipocampo episódico do
 * cognition/cerebro_humano.c.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vm/vm.h"

static double clamp(double v, double lo, double hi)
{
    if (!(v >= lo)) /* também pega NaN */
        return lo;
    if (v > hi)
        return hi;
    return v;
}

const char *vm_porta_nome(int porta)
{
    switch (porta) {
    case VM_VISAO:     return "VISAO";
    case VM_AUDICAO:   return "AUDICAO";
    case VM_LINGUAGEM: return "LINGUAGEM";
    case VM_MEMORIA:   return "MEMORIA";
    case VM_ACAO:      return "ACAO";
    case VM_ESTADO:    return "ESTADO";
    default:           return "?";
    }
}

const char *vm_plugin_estado_nome(int estado)
{
    switch (estado) {
    case VM_PLUGIN_DESPLUGADO:        return "desplugado";
    case VM_PLUGIN_PENDENTE_PLUGAR:   return "pendente-plugar";
    case VM_PLUGIN_ATIVO:             return "ativo";
    case VM_PLUGIN_PENDENTE_DESPLUGAR:return "pendente-desplugar";
    case VM_PLUGIN_QUARENTENA:        return "quarentena";
    default:                          return "?";
    }
}

int vm_porta_entrada(int porta)
{
    return porta == VM_VISAO || porta == VM_AUDICAO ||
           porta == VM_LINGUAGEM || porta == VM_MEMORIA;
}

uint32_t vm_feature_id(const char *nome)
{
    /* FNV-1a de 32 bits: determinístico entre sessões. */
    uint32_t h = 2166136261u;
    const unsigned char *p = (const unsigned char *)(nome ? nome : "");
    while (*p) {
        h ^= *p++;
        h *= 16777619u;
    }
    return h;
}

/* Nome válido: sem espaços nem controles (o registro é texto). */
static int nome_valido(const char *nome)
{
    const unsigned char *p;
    if (!nome || !*nome || strlen(nome) >= VM_NOME_MAX)
        return 0;
    for (p = (const unsigned char *)nome; *p; p++) {
        if (*p <= ' ' || *p == 0x7f)
            return 0;
    }
    return 1;
}

/* Contexto/ação: mesmo espírito do nome de característica, mas
 * até 63 bytes (cabe "olhar-esquerda", "vermelho", ...). */
static int nome_acao_valido(const char *nome)
{
    const unsigned char *p;
    if (!nome || !*nome || strlen(nome) >= 64)
        return 0;
    for (p = (const unsigned char *)nome; *p; p++) {
        if (*p <= ' ' || *p == 0x7f || *p == '=')
            return 0;
    }
    return 1;
}

void vm_init(Vm *vm, Nucleo5 *n5, CerebroHumano *ch)
{
    if (!vm)
        return;
    memset(vm, 0, sizeof(*vm));
    vm->n5 = n5;
    vm->ch = ch;
    vm->pref = NULL;
    vm->proximo_id = 1;
}

void vm_ligar_preferencias(Vm *vm, Preferencias *pref)
{
    if (vm)
        vm->pref = pref;
}

static VmPlugin *achar_plugin(Vm *vm, int plugin_id)
{
    int i;
    for (i = 0; i < VM_MAX_PLUGINS; i++)
        if (vm->plugins[i].usado && vm->plugins[i].id == plugin_id)
            return &vm->plugins[i];
    return NULL;
}

static const VmPlugin *achar_plugin_const(const Vm *vm, int plugin_id)
{
    int i;
    for (i = 0; i < VM_MAX_PLUGINS; i++)
        if (vm->plugins[i].usado && vm->plugins[i].id == plugin_id)
            return &vm->plugins[i];
    return NULL;
}

int vm_plugar(Vm *vm, const VmManifesto *m)
{
    VmPlugin *slot = NULL;
    VmOrcamento orc;
    int i;
    size_t j;

    if (!vm || !m || !nome_valido(m->nome))
        return -1;
    if (m->porta < 0 || m->porta >= VM_N_PORTAS)
        return -1;
    if (m->esquema != VM_ESQUEMA)
        return -1;
    orc = m->orcamento;
    if (orc.sinais_por_tick == 0)
        orc.sinais_por_tick = 4;
    if (orc.features_por_sinal == 0)
        orc.features_por_sinal = 16;
    if (orc.ms_por_tick == 0)
        orc.ms_por_tick = 5;
    if (orc.sinais_por_tick < 0 ||
        orc.sinais_por_tick > VM_MAX_SINAIS_FILA ||
        orc.features_por_sinal < 0 ||
        orc.features_por_sinal > VM_MAX_FEATURES_SINAL ||
        orc.ms_por_tick < 0 || orc.ms_por_tick > 100)
        return -1;
    if (m->n_caracteristicas > VM_MAX_FEATURES_SINAL)
        return -1;
    for (j = 0; j < m->n_caracteristicas; j++)
        if (!nome_valido(m->caracteristicas[j]))
            return -1;
    /* Guarda global de RAM: cérebro acima do teto não aceita
     * plugin novo (o orçamento do telefone é o limite real). */
    if (vm->n5 && vm->n5->ram_max_bytes > 0 &&
        n5_bytes(vm->n5) > vm->n5->ram_max_bytes)
        return -1;
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        VmPlugin *p = &vm->plugins[i];
        if (!p->usado) {
            if (!slot)
                slot = p;
            continue;
        }
        if (p->porta == m->porta &&
            strcmp(p->nome, m->nome) == 0 &&
            p->estado != VM_PLUGIN_DESPLUGADO)
            return -1; /* já plugado com esse nome nesta porta */
    }
    if (!slot)
        return -1;
    memset(slot, 0, sizeof(*slot));
    slot->usado = 1;
    slot->id = vm->proximo_id++;
    snprintf(slot->nome, sizeof(slot->nome), "%s", m->nome);
    snprintf(slot->versao, sizeof(slot->versao), "%s",
             m->versao ? m->versao : "0");
    slot->porta = m->porta;
    slot->estado = VM_PLUGIN_PENDENTE_PLUGAR;
    slot->orcamento = orc;
    slot->n_declaradas = m->n_caracteristicas;
    for (j = 0; j < m->n_caracteristicas; j++)
        snprintf(slot->declaradas[j], VM_NOME_MAX, "%s",
                 m->caracteristicas[j]);
    return slot->id;
}

int vm_desplugar(Vm *vm, int plugin_id)
{
    VmPlugin *p = vm ? achar_plugin(vm, plugin_id) : NULL;
    if (!p || p->estado == VM_PLUGIN_DESPLUGADO ||
        p->estado == VM_PLUGIN_PENDENTE_DESPLUGAR)
        return -1;
    p->estado = VM_PLUGIN_PENDENTE_DESPLUGAR;
    return 0;
}

int vm_replugar(Vm *vm, int plugin_id)
{
    VmPlugin *p = vm ? achar_plugin(vm, plugin_id) : NULL;
    if (!p || p->estado != VM_PLUGIN_DESPLUGADO)
        return -1;
    p->estado = VM_PLUGIN_PENDENTE_PLUGAR;
    p->sinais_neste_tick = 0;
    p->candidatos_neste_tick = 0;
    return 0;
}

int vm_reabrir(Vm *vm, int plugin_id)
{
    VmPlugin *p = vm ? achar_plugin(vm, plugin_id) : NULL;
    if (!p || p->estado != VM_PLUGIN_QUARENTENA)
        return -1;
    p->estado = VM_PLUGIN_ATIVO;
    p->violacoes = 0;
    p->sinais_neste_tick = 0;
    p->candidatos_neste_tick = 0;
    return 0;
}

int vm_plugin_estado(const Vm *vm, int plugin_id)
{
    const VmPlugin *p = vm ? achar_plugin_const(vm, plugin_id) : NULL;
    return p ? p->estado : -1;
}

int vm_plugins_ativos(const Vm *vm)
{
    int i, n = 0;
    if (!vm)
        return 0;
    for (i = 0; i < VM_MAX_PLUGINS; i++)
        if (vm->plugins[i].usado &&
            vm->plugins[i].estado == VM_PLUGIN_ATIVO)
            n++;
    return n;
}

static void registrar_violacao(Vm *vm, VmPlugin *p)
{
    size_t i;
    p->violacoes++;
    if (p->violacoes >= VM_VIOLACOES_QUARENTENA &&
        p->estado == VM_PLUGIN_ATIVO) {
        p->estado = VM_PLUGIN_QUARENTENA;
        /* Sinais dele ainda na fila são descartados: a porta
         * fecha já, o cérebro não processa o excedente. */
        i = 0;
        while (i < vm->n_fila) {
            if (vm->fila[i].plugin_id == p->id) {
                memmove(&vm->fila[i], &vm->fila[i + 1],
                        (vm->n_fila - i - 1) * sizeof(VmSinal));
                vm->n_fila--;
                p->sinais_descartados++;
                vm->sinais_descartados_total++;
            } else {
                i++;
            }
        }
    }
}

int vm_enviar(Vm *vm, int plugin_id, const VmFeature *features,
              size_t n_features, double saliencia)
{
    VmPlugin *p;
    VmSinal *s;
    size_t i, n;

    if (!vm || !features || n_features == 0)
        return -1;
    p = achar_plugin(vm, plugin_id);
    if (!p || !vm_porta_entrada(p->porta))
        return -1;
    if (p->estado == VM_PLUGIN_QUARENTENA)
        return -3;
    if (p->estado != VM_PLUGIN_ATIVO)
        return -1; /* cirurgia só vale na fronteira do tick */
    for (i = 0; i < n_features; i++)
        if (!nome_valido(features[i].nome))
            return -1;
    if (p->sinais_neste_tick >= p->orcamento.sinais_por_tick ||
        vm->n_fila >= VM_MAX_SINAIS_FILA) {
        p->sinais_descartados++;
        vm->sinais_descartados_total++;
        registrar_violacao(vm, p);
        return -2;
    }
    n = n_features;
    if (n > (size_t)p->orcamento.features_por_sinal) {
        n = (size_t)p->orcamento.features_por_sinal;
        registrar_violacao(vm, p); /* cortado, não enfileira infinito */
        if (p->estado == VM_PLUGIN_QUARENTENA)
            return -3;
    }
    s = &vm->fila[vm->n_fila++];
    memset(s, 0, sizeof(*s));
    s->plugin_id = plugin_id;
    s->porta = p->porta;
    s->tick = vm->tick;
    s->saliencia = clamp(saliencia, 0.0, 1.0);
    s->n_features = (int)n;
    for (i = 0; i < n; i++) {
        snprintf(s->features[i].nome, VM_NOME_MAX, "%s",
                 features[i].nome);
        s->features[i].intensidade =
            clamp(features[i].intensidade, -1.0, 1.0);
    }
    /* Anel de sinais recentes para a página da cirurgia: guarda
     * o que foi aceito (nome do plugin, porta, características),
     * sem expor índice de neurônio nenhum. */
    {
        VmSinalRecente *rec = &vm->recentes[vm->proximo_recente];
        char nome_plugin[64];
        snprintf(nome_plugin, sizeof(nome_plugin), "%s", p->nome);
        memset(rec, 0, sizeof(*rec));
        rec->plugin_id = plugin_id;
        snprintf(rec->plugin, sizeof(rec->plugin), "%s",
                 nome_plugin);
        rec->porta = p->porta;
        rec->tick = vm->tick + 1; /* entra na fronteira do tick */
        rec->saliencia = s->saliencia;
        rec->n_features = s->n_features;
        for (i = 0; i < (size_t)s->n_features; i++)
            rec->features[i] = s->features[i];
        vm->proximo_recente =
            (vm->proximo_recente + 1) % VM_MAX_SINAIS_RECENTES;
        if (vm->n_recentes < VM_MAX_SINAIS_RECENTES)
            vm->n_recentes++;
    }
    p->sinais_neste_tick++;
    p->sinais_aceitos++;
    return 0;
}

/* Tradução característica -> neurônio: sub-faixa da porta dentro
 * da região destino, posição pelo hash do nome. Estável entre
 * sessões porque o mapa persiste no registro. */
static int traduzir(Vm *vm, int porta, const char *nome)
{
    int i, livre = -1;
    size_t n_reg, inicio = 0, faixa, idx = 0;
    int regiao;

    for (i = 0; i < VM_MAX_FEATURES_MAPA; i++) {
        if (!vm->mapa[i].usado) {
            if (livre < 0)
                livre = i;
            continue;
        }
        if (vm->mapa[i].porta == porta &&
            strcmp(vm->mapa[i].nome, nome) == 0)
            return i;
    }
    if (livre < 0)
        return -1;
    switch (porta) {
    case VM_LINGUAGEM: regiao = N5_TOKENS; break;
    case VM_MEMORIA:   regiao = N5_MEMORIA; break;
    default:           regiao = N5_ATIVACAO; break;
    }
    n_reg = vm->n5 ? n5_n_neuronios_regiao(vm->n5, regiao) : 0;
    if (n_reg > 0) {
        if (porta == VM_VISAO) {
            faixa = n_reg / 4;
        } else if (porta == VM_AUDICAO) {
            inicio = n_reg / 4;
            faixa = n_reg / 4;
        } else {
            faixa = n_reg;
        }
        if (faixa == 0)
            faixa = 1;
        idx = inicio + (size_t)(vm_feature_id(nome) % faixa);
        if (idx >= n_reg)
            idx = n_reg - 1;
    }
    memset(&vm->mapa[livre], 0, sizeof(vm->mapa[livre]));
    vm->mapa[livre].usado = 1;
    snprintf(vm->mapa[livre].nome, VM_NOME_MAX, "%s", nome);
    vm->mapa[livre].id = vm_feature_id(nome);
    vm->mapa[livre].porta = porta;
    vm->mapa[livre].regiao_n5 = regiao;
    vm->mapa[livre].neuronio = idx;
    return livre;
}

static int declarada(const VmPlugin *p, const char *nome)
{
    size_t i;
    if (p->n_declaradas == 0)
        return 1;
    for (i = 0; i < p->n_declaradas; i++)
        if (strcmp(p->declaradas[i], nome) == 0)
            return 1;
    return 0;
}

static void associar(Vm *vm, int de, int para, double forca,
                     VmTickResultado *res)
{
    int i, livre = -1;
    for (i = 0; i < VM_MAX_ASSOC; i++) {
        if (!vm->assoc[i].usado) {
            if (livre < 0)
                livre = i;
            continue;
        }
        if (vm->assoc[i].de == de && vm->assoc[i].para == para) {
            double w = vm->assoc[i].peso;
            vm->assoc[i].peso = w + forca * (1.0 - w);
            vm->assoc[i].usos++;
            if (res)
                res->associacoes++;
            return;
        }
    }
    if (livre < 0)
        return;
    vm->assoc[livre].usado = 1;
    vm->assoc[livre].de = de;
    vm->assoc[livre].para = para;
    vm->assoc[livre].peso = clamp(forca, 0.0, 1.0);
    vm->assoc[livre].usos = 1;
    if (res)
        res->associacoes++;
}

void vm_tick(Vm *vm, VmTickResultado *res)
{
    VmTickResultado r;
    int i, limite, injetadas = 0;
    /* Co-ocorrência do tick: sensoriais x palavras. */
    int sensoriais[VM_MAX_FEATURES_SINAL * 4];
    double sens_forca[VM_MAX_FEATURES_SINAL * 4];
    int n_sens = 0;
    int palavras[VM_MAX_FEATURES_SINAL * 4];
    double pal_forca[VM_MAX_FEATURES_SINAL * 4];
    int n_pal = 0;
    uint64_t disparos_antes;

    if (!vm)
        return;
    memset(&r, 0, sizeof(r));
    vm->tick++;
    r.tick = vm->tick;

    /* 1. Cirurgia na fronteira do tick: plugar vale já (o plugin
     * pode mandar sinal neste tick). Desplugar vale no FIM do
     * tick: sinal/candidato aceito enquanto ele estava ativo não
     * se perde só porque o DESPLUGAR chegou no mesmo passo. */
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        VmPlugin *p = &vm->plugins[i];
        if (!p->usado)
            continue;
        if (p->estado == VM_PLUGIN_PENDENTE_PLUGAR)
            p->estado = VM_PLUGIN_ATIVO;
    }

    /* 2. Portão do tálamo: quantas características entram. */
    limite = vm->ch ? ch_talamo_limite(vm->ch) : 64;

    disparos_antes = vm->n5 ? n5_disparos(vm->n5) : 0;

    /* 3. Sinais da fila: injetar, associar, episódio. */
    {
        size_t si;
        for (si = 0; si < vm->n_fila; si++) {
            VmSinal *s = &vm->fila[si];
            VmPlugin *p = achar_plugin(vm, s->plugin_id);
            int f;
            if (!p || (p->estado != VM_PLUGIN_ATIVO &&
                       p->estado !=
                           VM_PLUGIN_PENDENTE_DESPLUGAR)) {
                r.sinais_descartados++;
                continue;
            }
            /* Energia baixa fecha o portão: só o muito saliente. */
            if (vm->ch && vm->ch->hom.energia < 0.15 &&
                s->saliencia < 0.8) {
                r.sinais_descartados++;
                p->sinais_descartados++;
                vm->sinais_descartados_total++;
                continue;
            }
            r.sinais_processados++;
            for (f = 0; f < s->n_features; f++) {
                int mi;
                double inten = s->features[f].intensidade;
                if (!declarada(p, s->features[f].nome)) {
                    registrar_violacao(vm, p);
                    continue;
                }
                if (injetadas >= limite) {
                    r.sinais_descartados++;
                    continue;
                }
                mi = traduzir(vm, s->porta, s->features[f].nome);
                if (mi < 0)
                    continue;
                vm->mapa[mi].usos++;
                if (vm->n5 &&
                    n5_n_neuronios_regiao(vm->n5,
                        vm->mapa[mi].regiao_n5) > 0) {
                    int valor = (int)lround(inten * 64.0);
                    if (valor > 64) valor = 64;
                    if (valor < -64) valor = -64;
                    if (n5_injetar(vm->n5, vm->mapa[mi].regiao_n5,
                                   vm->mapa[mi].neuronio,
                                   valor) == 0)
                        injetadas++;
                } else {
                    injetadas++;
                }
                if ((s->porta == VM_VISAO ||
                     s->porta == VM_AUDICAO) &&
                    n_sens < (int)(sizeof(sensoriais) /
                                   sizeof(sensoriais[0]))) {
                    sensoriais[n_sens] = mi;
                    sens_forca[n_sens] = fabs(inten);
                    n_sens++;
                } else if (s->porta == VM_LINGUAGEM &&
                           n_pal < (int)(sizeof(palavras) /
                                         sizeof(palavras[0]))) {
                    palavras[n_pal] = mi;
                    pal_forca[n_pal] = fabs(inten);
                    n_pal++;
                }
            }
            /* Episódio saliente no hipocampo (uma exposição). */
            if (vm->ch && s->saliencia >= VM_SALIENCIA_EPISODIO &&
                (s->porta == VM_VISAO || s->porta == VM_AUDICAO ||
                 s->porta == VM_MEMORIA)) {
                char fala[256], resposta[256];
                int pos = snprintf(fala, sizeof(fala), "%s",
                    s->porta == VM_VISAO ? "vi" :
                    s->porta == VM_AUDICAO ? "ouvi" : "registrei");
                for (f = 0; f < s->n_features && pos > 0 &&
                     pos < (int)sizeof(fala) - VM_NOME_MAX; f++)
                    pos += snprintf(fala + pos,
                                    sizeof(fala) - (size_t)pos,
                                    " %s", s->features[f].nome);
                snprintf(resposta, sizeof(resposta),
                         "episodio de %s via plugin %s",
                         vm_porta_nome(s->porta), p->nome);
                if (ch_hip_registrar(vm->ch, NULL, fala, resposta,
                                     s->saliencia) == 0)
                    r.episodios++;
            }
        }
    }
    vm->n_fila = 0;
    r.features_injetadas = injetadas;

    /* 4. Aprendizado por co-ocorrência (sensorial x palavra). */
    {
        int a, b;
        for (a = 0; a < n_sens; a++)
            for (b = 0; b < n_pal; b++) {
                double forca = sens_forca[a] < pal_forca[b]
                             ? sens_forca[a] : pal_forca[b];
                associar(vm, sensoriais[a], palavras[b],
                         0.5 * forca, &r);
            }
    }

    /* 4b. Impulso interno: a associação sensorial mais forte do
     * tick vira UM candidato de ação ("olhar-<palavra>") quando
     * há plugin ACAO ativo para executar. É o cérebro propondo,
     * não só o plugin. Proposta explícita no mesmo contexto
     * manda: o impulso interno só preenche o vácuo. */
    {
        int tem_acao = 0, a, melhor_sens = -1, melhor_assoc = -1;
        double melhor_forca = 0.0;
        for (i = 0; i < VM_MAX_PLUGINS; i++)
            if (vm->plugins[i].usado &&
                vm->plugins[i].porta == VM_ACAO &&
                vm->plugins[i].estado == VM_PLUGIN_ATIVO)
                tem_acao = 1;
        if (tem_acao) {
            for (a = 0; a < n_sens; a++) {
                int j;
                for (j = 0; j < VM_MAX_ASSOC; j++) {
                    double forca;
                    if (!vm->assoc[j].usado ||
                        vm->assoc[j].de != sensoriais[a])
                        continue;
                    forca = vm->assoc[j].peso * sens_forca[a];
                    if (forca > melhor_forca) {
                        melhor_forca = forca;
                        melhor_sens = a;
                        melhor_assoc = j;
                    }
                }
            }
            if (melhor_assoc >= 0 &&
                vm->assoc[melhor_assoc].peso > 0.05) {
                const char *contexto =
                    vm->mapa[sensoriais[melhor_sens]].nome;
                int j, explicito = 0;
                char acao[64];
                for (j = 0; j < VM_MAX_CANDIDATOS_ACAO; j++)
                    if (vm->candidatos[j].usado &&
                        strcmp(vm->candidatos[j].contexto,
                               contexto) == 0)
                        explicito = 1;
                if (!explicito) {
                    snprintf(acao, sizeof(acao), "olhar-%s",
                             vm->mapa[vm->assoc[melhor_assoc]
                                          .para].nome);
                    vm_propor_acao(vm, -1, contexto, acao,
                                   melhor_forca);
                }
            }
        }
    }

    /* 4c. Gânglios da base: uma seleção competitiva por tick. */
    if (vm->n_candidatos > 0 &&
        vm_selecionar_acao(vm, NULL, NULL) == 1)
        r.acoes_selecionadas = 1;

    /* 5. Passo do núcleo com as pontes + Hebb. */
    if (vm->n5 && n5_n_neuronios(vm->n5) > 0) {
        int passo;
        for (passo = 0; passo < 3; passo++)
            n5_passo(vm->n5);
        n5_aprender(vm->n5);
        r.disparos = n5_disparos(vm->n5) - disparos_antes;
    }

    /* 5b. Desplugue pendente vale agora, no fim do tick. */
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        VmPlugin *p = &vm->plugins[i];
        if (p->usado &&
            p->estado == VM_PLUGIN_PENDENTE_DESPLUGAR)
            p->estado = VM_PLUGIN_DESPLUGADO;
    }

    /* 6. Novo orçamento para o próximo tick (guardando o uso do
     * tick que acabou, para a página mostrar usado/limite). */
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        vm->plugins[i].sinais_ultimo_tick =
            vm->plugins[i].sinais_neste_tick;
        vm->plugins[i].sinais_neste_tick = 0;
        vm->plugins[i].candidatos_neste_tick = 0;
    }

    if (res)
        *res = r;
}

int vm_recordar(const Vm *vm, const char *feature,
                char nomes[][VM_NOME_MAX], double *pesos, int max)
{
    int i, n = 0;
    /* Coleta e ordena por peso (seleção simples; mapa é pequeno). */
    int idx[VM_MAX_ASSOC];
    if (!vm || !feature || max <= 0)
        return 0;
    for (i = 0; i < VM_MAX_ASSOC; i++) {
        if (!vm->assoc[i].usado)
            continue;
        if (strcmp(vm->mapa[vm->assoc[i].de].nome, feature) != 0)
            continue;
        idx[n++] = i;
    }
    for (i = 0; i < n; i++) {
        int j, melhor = i;
        for (j = i + 1; j < n; j++)
            if (vm->assoc[idx[j]].peso > vm->assoc[idx[melhor]].peso)
                melhor = j;
        if (melhor != i) {
            int t = idx[i];
            idx[i] = idx[melhor];
            idx[melhor] = t;
        }
    }
    if (n > max)
        n = max;
    for (i = 0; i < n; i++) {
        if (nomes)
            snprintf(nomes[i], VM_NOME_MAX, "%s",
                     vm->mapa[vm->assoc[idx[i]].para].nome);
        if (pesos)
            pesos[i] = vm->assoc[idx[i]].peso;
    }
    return n;
}

double vm_associacao_peso(const Vm *vm, const char *feature,
                          const char *palavra)
{
    int i;
    if (!vm || !feature || !palavra)
        return 0.0;
    for (i = 0; i < VM_MAX_ASSOC; i++) {
        if (!vm->assoc[i].usado)
            continue;
        if (strcmp(vm->mapa[vm->assoc[i].de].nome, feature) == 0 &&
            strcmp(vm->mapa[vm->assoc[i].para].nome, palavra) == 0)
            return vm->assoc[i].peso;
    }
    return 0.0;
}

int vm_ajustar_associacao(Vm *vm, int porta, const char *feature,
                          const char *palavra, double delta)
{
    int i, de = -1, para = -1;
    if (!vm || !nome_valido(feature) || !nome_valido(palavra))
        return -1;
    if (porta != VM_VISAO && porta != VM_AUDICAO)
        return -1;
    delta = clamp(delta, -1.0, 1.0);
    if (delta == 0.0)
        return 0;
    if (delta > 0.0) {
        de = traduzir(vm, porta, feature);
        para = traduzir(vm, VM_LINGUAGEM, palavra);
        if (de < 0 || para < 0)
            return -1;
        associar(vm, de, para, delta, NULL);
        return 0;
    }
    /* Enfraquecer não cria mapa nem associação: só mexe no que
     * já existe (corrigir o que nunca foi aprendido é no-op). */
    for (i = 0; i < VM_MAX_FEATURES_MAPA; i++) {
        if (!vm->mapa[i].usado)
            continue;
        if (vm->mapa[i].porta == porta &&
            strcmp(vm->mapa[i].nome, feature) == 0)
            de = i;
        if (vm->mapa[i].porta == VM_LINGUAGEM &&
            strcmp(vm->mapa[i].nome, palavra) == 0)
            para = i;
    }
    if (de < 0 || para < 0)
        return 0;
    for (i = 0; i < VM_MAX_ASSOC; i++) {
        if (vm->assoc[i].usado && vm->assoc[i].de == de &&
            vm->assoc[i].para == para) {
            vm->assoc[i].peso =
                clamp(vm->assoc[i].peso + delta, 0.0, 1.0);
            vm->assoc[i].usos++;
            return 0;
        }
    }
    return 0;
}

/* Bônus de associação: contexto é uma característica sensorial e
 * a ação cita a palavra associada (exata ou como parte separada
 * por '-', '_' ou '.'): "gato" -> "olhar-gato". */
static double bonus_associacao(const Vm *vm, const char *contexto,
                               const char *acao)
{
    int i;
    double melhor = 0.0;
    size_t n_acao = strlen(acao);
    for (i = 0; i < VM_MAX_ASSOC; i++) {
        const char *palavra;
        size_t n_pal;
        const char *p;
        if (!vm->assoc[i].usado)
            continue;
        if (strcmp(vm->mapa[vm->assoc[i].de].nome, contexto) != 0)
            continue;
        palavra = vm->mapa[vm->assoc[i].para].nome;
        n_pal = strlen(palavra);
        if (n_pal == 0 || n_pal > n_acao)
            continue;
        for (p = acao; (p = strstr(p, palavra)) != NULL; p++) {
            int antes_ok = p == acao || p[-1] == '-' ||
                           p[-1] == '_' || p[-1] == '.';
            int depois_ok = p[n_pal] == '\0' || p[n_pal] == '-' ||
                            p[n_pal] == '_' || p[n_pal] == '.';
            if (antes_ok && depois_ok) {
                double b = 0.5 * vm->assoc[i].peso;
                if (b > melhor)
                    melhor = b;
                break;
            }
        }
    }
    return melhor;
}

double vm_valor_acao(const Vm *vm, const char *contexto,
                     const char *acao)
{
    if (!vm || !vm->ch || !contexto || !acao)
        return 0.0;
    return ch_gan_valor(vm->ch, contexto, acao);
}

int vm_propor_acao(Vm *vm, int plugin_id, const char *contexto,
                   const char *acao, double impulso)
{
    VmPlugin *p = NULL;
    VmAcaoCandidata *c = NULL;
    int i;

    if (!vm || !nome_acao_valido(contexto) ||
        !nome_acao_valido(acao))
        return -1;
    if (plugin_id > 0) {
        p = achar_plugin(vm, plugin_id);
        if (!p || p->porta == VM_ESTADO)
            return -1; /* ESTADO é só leitura */
        if (p->estado == VM_PLUGIN_QUARENTENA)
            return -3;
        if (p->estado != VM_PLUGIN_ATIVO)
            return -1;
        if (p->candidatos_neste_tick >=
            p->orcamento.sinais_por_tick) {
            p->candidatos_descartados++;
            registrar_violacao(vm, p);
            return p->estado == VM_PLUGIN_QUARENTENA ? -3 : -2;
        }
    } else if (plugin_id < -1) {
        return -1;
    }
    /* Mesmo (contexto, ação) já candidato: reforça o impulso em
     * vez de duplicar (vários plugins pedindo a mesma ação). */
    for (i = 0; i < VM_MAX_CANDIDATOS_ACAO; i++) {
        VmAcaoCandidata *x = &vm->candidatos[i];
        if (x->usado && strcmp(x->contexto, contexto) == 0 &&
            strcmp(x->acao, acao) == 0) {
            double novo = clamp(impulso, -1.0, 1.0);
            if (novo > x->impulso)
                x->impulso = novo;
            if (p) {
                p->candidatos_neste_tick++;
                p->candidatos_aceitos++;
            }
            vm->candidatos_total++;
            return 0;
        }
        if (!x->usado && !c)
            c = x;
    }
    if (!c || vm->n_candidatos >= VM_MAX_CANDIDATOS_ACAO) {
        if (p)
            p->candidatos_descartados++;
        return -2;
    }
    memset(c, 0, sizeof(*c));
    c->usado = 1;
    c->origem = plugin_id;
    snprintf(c->contexto, sizeof(c->contexto), "%s", contexto);
    snprintf(c->acao, sizeof(c->acao), "%s", acao);
    c->impulso = clamp(impulso, -1.0, 1.0);
    c->tick = vm->tick;
    c->ordem = vm->proxima_ordem_acao++;
    vm->n_candidatos++;
    vm->candidatos_total++;
    if (p) {
        p->candidatos_neste_tick++;
        p->candidatos_aceitos++;
    }
    return 0;
}

static void registrar_acao(Vm *vm, const VmAcaoSelecionada *sel)
{
    vm->historico_acoes[vm->proximo_historico_acao] = *sel;
    vm->proximo_historico_acao =
        (vm->proximo_historico_acao + 1) %
        VM_MAX_HISTORICO_ACOES;
    if (vm->n_historico_acoes < VM_MAX_HISTORICO_ACOES)
        vm->n_historico_acoes++;
    vm->ultima_acao = *sel;
    vm->tem_ultima_acao = 1;
}

int vm_selecionar_acao(Vm *vm, const char *contexto,
                       VmAcaoSelecionada *out)
{
    int i, melhor = -1;
    VmAcaoSelecionada sel;
    double melhor_nota = 0.0;

    if (!vm)
        return -1;
    if (contexto && !nome_acao_valido(contexto))
        return -1;
    for (i = 0; i < VM_MAX_CANDIDATOS_ACAO; i++) {
        VmAcaoCandidata *c = &vm->candidatos[i];
        double nota;
        if (!c->usado)
            continue;
        if (contexto && strcmp(c->contexto, contexto) != 0)
            continue;
        nota = c->impulso +
               vm_valor_acao(vm, c->contexto, c->acao) +
               bonus_associacao(vm, c->contexto, c->acao);
        if (melhor < 0 || nota > melhor_nota + 1e-12 ||
            (fabs(nota - melhor_nota) <= 1e-12 &&
             c->ordem < vm->candidatos[melhor].ordem)) {
            melhor = i;
            melhor_nota = nota;
        }
    }
    if (melhor < 0)
        return 0;
    if (vm->n_acoes >= VM_MAX_ACOES)
        return -1; /* fila cheia: candidatos ficam para depois */
    memset(&sel, 0, sizeof(sel));
    snprintf(sel.contexto, sizeof(sel.contexto), "%s",
             vm->candidatos[melhor].contexto);
    snprintf(sel.acao, sizeof(sel.acao), "%s",
             vm->candidatos[melhor].acao);
    sel.impulso = vm->candidatos[melhor].impulso;
    sel.valor_ganglios =
        vm_valor_acao(vm, sel.contexto, sel.acao);
    sel.bonus_associacao =
        bonus_associacao(vm, sel.contexto, sel.acao);
    sel.nota = sel.impulso + sel.valor_ganglios +
               sel.bonus_associacao;
    sel.tick = vm->tick;
    /* A competição consome os candidatos do contexto vencedor:
     * a próxima rodada propõe de novo (é assim que o hábito se
     * mede — escolha repetida, não candidato velho). */
    for (i = 0; i < VM_MAX_CANDIDATOS_ACAO; i++) {
        VmAcaoCandidata *c = &vm->candidatos[i];
        if (c->usado && strcmp(c->contexto, sel.contexto) == 0) {
            c->usado = 0;
            vm->n_candidatos--;
        }
    }
    vm->acoes[vm->n_acoes++] = sel;
    registrar_acao(vm, &sel);
    vm->selecoes_total++;
    if (out)
        *out = sel;
    return 1;
}

int vm_recompensar_acao(Vm *vm, int plugin_id,
                        const char *contexto, const char *acao,
                        double recompensa)
{
    VmPlugin *p = NULL;
    double antes, erro;
    size_t k;

    if (!vm || !vm->ch)
        return -1;
    if (plugin_id > 0) {
        p = achar_plugin(vm, plugin_id);
        if (!p || p->porta != VM_ACAO)
            return -1;
        if (p->estado == VM_PLUGIN_QUARENTENA)
            return -3;
        if (p->estado != VM_PLUGIN_ATIVO)
            return -1;
        if (!contexto)
            contexto = p->ultima_acao_contexto;
        if (!acao)
            acao = p->ultima_acao;
    }
    if (!nome_acao_valido(contexto) || !nome_acao_valido(acao))
        return -1;
    recompensa = clamp(recompensa, -1.0, 1.0);
    antes = vm_valor_acao(vm, contexto, acao);
    erro = recompensa - antes;
    /* Erro de previsão de recompensa: é o aprendizado dos
     * gânglios (valor += 0,3 * erro) + dopamina marcando a
     * surpresa/correção. */
    ch_gan_atualizar(vm->ch, contexto, acao, recompensa);
    ch_observar_turno(vm->ch, fabs(erro) * 0.5, fabs(erro) * 0.5,
                      recompensa < 0.0, 0);
    /* Peça da opinião: sucesso/falha da ação é experiência
     * sobre o tema da ação (sinal ACAO do desenho F1). */
    if (vm->pref)
        pref_sinal_acao(vm->pref, contexto, acao, recompensa);
    /* Marca a ocorrência mais recente no histórico. */
    for (k = 0; k < vm->n_historico_acoes; k++) {
        size_t idx = (vm->proximo_historico_acao +
                      VM_MAX_HISTORICO_ACOES - 1 - k) %
                     VM_MAX_HISTORICO_ACOES;
        VmAcaoSelecionada *h = &vm->historico_acoes[idx];
        if (strcmp(h->contexto, contexto) == 0 &&
            strcmp(h->acao, acao) == 0 && !h->recompensada) {
            h->recompensa = recompensa;
            h->recompensada = 1;
            if (vm->tem_ultima_acao &&
                strcmp(vm->ultima_acao.contexto, contexto) == 0 &&
                strcmp(vm->ultima_acao.acao, acao) == 0) {
                vm->ultima_acao.recompensa = recompensa;
                vm->ultima_acao.recompensada = 1;
            }
            break;
        }
    }
    vm->recompensas_total++;
    return 0;
}

int vm_publicar_acao(Vm *vm, const char *comando)
{
    VmAcaoSelecionada sel;
    if (!vm || !nome_acao_valido(comando) ||
        vm->n_acoes >= VM_MAX_ACOES)
        return -1;
    memset(&sel, 0, sizeof(sel));
    snprintf(sel.contexto, sizeof(sel.contexto), "manual");
    snprintf(sel.acao, sizeof(sel.acao), "%s", comando);
    sel.tick = vm->tick;
    vm->acoes[vm->n_acoes++] = sel;
    registrar_acao(vm, &sel);
    return 0;
}

int vm_ler_acao(Vm *vm, int plugin_id, char *out, size_t out_size)
{
    VmPlugin *p = vm ? achar_plugin(vm, plugin_id) : NULL;
    if (!p || p->porta != VM_ACAO ||
        p->estado != VM_PLUGIN_ATIVO || vm->n_acoes == 0 ||
        !out || out_size == 0)
        return -1;
    snprintf(out, out_size, "%s", vm->acoes[0].acao);
    snprintf(p->ultima_acao_contexto,
             sizeof(p->ultima_acao_contexto), "%s",
             vm->acoes[0].contexto);
    snprintf(p->ultima_acao, sizeof(p->ultima_acao), "%s",
             vm->acoes[0].acao);
    p->ultima_acao_tick = vm->tick;
    memmove(&vm->acoes[0], &vm->acoes[1],
            (vm->n_acoes - 1) * sizeof(vm->acoes[0]));
    vm->n_acoes--;
    return 0;
}

int vm_ler_estado(Vm *vm, int plugin_id, VmEstado *out)
{
    VmPlugin *p = vm ? achar_plugin(vm, plugin_id) : NULL;
    if (!p || p->porta != VM_ESTADO ||
        p->estado != VM_PLUGIN_ATIVO || !out)
        return -1;
    vm_estado_geral(vm, out);
    return 0;
}

void vm_estado_geral(const Vm *vm, VmEstado *out)
{
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    if (!vm) {
        out->energia = 1.0;
        out->talamo_limite = 64;
        return;
    }
    out->tick = vm->tick;
    out->plugins_ativos = vm_plugins_ativos(vm);
    if (vm->ch) {
        out->dopamina = vm->ch->mod.dopamina;
        out->acetilcolina = vm->ch->mod.acetilcolina;
        out->noradrenalina = vm->ch->mod.noradrenalina;
        out->serotonina = vm->ch->mod.serotonina;
        out->saliencia = vm->ch->mod.saliencia;
        out->energia = vm->ch->hom.energia;
        out->necessidade_sono = vm->ch->hom.necessidade_sono;
        out->talamo_limite = ch_talamo_limite(vm->ch);
    } else {
        out->energia = 1.0;
        out->talamo_limite = 64;
    }
    if (vm->n5) {
        out->ram_bytes = n5_bytes(vm->n5);
        out->ram_max_bytes = vm->n5->ram_max_bytes;
    }
}

/* ---------------- persistência do registro ---------------- */

int vm_salvar_registro(const Vm *vm, const char *path)
{
    char tmp[512];
    FILE *f;
    int i;
    size_t j;

    if (!vm || !path)
        return -1;
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >=
        (int)sizeof(tmp))
        return -1;
    f = fopen(tmp, "w");
    if (!f)
        return -1;
    fprintf(f, "ABRVM1\n");
    for (i = 0; i < VM_MAX_PLUGINS; i++) {
        const VmPlugin *p = &vm->plugins[i];
        if (!p->usado)
            continue;
        fprintf(f, "plugin %s %s %d %d %d %d %d\n", p->nome,
                p->versao, p->porta, p->estado,
                p->orcamento.sinais_por_tick,
                p->orcamento.features_por_sinal,
                p->orcamento.ms_por_tick);
        for (j = 0; j < p->n_declaradas; j++)
            fprintf(f, "declarada %s %s\n", p->nome,
                    p->declaradas[j]);
    }
    for (i = 0; i < VM_MAX_FEATURES_MAPA; i++) {
        const VmFeatureMapa *m = &vm->mapa[i];
        if (!m->usado)
            continue;
        fprintf(f, "feature %d %s %d %zu %llu\n", m->porta, m->nome,
                m->regiao_n5, m->neuronio,
                (unsigned long long)m->usos);
    }
    for (i = 0; i < VM_MAX_ASSOC; i++) {
        const VmAssociacao *a = &vm->assoc[i];
        if (!a->usado)
            continue;
        fprintf(f, "assoc %s %s %.6f %llu\n",
                vm->mapa[a->de].nome, vm->mapa[a->para].nome,
                a->peso, (unsigned long long)a->usos);
    }
    /* Fase 3: valores de ação aprendidos (contexto, ação) dos
     * gânglios, para o hábito sobreviver à sessão mesmo sem o
     * hipocampo.bin ser salvo junto. Linhas novas: um leitor
     * antigo simplesmente as ignora. */
    if (vm->ch) {
        size_t k;
        for (k = 0; k < vm->n_historico_acoes; k++) {
            const VmAcaoSelecionada *h =
                &vm->historico_acoes[k];
            size_t j;
            int repetido = 0;
            for (j = 0; j < k; j++)
                if (strcmp(vm->historico_acoes[j].contexto,
                           h->contexto) == 0 &&
                    strcmp(vm->historico_acoes[j].acao,
                           h->acao) == 0)
                    repetido = 1;
            if (!repetido)
                fprintf(f, "acao-valor %s %s %.6f\n",
                        h->contexto, h->acao,
                        ch_gan_valor(vm->ch, h->contexto,
                                     h->acao));
        }
    }
    fprintf(f, "fim\n");
    if (fclose(f) != 0) {
        remove(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

static int achar_mapa(const Vm *vm, int porta, const char *nome)
{
    int i;
    for (i = 0; i < VM_MAX_FEATURES_MAPA; i++)
        if (vm->mapa[i].usado && vm->mapa[i].porta == porta &&
            strcmp(vm->mapa[i].nome, nome) == 0)
            return i;
    return -1;
}

int vm_carregar_registro(Vm *vm, const char *path)
{
    FILE *f;
    char linha[512];

    if (!vm || !path)
        return -1;
    f = fopen(path, "r");
    if (!f)
        return 1; /* sem arquivo: registro vazio, sem aviso */
    if (!fgets(linha, sizeof(linha), f) ||
        strncmp(linha, "ABRVM1", 6) != 0) {
        fclose(f);
        return -1;
    }
    while (fgets(linha, sizeof(linha), f)) {
        char a[64], b[64];
        if (strncmp(linha, "fim", 3) == 0)
            break;
        if (sscanf(linha, "plugin %63s %63s", a, b) == 2 &&
            strncmp(linha, "plugin ", 7) == 0) {
            char nome[64], versao[16];
            int porta, estado, sinais, features, ms;
            VmManifesto m;
            int id;
            if (sscanf(linha, "plugin %63s %15s %d %d %d %d %d",
                       nome, versao, &porta, &estado, &sinais,
                       &features, &ms) != 7)
                continue;
            memset(&m, 0, sizeof(m));
            m.nome = nome;
            m.versao = versao;
            m.porta = porta;
            m.esquema = VM_ESQUEMA;
            m.orcamento.sinais_por_tick = sinais;
            m.orcamento.features_por_sinal = features;
            m.orcamento.ms_por_tick = ms;
            id = vm_plugar(vm, &m);
            if (id > 0) {
                /* Volta desplugado: replugar é cirurgia explícita.
                 * Quarentena persiste como quarentena. */
                VmPlugin *p = achar_plugin(vm, id);
                if (p)
                    p->estado = estado == VM_PLUGIN_QUARENTENA
                              ? VM_PLUGIN_QUARENTENA
                              : VM_PLUGIN_DESPLUGADO;
            }
        } else if (strncmp(linha, "declarada ", 10) == 0) {
            char nome[64], feature[VM_NOME_MAX];
            int i;
            if (sscanf(linha, "declarada %63s %47s", nome,
                       feature) != 2)
                continue;
            for (i = 0; i < VM_MAX_PLUGINS; i++) {
                VmPlugin *p = &vm->plugins[i];
                if (p->usado && strcmp(p->nome, nome) == 0 &&
                    p->n_declaradas < VM_MAX_FEATURES_SINAL) {
                    snprintf(p->declaradas[p->n_declaradas],
                             VM_NOME_MAX, "%s", feature);
                    p->n_declaradas++;
                    break;
                }
            }
        } else if (strncmp(linha, "feature ", 8) == 0) {
            int porta, regiao, mi;
            char nome[VM_NOME_MAX];
            size_t neuronio;
            unsigned long long usos;
            if (sscanf(linha, "feature %d %47s %d %zu %llu",
                       &porta, nome, &regiao, &neuronio,
                       &usos) != 5)
                continue;
            mi = traduzir(vm, porta, nome);
            if (mi >= 0) {
                /* O índice salvo manda: tradução estável mesmo
                 * se o núcleo mudou de tamanho. */
                vm->mapa[mi].regiao_n5 = regiao;
                vm->mapa[mi].neuronio = neuronio;
                vm->mapa[mi].usos = usos;
            }
        } else if (strncmp(linha, "acao-valor ", 11) == 0) {
            char contexto[64], acao[64];
            double valor;
            if (vm->ch &&
                sscanf(linha, "acao-valor %63s %63s %lf",
                       contexto, acao, &valor) == 3 &&
                nome_acao_valido(contexto) &&
                nome_acao_valido(acao))
                ch_gan_definir(vm->ch, contexto, acao, valor);
        } else if (strncmp(linha, "assoc ", 6) == 0) {
            char de[VM_NOME_MAX], para[VM_NOME_MAX];
            double peso;
            unsigned long long usos;
            int di = -1, pi, i;
            if (sscanf(linha, "assoc %47s %47s %lf %llu", de,
                       para, &peso, &usos) != 4)
                continue;
            for (i = 0; i < VM_MAX_FEATURES_MAPA; i++)
                if (vm->mapa[i].usado &&
                    strcmp(vm->mapa[i].nome, de) == 0 &&
                    vm->mapa[i].porta != VM_LINGUAGEM) {
                    di = i;
                    break;
                }
            pi = achar_mapa(vm, VM_LINGUAGEM, para);
            if (di < 0 || pi < 0)
                continue;
            associar(vm, di, pi, 0.0, NULL);
            for (i = 0; i < VM_MAX_ASSOC; i++)
                if (vm->assoc[i].usado && vm->assoc[i].de == di &&
                    vm->assoc[i].para == pi) {
                    vm->assoc[i].peso = clamp(peso, 0.0, 1.0);
                    vm->assoc[i].usos = usos;
                }
        }
    }
    fclose(f);
    return 0;
}

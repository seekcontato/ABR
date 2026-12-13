/* ABR — Assistente Bioinspirado Reativo
 * vm/visao_falsa.c — Plugin falso de visão (ver vm/visao_falsa.h)
 */
#include <stdio.h>
#include <string.h>
#include "vm/visao_falsa.h"

static const char *const caracteristicas[] = {
    "gato", "sofá", "borda-h", "cachorro", "rosto"
};

int vm_visao_falsa_plugar(Vm *vm)
{
    VmManifesto m;
    memset(&m, 0, sizeof(m));
    m.nome = "visao-falsa";
    m.versao = "0.1";
    m.porta = VM_VISAO;
    m.esquema = VM_ESQUEMA;
    m.orcamento.sinais_por_tick = 4;
    m.orcamento.features_por_sinal = 8;
    m.orcamento.ms_por_tick = 5;
    m.caracteristicas = caracteristicas;
    m.n_caracteristicas =
        sizeof(caracteristicas) / sizeof(caracteristicas[0]);
    return vm_plugar(vm, &m);
}

static VmFeature feat(const char *nome, double intensidade)
{
    VmFeature f;
    memset(&f, 0, sizeof(f));
    snprintf(f.nome, sizeof(f.nome), "%s", nome);
    f.intensidade = intensidade;
    return f;
}

int vm_visao_falsa_quadro(Vm *vm, int plugin_id, int quadro)
{
    VmFeature f[3];
    if (quadro == 1) {
        f[0] = feat("gato", 0.8);
        f[1] = feat("sofá", 0.5);
        return vm_enviar(vm, plugin_id, f, 2, 0.75);
    }
    if (quadro == 2) {
        f[0] = feat("cachorro", 0.7);
        f[1] = feat("rosto", 0.4);
        return vm_enviar(vm, plugin_id, f, 2, 0.6);
    }
    f[0] = feat("gato", 0.9);
    f[1] = feat("sofá", 0.6);
    f[2] = feat("borda-h", 0.3);
    return vm_enviar(vm, plugin_id, f, 3, 0.85);
}

/* Helpers internos para os nomes e caminhos do modo fluxo da visão. */
#ifndef ABR_VISAO_FLUXO_UTIL_H
#define ABR_VISAO_FLUXO_UTIL_H

#include <stddef.h>
#include <string.h>

static inline int visao_fluxo_copiar_nome(char *destino, size_t capacidade,
                                          const char *nome)
{
    size_t tamanho;
    if (!destino || !nome || capacidade == 0)
        return -1;
    tamanho = strlen(nome);
    if (tamanho >= capacidade) {
        destino[0] = '\0';
        return -1;
    }
    memcpy(destino, nome, tamanho + 1);
    return 0;
}

static inline int visao_fluxo_montar_caminho(char *destino,
                                             size_t capacidade,
                                             const char *pasta,
                                             const char *nome)
{
    size_t tamanho_pasta, tamanho_nome;
    if (!destino || !pasta || !nome || capacidade == 0)
        return -1;
    destino[0] = '\0';
    if (capacidade < 2)
        return -1;
    tamanho_pasta = strlen(pasta);
    tamanho_nome = strlen(nome);
    if (tamanho_pasta > capacidade - 2 ||
        tamanho_nome > capacidade - tamanho_pasta - 2)
        return -1;
    memcpy(destino, pasta, tamanho_pasta);
    destino[tamanho_pasta] = '/';
    memcpy(destino + tamanho_pasta + 1, nome, tamanho_nome + 1);
    return 0;
}

#endif /* ABR_VISAO_FLUXO_UTIL_H */

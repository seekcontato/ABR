/* ABR — Artificial Brain Runtime
 * core/nucleo_memoria.h — Persistência da memória do núcleo (v1.0.0)
 *
 * O problema: cada `conversar` nascia o núcleo zerado — 2.000
 * neurônios frescos, e os rótulos de palavra e traços de
 * aprendizado da sessão anterior se perdiam. O cérebro não
 * lembrava de uma sessão para a outra. A memoria.txt já faz isso
 * com a conversa (salva ao sair, relê ao abrir) — este módulo faz
 * o mesmo com o núcleo: salva o estado vivo em `nucleo.bin` ao
 * sair e restaura ao abrir.
 *
 * FORMATO (binário, como conversa.bin):
 *   Cabeçalho (64 B): magic "ABRNUC01", versão, flags, contagens
 *   (neurônios/sinapses dos dois núcleos), tamanho do payload e
 *   checksum FNV-1a de 32 bits sobre o payload.
 *   Payload: seção do núcleo float (Brain + Life) e seção do
 *   núcleo compacto (Nucleo5, INT8).
 *   Salva-se SÓ a população viva (esparso): nunca se materializam
 *   os 5M de capacidade só para salvar — o arquivo é proporcional
 *   ao que está vivo (2.000 + crescimento).
 *   Estado transiente de passo (ativação, entrada acumulada,
 *   flags de disparo/repouso, fileira) NÃO é persistido: na carga,
 *   a fileira começa vazia e o passo seguinte a reconstrói. O que
 *   persiste é a memória: rótulos de palavra, pesos, traços,
 *   contadores de disparos e de vida, regiões e contadores.
 *   Arquivo corrompido ou de versão incompatível: a carga recusa
 *   (retorna -1) e quem chamou semeia um núcleo novo — nunca
 *   trava nem quebra a sessão.
 */
#ifndef ABR_NUCLEO_MEMORIA_H
#define ABR_NUCLEO_MEMORIA_H

#include <stddef.h>
#include "core/brain.h"
#include "core/life.h"
#include "core/nucleo5.h"

#define NUCLEO_MEMORIA_PATH "nucleo.bin"
#define NUCLEO_MEMORIA_VERSION 1

/* Salva o estado vivo dos dois núcleos em `path` (cria ou
 * sobrescreve), usando temporário no mesmo diretório, sincronização
 * e rename atômico. Falhas antes da substituição preservam o destino
 * anterior. `b`/`vida` ou `n5` podem ser NULL — nesse caso a seção
 * correspondente é salva vazia. Retorna 0 ou -1 (erro de escrita). */
int nucleo_salvar(const char *path, const Brain *b, const Life *vida,
                  const Nucleo5 *n5);

#ifdef ABR_NUCLEO_MEMORIA_TESTING
enum {
    NUCLEO_MEMORIA_TESTE_SEM_FALHA = 0,
    NUCLEO_MEMORIA_TESTE_FALHA_FLUSH = 1,
    NUCLEO_MEMORIA_TESTE_FALHA_RENAME = 2
};
void nucleo_memoria_teste_falha(int etapa);
#endif

/* Carrega o estado salvo em `path` para `b`/`vida`/`n5` (que devem
 * estar inicializados e VAZIOS: brain_init/life_init/n5_init).
 * Retorna 0 (restaurado), 1 (não existe arquivo — semeie fresco,
 * sem aviso) ou -1 (corrompido ou incompatível — semeie fresco
 * COM aviso). Em caso de erro, `b`/`vida`/`n5` ficam vazios.
 * `*tem_n5` sai 1 se a seção compacta foi restaurada (população
 * > 0) e 0 se ela estava vazia (semeie o compacto fresco). */
int nucleo_carregar(const char *path, Brain *b, Life *vida, Nucleo5 *n5,
                    int *tem_n5);

/* Lê só o cabeçalho de `path`: quantos neurônios/sinapses há em
 * cada núcleo salvo e quantos bytes tem o arquivo. Retorna 0 ou
 * -1 (sem arquivo, corrompido ou incompatível). */
int nucleo_info(const char *path, size_t *n_float, size_t *s_float,
                size_t *n_n5, size_t *s_n5, long *bytes);

/* Quantos neurônios do núcleo float carregam rótulo de palavra
 * (memória da reconstrução) e quantos neurônios de Tokens do
 * compacto carregam rótulo. */
size_t nucleo_n_rotulos(const Brain *b);
size_t nucleo_n_rotulos_n5(const Nucleo5 *n);

#endif /* ABR_NUCLEO_MEMORIA_H */

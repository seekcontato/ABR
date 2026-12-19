/* ABR — Artificial Brain Runtime
 * core/brain.h — Núcleo Neural (PLANO.md §3.3)
 *
 * O cérebro junta a rede e coordena um passo completo de simulação:
 * receber sinais, acumular estímulos, ativar neurônios, propagar,
 * atualizar estados, modificar conexões (Hebb) e regular a atividade.
 */
#ifndef ABR_BRAIN_H
#define ABR_BRAIN_H

#include <stdint.h>
#include "neural_web.h"

/* Janela da fileira de ativação: um neurônio sai do conjunto ativo
 * após este número de passos sem disparar nem receber entrada.
 * Janela larga (500): um estímulo espalhado mantém centenas de
 * neurônios na fileira por centenas de passos — mais "processamento"
 * simultâneo — sem tocar nos dormentes (o custo segue O(ativos)). */
#define BRAIN_ACTIVE_WINDOW 500

typedef struct {
    NeuralWeb web;
    uint64_t step_count;   /* passos de simulação executados */
    uint64_t total_firings; /* disparos totais desde o início */
    double activity;       /* fração de neurônios ativos no último passo */
    double *prev_activation; /* rascunho: ativações do passo anterior */
    size_t prev_cap;
    /* --- Fileira de ativação inteligente (esparsa) ---
     * Só os neurônios da fileira são processados a cada passo; os
     * demais ficam dormentes e CONGELADOS (sem custo e sem mudança
     * de estado). active_stamp[n] é o último passo em que o neurônio
     * n teve atividade (injeção, entrada sináptica ou disparo);
     * 0 = nunca. A expiração varre só a fileira: O(ativos). */
    uint64_t *active_stamp;
    size_t stamp_cap;
    int *active_list;      /* ids atualmente na fileira */
    size_t n_active;
    size_t cap_active;
    unsigned char *in_active; /* 1 se o neurônio está na fileira */
    size_t in_cap;
    /* --- Rótulos de palavras (v1.0.0 — reconstrução) ---
     * Cada neurônio pode carregar o id de UMA palavra do
     * vocabulário do modelo (-1 = sem rótulo): a palavra que o
     * ativou pela última vez. É o que liga a fileira ativa às
     * palavras: quando o núcleo reconstrói, os neurônios que
     * mais dispararam devolvem suas palavras, e a geração as
     * usa para reconstruir a resposta — não a mesma palavra, a
     * melhor palavra que o núcleo encontrou. O rótulo é da
     * sessão (o núcleo nasce sem rótulos); trocar de palavra
     * reescreve o rótulo, não duplica. */
    int *word_label;
    size_t word_cap;
} Brain;

/* Inicializa um cérebro vazio. */
void brain_init(Brain *b);

/* Libera a memória do cérebro. */
void brain_free(Brain *b);

/* Atalhos para a rede: região, neurônio, conexão. */
int brain_add_region(Brain *b, const char *name);
int brain_add_neuron(Brain *b, int region, int spec);
int brain_connect(Brain *b, int from, int to, double weight);

/* Injeta um estímulo finito num neurônio (e o traz para a fileira de
 * ativação). Retorna 0 ou -1 (cérebro/id inválido ou valor não finito). */
int brain_inject(Brain *b, int id, double value);

/* Marca um neurônio como ativo neste passo: entra na fileira (se já
 * não estiver) e renova seu carimbo de atividade. É o gancho pelo
 * qual estímulos, entradas sinápticas e disparos alimentam a fileira. */
void brain_touch(Brain *b, int id);

/* Quantos neurônios estão agora na fileira de ativação. */
size_t brain_active_count(const Brain *b);

/* Um passo completo de simulação (ver MODELO.md §7). */
void brain_step(Brain *b);

/* Rotula um neurônio com uma palavra do vocabulário (id >= 0):
 * a palavra que o ativou. `word_id` < 0 tira o rótulo.
 * Retorna 0 ou -1 (id inválido). */
int brain_set_word_label(Brain *b, int id, int word_id);

/* O rótulo de palavra de um neurônio (id do vocabulário, ou -1
 * quando não há rótulo / id inválido). */
int brain_word_label(const Brain *b, int id);

/* Regulação homeostática: atividade alta demais eleva os limiares,
 * atividade baixa demais reduz os limiares (ver MODELO.md §8).
 * Na dinâmica esparsa, a regulação alcança apenas os neurônios da
 * fileira — o limiar de um neurônio dormente fica congelado até ele
 * voltar a ser ativado. */
void brain_regulate(Brain *b);

/* Fração de neurônios ativos no último passo (0..1). */
double brain_activity(const Brain *b);

#endif /* ABR_BRAIN_H */

/* ABR — Artificial Brain Runtime
 * language/giria.h — Gírias e abreviações (v0.9.1)
 *
 * Expande as gírias e abreviações que o Sergio usa de verdade
 * ("eai", "pq", "ta", "vc", "blz"...) para o português completo
 * ("e aí", "por que", "está", "você", "beleza"...), na hora de
 * entender a fala — como o Cérebro Neural já faz com vc=você.
 *
 * A expansão acontece em dois lugares (ver MODELO.md §19.1):
 *
 *   - `cog_ask` (motor cognitivo): a pergunta é expandida antes
 *     de interpretar o tipo, identificar o conceito e lembrar da
 *     memória — "o que é vc?" vira "o que é você?";
 *   - `montar_prompt` (conversa gerativa): a fala é expandida
 *     antes de codificar o prompt — o modelo treinado com o
 *     corpus em português completo vê "e aí, como vai?" em vez
 *     de "eai", que nem está no vocabulário.
 *
 * Só palavras inteiras são expandidas ("ta" vira "está", mas
 * "taça" não muda) e a expansão é idempotente (expandir de novo
 * não muda nada: "e aí" não está na tabela). Pontuação, espaços
 * e palavras fora da tabela passam como estão.
 */
#ifndef ABR_GIRIA_H
#define ABR_GIRIA_H

#include <stddef.h>

/* Expande as gírias de `texto` em `saida` (até saida_size-1
 * bytes, com '\0'). Retorna 0 ou -1 (texto ou saida NULL, ou a
 * saída não cabe — nesse caso `saida` fica truncada, com '\0',
 * e o chamador deve usar o texto original). */
int giria_expandir(const char *texto, char *saida, size_t saida_size);

#endif /* ABR_GIRIA_H */

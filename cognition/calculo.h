/* ABR — Artificial Brain Runtime
 * cognition/calculo.h — Conta simples no motor cognitivo (v0.9.1)
 *
 * Aritmética por REGRA, não por geração: o ABR não aprende a
 * somar prevendo palavras — ele detecta a conta na pergunta e
 * CALCULA o resultado. Ver MODELO.md §19.3.
 *
 *   "2+2"              -> "2 + 2 = 4, Senhor."
 *   "quanto é 3 + 5?"  -> "3 + 5 = 8, Senhor."
 *   "5 vezes 4"        -> "5 vezes 4 = 20, Senhor."
 *   "10 / 3"           -> "10 / 3 = 3,33, Senhor."
 *   "2,5 + 1,5"        -> "2,5 + 1,5 = 4, Senhor."
 *
 * Só é reconhecido quando a pergunta É a conta (com aberturas
 * como "quanto é", "calcule" ou "ta mas" antes, e "?" ou "="
 * depois). Sem conta reconhecível, retorna 0 e a conversa segue
 * normal — nunca inventa resultado. Divisão por zero não é
 * calculada: responde que não dá para dividir por zero.
 */
#ifndef ABR_CALCULO_H
#define ABR_CALCULO_H

#include <stddef.h>

/* Detecta uma conta simples em `texto` e calcula o resultado.
 * Escreve a resposta em português em `resposta` (até
 * resposta_size-1 bytes, com '\0'). Retorna 1 se reconheceu a
 * conta (inclusive divisão por zero, que tem resposta própria)
 * ou 0 se não há conta — nesse caso `resposta` não é tocada. */
int cog_calcular(const char *texto, char *resposta, size_t resposta_size);

#endif /* ABR_CALCULO_H */

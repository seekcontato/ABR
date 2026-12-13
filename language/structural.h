/* ABR — Artificial Brain Runtime
 * language/structural.h — Via estrutural da linguagem (PLANO.md
 * §18.4, portado da v1.0.0 local em 2026-12-13; CEREBRO-COMPLETO.md §9)
 *
 * A via estrutural é o lado da FORMA da linguagem: sintaxe e
 * construção de frases como módulo próprio, por cima da geração
 * autorregressiva. Ela não substitui a rede — a rede continua
 * escolhendo as palavras; a via estrutural REVISA e ORGANIZA o
 * que a rede gera, com regras simples e documentadas:
 *
 *   - ordem de palavras: a frase começa com palavra (não com
 *     pontuação) e não repete a mesma palavra em sequência;
 *   - concordância básica: aqui, só o corte no lugar certo — a
 *     frase termina num sinal final (. ? !) e o próximo turno
 *     ("senhor :" / "abr :") não entra na resposta;
 *   - pontuação: maiúscula no começo, um só sinal no fim, sem
 *     espaço antes da pontuação e sem espaço duplo;
 *   - corte de frases: dividir o texto gerado em frases
 *     completas e ficar só com as N primeiras.
 *
 * Não é gramática completa: não há análise sintática, flexão nem
 * concordância de gênero/número — isso fica para a v1.1.0+ (e a
 * organização de parágrafos e textos longos também). O que há são
 * regras de superfície que deixam a frase gerada legível sem
 * inventar conteúdo. Ver MODELO.md §24.2.
 */
#ifndef ABR_STRUCTURAL_H
#define ABR_STRUCTURAL_H

#include <stddef.h>

/* Maior frase que a via estrutural manipula, em bytes. */
#define STRUCT_SENTENCE_MAX 512

/* Arruma uma frase: tira os espaços das pontas, colapsa espaços
 * duplos, tira o espaço antes da pontuação, colapsa pontuação
 * final repetida (".." -> ".", "!!" -> "!"), põe maiúscula na
 * primeira letra e garante um sinal final (. ? !). Escreve em
 * `out` (até out_size-1 bytes) e retorna 0, ou -1 (texto vazio,
 * sem palavra, ou não cabe). `in` e `out` podem ser o mesmo
 * buffer. */
int struct_fix_sentence(const char *in, char *out, size_t out_size);

/* Quantas frases completas há no texto (cada corrida de ".?!" no
 * fim de uma frase conta uma vez: "oi!!" é uma frase). */
size_t struct_sentence_count(const char *text);

/* A n-ésima frase completa (0 = a primeira), com o sinal final
 * incluído e os espaços das pontas tirados. Escreve em `out` e
 * retorna 0, ou -1 (não há essa frase ou não cabe). */
int struct_nth_sentence(const char *text, size_t n,
                        char *out, size_t out_size);

/* Junta as `max_sentences` primeiras frases completas do texto,
 * cada uma arrumada por `struct_fix_sentence`, separadas por um
 * espaço. Retorna 0 ou -1 (nenhuma frase completa ou não cabe). */
int struct_join_first(const char *text, size_t max_sentences,
                      char *out, size_t out_size);

/* Checa a forma do texto e descreve os problemas em `issues`
 * (separados por "; ", até issues_size-1 bytes). Retorna quantos
 * problemas achou (0 = forma ok): texto vazio, começar com
 * pontuação, espaço duplo, espaço antes da pontuação, pontuação
 * final repetida, palavra repetida em sequência, sem pontuação
 * final. */
int struct_check(const char *text, char *issues, size_t issues_size);

/* O "padrão" de uma frase: as 3 primeiras palavras, em
 * minúsculas, separadas por espaço ("o gato dorme"). É o que o
 * SGC usa para a anti-repetição: duas frases com o mesmo padrão
 * são o mesmo começo de ideia. Retorna 0 ou -1 (frase sem
 * palavra). */
int struct_pattern(const char *sentence, char *out, size_t out_size);

#endif /* ABR_STRUCTURAL_H */

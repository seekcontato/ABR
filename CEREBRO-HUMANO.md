# O cérebro humano no ABR — grande atualização

Pedido do Sergio (2026-12-11): pesquisar como funciona o cérebro
humano, todas as suas funções, fazer uma grande atualização — e
tirar o que é inútil e não se relaciona com o cérebro.

A lição central da pesquisa: o cérebro **não é uma rede
homogênea**. São sistemas especializados em escalas de tempo
diferentes — ativar pouco, prever, errar, marcar o que importa,
guardar episódios rápido, consolidar devagar, esquecer
seletivamente. Este documento é o mapa: sistema biológico →
módulo do ABR → o que foi implementado → medição.

Código novo: `cognition/cerebro_humano.h/.c` (os cinco sistemas),
ligado ao motor cognitivo (`CogEngine.ch`), à conversa
(`cognition/conversa.c`), à simulação (`mental/simulation.c`), ao
treino autônomo (`training/autonomo.c`) e à interface
(`main.c`). Raciocínio sempre visível: cada sistema aparece na
árvore do `conversar`.

## Mapa

| Sistema biológico | Função | No ABR | Estado |
|---|---|---|---|
| Córtex hierárquico esparso | representação distribuída, top-k, previsão | núcleo compacto 5M + fileira ativa + reconstrução + modelo MLP nos neurônios | já existia |
| Neuromoduladores + amígdala | saliência; aprendizagem de três fatores | **novo** — etapa 1 | implementado |
| Hipocampo | memória episódica rápida, separação/completação, replay | **novo** — etapa 2 | implementado |
| Sono | replay → consolidação, poda | **novo** — etapa 3 (`abr dormir`, `/dormir`) | implementado |
| Gânglios da base | seleção competitiva, valor por erro de previsão, hábitos | **novo** — etapa 4 | implementado |
| Tálamo + hipotálamo | portão de atenção, homeostase | **novo** — etapa 5 | implementado |
| Cerebelo | correção fina de sequência/ritmo | — | não feito (menor valor aqui) |

## Etapa 1 — Neuromoduladores + saliência (amígdala)

Quatro escalares globais no motor cognitivo, com decaimento para
o basal a cada turno:

- **dopamina** — correção do Sergio ou hipótese rejeitada
  (erro de previsão): sobe;
- **acetilcolina** — novidade (conceito não achado, "não sei"):
  sobe; familiaridade (hipocampo reconheceu a fala) derruba a
  novidade — repetir "oi" não satura;
- **noradrenalina** — surpresa (1 − confiança média da geração);
- **serotonina** — calma: rotina sobe, correção derruba.

A **saliência** (amígdala) mistura os sinais e modula a força do
treino autônomo por troca — épocas e lr escalam em [0,35, 2,2],
nunca zero (o treino autônomo continua ligado, decisão do
Sergio; a modulação é o remédio, não o desligamento). Correção
treina com força mínima 1,8. A acetilcolina também aprofunda a
reconstrução (+2 passos de fileira quando > 0,55). Os níveis
aparecem na árvore: `neuromoduladores: dopamina … (saliência …,
força do treino …)`.

Medição (sessão real, modo palavra): "oi" repetido → força do
treino **1,00 → 0,73 → 0,71 → 0,62** (rotina treina cada vez
mais fraco); correção "não é isso" → dopamina 0,75, saliência
0,92, força **1,82**. Prova de deriva curta (3 sessões de
oi/tudo bem/obrigado): a saudação ainda alonga ("oi, senhor." →
"oi, tudo bem, senhor." → "oi, tudo bem, até, senhor.") — a
modulação freia, não zera, a deriva nesta prova.

## Etapa 2 — Hipocampo episódico

Índice rápido de até 256 episódios (anel): cada troca vira padrão
esparso de palavras (hashes) com assinatura própria (separação:
episódios parecidos não colidem) e saliência, gravado em **uma
exposição**. Os neurônios do padrão são estimulados na região de
Memória do núcleo compacto com passo + Hebb — o episódio mora
também nos neurônios. **Completação**: pista parcial recupera o
episódio inteiro (cosseno de palavras, limiar 0,45, bônus de
saliência); as palavras da resposta lembrada entram no reforço
da geração (modo palavra) e a recuperação aparece na árvore.
Persiste em `hipocampo.bin`, ao lado do `nucleo.bin` (formato do
`nucleo.bin` intacto), junto com gânglios e homeostase.

Medição: 2º "oi" já recupera o episódio do 1º (semelhança 0,70);
sessão nova restaura o hipocampo e completa "gato sofá" com o
episódio da sessão anterior.

## Etapa 3 — Sono / consolidação

`abr dormir [memoria] [conceitos] [modelo]`, `/dormir` dentro do
conversar, ou `ABR_DORMIR_AO_SAIR=1` ao sair. O sono faz:
**replay** dos episódios mais salientes treinando a rede lenta,
**consolidação** da memória (`mem_consolidate`), **poda** do
núcleo (`n5_reciclar`: sinapses fracas somem, neurônios fracos
reciclados com herança) e restauração da homeostase.

Replay seletivo, medido: a primeira versão (replay de tudo,
até 3 épocas) **degradou** a saudação ("oi" → "gato entendi.")
porque revivia recusa ("não sei...") e fato longo verbatim.
Agora recusa e resposta longa (>90 caracteres) não entram, e o
replay é de 1 época (2 se saliência > 0,75). Depois do conserto:
replay de 5 episódios, 64 neurônios reciclados, e "oi" →
"oi, senhor.", "quem é você" → "sou o abr, senhor." — intactos.

## Etapa 4 — Gânglios da base

Valor aprendido por **erro de previsão de recompensa** para pares
(fala, resposta): `valor += 0,3·(recompensa − valor)`. Recompensa:
hipótese aceita na simulação +1, segunda chance +0,2, rejeição
−0,8, correção do Sergio no turno seguinte −1. A **seleção
competitiva** soma `0,15·valor` à nota de cada hipótese.
Resposta com ≥3 usos e valor > 0,65 vira **hábito**: caminho
rápido sem gerar, marcado na árvore (`gânglios da base: hábito`)
— fato da base e conta têm prioridade, e correção derruba o
valor e desfaz o hábito. Não é resposta pronta escondida: foi
aprendido por recompensa e continua visível.

Medição: 4º "oi" seguido sai pelo hábito ("oi, senhor.", conf
0,90); correção em seguida derruba o valor abaixo do limiar
(teste unitário).

## Etapa 5 — Tálamo + homeostase

**Portão de atenção**: poucos sinais de reforço por vez para a
geração (8–64; saliência/acetilcolina abrem, energia baixa
fecha), aplicado ao conjunto conhecimento+reconstrução+hipocampo.
**Homeostase**: energia cai a cada turno (custo = passos de
geração), necessidade de sono cresce com episódios salientes;
quando passa do limiar, a árvore sugere `/dormir`. O sono
restaura os dois.

Cerebelo (correção fina de sequência/ritmo) não foi feito: é o
de menor valor aqui — a geração já é letra a letra visível, e a
guarda anti-repetição continua pendente como item próprio.

## Auditoria — o que não é cérebro

Pedido do Sergio: "tirar coisas inútil que não se relaciona com
o cérebro". Achados:

**Não há assistente de comandos no código.** Busca por frases
prontas ("como posso ajudar" e afins): nada. A camada roteirizada
já tinha sido removida antes; o que resta de texto fixo está na
lista de fronteira abaixo.

**Removido (código morto, sem nenhum chamador, nem testes):**

- `gen_encode_prompt_char` (`language/generation.c/.h`) — o
  caminho real usa `tokenizer_encode_char` direto;
- `neuron_is_resting` (`core/neuron.c/.h`) — ninguém lia.

**Candidatos de fronteira — NÃO removidos, para o Sergio decidir:**

1. **Regra de matemática** (`cognition/calculo.c`): "2+2" é
   calculado por regra, não gerado pelo cérebro. A favor de
   ficar: acerta sempre e aparece marcado como regra na árvore.
   Contra: não é o modelo gerando as próprias palavras.
2. **Servidor web `servir`** (`web/server.c`, 743 linhas): chat
   no navegador; não está ligado ao núcleo/hipocampo (o motor
   cognitivo roda, mas sem persistir os sistemas novos nem
   mostrar a árvore). É interface, não cérebro.
3. **Fallbacks prontos**: "não sei responder isso, Senhor." e o
   "Não sei o que é 'X'. Me ensina?" — texto fixo, mas é a
   honestidade do desenho (não inventar) e o convite ao ensino
   por experiência, que fica.
4. **Respostas verbatim da base de conceitos**: fato achado sai
   como está escrito em `conceitos.txt`, sem passar pela geração.
   É a memória declarativa; a alternativa seria gerar a partir
   dela (o reforço de conhecimento já faz parte disso).
5. **Demos** (`demo`, `demo-vivo`, `demo-memoria`,
   `demo-cognicao`, `demo-mental` + `runtime/scheduler.c`, que só
   a demo-vivo usa): comandos de demonstração, não de conversa.
   Remover muda a superfície da CLI, por isso não foi removido
   sem decisão.
6. **Comandos de inspeção** (`tokens`, `info`, `conceitos`,
   `frases`, `memoria`, `perguntar`, `pensar`): ferramentas de
   diagnóstico/treino, não cérebro — mas são como o Sergio
   inspeciona e alimenta o modelo.

## Validação

- `make test`: **2570 ok, 0 falhas** (era 2530; +40 checagens em
  `teste_cerebro_humano`: moduladores, hipocampo
  separação/completação, gânglios/hábito, tálamo/homeostase,
  sono e persistência).
- Conversar real `--char --cerebro` (mlp2, 10 falas, sessão
  limpa por fala): **idêntico à base** — "oi" → "oi, senhor."
  (0,79), "kkk" → "kk é risado, senhor." (0,81), 2/9 critérios,
  sem regressão.
- Modo palavra: "oi"/"quem é você" intactos; hábito, correção,
  hipocampo entre sessões e sono medidos acima.
- Nada publicado; modelo vivo e mlp2 intocados (md5 conferidos).

## Veredito honesto

Os cinco sistemas estão vivos e visíveis, e dois efeitos são
reais e medidos: a rotina treina fraco e a correção treina forte
(o freio da deriva sem desligar o aprendizado), e o hipocampo
reconhece e completa episódios entre sessões. O que ainda não
mudou: a qualidade da geração em si (o mlp2 continua 2/9 — o
gargalo segue sendo a fidelidade da realização int8) e a deriva
de longo prazo, que a modulação freia mas não zerou na prova
curta. Os sistemas novos dão ao ABR os *órgãos* que faltavam;
a inteligência da fala continua limitada pelo modelo.

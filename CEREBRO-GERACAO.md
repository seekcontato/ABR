# O modelo inteiro dentro do cérebro

ABR v1.0.0 — modo único. Decisão do Sergio (2026-12-11, 02:15):
o modelo de caracteres deve morar **inteiro dentro do núcleo** e a
geração deve nascer da ativação se espalhando pelos neurônios, sem
consultar a tabela. A intuição dele: a tabela faz a média ponderada
do contexto e perde a ordem; o cérebro guarda a sequência na cadeia
de disparos — por isso a geração do cérebro pode ser melhor.

Este documento registra o desenho, o mapeamento exato, a calibração
e a medida honesta: **o cérebro ainda NÃO gera melhor que a tabela**
(ver "Veredito"). A hipótese da ordem se confirma por passo (o modo
temporal acerta 81% do top-1 da tabela, contra 56% do uniforme), mas
o erro por passo se acumula no rollout e o cérebro perde o fio mais
rápido que a tabela. A frente 2(a) — 1 neurônio por posição da
janela — **consertou o colapso do uniforme** (não há mais corridas
`ssss…`/`aaaa…`), mas não moveu o top-1; as frentes 2(b)
(acumulação mais fina) e 2(c) (amostragem) foram tentadas, medidas
e **revertidas** (pioraram — ver "Frente 2"). Em 2026-12-11, duas
frentes novas: **Frente 1 — mais dados** (livros e dicionário em
doses pequenas, intercaladas com o kkk) **não passou do platô de
13/16** — o teto é de expressividade, não de dados; e **Frente 2
(continuação) — calibrar as probabilidades**: o softmax sobre os
potenciais (T=4, medido) aproxima a distribuição da tabela
(KL 3,5→0,70) e a amostragem com temp 1,3 **agora se comporta**
(mantém as frases exatas no temporal) — o pré-requisito da
amostragem está cumprido, mas o cérebro continua sem gerar melhor
que a tabela.

## O que é

Hoje o ABR é híbrido: a rede autorregressiva (tabela de pesos) gera
a resposta e o núcleo só reforça/reordena candidatas (reconstrução).
Aqui o caminho é outro: na carga, os pesos do modelo de caracteres
são importados para dentro do núcleo compacto (Nucleo5) como
sinapses; na geração, os neurônios do prompt são estimulados, a
ativação se propaga pela fileira ativa, e o neurônio de saída de
maior potencial é o próximo caractere — letra por letra, até `<fim>`.
A tabela **não é consultada** na geração: a rede só é lida na
importação (o teste de geração sem a tabela prova isso — ver
"Testes").

O modelo de caracteres tem 64 tokens, K=16, dim=64, ~8 mil pesos,
33 KB (`treino-char/modelo_char16.bin`). É ele que mora no cérebro:
o modelo de palavras tem 11,5M de pesos e não caberia no semeado.

## Mapeamento exato

Todo o modelo vive na região de **Ativação, bloco 0**, nos locais
**200..2313** (acima dos espelhos da reconstrução, que usam os
locais 0..99 — sem colisão). Desde a frente 2(a) (2026-12-11), o
layout é **1 neurônio por POSIÇÃO da janela**, não por caractere
(ver "Frente 2(a)"):

| Papel | Neurônios | Locais |
|---|---|---|
| contexto: posição p (0..15) × token c (0..63), 2 por par | 2.048 | 200 + (p·64 + c)·2 (fatias 0/1) |
| saídas: token j (0..63), 1 por caractere | 64 | 2248+j |
| viés: 2 neurônios | 2 | 2312 (saídas 0..31), 2313 (saídas 32..63) |

Total: **2.114 neurônios do modelo, 65.600 sinapses** (+1.314
neurônios / +173 KB sobre o layout antigo). Cada par ((posição p,
caractere c), saída j) tem **exatamente uma sinapse**, com o peso
aprendido — o MESMO peso para todas as posições (a recência vem do
momento do disparo, não do peso). A sinapse de `ctx[c][0]` vai para
as saídas 0..31 e a de `ctx[c][1]` para as saídas 32..63. O peso é
o produto interno `W_j . emb[c]` — a contribuição do caractere c
para o logit da saída j — quantizado para int8 na escala da
pontuação:

- uniforme: `w = q(4 * (S/K) * (W_j . emb[c]))`, viés `w = q(4 * S * bias_j)`
- temporal: `w = q(4 * (S/soma_dec) * (W_j . emb[c]))`, viés `w = q(4 * (S/0,85) * bias_j)`,
  com `soma_dec = soma_{k=1..K} 0,85^k` (≈ 5,25 para K=16)

com `q(x) = round(x)` grampeado em [-127, 127] e **S = 4,0**
(`CG_ESCALA_PADRAO`). O traço de cada sinapse importada é zerado e
os limiares das saídas são fixados em +32 (o máximo): as saídas
**não disparam** — o potencial é a leitura, não o disparo. Os
neurônios de contexto/viés têm energia cheia e limiar 0 (o estímulo
64 dispara).

A importação é **idempotente** (os mesmos pesos, os mesmos valores)
e os pesos persistem em `nucleo.bin` como as demais sinapses do
núcleo (a seção compacta salva os arrays crus). O treino continua
manual e na tabela; o cérebro é um snapshot dos pesos — no
`conversar`, ele é **reimportado após cada treino autônomo**, para
não ficar defasado.

## Pontuação (um próximo caractere)

Antes de pontuar, o estado transitório é zerado: os flags de passo
(PRE/disparo/repouso) de todo o núcleo, a fileira é esvaziada (só os
neurônios do modelo entram nela, pela injeção) e os 2.114 neurônios
do modelo voltam a potencial zero, energia e limiar iniciais. As
**pontes entre regiões são desligadas** durante a pontuação
(`n5_sem_pontes`) e religadas depois — ver "O bug do determinismo".

Dois modos de injeção (`ABR_CEREBRO_MODO=uniforme` alterna; o
padrão é o temporal):

- **uniforme**: os K caracteres do contexto entram juntos, mais o
  viés; 2 passos de núcleo por caractere gerado. Cada caractere
  distinto pesa S/K (o viés pesa S, uma vez, como no logit).
- **temporal**: os caracteres entram um por passo, do mais antigo
  ao mais recente; K+1 passos por caractere gerado. O decaimento
  0,85 por passo vira o peso de recência: o mais antigo chega com
  0,85^K e o mais recente com 0,85 — como a média ponderada da
  tabela. O viés entra com o último caractere (decai só 0,85).

A propagação soma `w/4` (divisão inteira — |w|<4 contribui zero) no
potencial da saída; a saída de **maior potencial** é o próximo
caractere. A leitura é depois do decaimento do último passo
(×0,85): um total de 3 é lido como 2, e um total de 1 some (1×0,85
= 0). A "probabilidade" mostrada na tela é o **softmax sobre os
potenciais** à temperatura `temp_softmax` (padrão 4,0 — ver
"Calibração (softmax)"): antes era o potencial normalizado
mín-máx (1,00/0,93/0,89 em média — achatado, quase uniforme
entre as 3, por isso a amostragem falhava). O softmax é monótono
no potencial, então o argmax e o top-3 não mudam — só a forma da
distribuição.

Disparos esperados por caractere: 2 por POSIÇÃO da janela (cada
ocorrência dispara uma vez, mesmo repetida — são neurônios
diferentes) + 2 do viés = **34** (2·16 + 2). A repetição pesa de
verdade: com "aa" na janela, o 'a' aparece em duas posições e a
contribuição dobra (o teste prova: potencial lido 5 com "aa"
contra 2 com "ab" na rede sintética — no layout antigo os dois
liam 2, porque o repetido saturava e contava uma vez só).

## Interface

O caminho do cérebro é um modo; o modo palavra e a geração por
tabela continuam existindo e funcionando:

```bash
abr gerar --char --cerebro "texto" [n] [modelo] [-v]
abr conversar memoria.txt conceitos.txt modelo.bin --char --cerebro
```

`--cerebro` exige `--char` e um modelo de caracteres carregado.
No `gerar -v`, a linha `geração no cérebro: N passo(s), M
disparo(s), maior potencial V, menor V, N saturada(s)` aparece
depois dos passos. No `conversar`, a mesma linha aparece no
raciocínio (sempre visível, como o mecanismo principal de geração,
não como reforço) e o cabeçalho mostra `geração no cérebro (modelo
dentro do núcleo)`. A geração continua visível e não-instantânea
(ritmo por letra no TTY, como já existe).

## Calibração

Medida com sondas contra o `modelo_char16.bin` (antes da
implementação, em simulação float):

- Produtos internos W.emb: min −125,2, max +136,8, desvio 9,5.
  Viés: min −3,894, max +5,766.
- Simulação da pontuação quantizada (56 amostras de
  `dialogos_v4.txt`): **S=4** concorda com a tabela uniforme em
  **93%** e com a tabela (com recência) em 54%; maior |total| 40,
  longe do limiar 64 e da saturação 127. S=6: 84%/54%; S=8: 59%/52%.
  A divergência cérebro↔tabela é dominada pela aproximação uniforme
  (sem recência), não pela quantização int8 — por isso o modo
  temporal existe.

Medida depois, no núcleo real (16 prompts, modelo com o retomar do
kkk — ver "Veredito"): uniforme 9/16 top-1 (56%), temporal 13/16
(81%). No modelo base (sem o kkk): uniforme 6/16, temporal 5/16 —
o retomar afiou os pesos e o cérebro melhorou junto: a fidelidade
do cérebro depende dos pesos estarem grandes/claros.

## Frente 1 — mais treino no modelo de caracteres (2026-12-11)

O modelo base (`modelo_char16.bin`, 110 épocas, perda 2,3239) foi
continuado em cópia versionada (`treino-char/modelo_char16_v2.bin`;
o original ficou intacto), na mesma receita, com a sonda de 16
prompts medida após cada estágio (temporal / uniforme, top-1):

| estágio | o que foi | épocas | tokens | perda | temporal | uniforme |
|---|---|---|---|---|---|---|
| 0 (base) | `modelo_char16.bin` | 110 | 1.965.810 | 2,3239 | 5/16 | 6/16 |
| 1 | retomar `kkk.txt` 10 | 120 | 1.967.250 | 1,1162 | **13/16** | 9/16 |
| 2 | retomar `dialogos_v4.txt` 10 | 130 | 2.518.160 | 2,3222 | 5/16 | 2/16 |
| 3 | retomar `kkk.txt` 10 de novo | 140 | 2.519.600 | 1,0954 | 10/16 | 7/16 |
| 4 | retomar `conversa-treino.txt` 20 | 160 | 2.802.580 | 2,0142 | 5/16 | 4/16 |

**Veredito da frente 1: platô em 13/16.** Só o retomar do kkk
levou o temporal de 5/16 para 13/16 — mas o `dialogos_v4` lavou a
nitidez do kkk (5/16) e o segundo kkk só recuperou em parte
(10/16); mais 20 épocas de conversa-treino voltaram a 5/16.
Nenhum estágio passou do campeão do estágio 1. **Campeão =
estágio 1** (`modelo_char16_v2.bin`, 120 épocas, 1.967.250 tokens,
temporal 13/16, uniforme 9/16 — verificado após o restauro). Mais
épocas na mesma receita não empurram o cérebro além de 13/16: é
um teto de expressividade (o mesmo de MODO-CARACTERES.md §3), não
de épocas. Um segundo ciclo completo (dialogos 10 + kkk 10) a
partir do campeão não foi rodado: os estágios 2–3 já medem
exatamente esse ciclo (dialogos → 5, kkk → 10) e terminam abaixo
de 13/16.

## Frente 2 — melhorar o cérebro (2026-12-11)

Medido após cada mudança, no campeão v2, com a sonda de 16 prompts
(top-1 por passo) + rollout de 40 caracteres nos 6 prompts
("oi", "kkk é", "como você funciona", "quantos olhos nós temos",
"tchau", "o que é um gato"). Regra aplicada: piorou, reverteu.

### (a) 1 neurônio por POSIÇÃO da janela — MANTIDO

Antes, 1 neurônio por caractere (128 de contexto): cada caractere
distinto disparava uma vez por pontuação e o `<bos>` (14 das 16
posições num prompt curto) inflava. Agora são 2 fatias × 64 tokens
× 16 posições = **2.048 neurônios de contexto** (locais 200..2313;
o `cg_importar` estende o bloco 0 da Ativação quando precisa, com
`n5_estender_bloco0()` — neurônios novos nascem zerados, inertes;
+173 KB). Cada ocorrência dispara um neurônio diferente, então a
repetição conta e o `<bos>` não infla mais.

Medido no campeão v2 (sonda de 16 prompts):

| | antes (a) | depois (a) |
|---|---|---|
| uniforme top-1 | 9/16 | 9/16 |
| uniforme top-3 | 11/16 | **14/16** |
| temporal top-1 | 13/16 | 13/16 |
| temporal top-3 | 14/16 | **15/16** |

Top-1 parado, top-3 melhor nos dois modos — **mantido**. No
temporal, por prompt: consertou "sim" (→ 'k'), "bom dia" (→ '.')
e "obrigado" (→ '.'); quebrou "kkk" (tabela ' ', cérebro agora
',' — era certo antes). Os potenciais cresceram (até 49, sem
saturar) porque o `<bos>` agora dispara 14 vezes em vez de ~5.

O ganho grande apareceu no **rollout**: o uniforme **não colapsa
mais** em corridas de um só caractere. Antes: `oi
sasssssssssssssao midaaaaaaaaaasao.`; depois: `oikk kk é ssada. /
rakkkkk k, kk,ne nranhoor`. O mesmo em "tchau"
(`tchauoooooooooooo.` → `tchaukk ora. / kk, rinekkk kdao.`) e em
"o que é um gato" (`… aaaaamsiaaaaaaaa …` → `o que é um
gatoriandoi. / kkk ,k ekkk nréda soi.`). O temporal ficou
praticamente igual (`kkk é rasa. / k que sam qua endo.`).

### (b) Acumulação mais fina — REVERTIDO (duas tentativas)

**(b1) Divisor de propagação 1 em vez de 4.** Ideia: com `w/4`
inteiro, contribuições |w|<4 somem; com `w/1`, cada peso chega
inteiro ao potencial. Implementado com `div_propagacao` no núcleo
(padrão 4, 1 durante a pontuação) e o import quantizando com o
mesmo divisor. Medido: uniforme 9/16 → **10/16** (top-3 14/16 →
15/16), temporal 13/16 → **11/16** (top-3 15/16 → 13/16) — e o
teste de concordância passou a falhar (2043 ok, 1 falha).
**Revertido.** Lição: o `q(4·a·dot)` com clip em 127 funcionava
como teto por termo (31,75): com div=1, os dots extremos passam
cheios (até 104) e viram disputas próximas que o cérebro perde.
A calibração D=4 + decaimento final é um ótimo local — o ruído
da quantização é estrutural, não um defeito a remover.

**(b2) Pular o decaimento no último passo.** Ideia: o decaimento
final (×0,85) é um fator comum e não muda o argmax em aritmética
real — mas em inteiros apaga os totais pequenos (1→0, 2→1) e
empata totais próximos. Implementado com `sem_decaimento` no
núcleo (só no último passo da pontuação) e a escala temporal
ajustada (`soma_dec` 0,85^1..0,85^16 → 0,85^0..0,85^15, viés S
em vez de S/0,85 — o perfil de recência normalizado fica
idêntico). Medido: uniforme 9/16 (top-3 14/16), temporal 13/16 →
**11/16** (top-3 15/16 → 12/16); no rollout, sem ganho (`kkk é
rasa.` continua; "sanhro" no lugar de "sam"). **Revertido.**
Lição: o truncamento do decaimento final criava empates que o
desempate (menor id primeiro) resolvia a favor da tabela; sem
ele, os totais "verdadeiros" do cérebro discordam mais da tabela.
Prova de que o apagamento existe (e é real): na rede sintética
do teste de amostragem, o 'd' soma 1 e some no decaimento final
(1×0,85 = 0) — a prob dele fica 0.

### (c) Amostragem em vez de argmax guloso — REVERTIDO

Implementado reutilizando o mecanismo do conversar
(`gen_amostrar_top3_idx`, peso p^(1/temp), PRNG xorshift32
determinístico), com `ABR_CEREBRO_TEMP` (padrão 1,0 = argmax).
Medido no rollout (40 caracteres, campeão v2):

- temp 1,0: **idêntico ao guloso** (diff vazio contra o rollout
  da frente (a)) — o caminho padrão não mudou.
- temp 1,3: **bem pior**. O temporal perde o fio: `oi. / u
  érkido. / qk aéu ba." / ké! bo reide.k i` (guloso: `oi sa
  éra.k sado.kk isa qua endo.kk isado.`); `kkk é. / u é bao.k
  queindo.` (guloso: `kkk é rasa.` — perde até o "rasa.");
  `como você funcionad.` (guloso: `como você funciona.` exato).
  Quebra os loops, mas o que entra no lugar é ruído, não texto
  melhor.
- temp 1,6: **idêntico ao 1,3** nos primeiros prompts — o knob
  quase não muda nada.

**Revertido.** Causa medida: as "probabilidades" do cérebro são
potenciais normalizados mín-máx — achatadas perto de 1,0 (ex.:
1,00 / 0,86 / 0,78). Com p^(1/temp), os pesos ficam 1,0 / 0,89 /
0,83 a temp 1,3 — o sorteio é quase uniforme entre as 3, bem
mais aleatório que no conversar (onde as probs são softmax).
Pré-requisito para retomar a amostragem: **calibrar as
probabilidades** (softmax sobre os potenciais, com escala em
unidades de potencial), para o temp voltar a ter efeito.

## Frente 1 — mais dados (2026-12-11, segunda rodada)

Depois do platô de 13/16 com mais épocas na mesma receita, a
hipótese era dados novos: livros de domínio público e dicionário,
em doses pequenas, intercaladas com o retomar do kkk (a lição
medida: dado geral lava a nitidez do kkk). Base: campeão v2
(120 épocas, temporal 13/16, uniforme 9/16). Sonda de 16 prompts
após cada dose; regra: 2 doses sem ganho → parar.

| dose | o que foi | perda | temporal top-1 / top-3 | uniforme top-1 / top-3 | prova "kkk é" (tabela) |
|---|---|---|---|---|---|
| B0 (v2) | campeão | 1,1162 | 13/16 / 15/16 | 9/16 / 14/16 | `kkk é risada.` exato |
| B1 | Dom Casmurro inteiro, 3 ep | 2,6658 | 3/16 / 8/16 | 3/16 / 9/16 | `kkk éuri, a des…` (perdida) |
| S1 | Dom Casmurro fatia 97 KB, 1 ep | 2,7047 | 7/16 / 11/16 | 6/16 / 12/16 | `kkk éia ra com…` (perdida) |
| S1k | S1 + retomar kkk 10 | 1,2419 | 11/16 / 15/16 | 8/16 / 12/16 | `kkk é risada.` exato |
| D1 | dicionário fatia 100 KB, 1 ep | 2,6456 | 10/16 / 14/16 | **10/16** / 15/16 | `kkk éara a prada…` (perdida) |
| D1k | D1 + retomar kkk 10 | 1,1895 | 10/16 / 14/16 | 9/16 / 12/16 | `kkk é risada.` exato |

Lições medidas:

- **Qualquer dose de livro lava a nitidez**: até 1 época em 97 KB
  derruba o temporal de 13/16 para 7/16 (o livro inteiro, 3
  épocas: 3/16). O livro ensina estatística de prosa do século
  XIX ("masso", "essste", "temossse") que compete com os pesos
  afiados do diálogo na mesma matriz 64×64 — não há onde os dois
  viverem separados.
- **A intercalação com o kkk recupera, mas não passa do campeão**:
  S1k volta a 11/16, D1k fica em 10/16. O dicionário derruba
  menos (10/16 direto, e o uniforme bate 10/16 — o melhor
  uniforme até aqui) e o rollout dele traz "temos." exato no
  temporal (v2 tinha "temosa."), mas o top-1 não passa de 13/16.
- **O rollout não melhora**: S1k e D1k mantêm as primeiras frases
  (kkk exato, "como você funciona." exato) e continuam garbleando
  depois, com atratores novos ("kkk, que o bora.", "mora",
  "radeso"). O livro não ensina a soletrar frases limpas nesta
  escala.
- **Alarme no D1k**: disparos 1386–1446 por rollout (esperado
  1360) e menor potencial −90/−105 — os pesos do dicionário são
  maiores e algumas saídas disparam no meio da pontuação (ver a
  limitação da regulação em "O bug do determinismo").

**Veredito da frente 1 (segunda rodada): parar.** Três doses de
dados novos (livro inteiro, fatia, dicionário), todas com
intercalação do kkk, nenhuma passou de 13/16. O platô é de
**expressividade** (log-linear, K=16, dim=64, uma só matriz
64×64): dado novo dilui os pesos afiados mais rápido do que
ensina ortografia. **Campeão continua o v2.** As saídas estão em
`treino-char/probes/rollout_v3_b1.txt`, `rollout_v3_s1k.txt` e
`rollout_v3_d1k.txt`.

## Calibração (softmax) — frente 2, continuação (2026-12-11)

Implementado em `core/cerebro_geracao.{h,c}`: `cg_softmax_potenciais()`
(softmax sobre os 63 potenciais, `p_j = exp((v_j - max)/T) / soma`),
`cg_set_temp_softmax()`, `cg_ler_potenciais()` (diagnóstico) e a
amostragem de volta em `cg_gerar` (xorshift32 determinístico,
semente FNV-1a do prompt; `ABR_CEREBRO_TEMP`, padrão 1,0 =
argmax; `ABR_CEREBRO_SOFTMAX_T` sobrescreve o T). O softmax é
monótono: o argmax e o top-3 não mudam — a sonda prova (13/16
temporal, 9/16 uniforme, idênticos ao pré-calibração) e o rollout
com temp 1,0 é **byte-idêntico** ao guloso
(`rollout_v2_softmax_t10.txt`, diff vazio).

### A medida que escolheu o T (sonda 4, `probe4_softmax.c`)

16 prompts, campeão v2. Antes (mín-máx): top-3 médio
**1,00/0,93/0,89** (uniforme) e **1,00/0,92/0,86** (temporal) —
ainda mais achatado que o 1,00/0,86/0,78 do relatório anterior.
Depois (softmax), KL(tabela || cérebro) média e |Δ| na prob do
top-1 da tabela:

| T | uniforme KL / \|Δ\| | temporal KL / \|Δ\| | soft top-1 médio (tab: 0,63) |
|---|---|---|---|
| 1 | 3,455 / 0,431 | 3,681 / 0,320 | 0,85 / 0,90 |
| 2 | 1,395 / 0,379 | 1,817 / 0,258 | 0,73 / 0,81 |
| 3 | 0,850 / 0,359 | 1,042 / 0,196 | 0,61 / 0,71 |
| **4** | **0,698 / 0,355** | **0,746 / 0,153** | **0,50 / 0,61** |
| 5 | 0,701 / 0,381 | 0,648 / 0,175 | 0,41 / 0,52 |
| 6 | 0,772 / 0,411 | 0,648 / 0,239 | 0,33 / 0,43 |
| 8 | 0,982 / 0,471 | 0,777 / 0,355 | 0,22 / 0,30 |
| 16 | 1,671 / 0,563 | 1,437 / 0,532 | 0,08 / 0,10 |

**T=4 é o padrão** (`CG_SOFTMAX_T_PADRAO`): melhor |Δ| nos dois
modos, melhor KL no uniforme; no temporal o KL de T=5/6 é
ligeiramente menor (0,648 vs 0,746), mas o |Δ| é pior (0,175 vs
0,153). E 4 é o valor teórico: os potenciais valem ~S×logit, com
S=4 — `softmax(v/4)` aproxima o softmax da tabela. A prob média
do top-1 a T=4 (0,50 uniforme / 0,61 temporal) casa com a da
tabela (0,63). Saída completa em
`treino-char/probes/probe4_softmax.txt`.

### A amostragem agora se comporta (temp 1,3, antes/depois)

Antes (mín-máx), o temporal destruía as frases exatas: `kkk é. /
u é bao.`, `oi. / u érkido.`, `como você funcionad.` Depois
(softmax, `rollout_v2_softmax_t13.txt`):

| prompt | temporal temp 1,3 (agora) | temporal temp 1,3 (antes) |
|---|---|---|
| oi | `oik a casa sado.` | `oi. / u érkido.` |
| kkk é | `kkk é rasa.` | `kkk é. / u é bao.` |
| como você funciona | `como você funciona sa.` | `como você funcionad.` |
| quantos olhos nós temos | `quantos olhos nós temosa.` | `quantos olhos nós temoso.` |
| tchau | `tchauo. ik soad.` | `tchauro,.` |
| o que é um gato | `o que é um gato amraçode.` | `o que é um gato risa.` |

O temporal **mantém as frases exatas do guloso** ("kkk é rasa.",
"como você funciona", "o que é um gato", "quantos olhos nós
temosa") e varia **depois** delas — a amostragem deixou de
destruir o que o modelo sabe. A variação depois da primeira
frase continua sendo pseudo-palavras (o modelo é fraco), mas o
pré-requisito está cumprido: **o temp voltou a ter efeito**
(temp 1,6 difere de 1,3 — antes eram idênticos) e o sorteio é
determinístico (duas rodadas de 1,3 idênticas). No uniforme, o
1,3 continua ruidoso, mas não pior que o guloso uniforme.
`conversar --char --cerebro` revalidado em diretório limpo
(raciocínio sempre visível, probs softmax na tela: `é (0,77)`,
`rkk (0,33)` — antes 1,00/0,86/0,78).

## O bug do determinismo (achado e consertado)

A primeira versão gerava saídas **diferentes entre duas rodadas**
no mesmo núcleo (e depois de salvar/carregar): o teste de geração
sem a tabela falhava. Causa: a pontuação não estava isolada —

1. as **pontes entre regiões** acordavam os espelhos (Ativação
   0..99) durante a pontuação; os espelhos disparavam e suas
   sinapses aleatórias (semeadas) caíam nas saídas do modelo;
2. a **fileira** carregava neurônios com potencial acumulado da
   reconstrução ou de uma pontuação anterior, que disparavam no
   primeiro passo da pontuação seguinte.

Conserto (em `core/nucleo5.{h,c}` e `core/cerebro_geracao.c`):

- `Nucleo5.sem_pontes` + `n5_sem_pontes()`: o passo pula as pontes
  quando ligado. A pontuação liga antes dos passos e desliga
  depois; fora dela, as pontes funcionam normalmente.
- `cg_zerar_para_pontuar()` esvazia a fileira (`n_ativos = 0` e
  limpa `FL_ATIVO` em todo o núcleo) antes de cada pontuação. O
  potencial/energia dos demais neurônios é preservado: a pontuação
  não apaga o núcleo vivo, só não deixa ele falar junto.

Depois do conserto, duas gerações no mesmo núcleo são idênticas
(inclusive com a tabela zerada entre elas) e a geração após
salvar/carregar é idêntica à de antes de salvar — os testes provam
isso.

Limitação conhecida do isolamento: a **regulação** (fase 4 do
passo) corrói o limiar de todos os neurônios da fileira em 1 por
passo quando a atividade é baixa (sempre, na pontuação). O limiar
das saídas é restaurado para +32 a cada pontuação, então a erosão
máxima dentro de uma pontuação é 17 (temporal) e o limiar de
disparo das saídas nunca cai abaixo de 47 — acima do maior total
medido (40). Se os pesos crescerem muito, uma saída poderia
disparar no meio da pontuação: os disparos medidos são o alarme
(ver "Diagnóstico").

## Frente 2 — o erro do perfil de recência, medido (2026-12-11)

Sonda 5 (`treino-char/probes/probe5_recencia.c`, `probe5_saida.txt`,
`probe5_b2.txt`, `probe5_b4.txt`), no campeão v2. O erro tem três
camadas, em ordem de tamanho:

**1. O perfil ideal (linear vs exponencial) é real, mas pequeno.**
Em float, trocar o perfil linear da tabela pelo exponencial do
cérebro troca o argmax em **3/16** prompts ("tchau", "quem é
você", "tchau senhor"), KL média **0,130**, |Δp| médio 0,108 — e
o top-1 linear fica sempre dentro do top-3 exponencial. Dos 3
erros reais do cérebro na sonda 3 ("o que é um gato", "tchau
senhor", "kkk"), só "tchau senhor" coincide com as 3 trocas do
float. O perfil explica no máximo 1 dos 3 erros.

**2. O erro dominante é o apagamento por truncamento inteiro —
um piso de resolução, não um problema de forma.** A simulação
inteira ideal (pesos brutos medidos via `cg_ler_peso`, decaimento
×85/100 truncado por passo) mostra que as posições 0–6
contribuem **zero**: deltas ideais `[0,0,0,0,0,0,0,1,2,3,4,5,7,9,
11,13]` (soma 55, contra 85 em float). A metade antiga da janela
perde ~17,5 de ~45 unidades de potencial (39% do sinal) — e o
`w/4` inteiro apaga qualquer contribuição |w|<4. O perfil efetivo
medido por ablação não é exponencial nem linear: é quase plano na
metade recente e zero na antiga. Nenhuma reescala de perfil
resolve: a contribuição linear da posição 0 (~0,6 unidade) está
abaixo da resolução inteira — depois de 16 decaimentos truncados
ela é 0 ou ≥2, nunca 0,6.

**3. Saídas disparando no meio da pontuação — secundário, mas
real.** Em núcleo fresco, os 16 prompts reais dão exatamente 34
disparos e **nenhuma saída dispara** (só 1 em "kkk"). Mas em
contextos repetidos (16× o mesmo caractere) **3–9 saídas
disparam** (43–48 disparos): o potencial alto cruza o limiar
erodido pela regulação, a saída zera o potencial acumulado e
propaga suas sinapses semeadas (aleatórias) — é o que explica os
saltos discretos (10s e 20s planos) da ablação. Alarme latente:
com pesos maiores, piora.

**Alinhamento tentado e REVERTIDO.** Escala por posição na
importação (`r_p = T_p/B_p`, `rollout_v3_alinhado.txt`): temporal
13/16 → **12/16** (consertou "o que é um gato", quebrou "sim"),
top-3 igual (15/16), rollout sem melhora (`kkk é rasa.` continua),
perfil efetivo mais plano (razão novo/antigo 0,47×) e mais
disparos. O alinhamento ideal não sobrevive ao inteiro — e encolher
as posições antigas (r_0 = 0,52) só piora o apagamento. Desfeito;
o código voltou ao estado anterior (13/16 confirmado).

## Frente 1(a) — peso posicional aprendido (2026-12-11)

`network/autoregressive.{h,c}` (formato **v4**, ver MODELO.md
§13.5c): um peso treinável `pos_w[p]` por posição da janela,
substituindo a recência fixa linear. Forward:
`h = soma_p pos_w[p] * emb[ctx[p]]`; gradiente
`d pos_w[p] = soma_d dh[d] * emb[ctx[p]][d]` (calculado com os
embeddings de antes da atualização — o mesmo id aparece em várias
posições), taxa `lr/dim`, projeção no simplex após cada passo
(corta negativos, soma 1). Nasce linear; arquivos v<=3 carregam
com o linear. O kernel GPU usa pesos lineares fixos: com pos_w
aprendido, o treino cai para a CPU.

O cérebro realiza `pos_w` nos **dois** modos
(`core/cerebro_geracao.c`, `cg_razao_perfil`): temporal por escala
`r_p = alfa_p/B_p` (desfaz o decaimento) e uniforme por escala
direta `a_p = S * alfa_p` (uma só injeção, sem decaimento). Antes,
o uniforme usava perfil plano (S/K) — ele **não** realizava o
logit da tabela; agora realiza, e o modo passa a diferir do
temporal só na dinâmica (com ou sem cadeia de decaimento), não
no perfil. Efeito imediato no v2 (alfa ainda linear): uniforme
9/16 → **16/16** top-1 por passo; temporal 13/16 → 12/16 (o
alinhamento linear, já medido na frente 2).

Modelo v3 (`treino-char/modelo_char16_v3.bin`, cópia do v2 +
treino intercalado, 136 épocas, 2.107.458 tokens): rodada 1
(dialogos 2 + conversa 2 + kkk 2) e re-afiação kkk 10. O alfa
aprendido concentra no caractere mais recente e zera as antigas:

```
alfa: 0,0217 0,0000 0,0420 0,0159 0,0578 0,0223 0,0000 0,0765
      0,0810 0,0373 0,0162 0,0776 0,0509 0,1122 0,1413 0,2473
linear: 0,0074 0,0147 0,0221 0,0294 0,0368 0,0441 0,0515 0,0588
      0,0662 0,0735 0,0809 0,0882 0,0956 0,1029 0,1103 0,1176
```

Perdas por avaliação (sonda 7): conversa 3,43→3,28, dialogos
3,52→3,55, kkk 1,00→**0,68**. Sonda de 16 prompts: uniforme
**15/16** (top-3 16/16), temporal 12/16 (top-3 15/16). Rollout
(`rollout_v3_r1kkk.txt`): **a prova do "kkk" passa nos dois
modos do cérebro pela primeira vez** — tabela `kkk é risada
mo.`, temporal `kkk é risada mo.` (idêntico!), uniforme `kkk é
risada mesa`. Custo: o "oi" da tabela virou `oi risada.`
(vazamento do kkk 10 — o "oi" do modelo de caracteres já era
fraco no v2, `oi ké rsasa.`).

Rodada 2 (dialogos 1 + conversa 1 + kkk 5) **piorou e foi
revertida**: tabela `kkk é risa, sada.`, sonda 12/12 — 1 época
de dialogos/conversa lava o kkk mais do que 5 épocas de kkk
restauram. Checkpoint do melhor v3 guardado em
`treino-char/modelo_char16_v3_r1kkk.bin` (md5 igual ao v3).

O teste de tabela zerada continua valendo com alfa aprendido
(`teste_cerebro_geracao`, rede "abc": gera, zera W/emb/bias,
gera de novo — idêntico). A concordância cérebro↔tabela na rede
"abc" foi a **6/6 nos dois modos** (era 5/6) com o alfa
aprendido.

**Veredito da frente 1(a): resolveu o critério principal.**
O cérebro passa na prova do "kkk" nos dois modos — o que nenhuma
frente anterior conseguiu. Para no (a): o MLP (b) e mais
capacidade (c) ficam como próximos passos, não como necessidade
imediata.

## Veredito — o cérebro ficou melhor? Empatou no critério principal.

Comparação lado a lado no mesmo modelo (campeão da frente 1:
`treino-char/modelo_char16_v2.bin` = base + retomar `kkk.txt` 10
épocas, perda 1,1162; layout por posição, frente 2(a)), 40
caracteres gerados, guloso nos três caminhos:

| prompt | tabela | cérebro uniforme | cérebro temporal |
|---|---|---|---|
| oi | oi ké rsasa. / kkk, que eno sarsado. | oikk kk é ssada. / rakkkkk k, kk,ne nranhoor | oi sa éra. / k sado. kk isa qua endo. |
| kkk é | **kkk é risada.** | kkk é k érsa sasadam amm. / kkkk k, knkr aasdaen | kkk é rasa. / k que sam qua endo. |
| como você funciona | como você funciona. / kkk, ão enso sama. | como você funciona. / sa sato dkk / kkkk,,e no ennhrroido. | como você funciona. / k sado. kk isa qua endo. |
| quantos olhos nós temos | quantos olhos nós temosa. / kkk, qu eenhrora. | quantos olhos nós temosa. / a / kkkk k, nkdkkk,o enre nido. | quantos olhos nós temosa. / k que isa quo asa. |
| tchau | tchauo. / kkk é risada. | tchaukk ora. / kk, rinekkk kdao. | tchauo. / k ria. kk sade mando. |
| o que é um gato | o que é um gatora. / kkk, que eno sarsado. | o que é um gatoriandoi. / kkk ,k ekkk nréda soi. | o que é um gato. / k qua é rasa. |

A prova do "kkk" passava na tabela (`kkk é risada.` exato) e
**falhava nos dois modos do cérebro** no v2 (temporal:
`kkk é rasa.`; uniforme: `kkk é k érsa …`). Nas primeiras frases
(o que o `conversar` mostra), o temporal empatava com a tabela
em 3 de 6 (mesmo erro em "temosa"/"tchauo.", melhor em "o que é
um gato."). O uniforme não colapsava mais em corridas de um só
caractere (ganho da frente 2(a)), mas continuava garbleando
depois da primeira frase.

Por passo, no modelo real (16 prompts, campeão v2): uniforme 9/16
top-1 (56%), temporal 13/16 (81%), top-3 14/16 e 15/16. O temporal
confirmava a intuição do Sergio **direcionalmente** — a cadeia
preserva a ordem melhor que a média — mas 81% por passo não basta
num rollout autorregressivo: 0,81^40 ≈ 0, e cada caractere
divergente desloca a janela inteira.

**Depois da frente 1(a) — modelo v3 (136 épocas): a prova do
"kkk" passa no cérebro nos dois modos** (tabela `kkk é risada
mo.`, temporal `kkk é risada mo.` idêntico, uniforme `kkk é
risada mesa`). Por passo: uniforme 15/16, temporal 12/16. O
cérebro empatou com a tabela no critério principal — mas **não
ficou melhor que a tabela no geral**: o rollout do cérebro ainda
garbleia depois da primeira frase na maioria dos prompts
(`como você funciona` vira `funcionar.isada.` / `funcionado.a
sadoreisado.isada.`), e o "oi" da tabela vazou "risada". O
cérebro agora reproduz a tabela onde ela é nítida (kkk) e herda
onde ela é fraca (o resto).

Por que o cérebro perde, medido:

1. **A repetição agora pesa — e o top-1 não se moveu.** A frente
   2(a) consertou a estrutura (1 neurônio por posição, o `<bos>`
   não infla mais, o uniforme não colapsa), mas o top-1 ficou em
   13/16 e o top-3 subiu só de 14/16 para 15/16. A repetição era
   um problema real, mas não era o gargalo do top-1.
2. **Quantização — e a calibração é um ótimo local.** `w/4`
   inteiro apaga contribuições |w|<4 e a leitura pós-decaimento
   (×0,85) apaga totais de 1. As duas tentativas de afinar
   (divisor 1 e pular o decaimento final) **pioraram** o top-1
   (13/16 → 11/16) e foram revertidas (ver "Frente 2(b)"): o
   ruído da quantização e o truncamento do decaimento são
   estruturais — o cérebro depende deles para empatar as disputas
   próximas a favor da tabela.
3. **As "probabilidades" do cérebro eram achatadas — calibradas
   em 2026-12-11.** Eram potenciais normalizados mín-máx
   (1,00 / 0,93 / 0,89 em média): a amostragem com elas era
   quase uniforme entre as 3 e piorava o rollout (ver "Frente
   2(c)"). O softmax T=4 (ver "Calibração (softmax)") aproxima a
   distribuição da tabela (KL 3,5→0,70) e a amostragem voltou a
   se comportar — mas não gera melhor que o guloso: o modelo é
   o gargalo.
4. **O modelo em si é fraco — e dado novo não resolve.** Perda
   2,32 (campeão 1,12 só no kkk): a tabela também garbleia depois
   da primeira frase (`tchauo.`, `gatora.`). O cérebro herda o
   teto do modelo — não o supera. Mais épocas na mesma receita
   não passam de 13/16 (ver "Frente 1": platô) e a segunda
   rodada mediu que **nem livros nem dicionário passam do platô**
   (ver "Frente 1 — mais dados"): dado novo dilui os pesos
   afiados mais rápido do que ensina ortografia.

O que falta para ficar melhor (em ordem):

1. **Expressividade do modelo, não mais dados.** A frente 1
   (segunda rodada) mediu: livros e dicionário em doses pequenas
   não passam do platô de 13/16 — dado novo dilui os pesos
   afiados. O passo (a) **FOI DADO (2026-12-11)**: peso posicional
   aprendido (v4) — o cérebro passou na prova do "kkk" nos dois
   modos. Falta o passo (b) (pequeno MLP) e, se preciso, (c) (mais
   capacidade) — ver "Frente 1(a)".
2. ~~Calibrar as probabilidades do cérebro~~ — **FEITO
   (2026-12-11)**: softmax T=4 (KL 3,5→0,70); a amostragem voltou
   a se comportar (ver "Calibração (softmax)").
3. ~~Aproximar o perfil de recência do da tabela~~ — **MEDIDO e
   PARCIALMENTE RESOLVIDO (2026-12-11)**: a sonda 5 mediu o erro
   (o perfil ideal explica ≤1/3 dos erros; o dominante é o
   apagamento inteiro das posições antigas, um piso de resolução)
   e o alinhamento direto foi tentado e revertido (12/16). O
   peso posicional aprendido (frente 1(a)) resolve o que o
   alinhamento não resolveu: o modelo aprende a concentrar nas
   posições que o cérebro representa bem.
4. **Amostragem em vez de argmax guloso** — pré-requisito
   cumprido (item 2): o temp 1,3 agora mantém as frases exatas,
   mas não gera melhor que o guloso — o modelo é o gargalo.
5. **Ler antes do decaimento final** — tentado e revertido (ver
   "Frente 2(b)"); só volta a fazer sentido com outra calibração.

Diagnóstico de uma geração (a linha `geração no cérebro`): passos
(uniforme 2/caractere, temporal 17/caractere), disparos (**34 por
caractere** nos dois modos — 2 por posição da janela + 2 do viés;
antes da frente 2(a) eram ~11–18 no uniforme e ~32 no temporal),
maior/menor potencial (medido 19–49 / −17 a −48, 0 saturadas — sem
saturação, sem saída morta). Se os disparos superarem muito o
esperado (34 por caractere), alguma saída disparou no meio da
pontuação — ver a limitação da regulação acima.

## Frente (b) — pequeno MLP (2026-12-11)

Camada escondida sobre a média de contexto, mantendo o peso
posicional aprendido: `a = tanh(V h + c)`, `logits = U a + bias`
(formato v5, MODELO.md §13.5d; flag `--mlp[=H]` em
treinar/continuar/retomar). Tabela e cérebro andam juntos: cada
unidade escondida vira um **grupo de neurônios com limiares
diferentes** no núcleo — uma escada de G=12 níveis que aproxima
o tanh (`a_m ≈ c0 + soma_g Δ_g·1[z_m >= t_g]`, limiares
concentrados perto de 0, onde o tanh é íngreme). O modelo
continua morando inteiro dentro do cérebro (teste de tabela
zerada idêntico, nos dois modos).

**Tabela.** Inicialização identidade escalada (V=0,5I, U=2W):
ao ativar no campeão v3, argmax idêntico em 16/16 prompts, KL
médio 0,0001 — parte da função que já tinha. Com lr cheia
(0,10) o treino **diverge** (viés escondido explode, tanh
satura, perda 5,28 > uniforme); os parâmetros MLP aprendem com
`lr·0,1` (`AR_MLP_LR_FACTOR`). Mesma receita de dados do v3
(dialogos 2 + conversa 2 + kkk 2 + kkk 10, a partir do v3;
`treino-char/modelo_char16_mlp.bin`, 152 épocas, H=64):

| perda (última época) | v3 linear | MLP H=64 |
|---|---|---|
| dialogos_v4 | 3,55 | **2,07** |
| conversa-treino | 3,28 | **1,63** |
| kkk.txt | 0,68 | **0,35** |

Rollout da tabela MLP: `oi.` limpo (o vazamento de "risada"
sumiu da primeira frase), `kkk é risada.` exato, `como você
funciona.` exato. Novo atrator: frases "kkk" depois da primeira
frase. Rodada extra intercalada piorou (como no v3) e foi
descartada. Variante H=32 (init aleatória na época;
`modelo_char16_mlp32.bin`): perdas 1,92/1,54/0,63, mas o "oi"
da tabela vaza "risada" de novo.

**Cérebro.** Layout H=64: 48 fatias de contexto (49.152
neurônios) + 1.536 escondidos (64 unidades × 12 níveis × 2
fatias de saída) + vieses replicados + 64 saídas = 50.952
neurônios do modelo no bloco 0 (cabe nos 65.536; H=128 não
cabe e o import recusa). Pontuação: uniforme 3 passos, temporal
K+2, com as escondidas seguradas em repouso refratário durante
a acumulação temporal (relógio de fases — só decidem no passo
em que os limiares de nível são escritos).

A primeira realização deu concordância 5/16 (uniforme) e 2/16
(temporal), com a escada em float a 13/16 — o erro era da
realização, decomposto por simulação da aritmética do núcleo
(600 contextos reais de diálogos): escada 0,907 → +V
quantizado → +saída quantizada 0,578. Três correções, todas
medidas:

1. **Compensação de arredondamento**: a propagação soma
   `trunc(w/4)`; com `w=q(4x)` a contribuição é enviesada para
   zero — no linear são 34 termos, no MLP são centenas por
   saída e o viés afoga o sinal. O peso passou a ser escolhido
   para `trunc(w/4) = round(x)` (erro sem viés, ≤0,5/sinapse).
2. **Viés de saída replicado ×4**: `bias + soma U·c0` pedia
   contribuição até ±56 contra o teto 31 do int8 — clipava.
   (O viés escondido já era replicado pelo mesmo motivo.)
3. **Difusão de erro na importação** (escondidas→saídas): o
   erro de arredondamento de cada sinapse é carregado para a
   próxima (ordem unidade, nível), os erros se cancelam em vez
   de somar. Concordância simulada 0,578 → 0,82. Escada
   estreita (limiares até ±1,50, S_h=16, resolução de z de
   1/16) e escala de saída S=3,5 (varredura na sonda; S maior
   satura a acumulação sequencial, S menor perde resolução).

Resultado (sonda de 16 prompts, top-1/top-3): MLP H=64
**uniforme 13/16, top-3 16/16; temporal 11/16, top-3 14/16**
(v3 linear: 15/16 e 12/16 — a fidelidade do MLP ficou perto da
do linear, contra uma tabela melhor e mais afiada). H=32:
13/16 e 13/16 (menos termos ruidosos, tabela pior no "oi").

Rollout cérebro MLP H=64 (40 caracteres) vs tabela MLP:

| prompt | tabela | cérebro temporal | cérebro uniforme |
|---|---|---|---|
| oi | **oi.** / kkk é risada mesmo. | **oi.** / kkk é risêsado. | **oi.** / kkk é risado. |
| kkk é | **kkk é risada.** | **kkk é risada.** sadêo. | **kkk é risada.** |
| como você funciona | **como você funciona.** | **como você funciona.** | **como você funciona.** |
| quantos olhos nós temos | ...temosa. | ...temosrauebo. | ...temosarado. |
| tchau | tchauo. | **tchau.** | tchauo. |
| o que é um gato | o que é um gatogue nra. | **o que é um gato.** | **o que é um gato.** |

A prova do "kkk" passa nos dois modos e o "oi" não vaza mais
"risada" em nenhum dos três caminhos. Em "tchau" e "o que é um
gato" a primeira frase do cérebro é **melhor que a da tabela**
(o ruído de quantização, aqui, empurrou para a frase certa).
Depois da primeira frase, os três caminhos ainda garbleiam.

## Frente (c) — mais capacidade: dim 96/128 (2026-12-11)

Dimensão maior com a arquitetura vencedora (MLP + peso
posicional), treinando do zero replicando a linhagem do v3
(conversa 100 → dialogos 10 → kkk 10 → intercalação → receita
MLP), flag nova `--dim=N` em treinar. H continua 64 (H=dim não
cabe no bloco do cérebro com G=12; a inicialização identidade
virou parcial: V=0,5[I|0], U=2[W|0]).

| modelo | perdas dial./conv./kkk | sonda cérebro (unif./temp.) | "oi" tabela |
|---|---|---|---|
| dim64 MLP H64 (campeão) | 2,07 / 1,63 / 0,35 | 13/16 · 11/16 | **oi.** |
| dim96 linear | 2,11 / 1,82 / 0,65 | 13/16 · 12/16 | oi risada. |
| dim96 MLP H64 | 1,98 / 1,51 / 0,40 | 14/16 · 11/16 | oi risada. |
| dim128 MLP H64 | **1,93 / 1,43 / 0,34** | 11/16 · 10/16 | **oi.** |

A tabela melhora com a dimensão (dim128: primeiras frases
limpas em 5/6 prompts — `oi.`, `tchau.`, `o que é um gato.`
exatos), mas a fidelidade do cérebro cai (logits mais afiados
saturam a acumulação int8; varredura de S recupera parte:
dim96 a S=2,5 dá 15/16 no uniforme). Veredito da frente (c):
**capacidade ajuda a tabela, não o conjunto tabela+ cérebro** —
o campeão do conjunto continua o dim64 MLP H64. Os modelos
dim96/dim128 ficam versionados em `treino-char/` como
referência; nada foi revertido no código (`--dim` e a init
parcial são úteis e inofensivos).

## Veredito atualizado (2026-12-11, frentes (b) e (c))

O cérebro **ainda não gera melhor que a tabela no geral** —
depois da primeira frase os dois garbleiam, e a concordância
por passo (13/16 uniforme) não é 16/16. Mas o conjunto
melhorou de verdade: a tabela MLP é muito melhor que a linear
(perdas ~40% menores, "oi" limpo), e o cérebro MLP reproduz
essa tabela nas primeiras frases — prova do "kkk" exata nos
dois modos, "oi." sem vazamento, e em 2 de 6 prompts a primeira
frase do cérebro é melhor que a da tabela. Comparado ao cérebro
linear do v3 (`oi rado.isada.`, `funcionado.a...`), o cérebro
MLP é outro nível de geração.

O que ainda falta, em ordem: (1) fidelidade da realização —
a variância de arredondamento das centenas de termos por saída
é o teto atual (difusão de erro ajudou; difusão também no
contexto e/ou treino consciente da quantização são os próximos
candidatos); (2) o atrator "kkk" depois da primeira frase
(receita de dados: mais diálogo limpo intercalado sem lavar a
nitidez); (3) "quantos olhos nós temos" continua sem fechar
("temosa"/sufixo garbleado nos três caminhos).

## Testes

`teste_cerebro_geracao()`, `teste_peso_posicional()` e
`teste_mlp()` em `tests/teste_unidade.c` (a suíte está em
**2530 ok, 0 falhas** — era 2329; +201 checagens do MLP):

- **Peso posicional (v4)**: nasce linear (soma 1, todos
  positivos); o treino move (a posição mais recente ganha peso
  na rede "abc"); ida e volta exata no arquivo v4 (pesos e
  previsões idênticas depois da carga); arquivo **v3** antigo
  carrega com o linear (teste constrói o v3 byte a byte).
- **Mapeamento ida e volta**: amostra de pares (c, j) volta com o
  peso calculado à mão (`q(4·A·dot)`, com A = S·alfa_0 no
  uniforme); o alvo da sinapse é a saída j; o viés volta com o
  `bias_j`; traços zerados; limiar das saídas +32; importação
  idempotente; núcleo pequeno demais e modelo de palavras são
  recusados.
- **Argmax exato** numa rede sintética com gaps claros ('a'→'c'
  dot 12, 'b'→'d' dot 6): uniforme escolhe 'c' com potencial 4
  (5 pós-decaimento, com o uniforme realizando o perfil linear)
  em 2 passos; temporal escolhe 'c' em 17 passos; disparos ==
  esperados no uniforme (34 = 2 por posição + 2 do viés); com
  "aa" na janela, o 'c' lê 8 (a repetição pesa — no layout
  antigo lia 2).
- **Extensão do bloco 0** (`n5_estender_bloco0`): estende a
  Ativação além dos 1.000 semeados, com neurônios novos zerados e
  inertes, sem mexer nos totais do núcleo compartilhado.
- **Concordância com a tabela** (rede "abc", `ar_predict` com
  recência como referência): **6/6 nos dois modos** com o alfa
  aprendido (era 5/6); o top-1 do cérebro sempre entre os 3 da
  tabela. (A referência uniforme foi descartada: em prompt curto
  ela é dominada pelo `<bos>` e dá 'a' para tudo.)
- **Geração sem a tabela**: gera, zera `W`/`emb`/`bias` inteiros,
  gera de novo — saída **idêntica**. Sem importação, a geração
  falha.
- **Persistência**: importa, gera, salva `nucleo.bin`, carrega em
  núcleo fresco — os pesos lidos de volta são iguais e a geração
  é idêntica, **sem reimportar**.
- **Softmax (frente 2)**: `cg_softmax_potenciais` — todos iguais
  dá 1/63; um claro dá p0 > 0,99 a T=4; soma 1; maior T achata e
  menor T afia; monótono (a ordem das probs segue a dos
  potenciais); NULL e temp <= 0 tratados.
- **Amostragem (frente 2)**: na rede sintética "abc", temp 1,3
  duas vezes dá saída idêntica (determinística), temp 1,0 dá
  igual ao guloso, e os tokens amostrados são válidos (1..63).
  (O softmax é monótono, então a sonda de concordância 13/16
  não muda — verificado na sonda 3 após a calibração.)
- **MLP (frente (b))**: ativação identidade preserva o argmax
  (prob perto); tamanhos inválidos e troca de arquitetura são
  erro; treino MLP reduz a perda; gradiente de V/c/U confere
  com diferenças finitas; formato v5 ida e volta com probs
  idênticas e linear continua salvando v4; layout
  (`cg_mlp_fatias`, `cg_n_modelo_neuronios_mlp` = 50.952 para
  K=16/H=64); cérebro MLP sintético ('a'→'c' nos dois modos,
  disparos esperados determinísticos, ida e volta
  `cg_ler_peso_mlp_*`, leitor linear recusa); **tabela zerada**
  (emb/W/bias/V/c/U) com geração idêntica; layout grande demais
  (H=128) recusado; persistência em `nucleo.bin` sem reimportar.

## Arquivos

- Novo: `core/cerebro_geracao.h`, `core/cerebro_geracao.c`
  (`CerebroGen`, `cg_importar`, `cg_pontuar`, `cg_gerar`,
  `cg_ler_peso`, `cg_neuronio_contexto/saida/vies`,
  `cg_softmax_potenciais`, `cg_set_temp_softmax`,
  `cg_ler_potenciais`).
- Alterados: `core/nucleo5.h`/`nucleo5.c` (`n5_injetar`,
  `sem_pontes`/`n5_sem_pontes`, `n5_estender_bloco0`),
  `network/autoregressive.h`/`autoregressive.c` (formato v4:
  `pos_w`, `ar_pos_peso`, gradiente e projeção, portão da GPU;
  formato v5: camada MLP `mlp_h/mlp_v/mlp_c/mlp_u`,
  `ar_mlp_ativar`, forward/backward tanh, `AR_MLP_LR_FACTOR`),
  `core/cerebro_geracao.c` (`cg_razao_perfil`, os dois modos
  realizam `pos_w`; realização MLP: escada do tanh, difusão de
  erro, compensação de arredondamento, relógio de fases),
  `cognition/thinking.h`/`thinking.c`
  (`CogEngine.cerebro`, `cog_usar_cerebro`),
  `cognition/conversa.h`/`conversa.c` (ramo do cérebro em
  `chat_reply`, campos de diagnóstico em `ChatReply`), `main.c`
  (flags `--cerebro`, `--mlp[=H]`, `--dim=N`,
  `ABR_CEREBRO_MODO`, `ABR_CEREBRO_SOFTMAX_T`,
  `ABR_CEREBRO_TEMP`, `cmd_gerar` e `cmd_conversar`, reimportação
  após o treino autônomo),
  `Makefile` (`SRC`/`TEST_SRC`), `tests/teste_unidade.c`
  (`teste_cerebro_geracao`, `teste_peso_posicional`,
  `teste_mlp`),
  `MODELO.md` (§13.5c formato v4, §13.5d formato v5), `README.md`
  (uso).
- Validação: sondas em `treino-char/probes/` (versionadas junto
  com o trabalho): `probe3_cerebro.c` (top-1 por passo, 16
  prompts), `probe4_softmax.c` + `probe4_softmax.txt` (calibração
  do softmax, varredura de T), `probe5_recencia.c` +
  `probe5_saida.txt` / `probe5_b2.txt` / `probe5_b4.txt`
  (diagnóstico do perfil de recência), `probe6_concordancia.c`
  (concordância "abc" por modo), `probe7_alfa.c` (alfa + perdas
  por arquivo de treino), `rollout.sh` (lado a lado
  tabela/cérebro, 40 caracteres, 6 prompts), `comparacao_kkk.txt`
  (rollout antigo, layout por caractere), `rollout_v2_posicao.txt`
  (rollout atual, campeão v2), `rollout_v2_semdec.txt` e
  `rollout_v2_temp13.txt`/`rollout_v2_temp16.txt` (as tentativas
  revertidas da frente 2), `rollout_v2_softmax_t10.txt`
  (idêntico ao guloso), `rollout_v2_softmax_t13.txt` /
  `rollout_v2_softmax_t16.txt` (amostragem calibrada),
  `rollout_v3_b1.txt` / `rollout_v3_s1k.txt` /
  `rollout_v3_d1k.txt` (frente 1 — mais dados),
  `rollout_v3_alinhado.txt` (alinhamento do perfil, revertido),
  `rollout_v3_posw_linear.txt` (v2 com o código novo),
  `rollout_v3_r1.txt` / `rollout_v3_r1kkk.txt` (v3, frente 1(a)).
  Modelos: `treino-char/modelo_char16.bin` (base, intacto),
  `treino-char/modelo_char16_v2.bin` (campeão da frente 1, 120
  épocas), `treino-char/modelo_char16_v3.bin` (frente 1(a), 136
  épocas; checkpoint em `modelo_char16_v3_r1kkk.bin`),
  `treino-char/modelo_char16_mlp.bin` (frente (b), H=64, 152
  épocas — campeão do conjunto), `modelo_char16_mlp32.bin`
  (variante H=32), `modelo_char16_dim96.bin` /
  `modelo_char16_dim96_mlp64.bin` / `modelo_char16_dim128.bin` /
  `modelo_char16_dim128_mlp64.bin` (frente (c), referência).

## Dataset de exemplos e o atrator no caminho real (2026-12-11)

No celular do Sergio, o campeão MLP respondeu "oi" →
`kkk é risêsado.` — reproduzido aqui, idêntico, em diretório
limpo. **Por que a sonda divergia:** o rollout media completar a
frase do prompt (`gerar "oi"` → `oi.` — a primeira "frase" da
tabela era o próprio prompt completado); o `conversar` entrega a
fala já pontuada (`oi.`) e a resposta é a **linha seguinte**.
Depois de `.\n`, o padrão mais afiado do modelo é começar com
"kkk" (a receita terminou com kkk ×10, perda 0,35, contra 2,07
do diálogo) — o atrator domina qualquer fala curta. Linha de
base no caminho real (`treino-char/probes/medir_conversar.sh`,
uma sessão limpa por fala): oi/tchau → `kkk é risêsado.` /
`kkk, é raêsado.`, kkk → `kkk ê.`, como você funciona →
`ão sadora.`, quem é você → `oism.`, quantos olhos →
`que bomo.` (gato responde pela base de conceitos).

Diagnóstico do Sergio: "ele precisa de dataset com exemplos".
Criados `treino-char/exemplos_conversa.txt` (203 trocas curtas
variadas, voz "senhor", sem moldes repetidos) e
`treino-char/exemplos_foco.txt` (68 trocas: prompts variados,
respostas canônicas — saudação, despedida, risada, identidade,
função, olhos — para afiar as transições-alvo).

O que as iterações mediram (sempre no conversar real):

- **Ajuste fino direto destrói a ortografia do cérebro** em
  qualquer lr disponível (retomar 0,10; continuar 0,05; e, com a
  flag nova `--lr=X`, até 0,001): a tabela sai do atrator
  (`oi.` → `oi, senhor.`), mas a realização int8 perde o fio
  (sonda 13/16 → 10/16) e o rollout garbleia. O campeão vive num
  ponto estreito onde pesos afiados e quantização se entendem.
- Misturar exemplos ao corpus, intercalar, treinar do zero e
  varrer a escala S: nenhum passou no conversar real.
- **Média de pesos (model soup) funcionou**: campeão × modelo
  afiado no foco (`retomar exemplos_foco.txt 60 --lr=0.02`,
  perda 0,71), misturados com a=0,85 para o foco
  (`treino-char/probes/soup.c`) →
  `treino-char/modelo_char16_mlp2.bin`.

Lado a lado no conversar real (temporal):

| fala | campeão MLP | mlp2 (soup a=0,85) |
|---|---|---|
| oi | kkk é risêsado. | **oi, senhor.** (0,79) |
| tchau | kkk, é raêsado. | eso deso deso, senhor. |
| kkk | kkk ê. | **kk é risado, senhor.** (0,81) |
| como você funciona | ão sadora. | este,nhor. |
| quem é você | oism. | estou petou? |
| o que é um gato | (base de conceitos) | (base de conceitos) |
| quantos olhos nós temos | que bomo. | esenhor. |

Sonda de 16 prompts do mlp2: uniforme 10/16 (top-3 15/16),
temporal 11/16 (top-3 16/16) — fidelidade um pouco abaixo do
campeão (13/16, 11/16). **Veredito honesto: o atrator cedeu nos
dois critérios** ("oi" saúda, "kkk" ri, nos dois modos), mas o
resto continua garbleando — trocou-se o erro limpo e confiante
do campeão por respostas certas nos alvos e ruído ao redor. O
gargalo continua sendo a fidelidade da realização: qualquer
retreino que move os pesos cobra pedágio no cérebro.

## Expansão dos exemplos + dataset do Sergio (2026-12-11)

Pedido do Sergio: "mais exemplos no dataset", e depois ele enviou
um dataset próprio (`dataset_0_6hwi.txt`, 221 blocos
pergunta/resposta). **Não foi treinado cru**: marcadores
`<|PROMPT|>`/`<|THINK|>`/`<|MINIGPT|>` virariam as palavras
prompt/think/minigpt no modo caracteres (mesmo veneno dos
marcadores "Senhor:/ABR:"). Conversão
(`treino-char/probes/converter_sergio.py`): marcadores fora,
linhas THINK descartadas, deduplicação 221→187 únicas (181 pares
após a conversão), identidade MiniGPT→ABR na voz "senhor",
respostas encurtadas (primeira frase/corte em vírgula, média
64,8 chars — conhecimento geral é naturalmente mais longo que
as trocas de conversa), símbolos fora do alfabeto reescritos
(fórmulas em palavras, emoji fora, piada inadequada reescrita).
Resultado em `treino-char/exemplos_sergio.txt` (181 trocas).

Datasets expandidos (pares embaralhados com semente fixa, para o
SGD não ver blocos por categoria):

| arquivo | trocas | cobertura |
|---|---|---|
| `exemplos_conversa_v2.txt` | 520 (203 + 317 novas) | despedida, identidade, função, fatos curtos, agradecimento, concordância, saudações, dia a dia; 491 respostas distintas |
| `exemplos_foco_v2.txt` | 205 (63 + 142 novas) | prompts variados (inclusive grafias informais) → respostas canônicas das categorias fracas |
| `exemplos_conversa_v3.txt` | 701 | conversa v2 + 181 convertidas do Sergio |
| `exemplos_foco_v3.txt` | 238 | foco v2 + 33 do Sergio (identidade/estado/piada/aprender) |

Medição sempre no conversar real (`medir_conversar.sh`, agora
com 10 falas: as 7 de sempre + obrigado, bom dia, você
aprende), placar de 9 critérios (gato responde pela base).
Linha de base: campeão MLP 0/9, mlp2 **2/9** (oi e kkk, nos dois
modos). A receita antiga foi reproduzida byte a byte (md5 igual
ao mlp2) antes de culpar os dados novos.

**Veredito honesto: o soup saturou — nenhum candidato passou
nos critérios sem regredir oi/kkk nos dois modos, e o mlp2
continua o campeão; não foi gravado um mlp3.** O que foi medido:

- Afiar no foco v2/v3 ou conversa v2/v3 (5–60 épocas, lr
  0,005–0,02) e misturar com o campeão (a=0,50–0,92): tudo
  ≤1/9. A tabela do afiado também quebra (não é só o int8): o
  dataset maior move os pesos para fora da bacia estreita onde
  o soup funciona. Controle: até o foco antigo com 30 épocas
  (perda 0,88) falha — o afiamento precisa ir longe (0,71) e
  mesmo assim o ponto do mlp2 é um pico isolado (a=0,84/0,86
  já caem para 1/9).
- Foco v2 é canônico demais (46 respostas distintas em 205
  trocas, contra 45 em 63 no foco antigo): a repetição da
  mesma resposta 14–18× colapsa. Filtrar prompts curtos
  (≤18 chars, janela K=16) não resolveu.
- Soup por categoria a partir do mlp2 (afiar 10 épocas lr 0,01
  numa categoria, misturar a=0,30–0,70): troca um acerto por
  outro. O melhor foi bomdia a=0,70 → 3/9 no temporal (oi, kkk,
  bom dia), mas o kkk quebra no uniforme — viola o critério.
  Encadear categorias (guloso) colapsa na segunda.
- Média de vários afiados, aritmética de tarefas (delta do
  foco v2 sobre o mlp2), soup por tensor (máscaras
  emb/U/viés/MLP), replay com dialogos_v4, refazer o estágio
  MLP a partir do v3 já com os exemplos, soup entre irmãos:
  nenhum passou de 2/9 sem degradar a qualidade das respostas.
- O dataset do Sergio convertido, sozinho ou incorporado
  (v3), também não moveu o placar (0–1/9 nos soups) — as
  respostas longas de conhecimento geral não cabem no ponto
  estreito atual. Ele fica incorporado aos datasets v3 para
  quando a fidelidade da realização melhorar.

Validação: sonda de 16 prompts do mlp2 intacta (uniforme
10/16, temporal 11/16), `make test` 2530 ok (inclui tabela
zerada), modo palavra intacto, `conversa.bin` com md5
conferido. O gargalo continua sendo a fidelidade da realização
int8: qualquer movimento de pesos cobra pedágio, e o soup só
tinha uma direção compatível (a do foco antigo).

## Pendências

- Expansão de exemplos e dataset do Sergio: só local, nada
  publicado nesta rodada; modelo vivo, Colab e árvores
  abr-256/abr-500k intocados. (O código v5 já foi publicado
  antes, commit cb16dbac; o mlp2 roda no binário dele.)
- Próximos passos, em ordem: fidelidade da realização MLP
  (difusão de erro no contexto, treino consciente da
  quantização); receita de dados contra o atrator "kkk" depois
  da primeira frase; H entre 32 e 64 com init identidade
  parcial (fidelidade × tabela).
- `servir` (web) ainda não liga o gerador do cérebro.
- O reforço de conhecimento não se aplica na geração do cérebro
  (os pesos são as sinapses) — documentado no código; as palavras
  reconstruídas continuam aparecendo no raciocínio.

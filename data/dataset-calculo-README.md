# Dataset de cálculo — sintético, gerado por código próprio

Fase 1 dos quatro modelos pequenos (`abr-modelos-pequenos.md` §3):
o modelo de cálculo é o único que pode treinar até quase
perfeição, porque a verdade é computável. Nenhum dado externo,
nenhum dado de modelo de fora: tudo é gerado por código do
próprio projeto (`cognition/modelo_calculo.c` +
`tools/treinar_calculo.c`).

## O que a rede treina: passos de dígito, não expressões

A rede não decora expressões. Ela aprende o **passo local** do
procedimento, dígito a dígito da unidade pra cima, com o vai-um
explícito:

```
entra:  (operação, dígito x, dígito y, vai-um que entra)
sai:    (dígito do resultado, vai-um que sai)
```

O conjunto de passos possíveis é finito e pequeno — **1.750
passos** no total, gerados por `mc_gerar_passos()`:

| operação | passo | combinações |
|---|---|---|
| soma | `x + y + vai`, vai ∈ {0,1} | 10×10×2 = 200 |
| subtração | `x - y - empréstimo` | 10×10×2 = 200 |
| multiplicação | `x × y + vai`, vai ∈ {0..8} | 10×10×9 = 900 |
| divisão longa | `v ÷ divisor`, v = resto×10+dígito ∈ 0..89, divisor 1..9 | 450 |

Treinar no conjunto inteiro é treinar o procedimento completo.
Expressão nova (inclusive comprimento nunca visto: soma de 6
dígitos, 999×999) é **composição nova** de passos conhecidos —
é assim que a acurácia held-out é medida: expressões sorteadas
com semente própria, gabarito do conferente exato, por operação
e nº de dígitos (`tools/treinar_calculo.c`).

Composição dos passos em cada operação:

- **Soma/subtração:** dígitos da unidade pra cima; vai-um /
  empréstimo é o estado entre passos. Sinais reduzidos a
  soma/subtração de magnitudes (resultado negativo declarado).
- **Multiplicação:** produtos parciais (multi-dígito × um
  dígito, vai-um explícito) deslocados e somados pela própria
  rede.
- **Divisão:** divisão longa do dígito mais alto pra baixo;
  resto explícito a cada passo e no resultado. Divisor de 1
  dígito (1..9); divisor maior é fora do alcance declarado da
  rede (quem responde é só o conferente exato, marcado).

## Dataset de expressões (gerador)

Pra inspeção, sondas e eventual treino futuro em formato de
tags próprias, o gerador emite expressões completas:

```
cc -std=c11 -Wall -Wextra -O2 -I. -o /tmp/treinar_calculo \
   tools/treinar_calculo.c cognition/modelo_calculo.c -lm
/tmp/treinar_calculo --gerar-dataset /tmp/dataset-calculo.txt 100000 7
```

Formato (tags próprias do ABR, sem nome de pessoa):

```
<|CALCULO|> 37+48 <|RESULTADO|> 85
<|CALCULO|> 100/7 <|RESULTADO|> 14 resto 2
```

Dificuldade em escada: operandos de 1 a 4 dígitos sorteados
(divisor sempre 1 dígito, no alcance da rede), operações
equilibradas. O arquivo gerado é descartável — regenera igual
com a mesma semente; por isso ele não é versionado, só este
README e o gerador.

## Treino e checkpoint

```
/tmp/treinar_calculo calculo.bin          # 600 épocas padrão
/tmp/treinar_calculo --avaliar calculo.bin
```

Rede: MLP própria (entrada one-hot esparsa 113 → oculta 160
leaky-ReLU → cabeças softmax dígito 10 + vai-um 9), 21.299
parâmetros, backprop + Adam em mini-lotes de 64, semente
determinística. Checkpoint `calculo.bin`: magic `ABRCALC1`,
versão 1, dimensões, metadados de treino e CRC32 do payload;
ausente = peça desligada e honesta, corrompido = recusado pelo
checksum. Nunca treinar em cima de `conversa.bin` — são
checkpoints separados, um por peça, como manda o quebra-cabeça.

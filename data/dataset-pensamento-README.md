# Dataset do modelo de pensamento

Frente pensamento+linguagem+estilo dos quatro modelos pequenos
(2026-12-16, desenho em `abr-modelos-pequenos.md` na workspace).

## O que é

Pares fala → sinal de pensamento para treinar o modelo pensamento
(`cognition/modelo_pensamento.c`, atenção própria dim 64, 2 camadas,
contexto 256, 124.865 parâmetros, checkpoint `pensamento.bin`):

```
[<|EMOCAO|>/<|MEMORIA|>/<|HISTORICO|>/<|VISAO|> contexto]
<|FALA|> fala
<|PENSAMENTO|> rota: R. estilo: E. plano: <plano curto>.
<|FIM|>
```

- Rotas: `conversa`, `fato`, `conta`, `memoria`, `emocao`,
  `identidade`, `imaginacao`, `opiniao`.
- Estilos: `normal`, `elegante-1988`, `brincalhao`, `tecnico` —
  estilo é sinal do pensamento para a linguagem; mesmo plano,
  roupas diferentes.

## De onde veio (sem dado de modelo externo)

Gerado por `tools/montar_dataset_pensamento.py`:

1. **Base real**: os blocos `<|FALA|>/<|PENSAMENTO|>` do
   `dataset-v9-treino.txt` (12.212 blocos lidos; o v8 tinha 12.004
   pensamentos e o v9 o contém + lote de emoção). O pensamento
   original vira o `plano:`; a rota é classificada por regra
   transparente sobre fala+pensamento; estilo `normal` (o v9 não
   tem outro). Dedup por fala+pensamento e teto de 3.200 por rota
   no treino para fato não afogar as rotas raras.
2. **Lotes sintéticos por template próprio** (código do projeto):
   conta (números variados), imaginacao e opiniao (rotas do desenho
   sem lote no v9), memoria/emocao (o dedup colapsa as repetições
   do v9) e os três estilos não-normais (o pedido de estilo vem na
   fala: "responde de forma elegante: ...", "fala com humor...",
   "explica tecnicamente...").

## Divisão treino/prova

90/10 por hash determinístico da fala: a fala da prova **nunca**
aparece no treino (held-out de verdade quanto à fala; os lotes
sintéticos são template-similares entre treino e prova, então a
prova mistura falas reais do v9 com falas sintéticas — a leitura
honesta é separar: rota em fala real é a medida dura).

- `dataset-pensamento-treino.txt` — treino.
- `dataset-pensamento-prova.txt` — prova, com cabeçalho
  `# rota-esperada: X estilo-esperado: Y` por bloco para o
  avaliador (`tests/teste_modelo_pensamento.c avaliar`) medir
  rota/estilo certos.
- `avaliacao/sondas-pensamento.txt` — 26 sondas parafraseadas à mão.

## Linguagem seguindo plano+estilo (fine-tune em cópia)

O fine-tune da linguagem usa o mesmo formato com a resposta:
blocos do v9 reescritos com `rota:/estilo:/plano:` no pensamento +
lote sintético de estilo (mesmo conteúdo em normal/elegante-1988/
brincalhao/tecnico: saudação, identidade, gravidade, emoção) +
palavra inventada explicada com origem. Treino sempre em **cópia**
do `conversa.bin` v9 preservado (`abr continuar <cópia> ...`), com
matriz do harness antes/depois; candidato só vale se não regredir.

## Palavra inventada

Suporte em `modelo_pensamento.h` (`MpVocabulario`): palavra nova
que passa no gate de forma (3–24 letras pt-BR com vogal, sem
dígito) entra com `origem` marcada (`inventada`/`ensinada`),
estilo e turno, persiste em texto e é explicada declarando a
origem. Inventar forma pode; inventar fato não — entidade/fato
continua barrado pelo gate de ancoragem existente.

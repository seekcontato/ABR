# Tags de treinamento do ABR — especificação

Sistema próprio de tags do ABR, em português, com nomes claros e
convencionais. Sem nome de pessoa. As tags são texto comum dentro
do alfabeto fixo de 129 caracteres: nenhum token novo é criado e
nenhum peso precisa de migração.

## Tags

| Tag | Uso |
|---|---|
| `<\|FALA\|>` | fala de entrada |
| `<\|PENSAMENTO\|>` | pensamento gerado pelos neurônios, separado da resposta |
| `<\|ABR\|>` | resposta gerada |
| `<\|FIM\|>` | fim do bloco |
| `<\|HISTORICO\|>` | trocas recentes da conversa, quando a fala pede referência |
| `<\|MEMORIA\|>` | episódio recuperado do hipocampo, quando a fala pede lembrança |
| `<\|VISAO\|>` | características percebidas pelo órgão de visão |
| `<\|EMOCAO\|>` | estado emocional nomeado (lista de 29 do Sergio), quando a fala pede o estado ou a intensidade é forte |
| `<\|OPINIAO\|>` | posição aprendida sobre um tema (peça da opinião), só na pergunta de opinião |
| `<\|TEXTO\|>` | trecho de leitura |
| `<\|CONTINUA\|>` | continuação do trecho de leitura |

## Formato de conversa

```text
<|FALA|> oi
<|PENSAMENTO|> cumprimento de volta.
<|ABR|> olá, senhor! tudo bem?
<|FIM|>
```

Com contexto, `<|HISTORICO|>`, `<|MEMORIA|>`, `<|OPINIAO|>` e `<|EMOCAO|>` entram antes da
`<|FALA|>`, dentro do orçamento da janela de atenção.

## Formato de leitura e visão

```text
<|TEXTO|> trecho do texto
<|CONTINUA|> continuação do trecho
<|FIM|>
```

```text
<|VISAO|> vermelho, claro, liso
<|PENSAMENTO|> nomeio o que o órgão de visão percebeu.
<|ABR|> vejo algo vermelho e claro, senhor.
<|FIM|>
```

## Regras

1. O pensamento fica entre `<|PENSAMENTO|>` e `<|ABR|>` e nunca
   aparece na resposta exibida.
2. A geração para no `<|FIM|>`; qualquer tag crua que escape é
   removida antes da exibição (tag-leak medido no harness).
3. O alfabeto de 129 caracteres não tem maiúsculas, então o modelo
   gera as tags em minúsculas (`<|fala|>`, `<|pensamento|>`); a
   leitura das tags não distingue caixa.

## Compatibilidade

O formato fica gravado no campo `modo` do checkpoint:

| modo | significado |
|---|---|
| 0 | palavras |
| 1 | caracteres, sem tags |
| 2 | caracteres, tags antigas (`<\|PROMPT\|>`/`<\|THINK\|>`...) |
| 3 | caracteres, tags próprias (esta especificação) |

Modelo antigo (modo 2 ou menor) carrega e conversa como antes: o
runtime monta o prompt no sistema gravado no checkpoint. O parser
e o filtro de vazamento aceitam os dois sistemas. Para treinar no
sistema próprio: `--tags`. O sistema antigo só continua disponível
para compatibilidade: `--tags-antigas`.

## Histórico

Até o dataset v7 as tags de fala e pensamento eram herdadas de
outro projeto (`<|PROMPT|>`/`<|THINK|>`). A partir do dataset v8
são as tags próprias acima; o conteúdo do corpus não muda, só os
marcadores (`tools/montar_dataset_v8.py`).

A partir do dataset v9, `<|EMOCAO|>` carrega
`estado: X; intensidade: leve|moderada|forte; motivo: Y` — o
estado funcional nomeado pela peça das emoções
(`cognition/emocao.c`), verbalizado pelos neurônios. Só existe
no sistema próprio; modelo antigo não recebe o bloco.

A partir do dataset v10, `<|OPINIAO|>` carrega
`tema: X; posicao: gosto|não gosto|neutro|ainda não tenho opinião; emocao: Z; porque: episódio`
— a posição aprendida da experiência pela peça da opinião
(`cognition/preferencia.c`, valência+confiança por tema),
verbalizada pelos neurônios. Sem experiência/confiança a
posição injetada é o honesto "ainda não tenho opinião":
nunca um gosto inventado. Só existe no sistema próprio;
modelo antigo não recebe o bloco.

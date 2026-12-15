# Dataset v8 — tags próprias do ABR (2026-12-15)

Pedido do Sergio: o ABR ter a sua própria tag de treinamento,
normal e profissional, sem nome de pessoa. Especificação completa
em `data/tags-README.md`.

## Mudança

Mesmo conteúdo do dataset v7, só os marcadores herdados trocam:

```text
<|PROMPT|> -> <|FALA|>
<|THINK|>  -> <|PENSAMENTO|>
```

As demais já eram nomes convencionais em português e ficam:
`<|ABR|>`, `<|FIM|>`, `<|VISAO|>`, `<|TEXTO|>`, `<|CONTINUA|>`,
`<|HISTORICO|>`, `<|MEMORIA|>`.

Montagem reproduzível: `python3 tools/montar_dataset_v8.py`
(falha se sobrar tag fora do sistema ou se pergunta de sonda
aparecer como linha `<|FALA|>`). Resultado: 2.937.626 bytes,
11.324 `<|FALA|>`, 12.004 `<|PENSAMENTO|>`, sondas vazadas 0.

## Compatibilidade

O formato vai no campo `modo` do checkpoint: 2 = tags antigas,
3 = tags próprias. Modelo antigo carrega e conversa no sistema
dele; o runtime monta prompt, treino autônomo, replay do sono,
`gerar` e `visao-nomear` no sistema gravado no checkpoint. Parser
e filtro de vazamento aceitam os dois. `--tags` treina no sistema
próprio; `--tags-antigas` só para compatibilidade.

## Treino e medição

Ajuste fino a partir do modelo v7, 3 épocas no dataset v8
(perda média da última época 0,5283). Com 2 épocas a conversa
caiu para 11/23 no harness; a terceira época recuperou.

Matriz (66 sondas, modelo congelado, tag-leak 0, atratores 0):

| categoria | v7 (tags antigas) | v8 (tags próprias) |
|---|---|---|
| fato_treino | 15/16 | 15/16 |
| fato_fora honesto | 10/12 | 10/12 |
| identidade | 6/9 | 6/9 |
| conta | 5/6 | 5/6 |
| conversa | 16/23 | 15/23 |

Modelo vencedor: `conversa-v8.bin` (1.667.196 bytes, contexto
448, SHA-256
`1e043c7ff7f06e2c4727fb2015a3d624839aa1a6fda418cbe401c817abaff18d`),
instalado como `conversa.bin` local. Atenção: a cópia local
`~/workspace/conversa-v7.bin` foi sobrescrita por engano num teste
de compatibilidade (`conversar` interpretou o caminho como arquivo
de memória); restaurar do anexo entregue/telefone antes de reusar.

Limite honesto: conversa ficou 1 sonda abaixo do v7 no critério
fraco do harness; o ganho é o sistema de tags próprio e limpo,
não qualidade de conversa. Telefone precisa código + modelo
juntos (binário antigo recusa o modo 3); publicar aguarda o
"Pública" do Sergio.

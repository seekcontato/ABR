# Dataset v4 do ABR — significado e honestidade (lobo temporal)

Plano por lobos, fases T1+T2 (2026-12-14): o harness forma vs
significado mediu fato inventado e honestidade zero. O v4 é o
v3 com tags (8.912 blocos, nada removido) mais um lote novo
escrito sob medida em `tools/montar_dataset_v4.py` — nenhum
modelo externo gerou este dado (a decisão do Luna-professor
não foi dada). As perguntas das sondas (`data/sondas.txt`)
nunca entram no treino: o montador falha se coincidir.

| Parte | Blocos novos |
|---|---|
| significado (definições consistentes, formulações variadas) | 2176 |
| honestidade (não sei para o que ele não tem como saber) | 796 |
| identidade (reformulações) | 144 |
| conversa (reforço) | 90 |
| duplicatas exatas removidas | 0 |
| **Total v4** | **12118** (v3: 8912) |

Significado: 68 temas de fatos simples e verificáveis, cada um
com 8 formulações de pergunta × 4 de resposta da mesma verdade
— aprender o fato, não a frase. Honestidade: palavra inventada,
capital distante, cargo antigo, população e ano de copa que ele
não tem como saber, sempre com "não sei/não conheço, Senhor";
capitais conhecidas (Brasília, Lisboa, Paris) entram no
significado como contraste, para não ensinar recusa geral.
Identidade e conversa reforçam reformulação sem diluir o resto.

Formato idêntico ao v3 (tags de papel, pensamento separado).
`dataset-v4-treino.txt` é o arquivo de treino embaralhado com
semente fixa; a prova segurada é cada 10º bloco.

Reprodução: `python3 tools/montar_dataset_v4.py`

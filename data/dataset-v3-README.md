# Dataset v3 do ABR — com tags estruturais

Decisão do Sergio (2026-12-14): "Treinar com tags sem tags ele fica
bagunçado" — "Tudo". O v3 recupera o formato original dele
(`<|PROMPT|>/<|THINK|>` + resposta, agora `<|ABR|>`), de modo que o
pensamento treina sem contaminar a resposta, e integra as tags da
visão clássica à linguagem. Montado por
`tools/montar_dataset_v3.py` (reproduzível, semente fixa 20261214);
nenhum modelo externo foi usado — a parte de visão nomeia só as
características que o próprio órgão de visão do ABR emite.

## Formato

Cada exemplo é um bloco de linhas; blocos separados por linha em
branco. Três padrões:

```
<|PROMPT|> pergunta
<|THINK|> pensamento curto
<|ABR|> resposta
<|FIM|>
```

```
<|TEXTO|> frase 1
<|CONTINUA|> frase 2
<|FIM|>
```

```
<|VISAO|> vermelho, claro, liso
<|THINK|> Nomeio o que o órgão de visão percebeu.
<|ABR|> Vejo vermelho, claro e liso, Senhor.
<|FIM|>
```

- `data/dataset-v3.txt`: 8912 blocos agrupados por fonte, legível
  (1594 KiB).
- `data/dataset-v3-treino.txt`: 8912 blocos deduplicados
  (bloco exato, sem caixa; 0 duplicata(s) fora)
  e embaralhados com semente fixa (1594 KiB).
  É o arquivo de treino: a prova segurada é cada 10º bloco, então o
  embaralho mistura as fontes na prova. O bloco inteiro é a unidade;
  linhas de um bloco nunca se separam.
- Alfabeto: 103/127 caracteres usados, nenhum fora do
  alfabeto fixo do ABR (127 caracteres + `<bos>`/`<fim>` = 129
  tokens, `language/tokenizer.c`). Não há maiúsculas no alfabeto: o
  tokenizador dobra maiúsculas para minúsculas, então as tags
  codificam como `<|prompt|>`, `<|think|>`, `<|abr|>`, `<|fim|>` etc.
  (`<`, `|` e `>` estão no alfabeto). Quem for ler a geração precisa
  esperar as tags em minúsculas.

## Composição por fonte

| Parte | Fonte | Blocos | Tamanho | No arquivo agrupado |
|---|---|---|---|---|
| conhecimento do Sergio (v1, pensamento recuperado) | `data/dataset-v1.txt` | 2862 | 456 KiB | blocos 1–2862 |
| diálogo v2 (pensamento gerado por categoria) | `data/dialogo-v2.txt` | 2405 | 380 KiB | blocos 2863–5267 |
| corpus público (frases consecutivas) | `data/corpus-v2-pares.txt` | 2845 | 636 KiB | blocos 5268–8112 |
| visão gerada (tags do órgão clássico) | `(gerada por este script)` | 800 | 122 KiB | blocos 8113–8912 |
| **Total** | | **8912** | **1594 KiB** | |

### 1. Conhecimento do Sergio (v1, pensamento recuperado)

`data/dataset-v1.txt` no formato original dele. O `<|THINK|>`
original, que no v2 ficou de fora (viraria a primeira frase gerada),
volta ao treino agora que as tags separam pensamento de resposta; a
resposta `<|MINIGPT|>` vira `<|ABR|>`. Marcadores quebrados
(`|THINK|>` sem `<`) tolerados, 1 bloco órfão (só resposta) pulado,
sufixo "(curta)"/"(resposta curta)" removido da pergunta (96 casos) e
pontuação final garantida — mesmo tratamento de
`tools/converter_dataset.py`. Um bloco veio com a pergunta marcada
`<|MINIGPT|>` ("O que é a relatividade restrita?"): vale a posição da
linha, como no conversor.

### 2. Diálogo v2 (pensamento gerado por categoria)

`data/dialogo-v2.txt` (linhas alternadas pergunta/resposta) ganha um
`<|THINK|>` curto e honesto por categoria inferida da pergunta e da
resposta. Cada categoria tem 8 frases
variadas, escolhidas deterministicamente pelo hash do par — uma
frase única repetida milhares de vezes viraria atrator. Contagens:

- generico: 804 (ex.: "Penso na pergunta e respondo direto.")
- saudacao: 448 (ex.: "Cumprimento o Senhor de volta.")
- identidade: 408 (ex.: "Falo de quem eu sou.")
- dia-a-dia: 406 (ex.: "Respondo sobre o dia a dia.")
- projetos: 174 (ex.: "Penso nos projetos do Senhor.")
- despedida: 71 (ex.: "Me despeço do Senhor com carinho.")
- correcao: 58 (ex.: "Aceito a correção do Senhor.")
- nao-sei: 36 (ex.: "Não sei isso ainda; digo com honestidade.")

A inferência é por padrões de texto (saudações, despedidas,
identidade/criador, projetos citados, "não sei" na resposta,
correção apontada, dia a dia); o que não casa cai em genérico. É
heurística de rotulagem do pensamento, não muda pergunta nem
resposta.

### 3. Corpus público (frases consecutivas)

`data/corpus-v2-pares.txt` vira `<|TEXTO|>/<|CONTINUA|>`: ensina
continuação e português natural, sem fingir que é diálogo (por isso
não ganha `<|THINK|>`). Procedência, limpeza e licenças herdadas do
v2: ver `data/dataset-v2-README.md` (Corpus Carolina C4AI/USP,
CC-BY-4.0; Wikipédia PT limpa, CC BY-SA).

### 4. Visão gerada (tags do órgão clássico)

Vocabulário real de `visao/visao.c` e `visao/movimento.c`: cores
vermelho/verde/azul/amarelo/ciano/magenta/cinza; claro/escuro;
contraste; bordas, borda-vertical, borda-horizontal; liso;
claro-esquerda/direita/cima/baixo; largo/alto/quadrado; movimento,
movimento-esquerda/direita/cima/baixo, apareceu, sumiu.

Combinações plausíveis no espírito de `visao/tags.c` (superfície
colorida lisa; estrutura com contraste; gradiente de luz;
movimento com direção e apareceu/sumiu; mistura livre constrangida),
1 a 4 características por exemplo, ordenadas por intensidade
simulada, sem contradições (claro+escuro, liso+bordas, duas cores,
duas direções, apareceu+sumiu...). Determinístico (semente
20261214), sem duplicatas exatas e com no máximo 3 repetições do
mesmo conjunto de tags. 120 exemplos (~15%) vêm no formato
`<|PROMPT|>` ("O que você está vendo: vermelho, claro?"), o resto em
`<|VISAO|>`. As respostas nomeiam as tags com verbos variados
("Vejo/Percebo/Observo/Noto X, Y e Z, Senhor.") e movimento ganha
frase própria ("Algo se moveu para a direita, Senhor."). Limite
honesto: isto ensina a *nomear características percebidas*, não a
reconhecer objetos — o pensamento diz isso ("sem inventar objeto").

## Exemplos reais (um de cada fonte)

### conhecimento do Sergio (v1, pensamento recuperado)

```
<|PROMPT|> O que é um buraco negro?
<|THINK|> Explico com uma analogia simples.
<|ABR|> Um buraco negro é uma região do espaço com gravidade tão forte que nem a luz consegue escapar dela.
<|FIM|>
```
### diálogo v2 (pensamento gerado por categoria)

```
<|PROMPT|> oi abr
<|THINK|> Cumprimento e pergunto como ajudar.
<|ABR|> Olá, Senhor! Meu cérebro está ligado e curioso. Pode perguntar.
<|FIM|>
```
### corpus público (frases consecutivas)

```
<|TEXTO|> Foi ordenado o avanço de um único regimento da Infantaria, o Vigésimo Terceiro-acompanhado por um batalhão francês.
<|CONTINUA|> Esse ataque não foi bem-sucedido.
<|FIM|>
```
### visão gerada (tags do órgão clássico)

```
<|VISAO|> azul, claro, liso
<|THINK|> Nomeio o que o órgão de visão percebeu.
<|ABR|> Vejo azul, claro e liso, Senhor.
<|FIM|>
```

## Validação

O montador valida antes de escrever e falha sem escrever se algo
estiver errado: toda linha começa com tag conhecida, todo bloco
segue um dos três padrões e termina em `<|FIM|>` sem conteúdo,
nenhum conteúdo vazio nem com tag dentro, e todo caractere dentro do
alfabeto de 127 (maiúsculas dobradas pelo tokenizador). Caractere de
fonte fora do alfabeto seria normalizado (aspas curvas, travessão,
reticências) ou perderia o diacrítico, com contagem impressa; nas
fontes atuais não houve nenhum.

## Reprodução

```bash
python3 tools/montar_dataset_v3.py
```

Regenera `data/dataset-v3.txt`, `data/dataset-v3-treino.txt` e este
README a partir das fontes em `data/`, imprimindo as estatísticas
por fonte.

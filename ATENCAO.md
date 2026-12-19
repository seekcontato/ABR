# ATENCAO.md — Atenção causal no ABR (2026-12-13, local, não publicado)

Pedido do Sergio: "Ataca a arquitetura de geração (atenção)".
Regra dele, respeitada: **não misturar modelos** — a atenção é
código do ABR, do zero, C11 só com stdlib+libm, treinada no
dataset dele. O próprio ABR é o modelo.

## Por que atenção (o gargalo medido)

A geração anterior resumia o contexto numa **média ponderada de
embeddings** (K=16 caracteres) antes do MLP: média é saco de
caracteres — a **ordem se perde**. Treinando 500 épocas no
`data/dataset-v1-treino.txt` (2.862 exemplos), a perda estacionou
em **1,8944** e a geração livre saía sopa de letras com atratores
("gra aatdetra atzea atzegad..."). Não era falta de época: era
falta de ordem no contexto. O ambiente mental rejeitava a sopa
(19 de 20 perguntas do dataset rejeitadas) e o conversar
respondia "Não entendi, Senhor. Pode reformular?" — honesto, mas
o cérebro não respondia pelos neurônios.

## Desenho (`network/atencao.h` / `network/atencao.c`)

Transformer decoder-only pequeno, pré-norm, do zero:

| Peça | Valor |
|---|---|
| Vocabulário | 129 (alfabeto de 127 caracteres + `<bos>`/`<fim>`) |
| Contexto | 224 caracteres (pergunta+resposta do dataset: média ~100, p90 ~131, máx ~205) |
| Dimensão | 96 |
| Cabeças | 4 (24 por cabeça) |
| Camadas | 3 |
| FFN | 384, GELU |
| Parâmetros | **369.729** |
| Pesos | **1,41 MiB** (float32) |
| Cache KV | **0,49 MiB** |
| Posição | embeddings posicionais aprendidos |
| Saída | cabeça amarrada ao embedding de entrada + viés |
| Treino | AdamW, lote 24×224, aquecimento + cosseno, recorte de norma 1,0, decaimento de peso 0,05 só nas matrizes |
| Geração | cache KV, temperatura/top-k, penalidade de repetição (últimos 32), para na quebra de linha |

Cada camada: `x += Wo·concat_cabeças(softmax(QKᵀ/√d + máscara causal)V)`,
depois `x += W2·gelu(W1·LN(x))`. A máscara causal garante que a
posição i só atende j ≤ i (testado: pesos do futuro são
exatamente 0, cada linha soma 1, trocar o último token não muda
os logits anteriores, gradiente analítico = numérico).

### Realização honesta (neurônios, sem fingir)

Como o MLP virou grupos de neurônios com limiares no núcleo
INT8, a pergunta natural é se a atenção também mora lá. Não
mora, e o motivo é físico: a atenção multiplica Q·Kᵀ com
valores que **mudam a cada token**; sinapse estática INT8 não
realiza multiplicação dinâmica. A importação para o núcleo
**recusa** modelo com atenção em vez de fingir. Os neurônios da
atenção são unidades de ativação float no código do ABR,
treinadas por gradiente — a geração continua nascendo dos
neurônios treinados, agora com a ordem do contexto no cálculo.
O caminho do núcleo (linear/MLP) continua existindo para os
modelos antigos.

## Integração

- **Formato v6** no checkpoint: bloco de atenção (configuração +
  pesos) entre o viés e o registro de hashes. Formatos v1–v5 e
  vocabulário antigo de 64 continuam carregando; modelo sem
  atenção continua sendo salvo em v4/v5 (o binário publicado lê).
- **Criar**: `./abr treinar data/dataset-v1-treino.txt 60 conversa.bin --atencao`
  (implica `--char`). Modelo já treinado sem atenção **não** é
  convertido em silêncio — arquitetura nova, treino novo.
- **Escala configurável**: `--cabecas=N --camadas=N --dim=N
  --contexto=N --ff=N` ao criar o modelo; qualquer uma dessas
  flags implica `--atencao`/`--char`. A configuração vai no
  checkpoint v6 e `abr info` a mostra. Num modelo que já tem
  atenção, as flags só validam — divergência é recusada, não
  converte a arquitetura em silêncio. Sem `--dim`, a dimensão
  sobe para pelo menos 8 por cabeça quando 96 não divide pelas
  cabeças (20 cabeças → dim 160); sem `--ff`, FFN = 4×dim.
  Dim não divisível pelas cabeças é erro explícito.
- **Conversar/servir/gerar**: modelo com atenção gera pelo
  caminho da atenção por padrão. No conversar, o prompt é a fala
  preparada + quebra de linha (o formato exato do dataset:
  pergunta, `\n`, resposta), resposta até 200 caracteres,
  temperatura 0,7/top-k 10. Identidade, conta, fato conhecido,
  entidade desconhecida e o gate mental continuam na frente/
  atrás como antes — o gate ainda pode rejeitar geração ruim.
- **Treino contínuo/autônomo**: despacha para a atenção
  (AdamW com a lr do modelo, 0,003); a perda de avaliação
  (`/dormir`) usa janelas da atenção.
- `abr info` mostra cabeças/camadas/parâmetros/RAM.

## Números medidos

Ver a seção correspondente em `MELHORIAS-ABR.md` (perda antes/
depois com conjunto de prova segurado, exemplos reais de
geração, taxa de rejeição do gate, velocidade).

### Escala 20 cabeças / 12 camadas (pedido do Sergio, 2026-12-13)

Configuração treinada: **20 cabeças, 12 camadas, dim 160**
(8 por cabeça — 96 não divide por 20; 160 é a menor dimensão
coerente sem inflar o modelo para um dataset de ~300 KB),
FFN 640, contexto 224, vocabulário 129:
**3.768.289 parâmetros, 14,37 MiB de pesos, cache KV
3,28 MiB** (10,2× os parâmetros do padrão 4/3/96).

Mesmo protocolo de prova segurada (286 exemplos, 10%, mesma
divisão e mesma semente de janelas; lote 24×224, AdamW
lr 0,002 com aquecimento+cosseno): a prova caiu de 4,9760 até
**1,2470 na época 18** e depois piorou cinco épocas seguidas
(1,2510 → 1,2687 → 1,2890 → 1,3059 → 1,3264 na época 23,
quando um reinício do ambiente interrompeu o treino; o melhor
checkpoint já estava salvo). Ou seja: **não bateu o melhor
ponto do modelo menor (1,1985 na época 40)** — empatou com a
época 60 dele (1,2493) custando 10× os parâmetros. A perda de
treino no melhor ponto era 0,8888 contra prova 1,2470: o
modelo grande decora os ~300 KB e generaliza pior. Gate:
0/20 rejeitadas, igual ao menor — e a geração continua
português com forma de frase e semântica errada nos dois.
Geração gulosa na VM: ~982 tok/s contra ~13,2 mil tok/s do
4/3/96 (13,5× mais lenta); treino ~330 s/época na VM.

**Decisão medida: o `conversa.bin` continua o 4/3/96.** O
20/12 fica guardado como arquivo separado
(`abr-treino-atencao/conversa-20-12-160-melhor.bin`, fora do
repo) para quando o dataset crescer — com mais dado, a
capacidade extra pode virar ganho; com 300 KB, virou
memorização. No telefone (estimativa, não medido): pesos+KV
somam 17,65 MiB; somando o núcleo compacto totalmente
materializado (~507 MiB), ~525 MiB antes do restante do
processo. Geração estimada em 100–300 caracteres/s no
Galaxy A32 — resposta de ~100 caracteres em menos de 1 s;
treino no telefone continua inviável nessa escala.

### Perfil local de aproximadamente 124M parâmetros

A camada de atenção agora aceita esta configuração, sem mudar o
modelo padrão:

| Vocabulário | Contexto | Dimensão | Cabeças | Camadas | FFN | Parâmetros |
|---:|---:|---:|---:|---:|---:|---:|
| 129 | 224 | 1024 | 16 | 10 | 3983 | **124.010.519** |

Use as flags existentes ao criar um modelo de atenção:
`--atencao --dim=1024 --cabecas=16 --camadas=10 --ff=3983`
(contexto padrão 224). O teto do inicializador passou a 125 milhões;
`atn_contar_parametros` confere uma configuração sem alocar os pesos.
Isso habilita a arquitetura no código, não instala um checkpoint já
treinado.

Em float32, os pesos ocupam **473,06 MiB** e o cache KV do contexto
224 ocupa **17,5 MiB**. O treino usa lote padrão 24: pelas alocações
atuais, pesos + gradiente + Adam já somam ~1,85 GiB e o espaço de
ativações do lote acrescenta ~3,50 GiB (pico teórico próximo de
5,35 GiB, sem contar o restante do processo). Por isso, não é uma
configuração segura para treinar no Helio G80/Termux; a RAM disponível
no aparelho não foi informada. O modelo continua sem treino e a
mudança não afirma melhora de qualidade.

## Limites honestos

- É um cérebro pequeno treinado em ~300 KB: o salto esperado é
  de sopa de letras para português coerente **no domínio do
  dataset**, não qualidade de LLM grande. Fora do domínio, ele
  generaliza a forma (frases pt-BR plausíveis), não o fato.
- Sem dropout; com muitas épocas ele decora o treino e a prova
  piora — o ponto de parada é medido pela prova segurada.
- Treino no telefone é lento (o lote 24×224 é pesado para o
  Helio G80); a geração é leve (cache KV, ~0,37M parâmetros).
  Treino autônomo de uma troca curta continua viável.
- A atenção não está no núcleo INT8 (ver acima) e não usa a
  memória/hipocampo como contexto — próximos passos possíveis:
  contexto de conversa de verdade (turnos anteriores no prompt),
  opiniões próprias a partir das preferências aprendidas,
  dataset maior.

### Dataset v2 (2026-12-13): 1 MB misturado, os dois tamanhos de novo

Dataset v2: 8.111 pares, 1.056 KiB (v1 inteiro + diálogo sob
medida + corpus público Carolina/Wikipédia amostrado e limpo;
composição e licenças em `data/dataset-v2-README.md`). Mesmo
protocolo de prova segurada (10%, 811 exemplos; a perda não é
comparável com a do v1 — o dado mudou):

| | 4/3/96 | 20/12/160 |
|---|---|---|
| Prova época 1 | 2,3915 | 2,4014 |
| Melhor prova | **1,2560** (35 épocas) | 1,2730 (11 épocas, teto de 120 passos/época) |
| Gate | 0/20 | 0/20 |
| Parâmetros | 369.729 (1,41 MiB) | 3.768.289 (14,37 MiB) |

O ambiente reiniciou três vezes durante o treino do 20/12; ele
foi continuado do melhor checkpoint com Adam novo (registrado,
não é o mesmo protocolo contínuo). Mesmo com 3,5× mais dado, o
20/12 **não passou** o 4/3/96 — empatou na prática custando 10×
os parâmetros e ~13× a geração. O vencedor 4/3/96 virou o
`conversa.bin`. Comportamento: "eai, tudo bem?" → "oi, senhor!"
nos dois; conhecimento continua com semântica inventada. O
gargalo segue sendo dado (e agora também a diluição do diálogo
no corpus), não arquitetura.

## Dataset v3 com tags (2026-12-14)

Mesmo 4/3/96, dado reestruturado em blocos com marcadores de
papel + pensamento recuperado + visão (8.912 blocos; ver
`data/dataset-v3-README.md`). Prova segurada 10%: 1,7541
(ép.1) → **0,8889** (29 épocas, teto de 140 passos/época,
continuações após reinício do ambiente com Adam novo) + 6
épocas de ajuste em tudo. O número não é comparável ao 1,2560
do v2: tags e pensamento são tokens muito previsíveis (perda
por seção: pensamento 0,106; resposta 0,723; corpus 1,471).
Estrutura gerada completa em 98% de 120 prompts da prova;
significado continua o gargalo (harness forma vs significado:
fato_treino 0/5, fato_fora 0/4 honesto — ver MELHORIAS-ABR.md).

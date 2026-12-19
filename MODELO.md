# ABR — Modelo matemático neural (Etapa 2)

Este documento define as equações do Núcleo Neural. Cada fórmula aqui
é implementada exatamente como está escrita — nada no doc que o código
não faça, nada no código que o doc não descreva.

Implementação: `core/neuron.c`, `core/synapse.c`, `core/neural_web.c`,
`core/brain.c`, `core/life.c`, `runtime/scheduler.c`,
`language/tokenizer.c`, `language/vocabulary.c`,
`language/generation.c`, `network/autoregressive.c`,
`training/continuous.c`, `knowledge/concept.c`, `memory/memory.c`,
`cognition/thinking.c`, `cognition/reasoning.c`,
`cognition/association.c`, `cognition/conversa.c`,
`mental/environment.c`, `mental/simulation.c`. Constantes em
`core/neuron.h`, `core/synapse.h`, `core/life.h`,
`language/vocabulary.h`, `network/autoregressive.h`,
`training/continuous.h`, `knowledge/concept.h`, `memory/memory.h`,
`cognition/thinking.h`, `cognition/reasoning.h`,
`cognition/conversa.h`, `mental/environment.h` e
`mental/simulation.h`.

## 1. Integração do potencial (neurônio)

O potencial interno `V` acumula os estímulos do passo e decai com o tempo:

```
V(t+1) = 0.85 * V(t) + I(t)
```

- `I(t)` é a soma dos estímulos acumulados neste passo: externos
  (`brain_inject`) e sinápticos (`web_propagate`).
- O fator de decaimento é `NEURON_DECAY = 0.85`.
- No passo refratário, o estímulo é descartado (`I` não entra) e o
  potencial só decai: `V(t+1) = 0.85 * V(t)`.

## 2. Limiar efetivo de disparo

O limiar base é `θ = 1.0`, mas a fadiga eleva o limiar:

```
θ_efetivo = θ + 0.5 * fadiga
```

- `NEURON_FATIGUE_THRESHOLD_EFFECT = 0.5`.
- A regulação homeostática (ver §8) pode mover `θ` entre `0.5` e `2.0`.

## 3. Disparo

O neurônio dispara quando o potencial passa do limiar efetivo, há
energia suficiente e ele não está em período refratário:

```
se V >= θ_efetivo e energia >= 0.2 e refratário == 0:
    ativação = 1
    V = 0
    refratário = 1 passo
    energia -= 0.15
    fadiga += 0.10 (teto 1.0)
    disparos_totais += 1
senão:
    ativação = 0
```

- `NEURON_ENERGY_MIN_FIRE = 0.2`, `NEURON_ENERGY_COST = 0.15`,
  `NEURON_FATIGUE_PER_FIRE = 0.10`.
- Depois de disparar, o neurônio descansa obrigatoriamente 1 passo
  (período refratário): nesse passo ele não dispara nem acumula estímulo.

## 4. Energia e fadiga (repouso)

Quando o neurônio não dispara (inclusive no passo refratário):

```
energia += 0.05   (teto 1.0)
fadiga  *= 0.95
```

- `NEURON_ENERGY_RECOVERY = 0.05`, `NEURON_FATIGUE_DECAY = 0.95`.
- Energia e fadiga ficam sempre em `[0, 1]`.

## 5. Sinapse: transmissão e força

O sinal transmitido por uma sinapse ativa é:

```
saída = peso * ativação_pré
```

- Sinapse inativa transmite `0`.
- A força da conexão é `|peso|`.
- O peso fica sempre em `[-1, 1]` (positivo = excitatório,
  negativo = inibitório).
- A direção do sinal é sempre `origem -> destino` (`direction = 1`).

## 6. Plasticidade Hebbiana

A cada passo do cérebro, para cada sinapse, compara-se a ativação do
neurônio pré-sináptico no passo anterior com a do pós-sináptico agora
(o sinal leva um passo para atravessar a sinapse):

```
LTP (pré disparou e pós disparou agora):
    peso >= 0: peso += η * (1 - peso)
    peso <  0: peso -= η * (1 + peso)
    (peso zero vira excitatório: +η)

LTD (pré disparou e pós NÃO disparou agora):
    peso -= 0.25 * η * peso        (encolhe em direção a 0)

Pré inativo: nada muda.
```

- `η = 0.05` por padrão (`SYNAPSE_ETA`), guardado por sinapse em
  `plasticity` — cada sinapse pode ter sua própria taxa.
- `SYNAPSE_LTD_FACTOR = 0.25`.
- O peso é sempre limitado a `[-1, 1]` depois da atualização.

## 7. Passo completo do cérebro (`brain_step`)

Um passo de simulação executa, nesta ordem:

```
1. web_propagate: cada sinapse ativa transmite
   peso * ativação_pré (do passo anterior) para o destino.
2. Guarda as ativações atuais (o "pré" da plasticidade).
3. neuron_step em cada neurônio (integra, dispara ou descansa).
4. synapse_hebb em cada sinapse (pré anterior x pós atual).
5. brain_regulate (ver §8).

atividade = disparos_neste_passo / total_de_neurônios
```

## 8. Regulação homeostática da atividade

Depois de cada passo, os limiares de todos os neurônios são ajustados
conforme a atividade da rede:

```
atividade > 0.8:  θ += 0.05   (rede agitada demais -> fica mais difícil disparar)
atividade < 0.1:  θ -= 0.02   (rede quieta demais -> fica mais fácil disparar)
θ fica sempre em [0.5, 2.0]
```

- `BRAIN_ACTIVITY_HIGH = 0.8`, `BRAIN_ACTIVITY_LOW = 0.1`,
  `BRAIN_THRESHOLD_UP = 0.05`, `BRAIN_THRESHOLD_DOWN = 0.02`.

## 9. Estado, idade e especialização

- Estado do neurônio (derivado, não guardado; precedência nesta ordem):
  - `ACTIVE` se disparou neste passo;
  - `FATIGUED` se `fadiga > 0.7` ou `energia < 0.2`;
  - `RESTING` nos demais casos.
- Idade neural (`age`): +1 a cada passo de simulação.
- Histórico de atividade (`fired_count`): total de disparos do neurônio.
- Especialização funcional: `geral`, `entrada`, `saida` ou `memoria`
  (define o papel do neurônio, não muda a matemática).
- Região: cada neurônio pertence a uma região especializada
  (`entrada`, `processamento`, ...). Sinapses dentro da mesma região
  são locais; entre regiões diferentes, são inter-regionais.

## 10. Sistema Neural Vivo (Etapa 4)

O SNL coordena ciclos contínuos por cima do Núcleo Neural. Cada ciclo
do scheduler executa, nesta ordem:

```
1. ENTRADA — estímulos enfileirados entram na rede (brain_inject).
2. PASSO   — um passo completo do cérebro (brain_step, MODELO.md §7).
3. VIDA    — manutenção estrutural (desuso de sinapses, abaixo).
4. REPOUSO — se não houve entrada nem atividade, o ciclo é de
             repouso (recuperação extra, abaixo).
```

### 10.1 Repouso: recuperação extra

Quando o ciclo é de repouso, cada neurônio recupera mais do que no
passo normal (§4):

```
energia += 0.10   (teto 1.0)
fadiga  *= 0.90
```

- `LIFE_REST_ENERGY = 0.10`, `LIFE_REST_FATIGUE = 0.90`.
- O repouso não dispara neurônios nem propaga sinais; ele se soma à
  recuperação normal do passo (§4), então num ciclo de repouso um
  neurônio quieto recupera `0.05 + 0.10` de energia por passo.
- Um ciclo é de repouso quando não havia estímulo na fila e a
  atividade do passo foi `0` (nenhum neurônio disparou).

### 10.2 Manutenção estrutural: desuso de sinapses

Depois de cada passo, as sinapses ativas que não transmitem há mais de
`LIFE_IDLE_STEPS = 5` passos enfraquecem:

```
se passos_desde_o_último_uso > 5:
    peso *= 0.90
    se |peso| < 0.10: sinapse desativada (ativa = 0)
```

- `LIFE_DECAY_UNUSED = 0.90`, `LIFE_MIN_WEIGHT = 0.10`.
- O "último uso" é o último passo em que a sinapse transmitiu sinal
  (`last_step`, atualizado em `web_propagate`); uma sinapse que nunca
  transmitiu tem `last_step = 0`.
- O decaimento preserva o sinal do peso (multiplicação); uma sinapse
  desativada não transmite e não volta sozinha (reativação é trabalho
  futuro, de neurogênese — etapa 12).

## 11. Tokenização e vocabulário (Etapa 5)

O tokenizador divide o texto em palavras e sinais de pontuação, sem
BPE (palavras inteiras).

### 11.1 Divisão do texto

```
- espaço em branco (espaço, tab, \n, \r): separa tokens, não vira token;
- pontuação ASCII (! " # $ % & ' ( ) * + , - . / : ; < = > ? @ [ \ ] ^ _ ` { | } ~):
  cada sinal é um token próprio;
- palavra: sequência de letras, dígitos e bytes >= 0x80 (parte de um
  caractere UTF-8, como os acentos de "coração");
- qualquer outro byte é ignorado.
```

### 11.2 Normalização (minúsculas)

```
- ASCII: A-Z -> a-z;
- UTF-8 latino: À-Þ (0xC3 0x80..0x9E, exceto ×) -> à-þ (segundo byte + 0x20);
- o número de bytes não muda (a conversão é byte a byte).
```

Ex.: `"Olá, MUNDO!"` -> `["olá", ",", "mundo", "!"]`.

### 11.3 Ids e vocabulário

```
- cada palavra/pontuação tem um id (0, 1, 2, ...), em ordem de chegada;
- palavra repetida retorna o id que já tinha;
- palavra nova entra no vocabulário até o limite configurável
  (padrão 10000); acima dele, codificar retorna erro (-1);
- palavra maior que 256 bytes também retorna erro (-1).
```

### 11.4 Decodificação

```
- palavras separadas por um espaço;
- pontuação colada na palavra anterior (sem espaço antes dela);
- depois de pontuação de abertura (( [ { " '), a palavra seguinte
  cola nela (sem espaço): "(sim)", não "( sim)".
```

Ex.: ids de `["olá", ",", "mundo", "!"]` -> `"olá, mundo!"`.
Decodificar um id inválido retorna erro (-1), assim como um texto
que não cabe no buffer de saída.

## 12. Rede autorregressiva (Etapa 6)

Modelo log-linear com embeddings treináveis: prevê o próximo token
a partir dos últimos `K` tokens. Implementação:
`network/autoregressive.c`.

### 12.1 Por que este modelo

É uma rede neural de verdade (embeddings + pesos de saída treináveis
por gradiente), mas pequena o bastante para treinar em segundos na
CPU do telefone e caber na memória (ver §12.6). Uma contagem de
n-gramas aprenderia as mesmas transições, mas sem embeddings e sem
generalizar entre contextos parecidos; um transformer com atenção
(`network/transformer.c`, `attention.c`) fica para depois, quando o
vocabulário e o corpus forem maiores. A geração é gulosa (argmax).

### 12.2 Forward

Contexto: os últimos `K = 4` tokens (`AR_CONTEXT`). Se o contexto
tem menos que `K` tokens, o começo é preenchido com `<bos>`.

A oculta é a média ponderada por recência dos embeddings do contexto
(o token mais recente vale mais — sem isso, o modelo vira
saco-de-palavras e confunde "o café" com "o gato"):

```
w_i = (i+1) / (1 + 2 + ... + K)     (i = 0 é o token mais antigo)
h   = Σ_i w_i * E[ctx_i]            (E: embedding, dimensão D = 16)
```

Logits e softmax (com subtração do máximo, para estabilidade):

```
z_j = Σ_d W[j][d] * h[d] + b[j]
p_j = exp(z_j - max z) / Σ_k exp(z_k - max z)
```

- `E` (embeddings de entrada) e `W` (pesos de saída) têm uma linha
  por token do vocabulário, de dimensão `D = 16` (`AR_DIM`).
- Pesos iniciais: uniforme em `[-0.1, 0.1]`, PRNG determinístico
  (xorshift32, semente fixa) — o treino é reproduzível.
- `<bos>` = id 0 e `<fim>` = id 1, reservados pelo treino. Eles nunca
  saem do tokenizador (o "<" e o ">" virariam pontuação), então os
  ids são estáveis entre treino, salvamento e carga.

### 12.3 Perda e treino (SGD)

Perda por posição (entropia cruzada):

```
L = -log p(alvo)
```

Gradientes (um passo SGD por posição, taxa `lr = 0.1`):

```
g_j = p_j - [j == alvo]
dW[j] = g_j * h ;  db[j] = g_j
dh    = Σ_j g_j * W[j]
dE[ctx_i] = w_i * dh
θ -= lr * gradiente
```

O gradiente da oculta usa os pesos `W` de antes da atualização do
passo. `trained_tokens` conta os passos de treino; `epochs` conta as
épocas completas.

### 12.4 Sequência de treino

O texto é codificado e envolto em marcadores:

```
[<bos>] + ids do texto + [<fim>]
```

Para cada posição `i` (a partir de 1): contexto = os `K` ids
anteriores a `i` (com `<bos>` à esquerda no começo), alvo = `ids[i]`.
A geração para quando o modelo prevê `<fim>` (que não entra na saída)
ou quando acaba o limite de tokens.

### 12.5 Formato de pesos (weights.bin v1)

Base do `weights.bin` do PLANO.md §13. Tudo little-endian:

```
"ABRW" (4 bytes)
u32 versão (= 1)
u32 contexto (K) | u32 dimensão (D) | u32 nº de palavras (V)
u64 tokens treinados | u64 épocas
f32 taxa de aprendizagem
V palavras: u32 tamanho + bytes (sem '\0'), em ordem de id
V*D f32: embeddings E (linha por token)
V*D f32: pesos de saída W (linha por token)
V f32: viés b
```

A carga valida o magic, a versão e os limites (K ≤ 64, D ≤ 1024,
V ≤ 1000000) e reconstrói a rede e o vocabulário com os mesmos ids.

### 12.6 Limites desta versão

- Contexto curto (`K = 4`): o modelo só vê os últimos 4 tokens —
  sem memória de longo alcance e sem atenção.
- Geração gulosa: pode repetir trechos ("o gato dorme no sofá. o
  gato dorme no sofá.") e não tem amostragem por temperatura.
- Memória: com `D = 16`, cada token custa `2 * 16 * 4 + 4 = 132`
  bytes de pesos. Com o vocabulário padrão de 10000 palavras, o
  modelo inteiro tem ~1,3 MB. O arquivo de treino do CLI é limitado
  a 1 MB de texto.
- O vocabulário cresce durante o treino (palavras novas entram); as
  matrizes crescem junto e as linhas novas começam aleatórias.
- Palavras do prompt de geração que não estão no modelo salvo
  entram no vocabulário da sessão (com pesos aleatórios) — o modelo
  não é salvo de novo, então isso não contamina o arquivo.

## 13. Treinamento contínuo (Etapa 7)

O treino inicial (`abr treinar`) sempre começa do zero. O treino
contínuo (`abr continuar`) carrega um modelo salvo e continua
aprendendo com textos novos. Implementação:
`training/continuous.c`.

### 13.1 Taxa de aprendizagem reduzida

No treino contínuo, a taxa é reduzida durante o treino e restaurada
depois (a taxa salva no arquivo não muda):

```
lr_contínuo = 0.5 * lr_do_modelo
```

- `CONT_LR_FACTOR = 0.5`.
- A taxa menor move pouco os pesos antigos — mas, sozinha, ela NÃO
  basta: sem replay, o modelo mistura os temas (ver §13.6). Ela é o
  freio; o replay é o que segura o conhecimento antigo.

### 13.2 Replay: mistura do texto antigo

Quando um texto de replay é passado, cada época treina a sequência
combinada (o replay vem primeiro: o conhecimento antigo é reforçado
antes do novo):

```
sequência da época = replay + "\n" + texto novo
```

- A mistura é por concatenação dos textos, com `<bos>` no começo e
  `<fim>` no fim da sequência combinada (a mesma codificação do
  treino inicial, §12.4).
- Palavras novas do texto novo entram no vocabulário e as matrizes
  crescem junto, com linhas novas aleatórias — os pesos antigos não
  são zerados (`ar_ensure_vocab`, MODELO.md §12.6).

### 13.3 Registro de textos treinados (anti-duplicata)

O hash (FNV-1a, 64 bits) de cada texto treinado fica guardado no
modelo e é salvo no arquivo (weights.bin v2, §13.5):

```
h = 14695981039346656037
para cada byte b do texto: h = (h XOR b) * 1099511628211
```

- `abr treinar` registra o hash do texto no modelo que salva;
  `abr continuar` registra o do texto novo.
- `abr continuar` RECUSA um texto cujo hash já está registrado
  (retorna `CONT_DUPLICADO`, saída 2 no CLI): nada é treinado e
  nada muda no modelo.
- `abr retomar` NÃO recusa: é o mesmo treino continuando, então o
  texto pode já estar registrado — ele só registra se ainda não
  estiver.
- O hash é dos bytes exatos do arquivo: o mesmo conteúdo com outra
  formatação (espaços, quebras de linha) é outro hash e não é
  detectado como duplicata.

### 13.4 Checkpoints

O treino (inicial e contínuo) é feito em blocos de 10 épocas, e o
modelo é salvo em `<saída>.ckpt` depois de cada bloco:

```
CONT_CHECKPOINT_EVERY = 10
treinar N épocas = blocos de 10 (o último pode ser menor)
```

- `abr retomar <checkpoint> <texto> [epocas] [saida]` carrega o
  checkpoint e treina mais N épocas com a lr do modelo (sem reduzir
  — é o mesmo treino, não um treino novo) e salva em `saida`
  (padrão: o próprio checkpoint).
- Se o treino é interrompido, o checkpoint mais recente tem o modelo
  até o fim do último bloco completo.

### 13.5 Formato de pesos (weights.bin v2)

A v2 é a v1 (§12.5) mais o registro de hashes, no fim do arquivo.
Tudo little-endian:

```
"ABRW" (4 bytes)
u32 versão (= 2)
u32 contexto (K) | u32 dimensão (D) | u32 nº de palavras (V)
u64 tokens treinados | u64 épocas
f32 taxa de aprendizagem
V palavras: u32 tamanho + bytes (sem '\0'), em ordem de id
V*D f32: embeddings E (linha por token)
V*D f32: pesos de saída W (linha por token)
V f32: viés b
u32 nº de hashes de textos treinados
n_hashes x u64: hashes FNV-1a dos textos (ordem de treino)
```

A carga aceita v1 e v2: um arquivo v1 carrega normalmente, com o
registro vazio (0 textos). Salvar um modelo v1 carregado o regrava
como v2.

### 13.5b Formato de pesos (weights.bin v3): modo caracteres

A v3 é a v2 mais o modo do modelo, logo depois da taxa de
aprendizagem:

```
"ABRW" (4 bytes)
u32 versão (= 3)
u32 contexto (K) | u32 dimensão (D) | u32 nº de tokens (V)
u64 tokens treinados | u64 épocas
f32 taxa de aprendizagem
u32 modo (0 = palavras, 1 = caracteres)
V palavras: u32 tamanho + bytes (sem '\0'), em ordem de id
V*D f32: embeddings E (linha por token)
V*D f32: pesos de saída W (linha por token)
V f32: viés b
u32 nº de hashes de textos treinados
n_hashes x u64: hashes FNV-1a dos textos (ordem de treino)
```

A carga aceita v1, v2 e v3: v1/v2 são sempre modo palavras; v3
traz o modo no cabeçalho. Um modelo de caracteres tem
obrigatoriamente V = 64 (ver MODO-CARACTERES.md) e o vocabulário
carregado é conferido contra o alfabeto — arquivo com modo 1 e
vocabulário diferente é recusado. Salvar um modelo v1/v2 carregado
o regrava como v3 (modo palavras).

### 13.5c Formato de pesos (weights.bin v4): peso posicional aprendido

A v4 é a v3 mais os pesos posicionais (frente 1(a) do
CEREBRO-GERACAO.md), logo depois do modo:

```
"ABRW" (4 bytes)
u32 versão (= 4)
u32 contexto (K) | u32 dimensão (D) | u32 nº de tokens (V)
u64 tokens treinados | u64 épocas
f32 taxa de aprendizagem
u32 modo (0 = palavras, 1 = caracteres)
K f32: pesos posicionais pos_w (um por posição da janela,
  0 = mais antiga; soma 1, todos >= 0)
V palavras: u32 tamanho + bytes (sem '\0'), em ordem de id
V*D f32: embeddings E (linha por token)
V*D f32: pesos de saída W (linha por token)
V f32: viés b
u32 nº de hashes de textos treinados
n_hashes x u64: hashes FNV-1a dos textos (ordem de treino)
```

O forward usa `h = soma_p pos_w[p] * E[ctx[p]]` (antes, o peso
fixo linear `(p+1)/soma(1..K)`). O gradiente é
`d pos_w[p] = soma_d dh[d] * E[ctx[p]][d]`, com taxa `lr/dim`
(o gradiente soma `dim` termos), e depois de cada passo o perfil
é projetado no simplex (corta negativos, soma 1). Arquivos v<=3
carregam com o linear (o comportamento antigo é preservado).
O kernel GPU usa pesos lineares fixos: o treino por GPU só
acontece enquanto pos_w ainda é o linear; com pos_w aprendido,
o treino cai para a CPU. O cérebro realiza pos_w nos dois modos
(temporal: escala por posição que desfaz o decaimento; uniforme:
escala direta, sem decaimento) — ver CEREBRO-GERACAO.md.

### 13.5d Formato de pesos (weights.bin v5): camada escondida MLP

A v5 é a v4 mais o bloco da camada escondida (frente (b) do
CEREBRO-GERACAO.md), entre o viés e o registro de hashes.
`ar_save` só escreve v5 quando o modelo tem MLP (`mlp_h > 0`);
modelo linear continua v4, para o binário já publicado seguir
lendo. `ar_load` aceita v1 a v5.

```
"ABRW" (4 bytes)
u32 versão (= 5)
... (cabeçalho, pos_w, vocabulário, E, W, b como na v4)
u32 H (unidades escondidas, 1..1024)
H*D f32: V (contexto -> escondida, linha por unidade)
H f32: c (viés da escondida)
V*H f32: U (escondida -> saída, linha por token)
u32 nº de hashes de textos treinados
n_hashes x u64: hashes FNV-1a dos textos (ordem de treino)
```

O forward com MLP é `a = tanh(V h + c)`, `logits = U a + b`
(sem MLP, `logits = W h + b`; W continua gravado no arquivo —
é a origem da inicialização identidade e permite voltar ao
linear). A ativação é pela flag `--mlp[=H]` em
treinar/continuar/retomar (sem número, H = dimensão): a
inicialização é identidade escalada (V = 0,5[I|0], c = 0,
U = 2[W|0]), de modo que com H = dim os logits partem de ≈ W h
— a função que o modelo já tinha (medido: argmax idêntico em
16/16 prompts, KL médio 0,0001 ao ativar no campeão v3). Num
modelo que já tem MLP, a flag só valida o tamanho; tamanho
diferente é erro. Os parâmetros MLP aprendem com
`lr * AR_MLP_LR_FACTOR` (0,1): com lr cheia (0,10) o treino
diverge (o viés escondido explode, o tanh satura, perda 5,28 —
pior que uniforme); com o fator, a perda de diálogos do modelo
de caracteres cai de 3,55 (linear) para 2,07 em 2 épocas. O
kernel GPU não conhece a camada escondida: modelo com MLP
treina na CPU. No cérebro, cada unidade escondida vira um grupo
de neurônios com limiares diferentes (escada que aproxima o
tanh) — ver CEREBRO-GERACAO.md. A flag `--dim=N` em treinar
cria o modelo com outra dimensão (padrão 16 palavras / 64
caracteres); nos demais comandos a dimensão vem do arquivo.

### 13.6 Preservação do conhecimento anterior

O que garante que o treino contínuo não apaga o que já foi
aprendido:

1. **Taxa reduzida** (§13.1): os pesos antigos se movem pouco.
2. **Replay** (§13.2): os padrões antigos são treinados de novo a
   cada época, junto com o novo.
3. **Expansão sem zerar**: palavras novas ganham linhas novas nas
   matrizes; as linhas antigas continuam como estavam.

Limite honesto, verificado: a taxa reduzida SOZINHA não basta. Sem
replay, depois de continuar com `data/exemplo2.txt`, o modelo
misturou os temas ("o gato" gerou "o gato no mar. a chuva cai no
rio." e "o café" gerou "o café é azul e fundo."). COM replay
(`exemplo.txt` como replay), os dois temas ficam: "o gato dorme no
sofá.", "o café é forte e quente.", "o rio é fundo e calmo." e "o
mar é azul e fundo.". A recomendação é sempre passar o texto antigo
como replay no `continuar`.

Outros limites: com corpus muito pequeno (2 frases por tema), o
modelo pode misturar os ramos do mesmo prefixo ("a lua" gerou
"bonita" em vez de "brilha" ou "é") — com os arquivos
`data/exemplo*.txt` (padrões repetidos) a geração fica coerente;
o hash detecta só o arquivo byte a byte idêntico; o checkpoint é um
único arquivo (cada bloco sobrescreve o anterior).

- Contexto curto (`K = 4`): o modelo só vê os últimos 4 tokens —
  sem memória de longo alcance e sem atenção.
- Geração gulosa: pode repetir trechos ("o gato dorme no sofá. o
  gato dorme no sofá.") e não tem amostragem por temperatura.
- Memória: com `D = 16`, cada token custa `2 * 16 * 4 + 4 = 132`
  bytes de pesos. Com o vocabulário padrão de 10000 palavras, o
  modelo inteiro tem ~1,3 MB. O arquivo de treino do CLI é limitado
  a 1 MB de texto.
- O vocabulário cresce durante o treino (palavras novas entram); as
  matrizes crescem junto e as linhas novas começam aleatórias.
- Palavras do prompt de geração que não estão no modelo salvo
  entram no vocabulário da sessão (com pesos aleatórios) — o modelo
  não é salvo de novo, então isso não contamina o arquivo.
## 14. Sistema de conhecimento (Etapa 8)

Aprendizagem por textos explicativos estruturados no formato
`[CONCEITO]` (PLANO.md §6). Implementação: `knowledge/concept.c`.

### 14.1 Modelo de dados

```
Conceito:
  nome        (obrigatório; ex.: "Terra")
  categoria   (opcional; ex.: "Planeta")
  definição   (opcional; ex.: "A Terra é um planeta do Sistema Solar.")
  propriedades (lista; ex.: Água, atmosfera, solo)
  relações    (lista de nomes; ex.: Sol, Lua, vida, água)

Base: conceitos em ordem de chegada.
```

### 14.2 Parser do formato [CONCEITO]

```
- o texto é lido linha a linha; linhas fora dos blocos são ignoradas;
- "[CONCEITO]" abre um bloco, "[/CONCEITO]" fecha (sem diferenciar
  maiúsculas/minúsculas; espaços em branco nas pontas são ignorados);
- faltando o fechamento, o fim do arquivo fecha o bloco;
- dentro do bloco, cada linha é "Campo: valor" (o nome do campo não
  diferencia maiúsculas/minúsculas e aceita "Definição" ou "Definicao",
  "Relações" ou "Relacoes"; espaços ao redor do ':' são ignorados);
- campos desconhecidos e linhas sem ':' são ignorados;
- campos ausentes são opcionais — só o Nome é obrigatório (bloco sem
  Nome é descartado);
- valores maiores que 1024 bytes são recusados (o bloco é descartado);
- linhas maiores que 4096 bytes são ignoradas.
```

Listas (Propriedades e Relações): os itens são separados por `,` e
o último por ` e ` (o formato do plano: `"Água, atmosfera e solo."`).
Um ponto final no fim do valor é o ponto da frase, não parte do
último item, e é descartado. Itens repetidos (sem diferenciar
maiúsculas/minúsculas e acentos) entram uma só vez; no máximo 64
itens por lista.

### 14.3 Comparação de nomes e atualização por mesclagem

```
- nomes não diferenciam maiúsculas/minúsculas nem acentos latinos
  (mesma regra do tokenizador, §11.2): "Terra", "terra" e "TERRA"
  são o mesmo conceito;
- reler um conceito com o mesmo nome ATUALIZA (mescla) em vez de
  duplicar: os campos presentes no novo bloco substituem os antigos;
  os ausentes são mantidos (reler um bloco só com Nome e Definição
  não apaga a categoria, as propriedades nem as relações que já
  estavam lá). Listas presentes substituem a lista inteira; listas
  ausentes mantêm a antiga.
```

### 14.4 Relações e busca

```
- relação direta: Terra —relaciona→ Sol (o destino é só um nome e
  não precisa existir na base);
- relação reversa: os conceitos que relacionam um nome (associação
  entre conhecimentos — ex.: Sol e Lua relacionam a Terra);
- busca por palavra: substring, sem diferenciar maiúsculas/
  minúsculas e acentos, no nome, na definição e nas propriedades.
```

### 14.5 Frases de treino (integração com a rede autorregressiva)

Para cada conceito, na ordem em que foi aprendido, uma frase por
linha:

```
1. definição (se houver): a definição como está, garantindo '.'
   no fim ("A Terra é um planeta do Sistema Solar.");
2. categoria (se houver): "A categoria de {nome} é {categoria}."
   ("A categoria de Terra é Planeta.");
3. propriedades (se houver): "{nome} tem {lista}."
   ("Terra tem Água, atmosfera e solo.");
4. relações (se houver): "{nome} se relaciona com {lista}."
   ("Terra se relaciona com Sol, Lua, vida e água.");
```

A lista é juntada com ", " e " e " antes do último item ("a",
"a e b", "a, b e c"). O nome usado é o nome como foi guardado
("Terra"). O texto gerado alimenta a rede autorregressiva: `abr
frases` salva as frases num arquivo (para `abr treinar` /
`abr continuar`) e `abr ensinar` treina direto com elas — treino
inicial se o modelo não existe, treino contínuo se existe (com o
registro de hash da v0.4.0: ensinar duas vezes com a mesma base não
treina de novo, retorna 2).

### 14.6 Persistência (formato canônico)

A base é salva no mesmo formato `[CONCEITO]`, com os campos na
ordem canônica (Nome, Categoria, Definição, Propriedades, Relações)
e os campos vazios omitidos; um bloco por vez, com uma linha em
branco depois de cada um. Salvar duas vezes seguidas produz o mesmo
texto, byte a byte (ida e volta exata: salvar → carregar → salvar
não muda nada). O arquivo de conceitos é limitado a 1 MB.

### 14.7 Limites desta versão

- As frases de treino são fixas por conceito (definição + categoria
  + propriedades + relações): o modelo aprende os fatos, mas não
  aprende a responder perguntas sobre eles — isso é o motor
  cognitivo (etapa 10).
- A qualidade do que o modelo aprende com os conceitos depende do
  treino autorregressivo (contexto K = 4, geração gulosa — ver
  §12.6): com poucos conceitos, a geração mistura os temas.
- Um item de lista não pode conter " e " como parte do item (é
  tratado como separador) nem ',' (é o outro separador).
- Uma frase de treino por conceito é limitada a ~2 KB (definição
  longa ou muitas propriedades podem fazer a geração falhar — nesse
  caso `kb_training_text` retorna NULL).
- Os conceitos vivem só na base em arquivo (`conceitos.txt`); não
  há ainda memória de longo prazo nem associação automática entre
  conceitos novos e antigos (etapa 9).

## 15. Sistema de memória (Etapa 9)

Seis tipos de memória (PLANO.md §10). Implementação:
`memory/memory.c`. O tempo é um contador de ticks (`mem_tick`),
não o relógio do sistema: cada estímulo, episódio e expiração
usa o tick atual. Isso deixa o comportamento determinístico e
testável.

### 15.1 Os seis tipos

```
Sensorial   — últimos estímulos (MEM_SENSORIAL_MAX = 8), com TTL.
Curto prazo — informações temporárias (MEM_SHORT_MAX = 16).
Longo prazo — conhecimentos consolidados (MEM_LONG_MAX = 256).
Associativa — ligações "A lembra B" com força (MEM_ASSOC_MAX = 128).
Episódica   — experiências em ordem (MEM_EPISODE_MAX = 64).
Contextual  — a atividade atual (um texto só, ou nenhum).
```

### 15.2 Estímulo e expiração (sensorial)

```
mem_stimulus(m, texto)  -> guarda o estímulo com o tick atual
mem_tick(m)             -> tick += 1; expira os estímulos com
                           tick_atual - tick_do_estímulo > 5
```

- `MEM_SENSORIAL_TTL = 5` ticks: um estímulo registrado no tick 0
  ainda existe no tick 5 e some no tick 6.
- Quando o sensorial está cheio (8), o estímulo mais antigo sai.
- O sensorial não entra na busca (`mem_recall` procura só no curto
  prazo e no longo prazo): ele guarda o que acabou de chegar, não
  o que já foi guardado.

### 15.3 Curto prazo e usos

```
mem_remember(m, texto)  -> guarda no curto prazo (ou conta como
                           mais um uso, se o texto já existe)
```

- Texto igual não duplica: a comparação não diferencia
  maiúsculas/minúsculas nem acentos (mesma dobra do tokenizador,
  §11.2). Registrar de novo soma +1 uso.
- Quando cheio (16), o item mais antigo sai.
- Cada item guarda `uses` (quantas vezes foi usado) e o tick do
  registro.

### 15.4 Lembrar (recuperação)

```
mem_recall(m, palavra, out, max)  -> itens do curto prazo e depois
    do longo prazo cujo texto contém a palavra (substring, sem
    diferenciar maiúsculas/minúsculas e acentos). Cada item
    devolvido ganha +1 uso (relembrar fortalece).
```

- A busca é por palavra (substring): "gato" acha "o gato dorme no
  sofá" e "Gato: O gato é um animal doméstico...".
- Relembrar fortalece: o uso sobe a cada recuperação — é o que
  alimenta a consolidação (§15.5).
- No `abr conversar`, só palavras com 3 ou mais bytes entram no
  lembrar ("o", "a", "de", "é" batem em quase tudo e só fazem
  barulho) e o mesmo item não é mostrado duas vezes na mesma fala.

### 15.5 Consolidação (curto prazo -> longo prazo)

```
mem_consolidate(m)  -> para cada item do curto prazo com
    uses >= MEM_CONSOLIDATE_USES (3), copia para o longo prazo.
    Retorna quantos foram consolidados agora.
```

- A consolidação é idempotente: consolidar de novo um item que já
  está no longo prazo não conta como uso nem consolida de novo.
- O item continua no curto prazo depois de consolidado (a cópia é
  que vai para o longo prazo); ele só sai de lá quando o curto
  prazo enche ou a atividade muda (§15.8).
- O longo prazo guarda os usos do item no momento da consolidação
  (um item consolidado com 3 usos chega lá com usos = 3).

### 15.6 Associações ("A lembra B")

```
mem_associate(m, de, para)  -> 0 se é nova, 1 se já existia
    (força +1.0), -1 em erro. Força inicial 1.0.
mem_recall_assoc(m, chave, out, max)  -> o que `chave` lembra,
    por força (maior primeiro).
```

- A associação é dirigida: associar "gato" -> "sofá" não cria
  "sofá" -> "gato".
- A força começa em 1.0 e soma +1.0 a cada reforço (associar de
  novo o mesmo par).
- A busca da chave não diferencia maiúsculas/minúsculas e acentos.
- Importar a base de conhecimento cria as associações dos
  conceitos (§15.7).

### 15.7 Importar a base de conhecimento

```
mem_import_kb(m, kb)  -> cada conceito vira um fato no longo prazo
    ("Nome: definição", ou "Nome (Categoria)" sem definição) e cada
    relação vira uma associação (nome -> relação). Retorna quantos
    conceitos foram importados.
```

- Importar de novo não duplica os fatos (o texto igual conta como
  uso do fato que já existe — relembrar fortalece, §15.4).
- As associações importadas também não duplicam: importar de novo
  reforça a força (+1.0 por par).

### 15.8 Episódios e contexto

```
mem_episode(m, texto)       -> registra o que aconteceu agora,
    com o tick atual, em ordem (quando cheio, o mais antigo sai).
mem_set_context(m, texto)   -> define a atividade atual
    (NULL limpa). mem_context(m) devolve o contexto ou NULL.
mem_new_activity(m)         -> troca de atividade: esvazia o
    sensorial, o curto prazo e o contexto. Longo prazo,
    associações e episódios são mantidos.
```

- O episódio é a memória do que aconteceu ("o usuário perguntou
  sobre o gato"), com o tick em que aconteceu.
- O contexto é o que está acontecendo agora ("conversando sobre
  o gato") — o `abr conversar` define "conversa com o usuário".

### 15.9 Persistência (formato de texto)

Só o longo prazo, os episódios e as associações são persistidos
(sensorial, curto prazo e contexto são transitórios por desenho).
Formato de texto versionado, uma linha por item:

```
[MEMORIA ABR 1]
[LONGO]
<texto> | <usos>
[/LONGO]
[EPISODIO]
<tick> | <texto>
[/EPISODIO]
[ASSOCIACAO]
<de> | <para> | <força com 4 casas>
[/ASSOCIACAO]
```

- `mem_save` escreve o arquivo; `mem_load` soma ao que já existe
  (sem duplicar: fato igual conta como uso, associação igual
  recebe a força do arquivo). O arquivo é limitado a 1 MB.
- Salvar duas vezes seguidas produz o mesmo texto, byte a byte
  (ida e volta exata: salvar → carregar → salvar não muda nada).
- Carregar um arquivo sem o cabeçalho `[MEMORIA ABR 1]` falha.
- Textos guardados não podem ter quebra de linha nem `|` (na
  hora de registrar, `'\n'`, `'\r'` e `'|'` viram espaço) e são
  truncados em 512 bytes (`MEM_TEXT_MAX`).

### 15.10 Limites desta versão

- O relógio é um contador de ticks, não data/hora: não dá para
  saber quando (no relógio) uma memória foi registrada, só em
  que ordem e há quantos ticks.
- As associações são dirigidas e explícitas: nada cria
  associações sozinho a partir do texto (só `mem_associate` e a
  importação da base). Associar conceitos novos com antigos
  automaticamente é trabalho futuro (etapa 10, motor cognitivo).
- A busca é por substring, sem stemming: "gato" acha "gatos"? Não
  — acha "gato" dentro de "gatos" (substring), mas "dormir" não
  acha "dorme".
- Capacidades fixas: sensorial 8, curto prazo 16, longo prazo
  256, associações 128, episódios 64. Quando cheios, os itens
  mais antigos saem (exceto o longo prazo, que só cresce até o
  limite — acima dele, consolidar falha silenciosamente para os
  itens novos).
- Um item de memória é um texto só: não há memória de números,
  imagens ou estados da rede (isso é o ambiente mental, etapa 11).
- A memória não alimenta a rede autorregressiva ainda: lembrar
  um fato não muda o que o modelo gera — isso é o motor
  cognitivo (etapa 10).

## 16. Motor cognitivo (Etapa 10)

O motor cognitivo (`cognition/`) é o fluxo de pensamento
sequencial do ABR: ele recebe uma pergunta em português, usa a
base de conhecimento (etapa 8), a memória (etapa 9) e a rede
autorregressiva (etapa 6) — sem reescrevê-las — e produz uma
resposta em português, mostrando os passos do raciocínio. O
motor não "sabe" nada por si só: tudo o que ele afirma vem da
base, da memória ou do modelo, e cada passo carrega uma
confiança.

### 16.1 Tipos de pergunta

`cog_parse_question` detecta o tipo pelo prefixo da pergunta
(o mais longo primeiro) e extrai o alvo (o resto da pergunta,
sem as palavras de abertura "o", "a", "de" e sem pontuação
final):

| Tipo | Prefixos | Exemplo |
|------|----------|---------|
| `COG_O_QUE` | o que é, o que são, qual é, qual são, o que, qual | "o que é a Terra?" |
| `COG_QUEM` | quem é, quem são, quem | "quem é o gato?" |
| `COG_ONDE` | onde está, onde fica, onde | "onde está a Lua?" |
| `COG_COMO` | como | "como funciona o ABR?" |
| `COG_PORQUE` | por que, porque | "por que a Terra tem água?" |
| `COG_OUTRO` | (nenhum prefixo casa) | "oi" |

A comparação ignora maiúsculas/minúsculas e acentos (mesma
dobra do tokenizador, §11.2), mas o alvo guarda o texto
original — "a Terra" extrai `Terra`, não `terra`.

### 16.2 Identificação do conceito

`identify_concept` tenta, nesta ordem:

1. o alvo inteiro (`kb_find`);
2. pares de palavras do alvo (`kb_find` — "sistema solar");
3. palavras soltas (`kb_find`);
4. busca por substring na base (`kb_search`) — só com palavras
   de 3 ou mais bytes: palavra curta demais casa dentro de
   qualquer outra ("oi" casa com "noite", e "oi, tudo bem?"
   virava a Lua — corrigido na v0.8.0).

O primeiro acerto vence. Se nada casar, o conceito é `NULL` e
a resposta é honesta (ver §16.7).

### 16.3 Tipos de pensamento

Cada passo do fluxo é um `CogThought`: um tipo, um texto (até
512 bytes) e uma confiança em [0, 1]:

| Tipo | Confiança | Significado |
|------|-----------|-------------|
| `COG_PENS_FATO` | 1.0 | fato da base (definição, propriedades, categoria) |
| `COG_PENS_MEMORIA` | 0.9 | fato lembrado da memória |
| `COG_PENS_ASSOCIACAO` | 0.4–0.7 | conceito relacionado (ver §16.5) |
| `COG_PENS_INFERENCIA` | 0.5–0.7 | conclusão nova, marcada como tal (ver §16.6) |
| `COG_PENS_MODELO` | prob. do token | sugestão da rede autorregressiva |

### 16.4 O fluxo (`cog_ask`)

1. **Interpretar**: tipo + alvo (§16.1) — pensamento de fato.
2. **Identificar**: conceito na base (§16.2) — pensamento de
   fato (ou de fato com confiança 0.0 quando não há conceito).
3. **Recuperar**: definição e propriedades do conceito
   (pensamentos de fato); as relações do conceito (pensamento
   de associação); `mem_recall` no nome do conceito
   (pensamentos de memória, 0.9). A definição é lembrada com
   `mem_remember`, então relembrar fortalece — a segunda
   pergunta sobre o mesmo conceito já acha a definição na
   memória.
4. **Ativar associações**: `cog_activate` (§16.5) — um
   pensamento por ligação (o alvo nunca aparece como ligação
   de si mesmo).
5. **Inferir**: `cog_infer` (§16.6) — pensamentos de
   inferência.
6. **Sugestão do modelo** (se houver rede): `model_suggest`
   — o modelo recebe a definição como contexto e prevê o
   próximo token; o melhor token que não seja especial vira
   um pensamento de modelo, com a probabilidade como
   confiança. Tokens especiais (`<bos>`, `<fim>`) são
   ignorados.
7. **Compor a resposta** (§16.7) e **registrar**: a pergunta
   vira estímulo (`mem_stimulus`) e episódio
   (`mem_episode`, "pergunta: ..."), para a conversa ficar na
   memória episódica.

### 16.5 Associações (`cog_activate`)

Dado o alvo, devolve ligações (`CogLink`: nome, confiança,
profundidade, origem) em três camadas:

- **Reversas** (profundidade 1, confiança 0.7): conceitos que
  se relacionam com o alvo (`kb_related_to`).
- **Transitivas** (profundidade 2, confiança 0.4): o que os
  relacionados relacionam — passa pelas relações do alvo e
  pelas relações dos que relacionam o alvo.
- **Da memória associativa** (profundidade 1, confiança 0.6):
  `mem_recall_assoc` no alvo.

Nomes repetidos entram uma só vez, na menor profundidade
(uma ligação reversa vale mais que uma transitiva para o mesmo
nome).

### 16.6 Inferências (`cog_infer`)

Cinco regras simples e documentadas:

- **R1 — propriedade transitiva** (confiança 0.5): se A se
  relaciona com B e B tem a propriedade P, sugere A–P. Ex.:
  "Terra se relaciona com Luz (por meio de Sol)" — a Terra
  relaciona o Sol, e o Sol tem a propriedade Luz. Propriedades
  que A já tem são ignoradas (não é novidade).
- **R2 — categoria compartilhada** (confiança 0.6): se A e B têm
  a mesma categoria C, sugere a ligação. Ex.: "Terra e Marte são
  da mesma categoria (Planeta)".
- **R3 — relação reversa como fato** (confiança 0.8): se B
  relaciona A, sugere A–B. Ex.: "Terra se relaciona com Marte
  (Marte também se relaciona com Terra)". A confiança é a maior
  entre as inferências porque a relação está escrita na base —
  só é lida ao contrário.
- **R4 — propriedade comum** (confiança 0.6): se A e B têm a
  propriedade P, sugere a ligação. Ex.: "Terra e Marte têm solo
  em comum".
- **R5 — menção na definição** (confiança 0.7): se a definição
  de outro conceito D menciona A, sugere a ligação. Ex.: "Lua
  menciona Terra na definição" — a definição da Lua é "um
  satélite natural da Terra".

Toda inferência vai para a resposta marcada como sugestão,
com a confiança, nunca como fato. O encadeamento (inferência
sobre inferência) vive no ambiente mental (§18.2): R1 aplicado
sobre as ligações derivadas de R2/R3/R4, no nível 2.

### 16.7 Composição da resposta e confiança

A resposta é montada em frases, nesta ordem: definição;
propriedades ("Terra tem Água, atmosfera e solo."); relações
("Terra se relaciona com Sol, Lua, vida e água."); e, se
houver, a primeira inferência ("Possível inferência: ... —
é uma sugestão, não um fato."). Sem definição, a resposta
usa categoria, propriedades e relações, se existirem.

A confiança da resposta é:

| Situação | Confiança |
|----------|-----------|
| com definição | 1.0 |
| sem definição, mas com categoria/propriedades/relações | 0.8 |
| conceito achado, sem nada disso | 0.5 |
| sem conceito, mas outros conceitos se relacionam com o alvo | 0.3 |
| sem conceito e sem nada | 0.0 |

Sem conceito, a resposta é honesta: "Não encontrei 'X' na
base de conhecimento" — e, quando houver, completa com quem
se relaciona com X ("mas Gato, Café se relaciona(m) com
senhor.").

### 16.8 Limites desta versão

- O encadeamento existe, mas para no nível 2 (ver §18.2): não há
  negação, comparação nem contagem.
- O tipo da pergunta não muda a resposta: "onde está a Lua?"
  responde com a definição da Lua, como "o que é a Lua?" —
  o tipo só aparece no pensamento inicial.
- A sugestão do modelo no `cog_ask` é um token só, não uma
  frase: ela mostra o que a rede prevê depois da definição, mas
  não entra na resposta. A frase do modelo (vários tokens) é o
  ambiente mental que gera (§18.1).
- A pergunta é interpretada por prefixo, não por gramática:
  perguntas fora do padrão ("a Terra é um planeta?") caem
  em `COG_OUTRO` e o alvo vira a pergunta inteira.
- Capacidades fixas: 64 pensamentos por resposta, 64
  ligações por ativação, 8 inferências por pergunta, 4
  conceitos por menção no "não encontrei".
- O motor não escreve na base de conhecimento: aprender
  continua sendo `abr aprender` (etapa 8).

## 17. Corpus conversacional e conversa gerativa (Etapa 11 da v0.8.0)

A v0.8.0 junta o que já existia — rede autorregressiva (§12),
motor cognitivo (§16) e memória (§15) — num modo de conversa
que mostra o que está acontecendo por dentro: os pensamentos
do motor cognitivo e, palavra por palavra, as 3 candidatas
mais prováveis da rede.

### 17.1 O corpus (`data/conversa.txt`, 582 linhas)

582 linhas, 291 trocas no formato de diálogo (\"Senhor: ...\"\n/ \"ABR: ...\"), escritas para este projeto (nada copiado):\nsaudações e despedidas, perguntas e respostas do dia a dia,\n\"quem te criou\" (Sergio), o que o ABR faz (aprende, lembra,\npensa, gera), os conceitos da base (Terra, Sol, Lua, gato,\ncafé), os projetos do Sergio (luna, ABR, Cérebro Neural,\nMinecraft), tempo, comida, casa, dia a dia, animais, lugares,\nsentimentos, pedidos e o \"não sei\" honesto. As respostas do\nABR chamam o usuário de \"Senhor\". Os padrões principais são\nrepetidos 2–4 vezes com variações (como em `data/exemplo.txt`),\npara o modelo generalizar em vez de decorar uma frase só.\nNa v0.9.1 o corpus cresceu de 376 para 582 linhas (+100\ntrocas): gírias do Sergio (eai, pq, vc, blz, tbm, q, c, kd),\nmais saudações e perguntas do dia a dia, seguimentos\n(\"vou dormir\" -> \"dormir por que?\"), a hora honesta (\"não\nsei a hora\") e o fallback de conta por extenso (§19.1).

### 17.2 Treino sem marcadores (`data/conversa-treino.txt`)

O modelo de conversa é treinado do arquivo derivado
`data/conversa-treino.txt` — o diálogo sem os marcadores
"Senhor:" / "ABR:" (gerado com `sed -e 's/^Senhor: //' -e
's/^ABR: //'`), 582 linhas (v0.9.1; era 376 na v0.8.0). O motivo é o contexto K=4: com
os marcadores, o prompt "Senhor: <fala> ABR:" deixa só 1
slot de contexto para o conteúdo da fala — os marcadores
"abr" ":" e "?" ocupam os outros 3, com peso 0,9, e a rede
quase não vê o que foi perguntado (toda saudação virava
"sim, senhor, o vento sopra na praia"). Sem os marcadores,
a resposta começa direto depois da pergunta, e a primeira
palavra é prevista a partir das últimas palavras da fala:
"oi, tudo bem?" -> "tudo bem, senhor, e você?" e "tchau."
-> "tchau, senhor, até logo.". O arquivo com marcadores
continua sendo a fonte legível do diálogo; o sem marcadores
é só o formato de treino.

### 17.3 Geração verbosa (`language/generation.c`)

`gen_generate_top3` é a geração gulosa da v0.3.0
(`ar_generate`), mas cada passo guarda as 3 palavras mais
prováveis com as probabilidades (`GenStep`: escolhida,
probabilidade, 3 candidatas). A escolhida é sempre a de
maior probabilidade (argmax) — o que muda é que dá para VER
a escolha acontecendo, em vez de só receber o texto pronto.
`gen_encode_prompt` codifica o prompt só com palavras do
vocabulário do modelo (busca com `vocab_id`); palavra nova
é ignorada, não entra no vocabulário nem mexe nos pesos.
`gen_cut_sentence` corta os ids gerados na primeira frase
completa (primeiro ".", "?" ou "!" — incluído — ou antes de
"senhor" ":" / "abr" ":", o próximo turno).

### 17.4 A conversa (`cognition/conversa.c`)

`chat_reply` (motor cognitivo + rede) decide a resposta
nesta ordem (v0.9.1 — a ordem mudou: a conta vem antes do
fato, e o "não sei" tem exceções):

1. conta simples -> responde com o cálculo (regra do motor
   cognitivo, §19.3; `CogAnswer.conta`, `ChatReply.conta`);
2. achou conceito na base -> responde com o fato (como o
   `perguntar` da v0.7.0);
3. pergunta "o que é / quem é" sem conceito -> "Não sei o
   que é '<alvo>', Senhor. Me ensina?" (a rede, com K=4,
   não vê a palavra perguntada: ela fica fora do contexto
   e, se é nova, nem está no vocabulário — gerar seria
   inventar). Exceção: o alvo é "você" (ou vazio) — não é
   um conceito para procurar, a resposta está no corpus
   ("o que é você?" -> "eu sou um cérebro artificial,
   Senhor."), então segue para a geração;
4. fala sem nenhuma palavra conhecida de conteúdo -> "Não
   sei o que é '<fala>', Senhor." (só enchimento — "e", "o",
   "de" — e pontuação não contam: sem isso, "e o morango?"
   gerava qualquer coisa só porque "e" e "o" estão no
   vocabulário);
5. senão, gera palavra por palavra com a rede, a partir da
   fala com o contexto da conversa (§19.2) e com as gírias
   expandidas (§19.1). A fala é terminada com ponto ou
   interrogação, como no treino: "?" se parece pergunta,
   "." se não parece — sem o sinal final, o contexto fica
   sem o marcador de fim de frase e a rede cai num beco.
   O sinal é decidido pela fala, não pelo texto com o
   contexto (o contexto vem antes e esconderia o começo);
6. sem rede, fica a resposta honesta do motor cognitivo.

A pergunta já vira estímulo e episódio na memória dentro
do `cog_ask`; a resposta (fato, "não sei" ou gerada) vira
episódio aqui. O `abr conversar` mostra os pensamentos do
motor, depois a resposta: fato, "não sei" ou a geração
palavra por palavra com as 3 candidatas de cada passo.

### 17.5 Limites desta versão

- Contexto K=4 e geração gulosa: o corpus maior dá mais
  variedade e cobertura, mas o modelo NÃO entende de
  verdade como um modelo grande — ele prevê a próxima
  palavra a partir das últimas 4. A "noção do que está
  fazendo" são os pensamentos explícitos do motor
  cognitivo (o que processou), não consciência.
- A resposta gerada é gramatical e no tema do corpus, mas
  pode derivar para outro padrão no meio da frase: "o sol
  dorme no sofá" (combinação nova, 0 ocorrências no
  corpus) continua ", senhor, o vento sopra na praia." —
  é geração de verdade (a frase não existe no treino),
  mas a continuação mistura temas. Frases longas derivam
  mais; a resposta é cortada na primeira frase completa.
- Mais épocas não ajudam: com 200 épocas o modelo afina
  os padrões genéricos mais frequentes ("bom dia") e
  piora as respostas específicas. 100 épocas é o ponto
  usado na v0.8.0 (perda 0.73, vocabulário 317 palavras).
  Na v0.9.1, com o corpus maior (582 linhas), 100 épocas
  NÃO bastam (perda 0.81: "tchau" vira ", senhor.",
  "que horas são?" deriva) — o ponto passou para **500
  épocas** (perda 0.72, vocabulário 369 palavras; §19.5).
- A sugestão do modelo no `perguntar` (§16.4), com o
  modelo de conversa, aponta muitas vezes para o marcador
  de turno ("o", "abr"): a definição não está no corpus
  de diálogo, então a sugestão é ruído — ela não entra na
  resposta.
- O "não sei" das regras 2 e 3 é um texto fixo (modelo),
  não gerado: é a resposta certa quando o ABR não sabe,
  e o corpus ensina a mesma frase ("não sei, Senhor, me
  ensina o que é.").

## 18. Ambiente mental (Etapa 11)

O ambiente mental (`mental/`) é onde o ABR testa pensamentos
ANTES de responder: gera respostas candidatas (hipóteses),
avalia cada uma por regras simples e documentadas, e só então
responde — ou descarta e tenta outra. Se nenhuma passa, a
resposta é o "não sei" honesto, nunca uma invenção.

### 18.1 As hipóteses (`ment_ask`, `ment_reply`)

Uma simulação testa, nesta ordem, até 8 hipóteses:

| # | Origem | Quando existe | Confiança |
|---|--------|---------------|-----------|
| 1 | fato da base | o motor achou o conceito | a da resposta (1.0 com definição) |
| 2 | frase do modelo | há rede (definição como contexto, ou a pergunta quando não há conceito) | prob. média dos tokens gerados |

No `perguntar`/`pensar`, as hipóteses são a resposta com fatos
e a frase do modelo. No `conversar`, a hipótese é a resposta do
`chat_reply` (fato ou texto gerado). A melhor hipótese aceita
vira a resposta (maior nota; empate fica com a primeira — o
fato). A frase do modelo é gerada com `gen_generate_top3` (até
8 tokens, cortada na primeira frase — `ment_model_phrase`): é
a sugestão do modelo virando frase, não só 1 token (o `cog_ask`
continua sugerindo 1 token, §16.4).

### 18.2 Encadeamento de inferências (`ment_infer_chain`)

O encadeamento é R1 aplicado sobre ligações derivadas:

```
nível 1: R1–R5 direto dos fatos (cog_infer, §16.6)
nível 2: R1 sobre as ligações de R2/R3/R4
```

Ligações derivadas: reversas (`kb_related_to`), mesma categoria
(R2) e propriedade comum (R4), sem repetir o mesmo conceito.
Ligação que já é relação direta do conceito não gera nível 2
(R1 já a cobre no nível 1). Ex. (base com Marte): R3 dá
Terra–Marte (Marte relaciona a Terra); Marte tem poeira, que a
Terra não tem -> nível 2: "Terra se relaciona com poeira (por
meio de Marte) — encadeado", confiança 0.4 (menor que R1, 0.5:
é um palpite construído sobre outro palpite). Os pensamentos
do nível 2 entram na lista do motor, marcados "encadeado".

O nível 2 para por construção: as ligações dele apontam para
propriedades, que não têm propriedades — não há nível 3 com
estas regras.

### 18.3 Avaliação de hipóteses (`ment_eval_hypothesis`)

Quatro checagens, todas por substring (sem diferenciar
maiúsculas/minúsculas e acentos — mesma dobra do tokenizador,
§11.2):

```
usa_fatos       — o texto contém o nome do conceito ou uma
                  palavra (3+ bytes) da definição, das
                  propriedades ou das relações dele.
sem_contradição — o texto não diz "<nome> é <categoria de
                  outro conceito>" (só o padrão "é <artigo?>
                  <palavra>" depois do nome; a categoria do
                  próprio conceito não é contradição: "a Terra
                  é um planeta" é fato, mesmo que Marte também
                  seja Planeta).
confiança_ok    — confiança >= 0.5 (regra estrita) ou >= 0.4
                  (regra leve, conversa livre).
não_vazio       — o texto tem ao menos uma palavra.
```

Nota:

```
nota = 0.5 + 0.25*usa_fatos + 0.15*confiança_ok
       - 0.5*contradição - 0.3*vazio        (limitada a [0, 1])
```

Aceita se: não vazia, sem contradição, usa fatos, confiança ok
e nota >= 0.7. Fato da base é sempre aceito (nota 1.0, motivo
"fato da base — confiável").

Três casos:

- **Conceito perguntado existe** (regra estrita): a hipótese é
  conferida contra ele. Ex.: "a terra tem água e solo."
  (conf. 0.8) é aceita; "a Terra é uma estrela" (conf. 0.9)
  é rejeitada — contradiz a base.
- **Perguntou por algo que não existe na base**: usa_fatos é
  sempre 0 — nenhuma frase sobre outra coisa responde. Ex.:
  "o que é abacaxi?" com a frase "não sei, senhor, tudo bem?"
  (conf. 0.87) é rejeitada.
- **Conversa livre** (sem alvo perguntado): se a resposta
  afirma algo sobre um conceito conhecido, vale a regra
  estrita contra ele; se não afirma nada sobre conceito
  nenhum, vale a regra leve (basta não estar vazia e ter
  confiança >= 0.4). Ex.: "tudo bem, senhor, e você?"
  (conf. 0.84) é aceita como conversa livre.

Cada avaliação guarda o motivo em português ("aceita: usa
fatos, sem contradição (nota 0.90)" / "rejeitada: contradiz a
base ('estrela')"), mostrado na simulação.

### 18.4 Estados internos (`ment_state_for`)

O estado é derivado do resultado, não guardado — e não é
fingimento: é uma leitura direta da confiança e das rejeições:

```
nada aceito              -> confuso   (resposta: "não sei")
alguma hipótese rejeitada, mas respondeu -> inseguro
respondeu com inferência ou confiança < 0.9 -> curioso
respondeu com fatos, confiança >= 0.9, nada rejeitado -> calmo
```

Ex.: "quem é o gato?" (fato, sem inferência) -> calmo; "o que
é a Terra?" (fato + inferência) -> curioso; "o que é Marte?"
com a frase do modelo rejeitada -> inseguro; "o que é
abacaxi?" (nada passou) -> confuso.

### 18.5 Limites desta versão

- A avaliação é por regras estreitas e documentadas, não é
  julgamento de verdade: ela confere ancoragem nos fatos e
  contradição de categoria, mas NÃO confere se a frase
  responde à pergunta — "o que é a lua?" é aceita como
  hipótese para "o que é a Terra?" (usa "lua", relação da
  Terra), mas perde para o fato (nota 1.0) e nunca vira a
  resposta quando há fato. Sem fato, uma frase sobre outra
  coisa é rejeitada (§18.3, segundo caso).
- A contradição só enxerga o padrão "<nome> é <categoria de
  outro conceito>": outras formas de contradição passam.
- A frase do modelo é uma continuação da definição (ou da
  pergunta), não uma resposta construída para a pergunta: com
  o modelo de conversa, ela muitas vezes é outra pergunta do
  corpus ("o que é a lua?").
- O encadeamento para no nível 2; não há negação, comparação
  nem contagem.
- Quando a conversa rejeita uma resposta gerada, o episódio
  "abr disse" já foi registrado pelo `chat_reply` com o texto
  gerado; a rejeição é registrada num segundo episódio ("abr
  rejeitou a resposta gerada: <motivo>").
- Capacidades fixas: 8 hipóteses por simulação, 32 inferências
  encadeadas, 8 tokens na frase do modelo.
- O ambiente mental não escreve na base de conhecimento nem no
  modelo: só lê (a memória registra a pergunta e a resposta,
  como o motor já fazia).

## 19. Melhorar a conversa (v0.9.1)

O Sergio testou o `conversar` no telefone e disse que ele
"não responde": "eai como vai" -> "vou dormir.", "dormir
pq?" -> "sim, senhor, o vento sopra na praia.", "2+2" ->
"oi oi, senhor, tudo bem?". Três frentes, todas nesta
versão — e duas correções que a verificação encontrou no
caminho (§19.4).

### 19.1 Gírias e abreviações (`language/giria.c`)

`giria_expandir(texto, saida, saida_size)` expande as
abreviações que o Sergio usa — eai -> "e aí", pq -> "por
que", ta/tá -> "está", vc -> "você", blz -> "beleza", tbm/tmb
-> "também", q -> "que", c -> "você", kd -> "cadê", to/tô ->
"estou", vlw -> "valeu", obg -> "obrigado", td -> "tudo", hj
-> "hoje", mto/mt -> "muito", oq -> "o que", cm -> "com",
dps -> "depois", agr -> "agora", n -> "não", s/ss -> "sim",
nn -> "não", pfv/pf -> "por favor", flw -> "falou", né ->
"não é" — só palavra inteira (com fronteira de palavra) e
sem diferenciar maiúsculas/minúsculas: "ta" dentro de "tato"
não expande, e "q" dentro de "que" também não. Pontuação e
espaços passam como estão. Idempotente: expandir o já
expandido não muda nada.

A expansão acontece em dois lugares, para o prompt casar com
o corpus (que tem as formas expandidas e as cruas, §17.1):
dentro do `cog_ask` (antes de interpretar a pergunta — então
`perguntar`, `pensar` e `conversar` entendem a gíria) e
dentro do `montar_prompt` (o prompt da geração). Sem ela, a
fala "eai como vai" virava o prompt "eai como vai." e caía
no padrão de começo de frase ("vou dormir") em vez do
padrão de pergunta ("vou bem").

O corpus cresceu junto: 100 trocas novas com as gírias (forma
expandida e forma crua), saudações ("e aí como vai?",
"beleza?", "tudo certo?"), perguntas do dia a dia ("o que
você está fazendo?", "cadê você?", "você está aí?"), a hora
honesta ("que horas são?" -> "não sei a hora, Senhor.",
7 ocorrências — sem inventar hora) e os seguimentos do
dormir ("vou dormir." -> "boa noite, Senhor, durma bem.",
"dormir por que?" -> "porque você está com sono, Senhor.").

### 19.2 Memória da conversa como contexto (`cognition/conversa.c`)

Cada resposta era gerada só a partir da fala atual (últimos
4 tokens, K=4): "dormir pq?" depois de "vou dormir" perdia
o fio. Agora o `conversar`/`ment_reply` usa a última palavra
de conteúdo da resposta anterior do ABR (da memória
episódica, episódio "abr disse: ...") como contexto da
geração: `ultimo_contexto` pega essa palavra e o
`montar_prompt_contexto` junta "contexto + fala" antes de
codificar.

Três limites, todos aprendidos na verificação:

- **Uma palavra só, e só para pergunta.** Duas palavras de
  contexto deslocavam a fala curta na janela K=4 e quebravam
  padrões fortes ("tchau." virava ", senhor."). E o contexto
  só entra quando a fala termina com "?" (seguimento é
  pergunta: "dormir pq?", "pq?", "e você?"); saudação,
  despedida e afirmação ("tchau.", "oi.", "vou dormir.")
  respondem sozinhas, com o padrão delas.
- **Sem "senhor", sem enchimento e sem dígito solto.**
  "senhor" está em quase toda resposta e não carrega tópico;
  "e", "o", "você", "está" também não; dígito ("3 + 5 = 8")
  não diz do que se fala. O contexto de "vou dormir" é
  "durma bem" (de "boa noite, senhor, durma bem."), não
  "e você" (de "vou bem, senhor, e você?").
- **O contexto é curto e pode misturar (limite honesto).**
  Com K=4, a palavra de contexto só entra na janela quando
  a fala tem 3 tokens ou menos ("pq?" -> "por que?" tem 3:
  "bem por que?" usa 1 slot de contexto). Fala com 4 ou
  mais tokens ("dormir por que?" tem 4) usa a janela toda —
  aí quem segura o fio é o padrão do corpus (as trocas de
  seguimento estão adjacentes no treino, §17.2), não o
  contexto. E quando o contexto não casa com nenhum padrão
  do treino, a rede mistura temas como antes.

### 19.3 Conta simples no motor cognitivo (`cognition/calculo.c`)

`cog_calcular(texto, resposta, resposta_size)` detecta
aritmética simples na pergunta e CALCULA, em vez de gerar
palavra por palavra: "2+2" -> "2 + 2 = 4, Senhor.",
"quanto é 3 + 5?" -> "3 + 5 = 8, Senhor.", "5 vezes 4" ->
"5 vezes 4 = 20, Senhor.", "10 / 3" -> "10 / 3 = 3,33,
Senhor.". É uma REGRA do motor cognitivo, não algo
aprendido: tira as aberturas ("quanto é", "calcule", "me
diz", "e", "mas"...), tira o fim ("?", ".", "=", "é
quanto"), exige que o resto seja só a conta (números e
operadores) e avalia com precedência (* e / antes de + e -).
Operadores: `+ - * / x ×` e as palavras "mais", "menos",
"vezes", "dividido por", "sobre". Inteiros e decimais
(vírgula decimal na saída, até 2 casas, sem zeros à toa:
"2,5 + 1,5 = 4"). Divisão por zero responde "Não dá para
dividir por zero, Senhor." Data ("2026-12-07") não é conta.
Número maior que 1 bilhão não entra. Se a conta não for
reconhecida, devolve 0 e cai no comportamento normal — nunca
inventa resultado.

A conta é testada no `cog_ask` ANTES de procurar conceito
("2+2" não é um conceito e a rede não sabe somar): a resposta
é o cálculo, confiança 1.0, com o pensamento "conta
calculada: ...". O `chat_reply` marca `conta = 1` (e
`from_fact = 1`) e o ambiente mental aceita direto, sem
hipótese para testar (`ment_ask`/`ment_reply`: "simulação:
nenhuma hipótese para testar (conta calculada pela regra).",
estado calmo) — a avaliação rejeitaria o cálculo como fato
sem conceito, então ele nem chega lá.

Conta por extenso ("quanto é dois mais dois?") NÃO é
calculada: a regra só lê dígitos. O corpus ensina o
fallback honesto ("não sei fazer conta com números por
extenso, Senhor. Escreve com dígitos, por favor.") — as
primeiras 8 linhas com números por extenso foram retiradas
porque a rede misturava os números (K=4 perde o primeiro
operando: "dois mais dois" virou "três mais dois são
cinco") e respondia número errado com confiança. Número
errado com confiança é pior que "não sei".

### 19.4 Correções que a verificação encontrou

- **O sinal final era decidido pelo texto combinado.**
  O `montar_prompt` decidia "?" ou "." pelo começo do
  texto — com o contexto antes ("Sofá casa e aí como
  vai"), a pergunta ganhava "." e a rede gerava "?".
  Agora o sinal é decidido pela fala (`preparar_fala`),
  antes de juntar o contexto.
- **O `identify_concept` casava enchimento por substring.**
  A busca por substring ("que" aparece em quase toda
  definição) fazia "dormir por que?" virar fato do Gato
  ("que dorme no sofá") e "o que você está fazendo?"
  virar fato também — o seguimento nunca chegava à
  geração quando havia base carregada. Agora a busca
  pula enchimento (`COG_SUBSTRING_SKIP`: que, por, você,
  está, como, onde...). Junto: o "o que" sozinho saiu dos
  prefixos de pergunta (`COG_PREFIXES`) — sem o verbo,
  "o que você faz?" é pergunta de ação, não de definição,
  e a resposta está no corpus; e o "não sei" de O_QUE/QUEM
  não dispara quando o alvo é "você" ("o que é você?" ->
  "eu sou um cérebro artificial, Senhor.").
- **O teste da rejeição mental usava a fala "a".** Com o
  "não sei" por enchimento (§17.4, regra 4), "a" virou
  "não sei" e o teste perdia o gatilho de geração. O
  gatilho agora é "azul" (rede treinada só com "a terra é
  uma estrela azul.").

### 19.5 Limites desta versão

- A conta é só aritmética simples com regra, não
  compreensão: sem parênteses, sem potências, sem
  porcentagem, sem conta por extenso; dois operadores
  seguidos ("2 + -3") não são reconhecidos.
- O contexto é 1 palavra, só para pergunta, e só entra na
  janela K=4 quando a fala é curta; seguimento longo usa
  o padrão do corpus. Pode misturar temas como antes.
- Gíria fora do corpus continua desconhecida: a expansão
  cobre a tabela (§19.1); palavra nova que não está na
  tabela nem no vocabulário é ignorada na geração, e a
  fala sem palavra conhecida vira "não sei".
- O corpus maior precisa de mais épocas: 100 épocas
  (ponto da v0.8.0) subtreinam (perda 0.81) e 300 épocas
  ainda deixam "tchau" errado; **500 épocas** é o ponto
  usado (perda 0.72, vocabulário 369 palavras, treino em
  ~30 s nesta máquina). Com 100 épocas, "tchau" vira
  ", senhor." e "que horas são?" deriva.
- A resposta gerada continua gulosa e pode derivar no
  meio da frase; a resposta é cortada na primeira frase
  completa ("não sei fazer conta..." perde a segunda
  frase, "Escreve com dígitos, por favor.").

## 20. Interface de chat web (v0.9.2)

### 20.1 Servidor HTTP mínimo (`web/server.c`)

- **Só local**: o servidor ouve só em 127.0.0.1
  (`INADDR_LOOPBACK`) — nunca exposto na rede. Sem HTTPS e
  sem autenticação: a proteção é o endereço local, como no
  `luna serve`. Porta padrão 8080 (`abr servir [porta]
  [memoria.txt] [conceitos.txt] [modelo.bin]`).
- **Sequencial, sem threads**: um cliente por vez, com
  `Connection: close` (fecha depois de cada resposta). O
  scheduler cooperativo do plano §12 continua sem threads;
  o servidor é um loop de `accept` — simples, e suficiente
  para um usuário só no telefone.
- **Limites**: requisição de até 64 KiB (`SRV_MAX_REQUEST`),
  mensagem de até 2048 bytes, resposta JSON de até 64 KiB.
  Requisição maior é descartada (`-1` na leitura).
  `MSG_NOSIGNAL` no `send` (o cliente fechar não mata o
  servidor com SIGPIPE). `SO_REUSEADDR` para subir de novo
  logo depois de parar.
- **Carrega como o `conversar`**: memória (`memoria.txt`),
  base (`data/conceitos.txt`, importada para o longo prazo)
  e modelo (`conversa.bin` quando existe, sem ele responde
  só com fatos). A conversa pelo navegador usa e alimenta a
  mesma memória do `conversar` — e salva depois de **cada**
  resposta (`mem_save` por mensagem), para não perder nada
  se o servidor parar com Ctrl+C.

### 20.2 Rotas

- `GET /` — a página de chat (HTML + CSS + JS embutida
  em `srv_chat_page`, 2442 bytes): caixa de texto, histórico
  da conversa e, por mensagem, um `<details>` com os
  pensamentos (tipo, confiança e texto) e o estado interno.
  O JS usa `textContent` (nunca `innerHTML` com texto do
  usuário) e `fetch` para `POST /api/chat`.
- `POST /api/chat` — corpo `{"mensagem": "..."}`. Roda o
  mesmo caminho do `conversar` (`ment_reply`: motor
  cognitivo + ambiente mental + geração) e devolve:
  `{"resposta": "...", "confianca": 0.92, "estado":
  "curioso", "pensamentos": [{"tipo": "fato", "confianca":
  1.00, "texto": "..."}, ...]}`. Mensagem vazia → 400
  (`{"erro": "mensagem vazia"}`); rota desconhecida → 404;
  falha ao responder → 500.
- **Erros honestos no HTTP**: o JSON de erro é
  `{"erro": "..."}` com o código certo (400/404/500) — o
  navegador mostra "não consegui responder, Senhor." quando
  o `fetch` falha.

### 20.3 Lógica testável, sem socket

- O parse da requisição (`srv_parse_request`), o escape
  JSON (`srv_json_escape`), a extração da mensagem
  (`srv_extract_mensagem`) e a montagem da resposta
  (`srv_build_chat_json`) não abrem socket: recebem texto e
  devolvem texto — e são os testes da suíte. Só o
  `srv_servir` usa socket (`socket`/`bind`/`listen`/
  `accept`/`send`/`recv`).
- **Parse tolerante**: fim de linha CRLF ou LF; `Content-
  Length` sem diferenciar maiúsculas/minúsculas; a query
  (`?a=b`) não faz parte do caminho. Método diferente de
  GET/POST, caminho sem `/` no começo ou Content-Length
  inválido → `-1`.
- **JSON em pt-BR sem escape de acento**: bytes >= 0x20
  passam como estão (o UTF-8 de "não", "coração" não é
  escapado); só `"`, `\` e os controles são escapados
  (`\"`, `\\`, `\n`, `\t`, `\r`, `\u00XX`). Na leitura,
  `\uXXXX` volta para UTF-8 (até U+FFFF; par substituto
  não é aceito).
- **Cabeçalho `Content-Length` é a fonte da verdade** na
  leitura: o servidor lê até o fim dos cabeçalhos e depois
  até completar o corpo; corpo maior que o declarado é
  ignorado, menor é esperado até o limite.

### 20.4 Limites desta versão

- Servidor sequencial: duas abas ao mesmo tempo atendem
  uma depois da outra (sem paralelismo); sem streaming —
  a resposta só aparece quando o `ment_reply` termina.
- Sem HTTPS/autenticação: só 127.0.0.1; quem tiver acesso
  ao aparelho fala com o ABR (igual ao `luna serve`).
- A página é estática: sem histórico persistido no
  navegador (recarregar limpa a tela — a memória fica no
  servidor, em `memoria.txt`).
- A resposta JSON cabe em 64 KiB: com muitos pensamentos
  (29 na pergunta da Terra), ainda sobra; o limite é
  devolvido como 500 ("resposta grande demais") se um dia
  estourar.

## 21. Treino autônomo (v0.9.3)

### 21.1 Aprender das conversas

- **Troca pendente**: a cada fala no `conversar` e no
  `servir`, a troca (fala + resposta) fica pendente — ela só
  é treinada quando a fala SEGUINTE do usuário não a corrige.
  A validação é a ausência de correção: se ele continua a
  conversa, a resposta anterior foi aceita; se ele corrige
  ("não, é 5", "errado", "você errou", "o certo é...",
  "na verdade..."), a resposta errada não entra no treino —
  só a fala dele (`training/autonomo.c`, `auto_troca` +
  `auto_eh_correcao`).
- **Detecção de correção**: lista de marcadores em texto
  dobrado (minúsculas, sem acento — "não é" e "nao e"):
  frases, não palavras soltas ("não" sozinho não é correção
  — "não sei" é ignorância, não correção; "errei" não está
  na lista — é o usuário corrigindo a si mesmo). A detecção
  é simples e pode errar: quando erra, erra para o lado
  seguro (a resposta não é treinada). Ver
  `AUTO_CORRECAO_MARCADORES`.
- **O treino é leve e não trava a resposta**: acontece DEPOIS
  de responder (a resposta já foi mostrada/enviada), com
  AUTO_TREINO_EPOCAS = 3 épocas por troca, lr reduzida e
  dedup por hash (`cont_train_new_text`). Uma troca de ~10
  tokens em 3 épocas são ~30 passos de SGD — imperceptível.
- **Fechamento da sessão**: a última troca nunca é validada
  (não há fala seguinte): ao sair (`/sair` no `conversar`),
  treina só a última fala — nunca a última resposta
  (`auto_fechar_sessao`). No `servir`, que morre com Ctrl+C
  sem fechar, a última troca se perde (ver §21.4).
- **Log**: cada troca validada vai para `data/conversas.txt`,
  no formato de data/conversa.txt ("Senhor: ...\nABR: ...\n",
  com ponto final) — o log é o corpus futuro. A troca
  corrigida registra só a fala ("Senhor: ..."), sem a
  resposta errada. Sem modelo carregado, as trocas só vão
  para o log (o treino fica para depois).

### 21.2 Treinar sozinho com .txt novos (`abr observar`)

- `abr observar <pasta> [modelo] [epocas]` (padrão:
  conversa.bin, 50 épocas): varre a pasta por arquivos
  `.txt` regulares, em ordem alfabética (determinístico),
  treina cada um com `cont_train_new_text` e move o
  processado para `<pasta>/treinados/` — treinado ou já
  treinado (duplicado, pelo hash). Arquivo com erro, vazio
  ou maior que 1 MB fica na pasta. Resumo impresso:
  encontrados / treinados / já treinados / erros /
  ignorados.
- **Varredura ao iniciar o `servir`**: ao subir, o servidor
  varre `data/novos/` com o modelo já carregado (50 épocas
  por arquivo) e imprime o resumo quando há arquivos. Sem a
  pasta, nada acontece. A pasta tem um
  `data/novos/README.md` explicando onde jogar os .txt (o
  `.md` é ignorado pela varredura — só `.txt` é treinado).
- **Sem vigia em tempo real**: sem inotify no Termux; a
  varredura é por comando (`observar`) ou ao iniciar o
  servidor — simples e cabe na memória/CPU do telefone.

### 21.3 Salvamento atômico do modelo

- O `ar_save` abre o arquivo com "wb" (trunca na hora): se o
  processo morrer no meio da escrita (Ctrl+C no `servir`), o
  modelo fica vazio ou parcial — foi o que aconteceu com o
  `conversa.bin` num teste desta versão (0 bytes). O
  salvamento do treino contínuo agora é atômico
  (`cont_save_atomic`, `training/continuous.c`): escreve em
  "<modelo>.tmp" e renomeia por cima — se morrer no meio, o
  modelo antigo fica intacto (o `.tmp` sujo pode sobrar; é
  sobrescrito no próximo salvamento). O checkpoint do treino
  em blocos (`cont_train_ids_chunked`) e os dois salvamentos
  do auto-treino usam ele.
- **A lr do arquivo não cai**: o `cont_train_new_text` salva
  o checkpoint com a lr reduzida (o salvamento acontece
  durante o treino, antes de restaurar a lr): o auto-treino
  salva de novo com a lr original depois de treinar — sem
  isso, cada treino autônomo cortaria a lr do arquivo ao
  meio (0.10 -> 0.05 -> 0.025...). É o mesmo padrão do
  segundo `ar_save` no `continuar`.

### 21.4 Limites desta versão

- O treino autônomo aprende texto novo, mas NÃO corrige
  sozinho respostas erradas já gravadas: uma resposta errada
  que já foi treinada continua no modelo até ser corrigida
  por mais treino (ou por um corpus novo). A correção só
  impede que a resposta errada ENTRE no treino — não apaga
  o que já entrou.
- A detecção de correção é por marcadores e pode errar nos
  dois sentidos: uma correção com palavras fora da lista
  ("isso aí tá furado") não é detectada (a resposta errada
  é treinada); uma pergunta com "não é" ("não é verdade
  que...?") pode ser lida como correção (a resposta não é
  treinada — lado seguro).
- Treinar com trocas muito curtas ou fora do padrão do corpus
  pode deslocar respostas curtas: num teste desta versão,
  depois de vários treinos com frases de teste ("oi teste
  5"), "oi" gerou "sair, senhor." e "criou as horas agora
  são agora a?". O efeito é pequeno e some com mais conversa
  no padrão do corpus — mas o modelo é K=4 e guloso, e cada
  treino move os pesos um pouco.
- No `servir`, a última troca da sessão se perde para o
  treino (o servidor morre com Ctrl+C sem fechar a sessão);
  no `conversar`, o `/sair` salva só a última fala.
- O `observar` treina a rede, não a base de conhecimento: um
  .txt com `[CONCEITO]` vira texto de treino da rede, não
  conceito da base (para conceitos, use `abr aprender`).
- O log `data/conversas.txt` cresce sem limite: é o corpus
  futuro — quando ficar grande, vale aparar ou treinar o
  corpus inteiro de novo (`abr treinar
  data/conversa-treino.txt`).

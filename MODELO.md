# ABR — Modelo matemático neural (Etapa 2)

Este documento define as equações do Núcleo Neural. Cada fórmula aqui
é implementada exatamente como está escrita — nada no doc que o código
não faça, nada no código que o doc não descreva.

Implementação: `core/neuron.c`, `core/synapse.c`, `core/neural_web.c`,
`core/brain.c`, `core/life.c`, `runtime/scheduler.c`,
`language/tokenizer.c`, `language/vocabulary.c`. Constantes em
`core/neuron.h`, `core/synapse.h`, `core/life.h` e `language/vocabulary.h`.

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

- Estado do neurônio (derivado, não guardado):
  - `FATIGUED` se `fadiga > 0.7` ou `energia < 0.2`;
  - `ACTIVE` se disparou neste passo;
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

# ABR — Modelo matemático neural (Etapa 2)

Este documento define as equações do Núcleo Neural. Cada fórmula aqui
é implementada exatamente como está escrita — nada no doc que o código
não faça, nada no código que o doc não descreva.

Implementação: `core/neuron.c`, `core/synapse.c`, `core/neural_web.c`,
`core/brain.c`. Constantes em `core/neuron.h` e `core/synapse.h`.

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

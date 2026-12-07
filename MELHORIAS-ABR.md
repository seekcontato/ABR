# MELHORIAS-ABR.md — Histórico do ABR

## v0.1.0 — 2026-12-07 (primeira versão)

Etapas 1–3 do plano: especificação, modelo matemático neural e Núcleo
Neural. Projeto novo do zero, sem reaproveitar o Cérebro Neural.

### O que foi feito

- **Etapa 1 — Especificação**: o plano v0.5 já existia em `PLANO.md`
  (15 etapas, C11, Termux/Android, CPU, baixo consumo de memória).
  O código segue ele.
- **Etapa 2 — Modelo matemático**: equações documentadas em
  `MODELO.md` e implementadas exatamente como documentado:
  integração do potencial com decaimento, limiar efetivo com fadiga,
  disparo com custo de energia e período refratário, recuperação de
  energia e decaimento da fadiga, transmissão sináptica, plasticidade
  Hebbiana (LTP/LTD) e regulação homeostática da atividade.
- **Etapa 3 — Núcleo Neural**:
  - `core/neuron.c` — neurônio com potencial, limiar, energia,
    fadiga, repouso, idade, histórico de atividade e especialização.
  - `core/synapse.c` — sinapse com origem/destino, peso [-1, 1],
    força, direção, histórico de uso, plasticidade e estado.
  - `core/neural_web.c` — rede com regiões especializadas, conexões
    locais e inter-regionais, propagação do sinal.
  - `core/brain.c` — `brain_step()`: propagar, ativar, aprender
    (Hebb) e regular.
- **CLI** (`main.c`): `abr --version` (mostra "ABR 0.1.0") e
  `abr demo` (rede de 5 neurônios em 3 regiões, 12 passos, onda de
  ativação chega à saída no passo 10, pesos fortalecidos por Hebb).
- **Testes** (`tests/teste_unidade.c`): suíte em C sem framework
  externo, checagens contadas — **130 checagens, 0 falhas**.
- **Makefile**: alvos `all`, `test` e `clean`.

### Arquivos

```text
abr/
├── core/brain.c, core/brain.h
├── core/neuron.c, core/neuron.h
├── core/synapse.c, core/synapse.h
├── core/neural_web.c, core/neural_web.h
├── tests/teste_unidade.c
├── main.c
├── Makefile
├── PLANO.md
├── MODELO.md
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.1.0`.
- `./abr demo`: roda, saída legível, onda atravessa a rede até a saída
  (n4 dispara no passo 10), pesos usados fortalecem
  (n0->n2: 0.70 -> 0.78), energia/fadiga acompanhadas.
- `make test`: **130 ok, 0 falharam**.
- Correções durante a verificação: um teste esperava peso 1.5, mas o
  peso é limitado a [-1, 1] por desenho — o teste estava errado, não o
  código (ajustado para peso 1.0); a demo foi estendida de 8 para 12
  passos para a onda chegar até o neurônio de saída.

### Limites da v0.1.0

- Só o Núcleo Neural: sem linguagem, sem treinamento, sem memória
  persistente, sem scheduler — nada além das etapas 1–3.
- A plasticidade é Hebbiana simples (um passo de atraso causal);
  não há STDP com janela temporal nem poda (etapa 12).
- A regulação homeostática ajusta os limiares, mas não há ciclos de
  atividade/repouso do Sistema Neural Vivo (etapa 4).
- Sem persistência: a rede vive só na memória do processo; não há
  checkpoints nem arquivos (o formato híbrido binário+JSON do plano
  §13 vem depois).
- O demo usa valores fixos; não há entrada de dados externos ainda.

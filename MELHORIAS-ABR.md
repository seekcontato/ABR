# MELHORIAS-ABR.md — Histórico do ABR

## v0.2.0 — 2026-12-07

Etapas 4–5 do plano: Sistema Neural Vivo e tokenizador + vocabulário
(base do Motor de Linguagem). O Núcleo Neural da v0.1.0 não foi
reescrito — o SNL estende ele por cima.

### O que foi feito

- **Etapa 4 — Sistema Neural Vivo**:
  - `core/life.c` — ciclo de repouso (energia +0.10 e fadiga ×0.90
    por ciclo, além da recuperação normal do passo) e manutenção
    estrutural: sinapses sem transmitir há mais de 5 passos
    enfraquecem 10% por ciclo e são desativadas quando |peso| cai
    abaixo de 0.10.
  - `runtime/scheduler.c` — scheduler cooperativo, sem threads, um
    ciclo por vez. Cada ciclo executa as fases em prioridade:
    entrada (estímulos enfileirados, fila de 64) -> passo do cérebro
    -> manutenção do SNL -> repouso (se não houve entrada nem
    atividade). Equações em `MODELO.md §10`.
- **Etapa 5 — Tokenizador e vocabulário**:
  - `language/vocabulary.c` — palavras com ids em ordem de chegada,
    repetida retorna o id que já tinha, limite configurável
    (padrão 10000).
  - `language/tokenizer.c` — palavras inteiras, sem BPE: pontuação
    ASCII vira um token próprio, palavras normalizadas para
    minúsculas (inclui acentos latinos em UTF-8: "Olá" -> "olá"),
    codificar texto -> ids e decodificar ids -> texto (pontuação
    colada na palavra anterior, abertura colada na seguinte).
    Regras em `MODELO.md §11`.
- **CLI** (`main.c`): `abr --version` mostra "ABR 0.2.0";
  `abr demo-vivo` (estímulo nos ciclos 1–6 e depois descanso:
  energia volta a 1.00, fadiga cai, sinapse sem uso podada no ciclo
  19); `abr tokens "texto"` (codifica e decodifica). A `demo` da
  v0.1.0 continua igual.
- **Testes** (`tests/teste_unidade.c`): +93 checagens — **223 no
  total, 0 falhas** (SNL, scheduler, vocabulário e tokenizador).

### Arquivos

```text
abr/
├── core/life.c, core/life.h
├── runtime/scheduler.c, runtime/scheduler.h
├── language/tokenizer.c, language/tokenizer.h
├── language/vocabulary.c, language/vocabulary.h
├── main.c (demo-vivo, tokens, versão 0.2.0)
├── Makefile (novos fontes no build e nos testes)
├── MODELO.md (§10 SNL, §11 tokenização)
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.2.0`.
- `./abr demo-vivo`: roda, saída legível — 20 ciclos, 14 de repouso,
  energia n0 0.65 -> 1.00, fadiga 0.29 -> 0.03, sinapse n5->n2
  0.40 -> 0.0915 e podada no ciclo 19.
- `./abr tokens "Olá, mundo! Como você está?"`: 8 tokens, ids
  0–7, decodificado "olá, mundo! como você está?".
- `./abr demo`: continua igual (Hebb n0->n2 0.70 -> 0.78).
- `make test`: **223 ok, 0 falharam**.
- Correções durante a verificação: a decodificação colocava espaço
  depois de pontuação de abertura ("( sim)") — corrigido para colar
  na palavra seguinte ("(sim)"), com a regra documentada no
  MODELO.md §11.4; o contador de ciclos do SNL ficaria duplicado
  (manutenção + repouso) — a contagem ficou só no scheduler.

### Limites da v0.2.0

- Sem rede autorregressiva ainda: o tokenizador produz ids, mas
  nenhum modelo prevê o próximo token (etapa 6, v0.3.0).
- A busca no vocabulário é linear; com vocabulários grandes vai
  ficar lenta (índice rápido vem depois).
- A poda por desuso não reativa sinapses sozinha; reativação e
  neurogênese são da etapa 12.
- Sem persistência: vocabulário e rede vivem só na memória do
  processo (checkpoints vêm depois).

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

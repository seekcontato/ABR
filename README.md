# ABR — Artificial Brain Runtime

Cérebro artificial completo em C11, CPU, baixo consumo de memória,
feito para rodar no Termux/Android. Sem dependências externas — só stdlib.

O plano completo está em [PLANO.md](PLANO.md) (v0.5, 15 etapas).
O modelo matemático está em [MODELO.md](MODELO.md).
O histórico de versões está em [MELHORIAS-ABR.md](MELHORIAS-ABR.md).

## Versão atual: 0.2.0

Etapas 1–5 do plano: especificação, modelo matemático neural, Núcleo
Neural, Sistema Neural Vivo e tokenizador + vocabulário (base do Motor
de Linguagem). Sem rede autorregressiva, treinamento e memória
persistente ainda — isso vem nas próximas versões (ver "O que falta"
abaixo).

## O que o Núcleo Neural faz

- **Neurônio** (`core/neuron.c`): potencial interno, limiar de disparo,
  energia, fadiga, repouso (refratário), idade neural, histórico de
  atividade e especialização funcional.
- **Sinapse** (`core/synapse.c`): origem/destino, peso em [-1, 1],
  força, direção, histórico de uso, plasticidade Hebbiana (LTP/LTD) e
  estado da conexão (ativa/inativa).
- **Rede** (`core/neural_web.c`): neurônios organizados em regiões
  especializadas, conexões locais e entre regiões, propagação do sinal
  (um passo por sinapse).
- **Cérebro** (`core/brain.c`): um passo completo de simulação
  (`brain_step`) — propagar, ativar, aprender (Hebb) e regular a
  atividade (homeostase dos limiares).

## O que o Sistema Neural Vivo faz

- **Vida** (`core/life.c`): ciclos de repouso (recuperação extra de
  energia e fadiga) e manutenção estrutural — sinapses sem uso há mais
  de 5 passos enfraquecem 10% por ciclo e são desativadas (podadas)
  quando o peso cai abaixo de 0.10.
- **Scheduler** (`runtime/scheduler.c`): scheduler cooperativo, um
  ciclo por vez, sem threads. Cada ciclo executa as fases em ordem de
  prioridade: entrada (estímulos enfileirados) -> passo do cérebro ->
  manutenção do SNL -> repouso (se a rede ficou quieta e sem entrada).

## O que o tokenizador faz

- **Vocabulário** (`language/vocabulary.c`): palavras com ids em
  ordem de chegada (0, 1, 2, ...), palavra repetida retorna o id que
  já tinha, limite configurável de palavras (padrão 10000).
- **Tokenizador** (`language/tokenizer.c`): divide o texto em palavras
  e sinais de pontuação (cada sinal é um token), normaliza para
  minúsculas (inclui os acentos: "Olá" -> "olá"), codifica texto ->
  ids e decodifica ids -> texto ("olá, mundo!"). Palavras inteiras,
  sem BPE nesta versão.

## Compilar

```sh
make
```

Só precisa de um compilador C11 (`cc`/`gcc`/`clang`) e `make`.
Compila com `-std=c11 -Wall -Wextra`, 0 erros e 0 warnings.

## Rodar

```sh
./abr --version   # ABR 0.2.0
./abr demo        # demonstra o Núcleo Neural
./abr demo-vivo   # demonstra o Sistema Neural Vivo
./abr tokens "Olá, mundo!"  # codifica e decodifica um texto
./abr test        # lembra de usar `make test`
```

A demo cria uma rede pequena (entrada -> processamento -> saída),
injeta um estímulo e roda 12 passos imprimindo as ativações. O sinal
atravessa a rede até a saída (passo 10) e os pesos das sinapses usadas
aumentam por plasticidade Hebbiana.

A demo-vivo usa a mesma rede mais um neurônio de memória cuja sinapse
nunca é usada: estímulo nos ciclos 1–6 e depois a rede descansa.
Mostra a energia voltando a 1.00 e a fadiga caindo no repouso, e a
sinapse sem uso enfraquecendo 10% por ciclo até ser podada (ciclo 19).

## Testes

```sh
make test
```

Suíte em C sem framework externo (`tests/teste_unidade.c`), com
checagens contadas: neurônio (ativação/limiar/fadiga/energia),
sinapse (peso/plasticidade), rede (propagação/regiões), cérebro
(passo completo/Hebb/regulação), SNL (repouso/manutenção/poda),
scheduler (ordem das fases/fila) e tokenizador/vocabulário
(codificação/decodificação/limite). **223 checagens, 0 falhas.**

## No telefone (Termux)

```sh
pkg install clang make
cd ~/abr
make
./abr demo
./abr demo-vivo
./abr tokens "Olá, mundo!"
```

## Estrutura

```text
abr/
├── core/
│   ├── brain.c / brain.h       Núcleo Neural (brain_step)
│   ├── neuron.c / neuron.h     Neurônio
│   ├── synapse.c / synapse.h   Sinapse
│   ├── neural_web.c / neural_web.h  Rede e regiões
│   └── life.c / life.h         Sistema Neural Vivo (repouso/poda)
├── runtime/
│   └── scheduler.c / scheduler.h    Scheduler cooperativo
├── language/
│   ├── tokenizer.c / tokenizer.h    Tokenizador por palavras
│   └── vocabulary.c / vocabulary.h  Vocabulário
├── tests/
│   └── teste_unidade.c         Suíte de testes (223 checagens)
├── main.c                      CLI (--version, demo, demo-vivo, tokens)
├── Makefile
├── PLANO.md                    Especificação v0.5 (15 etapas)
├── MODELO.md                   Modelo matemático (equações)
├── MELHORIAS-ABR.md            Histórico de versões
└── README.md                   Este arquivo
```

## O que falta (próximas versões)

- **v0.3.0** (etapa 6): rede autorregressiva (previsão do próximo
  token sobre o vocabulário, usando o tokenizador da v0.2.0).
- Depois: treinamento, sistema de conhecimento, memória, motor
  cognitivo, ambiente mental, desenvolvimento neural, runtime e
  integração geral (etapas 7–15).

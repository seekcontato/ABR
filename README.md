# ABR — Artificial Brain Runtime

Cérebro artificial completo em C11, CPU, baixo consumo de memória,
feito para rodar no Termux/Android. Sem dependências externas — só stdlib.

O plano completo está em [PLANO.md](PLANO.md) (v0.5, 15 etapas).
O modelo matemático está em [MODELO.md](MODELO.md).
O histórico de versões está em [MELHORIAS-ABR.md](MELHORIAS-ABR.md).

## Versão atual: 0.1.0

Etapas 1–3 do plano: especificação, modelo matemático neural e Núcleo
Neural (neurônio, sinapse, rede e cérebro). Sem linguagem, sem
treinamento e sem memória persistente ainda — isso vem nas próximas
versões (ver "O que falta" abaixo).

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

## Compilar

```sh
make
```

Só precisa de um compilador C11 (`cc`/`gcc`/`clang`) e `make`.
Compila com `-std=c11 -Wall -Wextra`, 0 erros e 0 warnings.

## Rodar

```sh
./abr --version   # ABR 0.1.0
./abr demo        # demonstra o Núcleo Neural
./abr test        # lembra de usar `make test`
```

A demo cria uma rede pequena (entrada -> processamento -> saída),
injeta um estímulo e roda 12 passos imprimindo as ativações. O sinal
atravessa a rede até a saída (passo 10) e os pesos das sinapses usadas
aumentam por plasticidade Hebbiana.

## Testes

```sh
make test
```

Suíte em C sem framework externo (`tests/teste_unidade.c`), com
checagens contadas: neurônio (ativação/limiar/fadiga/energia),
sinapse (peso/plasticidade), rede (propagação/regiões) e cérebro
(passo completo/Hebb/regulação). **130 checagens, 0 falhas.**

## No telefone (Termux)

```sh
pkg install clang make
cd ~/abr
make
./abr demo
```

## Estrutura

```text
abr/
├── core/
│   ├── brain.c / brain.h       Núcleo Neural (brain_step)
│   ├── neuron.c / neuron.h     Neurônio
│   ├── synapse.c / synapse.h   Sinapse
│   └── neural_web.c / neural_web.h  Rede e regiões
├── tests/
│   └── teste_unidade.c         Suíte de testes (130 checagens)
├── main.c                      CLI (--version, demo)
├── Makefile
├── PLANO.md                    Especificação v0.5 (15 etapas)
├── MODELO.md                   Modelo matemático (equações)
├── MELHORIAS-ABR.md            Histórico de versões
└── README.md                   Este arquivo
```

## O que falta (próximas versões)

- **v0.2.0** (etapas 4–5): Sistema Neural Vivo (ciclos de atividade,
  energia/fadiga contínuos, scheduler) e tokenizador + vocabulário.
- Depois: rede autorregressiva, treinamento, sistema de conhecimento,
  memória, motor cognitivo, ambiente mental, desenvolvimento neural,
  runtime e integração geral (etapas 6–15).

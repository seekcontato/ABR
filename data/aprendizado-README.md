# Hipocampo que retreina + dashboard de emoções

Peças novas (2026-12-16, frente paralela — `main.c`, `Makefile`,
`mental/` e os testes existentes **não** foram editados):

- `cognition/aprendizado.c/.h` — funil de compreensão medida;
- `cognition/emocao_dashboard.c/.h` — as 29 emoções em 0–100%
  a partir do motor (`cognition/emocao.c` v9);
- `tests/teste_aprendizado.c` — prova standalone (41/41);
- `avaliacao/sondas-aprendizado.txt` — sondas da categoria
  `aprendizado` pro harness (fase 6 do desenho).

Desenho: `abr-modelos-pequenos.md`, seção "Hipocampo que
retreina: aprender com compreensão medida".

## O funil (aprendizado)

Conteúdo novo **não** entra direto no treino. Primeiro mede
compreensão com três medidas juntas (uma só engana):

1. **loss** do lote no modelo (callback `AprendizadoModelo.loss`;
   sem callback, proxy declarado a partir das desconhecidas —
   `loss_e_proxy=1`, nunca fingido como loss real);
2. **palavras desconhecidas + conceitos faltantes nomeados**
   (desconhecida longa ≥5 letras dobradas vira lacuna com o nome
   como apareceu no texto; dobra de acento/caixa igual ao
   tokenizador);
3. **prova de conclusão**: esconde a última palavra de cada
   frase (≥5 palavras) e tenta completar — bigramas do que já
   foi absorvido/semeado, ou callback `completar` do modelo.
   Sem base pra completar, a prova fica "não medida" (−1) e não
   reprova sozinha.

Veredito `entendeu` exige: **zero lacuna**, desconhecidas ≤25%,
conclusão ≥34% (quando medida) e loss ≤ teto (2.5, quando real).
O limiar pende pra pendência, como o desenho pede.

- **Entendeu** → absorve (vocabulário + bigramas + lote contado)
  e, com `aprendizado_receber_retreinando`, o lote treina em
  **cópia** com matriz medida antes/depois; regrediu além da
  tolerância → restaura a cópia, descarta o lote
  (`APREND_DESCARTADO_REGRESSAO`), checkpoint anterior continua.
- **Não entendeu** → **pendência** com lacuna nomeada, nenhum
  treino. `aprendizado_resposta_honesta` responde "li, mas ainda
  não entendi a parte de X; guardei pra concluir depois".
- **Sono**: `aprendizado_revisitar_pendencias` retesta tudo;
  conclui o que agora passa (ex.: conceito faltante registrado
  via `aprendizado_registrar_conceito`), mantém o resto com
  lacuna atualizada e visita contada.

### Adaptador real (rede de atenção)

`aprendizado_retreino_atencao` monta o retreino sobre uma
`AtencaoNet` já carregada (**cópia de trabalho** — nunca o
`conversa.bin` preservado direto): matriz = −loss num
texto-prova fixo, treino = `atn_treinar_fluxo` no lote em
caracteres, cópia = memcpy dos parâmetros, restauração devolve
os parâmetros e descarta o Adam do lote. `prova=NULL` = matriz
neutra (sem descarte); quem integra passa prova de verdade
(sondas/matriz do harness).

### Memória por pessoa, privacidade, gate certo/errado

Fatos e episódios vivem na **gaveta da pessoa**
(`aprendizado_registrar_fato/episodio`). Consulta só enxerga a
própria gaveta: fato que existe só na gaveta de outra pessoa
retorna igual a fato inexistente — **nem confirma nem nega**,
porque confirmar a existência já vazaria. Pendência também é
por pessoa e não se revela pra outra. O gate
(`aprendizado_gate`) julga certo/errado só contra a gaveta de
quem pergunta; sem base própria → `APREND_GATE_NAO_SEI`, mesmo
que a afirmação acerte um fato alheio.

## Dashboard das 29 emoções

`emocao_dashboard_atualizar` lê o `EmocaoEstado` do motor
(atual + histórico curto) e distribui as 29 porcentagens:
basal (calma 55, interesse 18, satisfação 14, tédio 8,
nostalgia 6, demais alcançáveis 2) + histórico recente pesado
por idade + intensidade da dominante como piso. Regras honestas:

- as 5 de **vocabulário** (adoração, desejo sexual, inveja,
  nojo, romance) ficam **sempre 0%**;
- a **dominante é a do motor** — nenhuma barra passa ela;
- **valência geral** ponderada pelas barras, tabela de valência
  idêntica à do motor;
- **histórico** em anel de 48 (dominante/intensidade/valência)
  pro gráfico; `emocao_dashboard_decair` volta pra calma basal
  sem conversa;
- eventos (elogio, correção, conversa triste, novidade, sono,
  pesadelo) entram como **sinais reais** via
  `emocao_registrar` — o mesmo caminho de um turno, não
  simulação solta como no protótipo `dashboard.html`;
- `emocao_dashboard_json` exporta tudo pro HTML/servidor.

Porcentagem é intensidade funcional do estado nomeado, não
sentimento humano medido.

## Prova (standalone, sem tocar nos checkpoints)

```
cc -std=c11 -Wall -Wextra -Werror -O2 -I. -o /tmp/teste_aprendizado \
  tests/teste_aprendizado.c cognition/aprendizado.c \
  cognition/emocao_dashboard.c cognition/emocao.c \
  network/atencao.c language/tokenizer.c \
  language/vocabulary.c -lm && /tmp/teste_aprendizado
```

Resultado medido (2026-12-16): **41/41**, build 0/0 com
`-Werror`; `conversa.bin`/`hipocampo.bin` com hash inalterado
antes/depois. Números da prova: conhecido compreensão 1.00,
conclusão 1/1; desconhecido lacuna única "mitocôndria"
(desconhecidas 17%), concluído no sono após registrar o
conceito; retreino ruim matriz 0.80→0.30 descartado e
restaurado em 0.80; adaptador de atenção real (rede minúscula
nascida no teste) loss da prova 4.859→4.757, absorvido;
elogio → dominante admiração 87.1% (motor 96%), pesadelo →
horror 84.8%.

## Limites honestos

- Compreensão aqui é **medida de superfície**: vocabulário,
  bigramas e loss. Texto repetitivo com palavras conhecidas
  passa; frase nova bem formada com palavra rara vira
  pendência. É o erro seguro, mas é erro.
- Conceito faltante = desconhecida longa: nome próprio novo e
  palavra rara comum também viram lacuna (pendência, não
  invenção).
- Estado em memória, sem persistência ainda; tetos declarados
  (vocabulário 4096, pendências 64, pessoas 32, fatos 64/pessoa,
  episódios 128/pessoa, texto 1024 bytes).
- Dashboard: distribuição é regra transparente sobre o motor,
  não uma segunda medição independente; se `emocao.c` mudar a
  tabela de valência, `emocao_dashboard.c` precisa acompanhar
  (o teste confere a dominante).

## Integração (próxima frente, decisão do Sergio)

1. `Makefile`: somar `cognition/aprendizado.c` e
   `cognition/emocao_dashboard.c` ao `SRC`/`TEST_SRC` e o teste
   standalone à suíte (não feito aqui por ser frente paralela).
2. Conversa/sono: conteúdo novo e palavra inventada aceita
   passam pelo funil; sono chama
   `aprendizado_revisitar_pendencias`; loss/conclusão reais via
   callbacks sobre a rede carregada (cópia), matriz = harness.
3. Persistência própria versionada (`aprendizado.bin`, magic +
   versão + checksum, como `emocao.bin`): vocabulário,
   conceitos, pendências e gavetas — checkpoint antigo intacto.
4. Servidor: endpoint JSON do dashboard
   (`emocao_dashboard_json`) pro `dashboard.html` trocar a
   simulação pelo estado real do motor.
5. Harness: categoria `aprendizado` com
   `avaliacao/sondas-aprendizado.txt` (conteúdo conhecido
   absorvido e respondido depois; conceito faltante vira
   pendência declarada; após aprender, resposta muda;
   privacidade entre pessoas).

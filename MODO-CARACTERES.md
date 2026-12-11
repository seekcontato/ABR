# Modo caracteres + conserto do vazio + gírias

Data: 2026-12-11. Trabalho **só local** (`~/workspace/abr-dev`), sem push,
sem tocar no modelo vivo (`conversa.bin`), sem tocar no Colab nem em
`abr-256/`/`abr-500k/`. Originais verificados intactos no fim:
`modelo_biblioteca.bin` md5 `ce737f7c41187cc1c91bb231bf1ee9f5`,
`conversa.bin` md5 `28d0eb7b1e859138f042983cddf6cac8`.

## 1. Modo caracteres — desenho

Motivo: o ABR é por palavras inteiras; palavra nunca vista ("kkk", "hhh")
tem probabilidade zero — o modelo nem consegue representá-la. O modo
caracteres gera letra por letra com o alfabeto EXATO pedido (62 caracteres):

`" \n.,!?;:-'"()0123456789abcdefghijklmnopqrstuvwxyzáàâãéêíóôõúüç"`

(1 espaço + `\n` + 11 sinais `.,!?;:-'"()` + 10 dígitos + 26 letras a-z +
13 acentuadas `áàâãéêíóôõúüç` = 62.)

- **Vocabulário fixo de 64 tokens**: `<bos>`=0, `<fim>`=1 + os 62 caracteres,
  na ordem do alfabeto. Não cresce: `vocab_add` recusa palavra nova quando
  o vocabulário está travado (`language/vocabulary.{h,c}`: campo `fixed`,
  `vocab_is_fixed()` / `vocab_set_fixed()`).
- **Tokenizador** (`language/tokenizer.{h,c}`): `TOKENIZER_CHAR_ALPHABET`,
  `TOKENIZER_CHAR_N`=62, `TOKENIZER_CHAR_VOCAB`=64;
  `tokenizer_encode_char()` quebra em caracteres UTF-8 individuais,
  maiúsculas → minúsculas (mesma regra do modo palavra), fora do alfabeto
  é DESCARTADO, `\n` e espaço são tokens; `tokenizer_decode_char()`
  concatena (sem inserir espaços); `tokenizer_vocab_init_char()` semeia
  os 64 e trava (idempotente).
- **Modo no arquivo**: `network/autoregressive.{h,c}` — campo `int char_mode`,
  `AR_FORMAT_VERSION` 2→3; `ar_save` escreve u32 modo após lr (v3); `ar_load`
  aceita v1/v2/v3 (v1/v2 = palavra; v3 lê o modo; modo 1 exige V=64; valida o
  vocabulário carregado contra o alfabeto e trava o vocab). Corrigido de
  passagem: o registro de hashes era lido só quando `version ==
  AR_FORMAT_VERSION` — após o bump, arquivos v2 perderiam os hashes; agora
  é `version >= 2`. Documentado em `MODELO.md §13.5b`.
- **Contexto/dim**: `AR_CHAR_CONTEXT`=16, `AR_CHAR_DIM`=64 (ver §3 — o
  ponto de partida 32/64 perdeu na medição). Defaults do modo palavra não
  mudam. O cabeçalho do modelo carrega os valores.
- **CLI** (`main.c`): flag `--char` / `--caracteres` em
  treinar/continuar/retomar/gerar/conversar; flag divergente do arquivo =
  erro (`erro_modo()`); `abr info` mostra o modo; `conversar` em caracteres
  mantém o raciocínio sempre visível e mostra "gerando letra por letra"
  com as palavras se formando (acumula caracteres, `print_passos_char`,
  ritmo 60 ms). Documentado no `README.md` e no `usage()`.
- **Integração**: `training/continuous.c` (`cont_encode_text` despacha por
  `net->char_mode`); `language/generation.{h,c}` (`gen_encode_prompt_char`,
  `gen_tem_conteudo`, `gen_cut_sentence` para antes de `"\n"`);
  `cognition/conversa.c` (`codificar_prompt_modo` /
  `decodificar_resposta_modo`, usados em `montar_prompt`,
  `montar_prompt_contexto`, `juntar_ids_texto` e na decodificação);
  `cognition/thinking.c` (`model_suggest`) e `mental/simulation.c`
  (`ment_phrase`) codificam/decodificam por modo. `gen_cut_sentence` /
  `gen_cut_sentence_skip` funcionam sem mudança no modo caracteres
  (marcadores "senhor:"/"abr:" nunca casam, pois `vocab_id("senhor")`=-1;
  corte em `.?!` funciona, pois são tokens de 1 char).

## 2. Números medidos — modo caracteres

Validação em diretório limpo (`/tmp/abr-char/`), receita pedida: treinar
`data/conversa-treino.txt` 100 épocas + retomar `treino-pack4/dialogos_v4.txt`
10 épocas. Modelo final `modelo_char16.bin`: **33.429 bytes**, 110 épocas,
1.965.810 tokens, perda final **2,3239**, vocab 64 fixo.
`abr info`: `modo: caracteres (vocabulario fixo de 64) | contexto: 16 |
dimensão: 64 | lr: 0.10`.

| treino | perda treinar 100 | perda retomar 10 |
|---|---|---|
| conversa-treino (24 s) + dialogos_v4 (9,5 s) | 2,0149 (K=16) | 2,3239 (K=16) |

## 3. Experimento K/dim (decide a validação, não o palpite)

`exp.sh` em `/tmp/abr-char/`: cada variante com `make clean && make`
(o Makefile não tem dependência de headers — o primeiro experimento saiu
idêntico ao baseline porque o `make` puro não reconstruiu após editar o
`.h`), treino do zero com a mesma receita, `gerar "oi" 60`:

| K | dim | perda 100 | perda retomar 10 | "oi" |
|---|---|---|---|---|
| 32 | 64 | 2,1961 | 2,4876 | `oi.` + pseudo-palavras |
| 48 | 64 | 2,2906 | 2,5711 | pior |
| 32 | 128 | 2,1960 | 2,4874 | idêntico ao 32/64 |
| **16** | **64** | **2,0149** | **2,3239** | melhor perda, ainda pseudo-palavras |
| 48 | 128 | 2,2903 | 2,5708 | pior |

Decisão: **padrão K=16, dim=64** (`AR_CHAR_CONTEXT` 16, com o comentário
da medição no header). dim=128 não mudou nada — capacidade não é o
gargalo; K maior piora (a média ponderada por recência dilui os caracteres
recentes). +20 épocas de retomar dialogos_v4 também não resolveram
(perda 2,4844 ≈ 2,4876): é parede de expressividade da arquitetura
log-linear, não de dados.

**Qualidade, com honestidade**: o modelo acerta a primeira palavra
(`gerar "oi"` → `oi.`) e depois degrada para pseudo-palavras
(`o, esho re preresso parse esnos` / `oto cos envore cosso e prenosso`).
No `conversar`, a resposta é cortada na primeira frase, então "oi" vira
`oito se presos eno preress.` (conf 0,26, aceita por segunda chance) e
"tchau" vira `oo mco vês ecesno tosso e preseno stos` (conf 0,27). A
mecânica está completa (vocab fixo, geração letra por letra, raciocínio
visível, palavras se formando na tela), mas o texto do modo caracteres
com esta receita ainda não soletra frases limpas. Próximo passo, se o
Sergio quiser: outra arquitetura (ex.: peso posicional aprendido ou um
pequeno MLP) ou mais dados de texto contínuo — fora do escopo aqui.

## 4. Prova do "kkk" no modo caracteres

Texto-teste `/tmp/abr-char/kkk.txt` (8 linhas, ex.: `kkk é risada.`),
`retomar modelo_char16.bin kkk.txt 10` → perda **1,1162**, 1.967.250 tokens:

```
$ abr gerar "kkk é" 40 modelo_kkk.bin
kkk é risada.
kkk, enhrora.
kkk, que eno sars

$ abr gerar "kkk" 40 modelo_kkk.bin
kkk é risada.
kkk, enhrora.
kkk, que eno sa
```

O modelo **GERA "kkk"** — palavra impossível no modo palavra — e reproduz
`kkk é risada.` exato (a frase treinada). Depois degrada para
pseudo-palavras, como no resto do modo caracteres.

`conversar` com o modelo kkk (cópia fresca, `/tmp/abr-char-kkk/`):

```
você › kkk
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.57 · nota 0.90] kkk, é risasado.
ABR › kkk, é risasado.
você › sim kkk
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.47 · nota 0.90] kk, é corisasa.
ABR › kk, é corisasa.
```

## 5. Conserto da geração vazia (modo palavra E caracteres)

### A falha, reproduzida exata (ANTES)

Cópia de `modelo_biblioteca.bin` em `/tmp/abr-vazio/` + cópias de
`memoria.txt` e `data/conceitos.txt`, entradas
`oi / sim kkk /?? / hhh / oi / oi / oi / /sair`, binário da época. Saída
idêntica ao log do Sergio (`/tmp/abr-vazio/saida.txt`):

```
você › oi
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.91 · nota 0.90] oi, senhor, tudo bem?
você › sim kkk
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.83 · nota 0.90] oi, senhor.
você › ??
ABR › Não sei o que é '??', Senhor.
você › hhh
ABR › Não sei o que é 'hhh', Senhor.
você › oi
  │ ✗ hipótese 1 [modelo · nível 0 · confiança 1.00 · nota 0.60] ?
  │   rejeitada: vazia
ABR › não sei responder isso, Senhor.
```

### O que mudou (`cognition/conversa.c`, `language/generation.{h,c}`)

1. **Retry no vazio**: a condição da segunda tentativa com temperatura
   1,3 foi estendida para `n_gerados <= 0 || n_cortados == 0 ||
   !gen_tem_conteudo(...)` — na primeira tentativa e após a retentativa.
   **No máximo 1 retentativa, sem loop**; se a retentativa também vier
   vazia, cai no "não sei" honesto. `gen_tem_conteudo()` (nova): 1 se há
   token cuja palavra tem letra/dígito (mesma regra do `has_word`).
2. **Pulo do `"\n"` inicial** (`gen_cut_sentence_skip`): no modo
   caracteres o modelo gera `"\n"` depois da fala completa ("oi." →
   `"\n"` → próxima fala) e o corte voltava 0. Agora o skip pula `"\n"`s
   iniciais como já fazia com marcadores de turno. Sem isto, o `conversar`
   em caracteres caía no fallback para "oi" mesmo com a resposta inteira
   logo depois. No modo palavra não há token `"\n"`, nada muda lá.
3. **Primeiro token com conteúdo na retentativa**
   (`gen_generate_top3_temp_knowledge_retry`, nova): a primeira versão do
   conserto (só temp 1,3) **não resolveu o caso real** — a validação
   mostrou o 2º "oi" ainda caindo no fallback. A bissecção isolou o
   gatilho: o treino autônomo do turno "??" (a recusa treina só a fala,
   regra b5bdb09d) saturou `P("?" | "oi.") = 1,00` — medido com
   `gerar "oi." -v` no estado exato antes do 2º "oi"
   (`1. '?' (1.00) · , 0.00 · . 0.00`). Temperatura nenhuma escapa de
   prob 1,00: o sorteio entre os top-3 devolve "?" sempre. A variante
   retry zera pontuação pura e `<fim>` no primeiro passo, então o
   primeiro token tem conteúdo; os passos seguintes são normais. A
   tentativa gulosa continua sendo o modelo como é — só a retentativa
   usa a guarda.

### DEPOIS (mesma sequência, cópia fresca, binário novo — `/tmp/abr-vazio3/saida.txt`)

```
você › oi
ABR › oi, senhor, tudo bem?
você › sim kkk
ABR › oi, senhor.
você › ??
ABR › Não sei o que é '??', Senhor.
você › hhh
ABR › Não sei o que é 'hhh', Senhor.
você › oi
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.52 · nota 0.90] oi?
ABR › oi?
você › oi
ABR › , senhor.
você › oi
ABR › oi?
```

O 2º "oi" agora **responde ("oi?", conf 0,52, aceita)** em vez do fallback.
Os passos da retentativa: `1. 'oi' (0.05) · tudo 0.00 · foi 0.00` /
`2. '?' (0.99)` — o primeiro token é "oi" (o maior conteúdo após banir o
"?" de prob 1,00). A resposta "oi?" é estranha (o "?" ficou grudado depois
do treino de "??"), mas é uma resposta gerada e aceita — o "não sei" honesto
fica reservado para quando nem a retentativa rende nada. Detalhe: o 3º
"oi" também dá "oi?" (conf 0,97) — o treino autônomo da resposta "oi?"
reforçou o atrator; é a deriva conhecida do treino autônomo, não do conserto.

## 6. Arquivo de treino de gírias

`treino-pack4/girias.txt`: **83 linhas, 1.618 bytes**, linhas curtas (2–5
palavras, maioria) e VARIADAS, voz "Senhor"; kkk em 9 linhas, rsrs/hhh em 9,
blz/vlw/tmj em 14. Nada de moldes repetitivos (lição do dataset_conversa
veneno).

### Validação — SÓ EM CÓPIA (nunca no vivo, nunca no original)

Cópia de `modelo_biblioteca.bin` em `/tmp/abr-girias/`, retomar 5 épocas:

- Antes: vocab **59.827**, 885 épocas, 10.451.400 tokens.
- Depois: vocab **59.843 (+16 palavras novas)**, 890 épocas,
  10.453.635 tokens, perda **2,0222**. `modelo salvo em 'modelo.bin'`.
- "rsrs" e "tmj" entraram no vocabulário (`strings -n 3`).
- **Correção de uma suposição**: "kkk" e "hhh" **já estavam** no
  vocabulário original (também `blz`, `vlw`) — herança da linhagem viva:
  as conversas do Sergio treinaram essas palavras no modelo. O que o
  `girias.txt` acrescenta de novo são "rsrs", "tmj" e outras 14 palavras.
  Estar no vocabulário ≠ saber responder: antes do retomar, "kkk"
  sozinho caía em "Não sei o que é 'kkk', Senhor." (sem conceito).

Conversa na cópia treinada (5 épocas):

```
você › kkk
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.61 · nota 0.90] kkk, kkk.
ABR › kkk, kkk.
você › sim kkk
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.79 · nota 0.90] , kkk.
ABR › , kkk.
você › oi
  │ ✓ hipótese 1 [modelo · nível 0 · confiança 0.65 · nota 0.90] , kkk.
ABR › , kkk.
```

(a) ✓ "kkk" no vocabulário (já estava; "rsrs"/"tmj" entraram).
(b) ✓ "kkk"/"sim kkk" respondem com kkk, sem cair no "não sei".
(c) ⚠️ **parcial**: "oi" não cai no fallback, mas a resposta degradou
para ", kkk." — 5 épocas num arquivo todo de kkk puxaram a saudação para
o atrator kkk.

Dose menor, medida em cópia fresca (`/tmp/abr-girias2/`, 2 épocas, perda
5,9380): o kkk **não** fixa ("kkk" → "muito, bom trabalho.", sem kkk na
resposta) e o "oi" também sai perturbado (", muito bom, trabalho.").
Nem 2 nem 5 épocas são limpas sozinhas.

### Ritual de reequilíbrio — NÃO MEDIDO aqui

A combinação girias (5 épocas) + `retomar dialogos_v4 10` (o remédio
conhecido do modelo vivo) **não foi medida**: o retomar no modelo dim 96
leva ~80 min nesta VM (dialogos_v4 tem ~11k tokens/época × 10 = ~110k
tokens, a ~43 ms/token pela camada de saída 59k×96) e foi interrompido
aos ~21 min, antes do primeiro salvamento — a cópia ficou intacta no
estado pós-gírias. Antes de recomendar a dose, vale rodar essa combinação
numa sessão longa (ou no Colab, onde a GPU faz o mesmo em minutos) e
conferir "oi" + "kkk" depois.

## 7. Testes

`make test`: **1766 ok, 0 falharam** (era 1608 antes do modo caracteres).
Novos testes em `tests/teste_unidade.c`: `teste_modo_caracteres()`
(alfabeto 62, ids 2..63 em ordem, vocab fixo 64 travado/idempotente,
round-trip, maiúsculas→minúsculas, descarte fora do alfabeto, `\n`/espaço
como tokens, `gen_tem_conteudo`, treino/salvar/carregar char com previsões
idênticas, geração só com ids 0..63); pulo de `"\n"` inicial no
`gen_cut_sentence_skip`; retentativa com primeiro token de conteúdo (rede
pequena treinada até saturar "?" depois de "oi": gulosa devolve "?",
retry devolve conteúdo, determinística com a mesma semente).
`make clean && make` sem warnings após editar `.h` (Makefile sem
dependência de headers).

## 8. Arquivos alterados (16 meus; 2 pré-existentes, não tocados)

Meus: `language/vocabulary.{h,c}`, `language/tokenizer.{h,c}`,
`network/autoregressive.{h,c}`, `training/continuous.c`,
`language/generation.{h,c}`, `cognition/conversa.c`,
`cognition/thinking.c`, `mental/simulation.c`, `main.c`,
`tests/teste_unidade.c`, `MODELO.md`, `README.md`,
`treino-pack4/girias.txt` (novo), este arquivo (novo).
Pré-existentes (conserto b5bdb09d, não tocados por mim):
`training/autonomo.{h,c}`.

## 9. Pendências

- **Maiúsculas perdidas**: o alfabeto dado não tem maiúsculas — o modelo
  de caracteres escreve tudo minúsculo ("senhor" em vez de "Senhor").
- **Qualidade do texto em caracteres**: pseudo-palavras após a primeira
  palavra com esta receita/arquitetura (§3). O "kkk" funciona; frases
  limpas pedem outra arquitetura ou mais texto contínuo.
- **"oi?" grudado**: depois do treino autônomo de "??", o "oi" do modelo
  de biblioteca vira "oi?" — deriva do treino autônomo, remédio é o
  ritual `retomar dialogos_v4` (ver §6).
- **Dose de gírias**: nenhuma dose isolada ficou limpa (5 épocas fixa o
  kkk mas puxa o "oi" para ", kkk."; 2 épocas não fixam o kkk). O
  reequilíbrio com `retomar dialogos_v4 10` depois da dose não foi medido
  aqui (ver §6 — ~80 min no dim 96 nesta VM); é o próximo passo antes de
  recomendar a dose para o modelo vivo.

---

## O modelo dentro do cérebro

O passo seguinte está em `CEREBRO-GERACAO.md`: o modelo de
caracteres mora inteiro dentro do núcleo (64 caracteres, 4.160
sinapses na Ativação) e a geração nasce da ativação, sem consultar
a tabela (`abr gerar --char --cerebro`, `abr conversar --char
--cerebro`). Veredito medido: o cérebro ainda não gera melhor que
a tabela — o modo temporal acerta 81% do top-1 por passo, mas o
erro se acumula no rollout e a prova do "kkk é risada." falha
(`kkk é rasa.`).

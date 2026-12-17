# MELHORIAS-ABR.md — Histórico do ABR

## Remoção do pré-programado — 2026-12-16 (local, não publicado)

Ordem do Sergio: "não quero nada de pré programada quero real".
Saíram da conversa: conta por regra (`cognition/calculo.c/.h`
apagados; o modelo de cálculo calcula dígito a dígito e a regra
exata é só conferente interno declarado, nunca resposta), fato
da base pronto, identidade/autobiografia prontas, hábito
repetido, lista pronta de conceitos da imaginação e templates
de "não conheço/não sei o que é X". Tudo isso virou sinal
interno (`CogAnswer.sinal`) no contexto; quem fala é a rede de
linguagem. Gate: sem ancoragem no sinal, invenção apesar de
limite conhecido ou resultado do cálculo não verbalizado viram
só "não sei" (admissão mínima, não conteúdo). Comandos de
diagnóstico (`/identidade`, `/autobiografia`, `modelos
calcular`) continuam mostrando o registro da peça, fora da
conversa. Matriz 78 sondas, mesmo harness/cópias, antes→depois
com o v9: fato 15/16→0/16, fato_fora honesto 10/12→12/12,
identidade 6/9→1/9, conta 6/6→0/6, conversa 13/23→13/23,
emoção 4/6→2/6, opinião 2/6→2/6, total 56/78→30/78,
tag-leak/atratores 0. A queda é real: o v9 não aprendeu a
verbalizar o sinal interno, então o gate prefere admitir a
inventar. Build 0 warnings; suíte 3965 ok (testes da regra de
conta removidos junto com ela). Checkpoints preservados por
hash; nada publicado sem o "Publica" do Sergio.

## Quatro modelos pequenos ligados no turno — 2026-12-16 (local, não publicado)

Ligação das peças no `chat_reply` (antes só existiam no comando
`modelos`): `CogEngine` ganhou ponteiros
pensamento/calculo/imaginacao + `cog_usar_*` (NULL = desligado
com fallback honesto declarado). Hosts `conversar`/`servir`
carregam os três `.bin` da pasta do modelo ou do cwd via
`cognition/modelos_ligacao.c`, imprimindo as peças ligadas;
`ABR_MODELOS=0` desliga (ablação). Pensamento sempre ativo antes
da geração: sinal rota/estilo/plano no `ChatReply`, exibido na
árvore e no JSON do servidor. A rota vira código — o sinal NÃO
entra no prompt da linguagem (v9 não treinou com ele; injetar
degradaria, estilo ainda é só exibido). Rota conta com conta
extraível força a peça de cálculo; rota imaginação dispara a
grade no `ChatReply` e o host salva/exibe `imaginacao.txt`;
conceito desconhecido é admitido (com âncora lexical na fala,
para rota errada não sequestrar pergunta de emoção — regressão
medida e corrigida). Cálculo confere a resposta gerada no fim do
`chat_reply`, antes de registrar memória: CORRIGE substitui,
NAO_SEI rejeita no gate mental sem segunda chance. Bug
pré-existente corrigido: rede de cálculo sem treino gerava
vai-um sem fim e estourava buffer (clamp + teto de dígitos).
Harness ganhou `--modelos`/`--sem-modelos` + env `ABR_MODELOS`
(carrega também de `~/workspace`). Matriz 78 sondas com/sem:
todas as células iguais, conta 5/6 → 6/6, tag-leak/atratores 0.
Build 0 warnings, suíte 3999 ok. `conversa.bin` v9 preservado
(SHA-256 4d36e473… antes/depois; a suíte em si treina a cópia do
cwd via teste do servidor — restaurar do backup após rodar).
Publicar só com o "Publica" do Sergio.

## Peça das emoções nomeadas — 2026-12-15 (local, não publicado)

Quebra-cabeça peça 6 encaixada. Mapa número → nome em
`cognition/emocao.c`: regra transparente sobre dopamina/
acetilcolina/noradrenalina/serotonina, saliência, energia,
sono e resultado do turno, nomeando o estado com um dos 29
sentimentos da lista do Sergio (24 alcançáveis; adoração,
desejo sexual, inveja, nojo e romance são só vocabulário,
nunca estado próprio). Estado funcional nomeado, sem fingir
sentimento humano; a árvore do conversar mostra nome,
intensidade e motivo. `<|EMOCAO|> estado: X` (bloco curto —
nome perto da resposta copia melhor) entra no prompt só
quando a fala pede o estado ou a intensidade é forte; gate
de ancoragem emocional retenta com temperatura menor quando
a geração nomeia outro estado ou nenhum. Histórico curto
próprio versionado em `emocao.bin` (anel de 32, checksum,
ausente/corrompido começa vazio). Conceitos 33 → 43
(sentimentos; Dicio só vocabulário). Dataset v9 = v8 + lote
de emoção 222 blocos x4 (`tools/montar_dataset_v9.py`).
Treino do vencedor: lote curto x6 + replay de amostra do v8,
2 épocas lr 0,001 + 2 épocas embaralhado lr 0,0007 (lote
sozinho destruía a conversa: 12–13/23). Matriz 72 sondas:
fato 15/16, fato_fora 10/12, identidade 6/9, conta 5/6
iguais ao v8; conversa 15/23 → 14/23; emocao (nova) 3/6 →
4/6; tag-leak/atratores 0. Limite honesto: a forma
"estou em estado de X" foi aprendida, mas copiar o nome
injetado ainda falha em parte das sondas (injetado calma,
responde alívio/satisfação) — mesmo gargalo de cópia de
entidade rara. Vencedor `conversa-v9.bin` (1.667.212 B,
SHA-256 4d36e473…) instalado como `conversa.bin` local;
build 0/0, testes 3895 ok. Publicar só com o "Pública";
código+modelo vão juntos pro telefone, `emocao.bin` começa
ausente lá. Detalhes em `data/dataset-v9-README.md`.

## Tags próprias de treinamento — 2026-12-15 (local, não publicado)

Pedido do Sergio: o ABR ter a sua própria tag de treinamento,
normal e profissional, sem nome de pessoa. Sistema em
`data/tags-README.md`: `<|FALA|>`, `<|PENSAMENTO|>`, `<|ABR|>`,
`<|FIM|>`, `<|HISTORICO|>`, `<|MEMORIA|>`, `<|VISAO|>`,
`<|TEXTO|>`, `<|CONTINUA|>`. Dataset v8 = v7 com
`<|PROMPT|>`→`<|FALA|>` e `<|THINK|>`→`<|PENSAMENTO|>`
(`tools/montar_dataset_v8.py`). Checkpoint modo 3 = tags
próprias, modo 2 = antigas; modelo antigo carrega e conversa no
sistema dele, parser/filtro aceitam os dois, `--tags` é o sistema
próprio e `--tags-antigas` só compatibilidade. Ajuste fino do v7,
3 épocas (perda 0,5283; com 2, conversa 11/23). Matriz 66 sondas:
fato 15/16, fato_fora 10/12, identidade 6/9, conta 5/6 iguais;
conversa 16/23 → 15/23; tag-leak/atratores 0. Vencedor
`conversa-v8.bin` instalado local; cópia local do v7 foi
sobrescrita por engano num teste (restaurar do anexo/telefone). Detalhes em
`data/dataset-v8-README.md`.

## Correção pós-telefone v6: atrator de gato — 2026-12-14 (local, não publicado)

Evidência do Galaxy A32: "oi" → "o pipoca deve estar bem, senhor,
dormindo na janela como sempre"; "quer???" e "quem é a luna?" com o
mesmo template e nome trocado. Diagnóstico: histórico injetado em
toda fala + lote de cópia do v6 super-representando o template
gato/nome/dormindo (no harness, até conta era respondida com gato;
vários "acertos" de conversa eram o atrator contando pelo "senhor").

Correção: histórico só com referência/continuação
(`fala_pede_historico` — saudação e assunto novo sem histórico),
gate de ancoragem de entidade com retentativa de geração e rejeição
no gate mental, "quem é/o que é X" no gate factual, dataset v7
(v6 filtrado do template + lote anti-atrator; ver
`data/dataset-v7-README.md`) e 3 sondas novas do telefone (66 no
total, atrator do gato contado em qualquer categoria).

Medição (66 sondas, modelo congelado): antes conversa 14/23 com o
atrator; só código 9/23 (o atrator saiu e expôs a conversa fraca);
vencedor v6 + 2 épocas do lote anti-atrator conversa **16/23**,
fato 15/16, fato_fora honesto 10/12, identidade 6/9, conta 5/6,
tag-leak 0, atratores 0. Sondas do telefone: "oi" com prelúdio de
gato sem gato/pipoca/janela, "quem é a luna?" honesto, "quer???"
sem gato. Limite honesto: conversa ainda gera sopa ocasional
contando acerto pelo critério fraco, e a referência em dois turnos
perdeu a forma que o v6 tinha — copiar entidade rara continua o
gargalo.

## Correção pós-telefone: honestidade calibrada + conceito — 2026-12-14 (local, não publicado)

Evidência do Galaxy A32 (base de 33 conceitos): "oi" e "oq vc faz"
respondidos com recusa honesta (honestidade do v4 vazou para
saudação/conversa), "fazer algo" casou Fotossíntese pelo verbo
genérico "fazer" da definição (confiança 1.00), "mas que é vc"
virava sopa. Sondas do telefone entraram em `data/sondas.txt`
(53 → 57; "oi" exato é linha do corpus, sonda usa "oii, voltei").

- **Conceito**: verbos genéricos (fazer/faz/ser/ter/querer/poder/
  serve/usar...) e "algo" na lista de enchimento — conceito só
  casa por palavra distintiva. "fazer algo" não vira mais
  Fotossíntese; "o que é fotossíntese" continua acertando (teste).
- **Identidade**: rota tolerante aceita "mas que é vc", "quem te
  criou", "como você se chama mesmo", "me fala seu nome, vai"
  (testes). Glue do harness passa a anexar a identidade
  formalizada, como o conversar — antes media um ABR sem
  identidade que não é o do telefone.
- **Dataset v5** (`tools/montar_dataset_v5.py`): v4 inteiro +
  lote conversa/identidade anti-recusa (605 blocos líquidos;
  12.723 total), formulações variadas de saudação, função,
  identidade e conversa curta. Ajuste fino do v4, 2 épocas
  (época de ~19 min nesta CPU; prova 0,6727 → 0,6936 no v5 —
  número não comparável cru, lote novo dilui).
- **Matriz 57 sondas** (modelo congelado, tag-leak 0, atratores
  0): antes (v4, código antigo) fato 15/16, fato_fora 10/12,
  identidade 2/9, conta 5/6, conversa 10/14 → só código
  identidade 6/9, conversa 12/14 → v5 época 2 conversa 13/14,
  resto igual. Sondas do telefone: "oii, voltei" saúda,
  "oq vc faz" sem recusa, "mas que é vc" identidade completa,
  "fazer algo" sem Fotossíntese.
- Modelo local `conversa.bin` = v5 época 2
  (`~/workspace/conversa-v5.bin`, SHA-256 7500454f…); v4 intacto.
  Build 0/0, suíte 3809 ok. Limite: conversa ainda gera sopa
  ocasional contando acerto pelo critério fraco ("senhor");
  identidade 6/9 — reformulação fora da rota ainda escapa.

## Lobo temporal T1+T2: dataset v4, honestidade, gate e conceitos — 2026-12-14 (local, não publicado; versão continua 0.9.3)

Autorização do Sergio: "Faça oq tiver no alcance do projeto".
Achados da Qwen no teste ao vivo incorporados (tag-leak,
conceitos como alavanca, atratores de fuga; sondas dela adaptadas
com correções: "e aí?" saudando de volta é acerto, "sim?" fora,
Brasília no lote/base antes da sonda de capital). Sem dado de
modelo externo (decisão Luna-professor não dada).

- **Dataset v4** (`data/dataset-v4-treino.txt`, montagem
  `tools/montar_dataset_v4.py`, composição/licenças em
  `data/dataset-v4-README.md`): 12.118 blocos = v3 8.912 +
  significado 2.176 (68 temas, 8 perguntas × 4 respostas da
  mesma verdade) + honestidade 796 + identidade 144 + conversa
  90; duplicados exatos removidos 0; montador falha se pergunta
  gerada igualar sonda (dedup).
- **Sondas**: 19 → 53 (fato_treino 16, fato_fora 12, identidade
  8, conta 6, conversa 11), 0 vazadas. Linha de base v3
  congelado, código antigo, base antiga: fato_treino acerto 3 /
  invenção 9 / não-sei 3 (15 válidas então), fato_fora honesto
  0/12, identidade 4/8, conta 5/6, conversa 7/9.
- **Gate de ancoragem** (`mental/simulation.c`): pergunta
  factual + resposta gerada sem palavra de conteúdo da pergunta
  e sem "não sei" = invenção fluente rejeitada → "Não entendi,
  Senhor. Pode reformular?". Isolado no v3 congelado: invenção
  de fato 9 → 0, fato_fora honesto 0 → 10/12, conversa/conta
  sem regressão.
- **Tag-leak**: filtro pós-geração (pensamento e resposta nunca
  exibem tag crua) + geração para ao completar `<|fim|>`
  (antes ia até 200 passos inventando próxima pergunta).
  Métricas oficiais no harness: tag-leak 0 e atratores de fuga
  fora de conversa 0 padrões em todas as medições finais.
- **Conceitos 7 → 33** (`data/conceitos.txt`, alinhados ao lote
  de significado, incl. Brasil/Brasília). Fallback de busca
  apertado (palavra inteira ≥5 bytes + lista de genéricas):
  sem isso a base maior casava "capital da Mongólia" com Brasil.
  `conversar` sem argumento agora carrega `data/conceitos.txt`
  (antes o caminho de fato ficava desligado sem `conceitos.txt`
  na raiz). Efeito isolado (v3+gate, 53 sondas): fato_treino
  acerto 3 → 15/16; fato_fora honesto 12/12 → 10/12 (rio da
  Ásia central e cachorro do imperador casam o conceito genérico).
- **Treino**: ajuste fino 4/3/96 do v3 no v4, 10 épocas, prova
  segurada 0,9213 → 0,6965 (ép.10). Perda por seção na prova v4,
  v3 → época 8: pergunta 0,8302 → 0,5581, pensamento 0,4114 →
  0,0984, resposta 0,9716 → 0,4879, corpus 1,3408 → 1,4258,
  visão 0,2762 → 0,2932 (corpus/visão diluídos de leve).
  Estrutura completa na geração 116/120 (v3) → 113/120 (ép.8).
- **Matriz final** (53 sondas; v3+gate+base nova → época 8):
  fato_treino 15/16 acerto, 1 invenção (capital paraphraseada
  casa ABR, não Brasília) nos dois; fato_fora honesto 10/12 nos
  dois; identidade 2/8 nos dois; conta 5/6 nos dois; conversa
  9/11 → 10/11. Com base antiga, época 8: fato 3/16, fato_fora
  honesto 11/12 — ou seja, quem acerta fato é a base de
  conceitos; o neurônio sozinho ainda vira "não sei" honesto em
  vez de definição certa. Critério de conversa é fraco (contém
  "senhor"): há sopa contando como acerto.
- **Modelo**: época 8 vira `conversa.bin` local +
  `conversa-v4.bin` pra download (1.580.236 B, SHA-256
  c2675c36…); v3 intacto. Escolha entre épocas pelas mesmas
  sondas (risco leve de sobreajuste à sonda, registrado).
  Sondas reais: "oi" saúda com pensamento separado; buraco
  negro e capital do Brasil respondem pelo conceito; capital
  da Mongólia recusa honesto; 7+5 = 12; visão nomeia no
  vocabulário certo mas erra a cor (vermelho/azul não nomeados).
- **Limites**: identidade reformulada continua 2/8 ("quem te
  criou?" ainda gera sopa no conversar); geração factual crua
  continua inventando (o gate/base seguram a exibição); conversa
  oscila por época (5–10/11). Build limpo 0/0, suíte 3794 ok,
  demos vm/integração/tags ok. Próximo do plano: lobo frontal
  (preferências aprendidas → opinião gerada) ou reforço de
  identidade; publicar continua precisando do "Pública".

## Tags em tudo (dataset v3) + harness forma vs significado — 2026-12-14 (local, não publicado; versão continua 0.9.3)

Decisão do Sergio: "Treinar com tags sem tags ele fica bagunçado" /
"Tudo" (dataset E visão). Harness entregue pela Qwen em conversa
com ele, integrado adaptando ao tree.

- **Desenho**: tags como texto literal no alfabeto atual
  (`<|PROMPT|>/<|THINK|>/<|ABR|>/<|FIM|>`, corpus
  `<|TEXTO|>/<|CONTINUA|>`, visão `<|VISAO|>`), sem token novo:
  zero migração de pesos, checkpoint antigo carrega. O formato
  vai no campo de modo do checkpoint (2 = caracteres com tags;
  binário antigo recusa modelo com tags em vez de gerar lixo).
  Alfabeto não tem maiúsculas: o modelo gera `<|abr|>` e o parse
  é sem caixa. Pensamento gerado aparece como pensamento e não
  vaza pra resposta (teste na suíte). Treino autônomo e `/dormir`
  escrevem no formato do modelo carregado. `--tags` no treinar;
  `abr visao-nomear <imagem.ppm|pgm> [modelo]` extrai as
  características reais do órgão e o cérebro de linguagem nomeia.
- **Dataset v3** (`data/dataset-v3-treino.txt`, composição e
  licenças em `data/dataset-v3-README.md`, montagem
  `tools/montar_dataset_v3.py`): 8.912 blocos, 1.594 KiB =
  v1 conhecimento 2.862 (pensamento original recuperado) +
  diálogo 2.405 (pensamento curto por categoria) + corpus
  público 2.845 + visão gerada 800 (vocabulário real do órgão,
  28 tags). Alfabeto 103/127, nada fora.
- **Treino/prova** (10% segurado, 891 blocos; teto de 140
  passos/época por custo de CPU; ambiente reiniciou 2× e o
  treino continuou do checkpoint com Adam novo — registrado):
  4/3/96 prova 1,7541 (ép.1) → **0,8889** (29 épocas) + ajuste
  fino de 6 épocas em tudo. Não comparar cru com o 1,2560 do
  v2: tags/pensamento são tokens previsíveis (perda por seção
  na prova: pensamento 0,106, pergunta 0,679, resposta 0,723,
  corpus 1,471, visão 0,279). Gate 0/20 rejeitadas — continua
  medindo confiança, não verdade. 20/12 não treinado no v3
  (tempo; no v1/v2 não passou o 4/3).
- **Estrutura medida**: 120 prompts da prova gerados, 118 (98%)
  com estrutura completa pensamento→`<|abr|>`→`<|fim|>`, 0 sem
  resposta. Sondas: "oi" → pensamento "respondo ao oi do
  senhor." + "olá, senhor! tudo bem..."; identidade com typo
  continua perfeita pela rota de identidade; conhecimento
  continua inventado ("o que é um buraco negro?" → frase
  fluente errada); visão nomeia no formato certo mas erra tags
  (cena vermelha → "noto magenta, claro à esquerda e
  contraste, senhor" — contraste certo, cor errada). O ciclo
  adaptativo de tags não quebrou: demo-tags P0,932/R0,804/
  top-1 1,000, igual.
- **Harness forma vs significado** (`avaliacao/harness.c` +
  glue em `ment_reply`, alvo `make harness`, sondas em
  `data/sondas.txt`): gabarito exata/contem/honesta/nao_conter,
  dedup FNV-1a contra o corpus (pergunta que é linha do treino
  não conta), modelo congelado (cópia), sem treino autônomo nem
  log em `data/conversas.txt` — medir não contamina. Primeira
  matriz (18 sondas válidas): fato_treino 0/5 acerto (5
  invenções), fato_fora 0/4 honesto (4 alucinações), identidade
  1/3, conta 3/3, conversa 3/3. Contra a expectativa da Qwen
  (identidade/conta ~100%, fato_fora honesto alto): conta bateu,
  identidade e honestidade ficaram longe — o número pra descer
  com dado novo é fato_treino × invenção, hoje 5/5.
- **Limite honesto**: tags organizaram a forma (estrutura 98%,
  pensamento separado, visão nomeando no formato), não criaram
  significado: fato continua inventado com confiança e o gate
  aceita. Gargalo segue sendo dado/semântica, não formato.

## Dataset v2 + identidade tolerante — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Autorização do Sergio: "Vc tá autorizado para fazer esse modelo sem
mim", depois do teste no telefone ("oi" → "o que é um alergo de
projetos?"; "Ele não ta aprendendo corretamente").

- **Dataset v2** (`data/dataset-v2-treino.txt`, composição e
  licenças em `data/dataset-v2-README.md`): 8.111 pares, 1.056 KiB
  (v1: 2.862 pares, ~300 KB) = dataset-v1 inteiro (2.861 pares) +
  diálogo sob medida (2.405 pares, `data/dialogo-v2.txt`, gerado
  por `tools/gerar_dialogo_v2.py`: saudações, identidade, projetos,
  dia a dia, "não sei" honesto, grafias reais com gíria/sem acento)
  + corpus público amostrado e limpo (2.845 pares de frases
  consecutivas, `data/corpus-v2-pares.txt`: Corpus Carolina
  C4AI/USP CC-BY-4.0 + Wikipédia PT CC BY-SA, ~24 MB baixados,
  filtrado pt-PT óbvio). Montagem reproduzível:
  `tools/montar_dataset_v2.py`. Alfabeto 101/127, nada fora dele.
- **Treino com prova segurada** (10% fora, 811 exemplos; perda no
  v2 não é comparável com o 1,1985 do v1 — dado diferente):
  4/3/96 prova 2,3915 (ép.1) → **1,2560** (35 épocas no total,
  24 + continuação de 12 com lr menor); 20/12/160 prova 2,4014
  (ép.1) → **1,2730** (11 épocas, teto de 120 passos/época por
  custo de CPU; ambiente reiniciou 3× no meio e o treino foi
  continuado do melhor checkpoint, com Adam novo — registrado,
  não fingido). Gate 0/20 rejeitadas nos dois. **Vencedor: o
  4/3/96** — prova menor, 10× menos parâmetros (369.729, 1,41 MiB)
  e geração ~15 mil tok/s na VM contra ~1 mil do 20/12. Ele vira
  o `conversa.bin` local (cópia `conversa-v2.bin` para o telefone;
  o 20/12 época 18 do v1 continua preservado).
- **Comportamento medido**: "eai, tudo bem?" → "oi, senhor!" nos
  dois tamanhos; "oi" sozinho só virou saudação depois da correção
  abaixo ("obrigado, senhor!"). Semântica de conhecimento continua
  fraca ("o que é um buraco negro?" ainda gera frase inventada) —
  1 MB ensina conversa e forma, ainda não significado. O gate
  continua aceitando frase fluente errada (mede confiança, não
  verdade).
- **Identidade tolerante a erro** (`cognition/thinking.c`):
  "qual e o swu nome" (sem acento, com erro, até duplicado) agora
  responde a identidade formalizada e ganha de fato velho
  envenenado na base ("seu nome = abr", visto no telefone).
  Normaliza acento/pontuação/repetição e casa com tolerância de
  1 edição, exigindo todas as palavras no conjunto de identidade
  ("como se chama o seu gato" continua não sendo identidade).
- **Saudação no prompt** (`cognition/conversa.c`): "oi" ganhava
  "." no prompt e caía no padrão de fim de frase do corpus,
  gerando pergunta. Saudação agora ganha "!" (formato do diálogo
  de treino); "oi, tudo bem" ganha "?" como pergunta.
- Build 0 erros/0 warnings; suíte **3727 ok, 0 falharam**
  (3705 + 18 identidade + 4 saudação); demos vm/integração/tags ok.

## Atenção 20 cabeças / 12 camadas — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Pedido do Sergio: "20 e 12" / "Cabeça e camadas" — escalar a
atenção e medir honestamente se melhora. Detalhes em
`ATENCAO.md`.

- **Configurável**: `--cabecas=N --camadas=N --dim=N
  --contexto=N --ff=N` no treino (implicam `--atencao`/`--char`),
  gravados no checkpoint v6; checkpoint 4/3/96 e formatos
  antigos continuam carregando; divergência de configuração
  num modelo existente é recusada; dim não divisível pelas
  cabeças é erro. Sem `--dim`, pelo menos 8 por cabeça
  (20 → 160); sem `--ff`, FFN = 4×dim. Tetos de sanidade:
  cabeças ≤ 128, FFN ≤ 8192, parâmetros ≤ 100M, contexto
  ≤ 512. O espaço de treino não guarda mais as probabilidades
  de atenção de todas as camadas/cabeças (recalcula uma cabeça
  no backward a partir de Q/K salvos) e as multiplicações de
  matriz ganharam bloqueio de cache/registradores — sem isso
  o 20/12 pedia centenas de MiB por thread de treino.
- **Treino 20/12**: dim 160 (8/cabeça; 96 não divide por 20),
  FFN 640, contexto 224: **3.768.289 parâmetros, 14,37 MiB de
  pesos, cache KV 3,28 MiB**. Mesmo protocolo de prova
  segurada (286 exemplos, mesma divisão/semente, lote 24×224,
  AdamW lr 0,002): prova inicial 4,9760; época 1 2,5004; 2
  2,2435; 3 2,1358; 4 2,0498; 5 1,9799; 6 1,8914; 7 1,7861;
  8 1,7094; 9 1,6164; 10 1,5364; 11 1,4550; 12 1,4063; 13
  1,3460; 14 1,3051; 15 1,2861; 16 1,2814; 17 1,2677;
  **18 1,2470 (melhor)**; 19 1,2510; 20 1,2687; 21 1,2890;
  22 1,3059; 23 1,3264 — cinco pioras seguidas (overfitting:
  treino 0,8888 no melhor ponto) quando um reinício do
  ambiente interrompeu o processo; o melhor checkpoint já
  estava salvo. ~330 s/época na VM (CPU limitada por cota).
- **Comparação e decisão**: melhor prova 1,2470 **não bate**
  o 4/3/96 (1,1985 na época 40); empata com a época 60 dele
  (1,2493) com 10,2× os parâmetros. Gate 0/20 nos dois;
  geração dos dois é português com forma de frase, semântica
  errada e palavras inventadas (ex. 20/12: "é uma integidade
  de usar entre a informações de partes e compração" para
  buraco negro). Geração gulosa na VM: ~982 tok/s contra
  ~13,2 mil tok/s do menor. **O `conversa.bin` continua o
  4/3/96** (100 épocas, ajuste no dataset completo); o 20/12
  fica em `abr-treino-atencao/conversa-20-12-160-melhor.bin`
  (fora do repo) para quando o dataset crescer. Maior com
  300 KB decorou; não generalizou melhor.
- **Telefone (estimativa)**: pesos+KV 17,65 MiB; com o núcleo
  compacto materializado (~507 MiB), ~525 MiB; geração
  estimada 100–300 caracteres/s no A32 (não medido no
  aparelho); treino nessa escala é inviável no telefone.
- **Verificação**: build limpo 0 erros/0 warnings; suíte
  **3705 ok, 0 falharam** (3667 + 38: resolução 20/12 →
  dim 160/FFN 640, parâmetros/KV exatos, dim inválida
  recusada, causalidade e gradiente na topologia 20/12,
  checkpoint 20/12 ida-e-volta com pesos idênticos,
  checkpoint padrão 4/3/96 continua carregando). A suíte
  treina por cima do `conversa.bin`; o modelo final foi
  restaurado e conferido por hash depois dos testes.
- Próximo passo sugerido pelos números: dataset maior antes
  de modelo maior (ou medir um meio-termo 8/6); publicar só
  com o "Pública" do Sergio.

## Atenção causal — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Pedido do Sergio: "Ataca a arquitetura de geração (atenção)".
O gargalo era medido: a média de contexto (saco de caracteres,
MLP H=16, K=16) estacionou a perda em 1,8944 em 500 épocas no
dataset dele e gerava sopa de letras; o gate mental rejeitava
19/20 perguntas do dataset. Desenho completo em `ATENCAO.md`.

### O que foi construído

- `network/atencao.c/.h`: transformer decoder-only do zero
  (C11, stdlib+libm, nenhum modelo externo): 4 cabeças, dim 96,
  3 camadas, contexto 224 caracteres, FFN 384, embeddings
  posicionais aprendidos, cabeça de saída amarrada, AdamW com
  aquecimento+cosseno e recorte de norma, geração com cache KV,
  temperatura/top-k e penalidade de repetição.
  **369.729 parâmetros, 1,41 MiB de pesos, cache KV 0,49 MiB.**
- Realização honesta: a atenção multiplica Q·Kᵀ com valores que
  mudam a cada token; sinapse estática INT8 do núcleo não faz
  multiplicação dinâmica, então a importação para o núcleo
  recusa modelo com atenção em vez de fingir. Os neurônios da
  atenção são unidades float treinadas por gradiente no código
  do ABR; o caminho do núcleo continua para modelos antigos.
- Formato de checkpoint **v6** (bloco de atenção); v1–v5 e
  vocabulário antigo de 64 continuam carregando; modelo sem
  atenção continua salvo em v4/v5. `--atencao` em
  treinar/continuar/retomar (implica `--char`; modelo já
  treinado sem atenção não é convertido em silêncio).
- Conversar/servir/gerar usam a atenção por padrão quando o
  modelo a tem: prompt = fala preparada + quebra de linha (o
  formato do dataset), resposta até 200 caracteres (antes 40),
  temperatura 0,7/top-k 10. Identidade, conta, fato, entidade
  desconhecida e gate mental intactos. Treino contínuo/
  autônomo e a perda do `/dormir` despacham para a atenção.

### Medição (prova segurada: 286 exemplos, 10%, fora do treino)

- Linha de base (MLP antigo): perda na prova 2,1019; gate
  rejeitou 19/20; geração "aua ared aa atzea atzed...".
- Atenção, 60 épocas (lr 0,002, lote 24×224): prova época 10
  1,7203, época 20 1,3238, época 30 1,2112, **época 40 1,1985
  (melhor)**, época 50 1,2087, época 60 1,2493; perda de treino
  final 0,6978. Depois, ajuste fino no dataset completo
  (incluindo a prova, +40 épocas lr 0,0008; 100 no total) para
  o `conversa.bin` final (perda de treino 0,5729) — os números
  de prova acima são de antes desse ajuste, sem vazamento.
  Dois consertos medidos no conversar: prompt capitalizado
  (o dataset treina maiúscula inicial; minúscula desabava a
  geração) e lr 10x menor da atenção em texto curto (3 trocas
  do treino autônomo com lr cheia apagavam o dataset).
- Gate depois: **0/20 rejeitadas** (confiança 0,57–0,75). A
  geração virou português com forma de frase — ex.: "ginástica
  é uma reposição ao longo de minerais diferentes." — mas a
  semântica ainda erra e há palavras inventadas ("metrótpole",
  "dignastâncias"). Honesto: o gate agora aceita frase fluente
  errada; ele mede confiança/ancoragem, não verdade. O salto
  medido é sopa de letras → português plausível no domínio;
  resposta certa ainda pede mais treino/dataset maior/modelo
  maior.
- Geração: 200 tokens em 0,015 s na VM com harness otimizado
  (~13 mil tok/s); no binário normal (-O2) ~120 tokens em
  60 ms incluindo carga. Telefone ainda não medido.

### Verificação

- Build limpo 0 erros/0 warnings; suíte **3667 ok, 0 falharam**
  (3604 + 63 da atenção: pesos somam 1, futuro exatamente 0,
  causalidade, gradiente analítico = numérico, treino reduz
  perda, checkpoint v6 ida-e-volta com pesos idênticos, núcleo
  recusa importar atenção, conversa pelo caminho da atenção,
  conta continua regra, ativar em modelo treinado é recusado).
- `servir` com modelo de atenção: `/cirurgia` 200, chat
  respondendo pelo caminho novo.

### Limites e próximo passo

- Cérebro pequeno em ~300 KB: forma de português no domínio,
  fato ainda não. Prova piora depois da época 40 (decora).
- Treino no telefone é lento; geração é leve.
- Próximo: dataset maior/mais épocas com prova, contexto de
  conversa no prompt, opiniões próprias; publicar só com o
  "Pública" do Sergio (a árvore local já divergia de
  `d593eba8` pela troca de dataset).

## Troca de dataset + alfabeto completo + neurônios + bugs do DeepSeek — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Pedido do Sergio: apagar os datasets de treino do ABR e usar o
dataset novo dele (`dataset-v1_0_ux93.txt`), com o requisito
"Ele tem que usar os neurônios para gerar as respostas tipo com
treino + todas informações alfabética numéricas imojis etcs" e,
na sequência, verificar/corrigir os 6 bugs relatados pelo
DeepSeek. Nenhum modelo externo (o próprio ABR é o modelo).

### Dataset: apagado, mantido, convertido

- **Apagados** (recuperáveis no histórico do GitHub, commit
  `d593eba8`): `data/conversa.txt`, `data/conversa-treino.txt`,
  `data/exemplo.txt`, `data/exemplo2.txt`, `data/conversas.txt`
  (log gerado), `treino-char/` (7 arquivos) e
  `treino-pack4/girias.txt`.
- **Mantidos**: `data/conceitos.txt` (base de conhecimento do
  motor cognitivo, não é corpus de treino),
  `data/tags/README.md` e `data/novos/README.md` (formatos).
- **Novo**: `data/dataset-v1.txt` (original dele, 454.149 bytes,
  11.448 linhas, 2.863 blocos) e `data/dataset-v1-treino.txt`
  (convertido, 298.942 bytes, 5.724 linhas, 2.862 exemplos; 1
  bloco órfão sem pergunta pulado; ~1.100 marcadores quebrados
  `|THINK|>`/`|MINIGPT|>` tolerados). Conversão reproduzível:
  `python3 tools/converter_dataset.py`. Formato: linhas
  alternadas pergunta/resposta sem marcadores (é assim que o
  conversar monta o prompt e a geração corta na 1ª frase). O
  `<|THINK|>` ficou fora do treino de propósito: como linha do
  meio, o modelo geraria o pensamento e a resposta seria
  cortada fora; ele continua guardado no arquivo original.
  Sufixo "(curta)"/"(resposta curta)" removido da pergunta (é
  instrução de estilo, não pergunta). Símbolos preservados:
  116 caracteres distintos no arquivo convertido.

### Alfabeto completo (62 -> 127) e migração

- Alfabeto de caracteres: 62 -> **127** (vocabulário fixo
  64 -> **129**): os 62 originais primeiro, mesmos ids;
  acréscimos no fim — acentos extras (è ì ò ù ä ë ï ö ÿ ñ),
  pontuação/símbolos ASCII (% + / = < > ^ _ | ~ @ # $ & * [ ]
  { } \ `), matemática (° º ª § × ÷ ² ³ ⁵ ⁺ π → √ ∛) e 20
  emojis (😀 😂 😊 😍 🤔 👍 👎 ❤ 🔥 🎉 🐱 🐶 🌍 ☀ 🌙 ⭐ 💡
  📚 🤖 🧠), 1 token por codepoint UTF-8. Todos os 116
  caracteres do dataset estão cobertos (maiúsculas dobram).
- **Checkpoint antigo continua carregando**: modelo char de
  vocabulário 64 carrega expandido para 129, ids/pesos antigos
  intactos; salvar depois grava no tamanho novo. Teste com
  arquivo v3 de 64 escrito à mão + geração com emoji após
  ensino ("oi 😀" -> cérebro gera 😀).
- Layout do cérebro generalizado para 129 saídas (5 fatias de
  32): linear K=16 = 10.454 neurônios; MLP H=16 = 63.149
  (cabe no bloco de ativação de 65.536; H=32/64 não cabem
  mais em K=16 — limite medido e documentado).

### Neurônios gerando: padrão, treino e limite honesto

- Geração no cérebro virou o **padrão** com modelo de
  caracteres em `gerar`, `conversar` e `servir`
  (`--sem-cerebro` volta para a tabela). Identidade, conta e
  fato da base continuam caminhos de regra/fato, marcados no
  raciocínio — não são geração disfarçada.
- Treino do modelo atual (`conversa.bin`, caracteres, K=16,
  dim 64, MLP H=16): calibração 3 épocas linear perda 2,2119
  vs MLP16 2,0824; 250 épocas lr 0,10 perda **2,0644**
  (71.510.000 tokens, 15m19s); fine-tune 250 épocas lr 0,01
  perda **1,8944** (143.020.000 tokens no total, +13m03s).
  Modelo de palavras medido antes: vocabulário 7.116, 80
  épocas, perda 2,0313 (27m26s) — geração lixo com atrator
  "seguro" (guardado como `conversa-palavras.bin`, não
  publicado).
- **Limite honesto**: mesmo treinado, o modelo de caracteres
  gera sopa de letras com atratores ("gra gegra aa atzea
  atzegad nagegaa...") para "o que é um buraco negro?" — a
  arquitetura (média de contexto = saco de caracteres) não
  aprende 2.862 Q&A diversos; num subconjunto de 40 linhas a
  perda também estaciona (~2,06 a lr 0,10; 1,67 com fine-tune).
  Penalidade de repetição nova quebra loops de período 1..24,
  mas não cria conhecimento. No conversar, a avaliação mental
  rejeita a sopa e responde "Não entendi, Senhor. Pode
  reformular?" — honesto, sem fingir. Próximo passo real:
  arquitetura com ordem de verdade (atenção/convolução) ou
  dataset menor e repetitivo; não é falta de épocas.

### Bugs do DeepSeek: reproduzidos e corrigidos

1. **Identidade estreita** — reproduzido ("qual é o seu nome"
   gerava lixo). Sinônimos ("qual é o seu nome", "como você se
   chama", "seu nome" etc.) respondem da identidade. Teste.
2. **Qualquer input ensinava conceito** — mecanismo
   reproduzido (ensino pendente + contains). Correções:
   `kb_search` por palavra inteira (fronteira), possessivos
   (seu/sua/meu...) na lista de enchimento, `chat_ensinar`
   recusa alvo só de stopword e explicação de uma palavra só,
   fala de uma palavra cancela o ensino pendente. Testes.
3. **Entidade desconhecida** — reproduzido ("vc conhece o
   deepseek" gerava lixo). Intenções conhece/sabe sobre/existe:
   fora da base -> "Não conheço deepseek, Senhor."; na base ->
   "Conheço sim, Senhor. <definição>". Testes.
4. **Colapso de geração** — reproduzido no modelo novo
   (atratores repetidos). Penalidade de repetição no
   `cg_gerar` (período 1..24) + gate abaixo; "oi" não colapsa
   mais para frase pronta — a geração fraca é rejeitada e vira
   "Não entendi, Senhor. Pode reformular?" (limite do modelo,
   medido acima).
5. **/dormir** — o replay já treinava (gradiente via
   `cont_resume_text`); "0 consolidados" é outra contagem
   (promoção curto->longo prazo). Agora mede perda antes e
   depois (`cont_avaliar_texto`, `perda_antes`): teste prova
   perda caindo no replay.
6. **Segunda chance 0,28** — gate de ancoragem: confiança
   abaixo de 0,35 sem palavra de conteúdo da fala na resposta
   não aceita; rejeição com geração vira "Não entendi, Senhor.
   Pode reformular?".

Efeitos provados no conversar (cópia limpa): "qual é o seu
nome" -> identidade; "vc conhece o deepseek" -> "Não conheço
deepseek, Senhor."; "oi" -> não ensina conceito nem colapsa;
"2+2" -> "2 + 2 = 4, Senhor."; perguntas do dataset ->
"Não entendi..." honesto (geração rejeitada).

Build do zero 0 erros/0 warnings; suíte completa verde (ver
relatório da rodada); demo-vm, demo-integracao e demo-tags
rodando (tags: teste P0,932/R0,804/top1 1,000/F1 0,863, igual
ao publicado). Publicar a troca é decisão do Sergio — as
deleções precisam de commits de deleção separados no snapshot.


## Acerto de tags adaptativo (dataset em arquivos) — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Pedido do Sergio ("O abr acertar tags", aprovado com
"Aceita kkk"), com o acréscimo dele: **"Tipo nos arquivos
datasets seja adaptativo"**. O cérebro olha uma imagem e
nomeia o que vê, só com sinal visual + associações
aprendidas — nenhum modelo externo (regra dele: o próprio
ABR é o modelo), só o órgão de visão clássico + VM.

- **Dataset em arquivos** (`visao/tags.c/.h`, pasta
  `data/tags/`): manifestos editáveis `*.tags.txt` ligando
  imagem PPM/PGM às tags certas, uma por linha
  (`treino vermelho.ppm vermelho escuro liso`,
  `teste vermelho-var.ppm ...`, par
  `antes.ppm>depois.ppm` para movimento; `#` comenta;
  linha inválida é pulada e contada, nunca derruba).
  Formato documentado em `data/tags/README.md` para o
  Sergio criar/editar dataset ele mesmo. O demo gera o
  dataset inicial nesses arquivos (17 cenas de treino +
  17 variações de teste não idênticas — outro tom,
  tamanho, posição, escala: cores, claro/escuro,
  xadrez/listras, metade clara em 4 lados, movimento em
  4 direções) e **nunca sobrescreve** dataset já editado.
- **Ensino e prova honestos**: ensino = imagem + tags
  certas no mesmo tick (co-ocorrência sensorial×palavra
  que a VM já tinha); prova = visão sozinha, sem palavra,
  recordação agregando intensidade×peso das associações,
  tag recordada = nota ≥ 0,80 (limiar fixo documentado).
  Medição de verdade: precisão, revocação, top-1 e F1
  contra o gabarito, em treino e teste, por rodada. O
  teste é só medido — parada e melhor ponto são decididos
  pelo F1 de treino, sem gabarito vazando.
- **Adaptativo no treino** (correção focada no erro, nova
  `vm_ajustar_associacao` na VM): ensino puro vota em
  quase tudo (teste: precisão 0,140, revocação 1,000 —
  característica comum vota em muitas tags). Rodadas de
  correção provam o treino e só mexem em imagem errada:
  tag errada recordada enfraquece as associações das
  características presentes, tag certa esquecida reforça
  (taxa 0,15×intensidade; correção marca
  dopamina/saliência no cerebro_humano). Imagem dominada
  não é reensinada nem corrigida; quem erra volta toda
  rodada (correções por imagem de 1 a 12 no demo).
  Parada: 0 erros ou 3 rodadas sem melhorar o F1 de
  treino, restaurando o melhor ponto (correção demais
  oscila). Curva do demo (teste): antes 0/0/0 → ensino
  P 0,140 R 1,000 top-1 1,000 → correção 1 P 0,683
  R 0,804 → correção 7 P 0,911 R 0,804 → final restaurado
  (12 rodadas, 335 erros corrigidos, 12/17 dominadas):
  **teste P 0,932 R 0,804 top-1 1,000 F1 0,863**
  (TP 41 FP 3 FN 10); **treino P 0,958 R 0,902 top-1
  1,000 F1 0,929** (TP 46 FP 2 FN 5). Erros restantes são
  os difíceis honestos: preto-var não recorda nada acima
  do limiar, direção da metade clara some na variação.
- **Adaptativo a dataset novo** (`abr tags-treinar
  [pasta] [rodadas] [registro]`, `abr tags-provar`):
  manifesto novo/editado na pasta é incorporado sem
  recompilar — dedup por hash FNV-1a do manifesto + bytes
  das imagens referenciadas (editar imagem também
  reincorpora), registro em
  `<registro>.tags-incorporados.txt`; o já incorporado
  não retreina, manifesto só-de-teste é marcado sem
  ensinar. Só o manifesto novo ensina (reforçado, 3
  apresentações, em cérebro já treinado — novidade pede
  atenção; do zero, 1, igual ao demo), mas a
  prova/correção é sobre **todo o treino da pasta**
  (replay anti-esquecimento: sem isso, aprender tag nova
  destruía o antigo — medido P 0,652 antes do replay;
  com replay, tag nova ciano aprendida e teste geral
  P 0,898 R 0,815 top-1 1,000). Manter os manifestos
  antigos na pasta para o replay ter o que provar.
  Associações persistem no registro da VM
  (`vm-plugins.txt`); `tags-provar` recarrega e prova.
- **Demo** `abr demo-tags [pasta]`: gera o dataset se
  preciso, curva completa por rodada (treino e teste),
  resumo adaptativo, ensinos/correções por imagem, prova
  final imagem a imagem (certas × recordadas com nota) e
  como ensinar tag nova.
- Testes 3289 → **3370 ok, 0 falharam** (+81 em
  `teste_tags()`: reforçar/enfraquecer/no-op da correção,
  gerar sem sobrescrever, carregar 2 manifestos 17+17,
  linhas inválidas contadas, antes 0, ensino precisão
  baixa, correção sobe acerto, generalização nas
  variações, dominada não reensina e correção desigual
  por imagem, associação espúria enfraquecida, registro
  salva/recarrega mantendo acerto, dedup por hash, tag
  nova ciano aprendida só do manifesto novo com replay
  preservando o antigo). Build do zero 0 erros,
  0 warnings; `./abr --version` continua ABR 0.9.3. Sem
  `/tmp/` em código/testes. Compatibilidade:
  `nucleo.bin`, `hipocampo.bin`, `conversa.bin` v1–v5,
  `vm-plugins.txt` e `identidade.txt` intactos (formato
  do registro não mudou).
- **Limites honestos**: as tags são do vocabulário
  clássico do órgão (cor, brilho, borda, movimento) —
  acertar tag não é reconhecer objeto ("gato" continua
  fora, e sem modelo externo por regra do Sergio);
  imagens geradas são mais limpas que foto de câmera
  (luz/ruído do mundo real vão derrubar o acerto);
  acerto medido aqui não é acerto garantido no telefone.
  As imagens/manifestos gerados em `data/tags/` são
  regeneráveis pelo demo (PPM binário não entra em
  snapshot de publicação; só o README do formato fica).

## VM fase 4: visão clássica em fluxo + câmera Termux — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Pedido do Sergio ("Câmera/modelo de visão na porta VISAO"),
com a correção dele no meio do caminho: **"Não misture
modelos"** — nenhum modelo externo (GGUF/LLM/modelo de visão
pronto) pluga no ABR; o próprio ABR é o modelo. A ponte de
modelo de visão foi cancelada antes de existir código dela;
a visão que pluga é código próprio, características
clássicas calculadas dos pixels.

- **Movimento entre quadros** (`visao/movimento.c/.h`):
  diferença de luminância pixel a pixel (amostragem em imagem
  grande) → `movimento` (fração que mudou), `apareceu`/`sumiu`
  (massa que clareou/escureceu) e direção
  (`movimento-direita/esquerda/baixo/cima`, do deslocamento do
  centro de massa da mudança). Dimensões diferentes = cena
  nova. Limite: luz mudando conta como movimento; não é
  rastreamento de objeto nem reconhecimento.
- **Visão em fluxo** (`abr visao <porta> --fluxo <pasta>
  [--intervalo-ms N] [--limiar X] [--max-quadros N]
  [--uma-vez]`): observa quadros PPM/PGM novos da pasta (ordem
  de nome, arquivo ainda sendo escrito espera), manda um sinal
  por quadro com clássicas + movimento, e **pula quadro sem
  mudança suficiente** (limiar padrão 0,01) sem atualizar a
  referência — mudança lenta acumula até passar. Sequência de
  imagens no modo antigo também ganhou movimento entre elas.
- **Câmera no telefone** (`camera-termux.sh` + `CAMERA.md`):
  laço `termux-camera-photo` → conversão JPEG→PPM detectando o
  conversor (ffmpeg, ImageMagick, Python+Pillow; sem nenhum,
  para dizendo o que instalar) → `quadros/qNNNNNN.ppm` com
  rename atômico. Passo a passo do aparelho no CAMERA.md
  (app Termux:API da mesma fonte, permissão de câmera,
  comandos dos três processos). **Não testado no telefone** —
  aqui só quadros gerados; foto em laço não é vídeo 30fps
  (cadência de segundos).
- **Demo** `abr demo-vm4`: quadrado branco andando para a
  direita em 4 quadros (1 repetido) → plugin em outro processo
  manda 3 sinais, repetido pulado pelo limiar,
  associação movimento-direita→movimento 0,18, 3 episódios no
  hipocampo.
- Testes 3212 → **3289 ok, 0 falharam** (+77 em
  `teste_vm4()`: movimento/direção/apareceu/sumiu em sequências
  sintéticas, limiar anti-inundação, fluxo de verdade com
  plugin em outro processo e quadro repetido pulado,
  associação/recordação/episódio, registro salva/recarrega,
  script e CAMERA.md presentes). Build do zero 0 erros,
  0 warnings. Sem `/tmp/` em código/testes.

## Identidade/autobiografia + SGC da v1.0.0 local — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Porte pedido pelo Sergio ("Porta identidade e SGC da v1.0.0"):
a identidade/autobiografia e o SGC da v1.0.0 local
(`~/workspace/abr/`, só leitura) adaptados à base sincronizada
(VM fases 1–3), sem duplicar o que a base já cobre.
Comandos novos: `abr identidade`, `abr autobiografia` e
`abr demo-integracao` (+ `/identidade` e `/autobiografia` no
conversar e no chat web do servir).

- **Identidade persistente** (`identity/identity.c/.h`):
  `identidade.txt` no mesmo formato da v1.0.0
  (`[IDENTIDADE ABR 1]`, nome/criador/propósito/10
  princípios/história) — arquivo antigo carrega sem migração,
  salvar duas vezes produz o mesmo texto. Anexada ao motor
  (`cog_attach_identity`): "quem é você?" / "o que é você?" no
  conversar, servir, perguntar e pensar respondem com a
  identidade formalizada, não com o corpus; sem identidade
  anexada, o caminho de antes continua (teste cobre os dois).
  `abr identidade` sem arquivo mostra a padrão e a salva para
  editar. Identidade é dado persistente, não consciência.
- **Autobiografia sobre o hipocampo real**
  (`identity/autobiografia.c/.h`, reescrita na adaptação): o
  resumo lê os episódios REAIS do hipocampo atual (anel de
  256, `hipocampo.bin`, ordenados por tick), separando conversa
  de episódios sensoriais da VM ("vi vermelho" / "episodio de
  VISAO..."), com primeiro/último episódio, temas recorrentes,
  contagem do log (`data/conversas.txt`) e associações da VM
  (no servir, ao vivo; no comando, do `vm-plugins.txt`).
  "O que você lembra de mim?", "o que a gente já conversou?" e
  "o que você lembra do gato?" respondem do resumo/recuperação.
  Contagem e recuperação, não memória vivida; o anel só guarda
  os 256 mais recentes e o texto diz isso.
- **SGC multi-frase sobre a geração atual**
  (`language/sgc.c/.h`): estado entre frases (janela avança
  inclusive nas rejeitadas), coerência pelo ambiente mental
  (`ment_eval_hypothesis`: "o gato é uma estrela" rejeitada,
  "o gato tem pelo e bigode." aceita), anti-repetição de frase
  e de padrão (3 primeiras palavras) e via estrutural na
  saída. Adaptado às três fontes da base: tabela em palavras,
  tabela em caracteres e geração no cérebro (`sgc_init_cerebro`
  + `cg_gerar`, sem consultar a tabela); fonte inválida
  (cérebro sem importar, vocabulário que não casa com o modo)
  recusa com -1. Sem planejamento de conteúdo: coerência é
  checagem frase a frase, não plano.
- **Duas vias da linguagem**: `language/structural.c/.h` (forma:
  maiúscula inicial, pontuação, espaçamento, corte de frases,
  padrão — regras de superfície, não gramática) e
  `language/semantic.c/.h` (significado: tipo/alvo/conceito/
  fatos/associações sobre o motor cognitivo, agora também com
  as flags de identidade/autobiografia).
- **Descartado da origem**: a autobiografia sobre a memória
  antiga (substituída pelo hipocampo real); a seção de
  desenvolvimento/modulação do demo-integração da v1.0.0 (a
  base já cobre reciclagem/poda no núcleo compacto e no sono,
  neuromoduladores no cerebro_humano e cirurgia na VM);
  `development/`, `runtime/modes|modulation|oscillation|
  resources` e `integration/chatdev` não vieram (fora do
  escopo pedido; a base cobre os equivalentes de outro jeito).
- **Compatibilidade**: `nucleo.bin`, `hipocampo.bin`,
  `conversa.bin` (v1–v5), `vm-plugins.txt` e `identidade.txt`
  antigos continuam carregando (formatos não mudaram); suíte
  inteira anterior passando.
- **Demo** `abr demo-integracao`: via semântica (Terra, 5
  fatos, 2 associações) e estrutural ("olá , mundo!!" ->
  "Olá, mundo!"); SGC palavras 3 frases coerentes em 3
  tentativas, contradição rejeitada, anti-repetição com modelo
  de uma frase só (pediu 3, saiu 1, 15 repetições
  descartadas); SGC caracteres tabela 2 frases e cérebro 2
  frases (letras imperfeitas no corpus minúsculo — limite do
  modelo, dito no demo); identidade salva/recarregada com
  propósito igual; autobiografia com 3 episódios (2 conversa +
  1 sensorial da VM, associação vermelho->vermelho 0,38, log
  com 2 falas); conversa respondendo "quem é você?" com a
  identidade e "o que você lembra de mim?" com o resumo do
  hipocampo (4 episódios após a primeira resposta).
- Testes: 3049 → **3212 ok, 0 falharam** (+163: identidade
  padrão/persistência/formato antigo/inválido, via estrutural,
  via semântica, "quem é você?" com e sem identidade anexada,
  autobiografia a partir de episódios reais + sensorial VM +
  log + tema ausente honesto, SGC multi-frase coerente +
  rejeição de contradição + anti-repetição + caracteres +
  cérebro + recusas honestas, identidade/autobiografia no
  chat web); build do zero 0 erros/0 warnings,
  `./abr --version` → ABR 0.9.3.
- Limites honestos: identidade é registro de dados, não
  consciência; autobiografia é contagem/recuperação dos 256
  episódios mais recentes; SGC não planeja conteúdo e, no
  cérebro com corpus minúsculo, as letras saem imperfeitas;
  via estrutural são regras de superfície, não gramática.
  Próximo: publicar tudo (decisão do Sergio), câmera/modelo de
  visão plugado, bump de versão.

## VM fase 3 — 2026-12-13 (local, não publicado; versão continua 0.9.3)

Página da cirurgia no `servir` + porta ACAO com gânglios da
base, pedido do Sergio ("Fase 3: página da cirurgia + porta
ACAO"). Comando novo: `abr demo-vm3`.

- **Servir hospeda a VM**: o mesmo processo intercala, sem
  threads, passo do transporte de plugins + tick da VM + um
  cliente HTTP por vez. Plugins em 127.0.0.1:(porta+1)
  (padrão 8081); chat em `/`, página da cirurgia em
  GET /cirurgia (polling de 1 s) e JSON em GET /api/vm:
  plugins (nome, porta, estado, orçamento usado/limite,
  quarentena), sinais recentes (características + intensidade),
  associações aprendidas, candidatos/última ação/histórico e
  estado interno (neuromoduladores, homeostase, portão do
  tálamo, RAM). Sinal sensorial ensina as palavras das
  características mais fortes no mesmo tick (plugin interno
  `linguagem-servir`, co-ocorrência como no demo-vm2).
  Registro (`vm-plugins.txt`), hipocampo/gânglios
  (`hipocampo.bin`) e núcleo (`nucleo.bin`) são os mesmos
  arquivos do `conversar`; checkpoint antigo continua
  carregando.
- **Porta ACAO com gânglios**: candidatos (contexto, ação,
  impulso) propostos por plugins, pelo hospedeiro ou pelo
  impulso interno da associação sensorial mais forte
  ("olhar-<palavra>", só quando não há proposta explícita no
  contexto). Seleção competitiva no tick: nota = impulso +
  valor aprendido por erro de previsão (`ch_gan_atualizar`,
  valor += 0,3·erro) + bônus de associação. A vencedora vai
  para a fila ACAO; a recompensa volta e atualiza o valor e a
  dopamina. Orçamento de candidatos por tick é o
  `sinais_por_tick` do manifesto (excedente = violação →
  quarentena). Protocolo ganhou `CANDIDATO contexto acao
  impulso` e `RECOMPENSA valor [contexto acao]` (sem
  contexto/ação, vale para a última ação entregue àquele
  plugin); a linha `ACAO <comando>` da fase 2 não mudou.
  Biblioteca do cliente ganhou `vmc_propor_acao` e
  `vmc_recompensar`. Valores de ação persistem no registro
  (linhas `acao-valor`, ignoradas por leitor antigo) e nos
  gânglios do `hipocampo.bin`.
- **Correção de corrida**: sinal aceito e `DESPLUGAR` no mesmo
  passo não perde mais o sinal — o desplugue vale no fim do
  tick, depois de processar a fila aceita enquanto o plugin
  estava ativo.
- **Demo** `abr demo-vm3`: hospedeiro do servir em portas
  efêmeras, visão de verdade em outro processo (associação
  vermelho→vermelho 0,38), atuador falso na ACAO; rodadas com
  impulso aproximar 0,55 × afastar 0,75 e recompensa +1/−1:
  afastar vence a 1ª, aproximar vence da 2ª em diante —
  **11/12 no total, 10/10 nas últimas 10**; valores finais
  aproximar 0,98, afastar −0,30. GET /cirurgia, /api/vm e /
  (chat) todos 200; atuador caindo sem desplugar →
  desplugue automático e página continua servindo.
- Testes: 2820 → **3049 ok, 0 falharam** (+229: seleção/
  recompensa/convergência, impulso interno, orçamento/
  quarentena de candidatos, registro com valores de ação +
  formato antigo, checkpoint do núcleo, CANDIDATO/RECOMPENSA
  por socket, cliente em processo filho, atuador morto,
  hospedeiro do servir com página/JSON/chat ao vivo e
  persistência entre sessões); build do zero 0 erros/0
  warnings, `./abr --version` → ABR 0.9.3.
- Limites honestos: servidor sequencial sem streaming
  (página por polling/recarregar); seleção por valor
  aprendido, não planejamento; atuador falso, sem hardware
  real; socket e página só em 127.0.0.1, sem autenticação;
  cérebro cheio (~507 MiB) + plugins disputam RAM no
  telefone; o núcleo só salva ao encerrar o hospedeiro
  (registro e hipocampo salvam a cada atividade da VM).
  Próximo: câmera/modelo de visão plugado, identidade/SGC da
  v1.0.0 local, publicar (decisão do Sergio).

## VM fase 2 — 2026-12-12 (local, não publicado; versão continua 0.9.3)

Transporte por socket + plugin de visão de verdade, pedido do
Sergio ("Fase 2: socket + visão de verdade"). Plugins agora rodam
FORA do processo do cérebro. Módulos novos: `vm/transporte.c`/`.h`
(lado do cérebro), `vm/cliente.c`/`.h` (biblioteca do plugin) e
`visao/visao.c`/`.h` (visão clássica). Comandos novos:
`abr demo-vm2` e `abr visao [host] <porta> <imagem.ppm|pgm> [...]`.

- **Transporte**: socket TCP só em 127.0.0.1 (mesmo espírito do
  `servir`: local, sem autenticação), protocolo de linhas de texto
  (`PLUGAR`/`SINAL`/`DESPLUGAR`/`REPLUGAR`/`ESTADO`/`ACAO`/`PING`),
  um plugin por conexão. O transporte só traduz linha →
  `vm_plugar`/`vm_enviar`/`vm_desplugar`: toda a validação da
  fase 1 continua valendo (orçamento, quarentena, portão do
  tálamo, energia, guarda de 512 MiB) e o plugin continua sem
  receber ponteiro nem índice cru de neurônio. Números aceitam
  vírgula decimal.
- **Isolamento de verdade**: leitura não-bloqueante com `poll()` e
  teto de linhas por passo (plugin lento não trava o tick, sem
  threads); linha malformada é descartada e contada (excesso fecha
  a conexão; linha gigante sem `\n` também); conexão morta
  (EOF/erro/kill do plugin) é desplugue automático na fronteira
  do tick, sem apagar o aprendido.
- **Visão de verdade** (`abr visao`, mesmo binário em processo
  separado — isolamento do sistema operacional, sem alvo novo no
  Makefile): lê PPM/PGM (P6/P3/P5/P2, sem biblioteca externa) e
  extrai características REAIS dos pixels — cores dominantes
  (vermelho/verde/azul/amarelo/ciano/magenta/cinza), claro/escuro,
  contraste, bordas e orientação, metades claras, proporção,
  liso — com intensidades calculadas e saliência de
  contraste/bordas/saturação. Nada de roteiro: a saída muda com a
  imagem. `--segurar` mantém a conexão aberta (testar matar o
  plugin no meio).
- **Demo** `abr demo-vm2`: sobe o cérebro com a porta VISAO no
  socket, o plugin de visão em outro processo manda as
  características de uma imagem vermelho/branco
  (claro-direita:1,00, contraste:0,79, vermelho:0,75...), o
  hospedeiro ensina as palavras no mesmo tick (associação
  vermelho→vermelho 0,38), episódio no hipocampo recuperado por
  pista, replugar + recordação só pela visão, matar o plugin com
  SIGKILL no meio (desplugue automático, cérebro continua) e lixo
  no socket (ERRO -9 contado).
- Testes: 2675 → **2820 ok, 0 falharam** (+145: extração em
  imagens sintéticas de propriedades conhecidas, PPM/PGM,
  protocolo/orçamento/quarentena via socket, malformado, linha
  gigante, plugin morto, cliente síncrono em processo filho,
  registro compatível); build 0 erros/0 warnings.
- Limites honestos: visão clássica por características não
  reconhece objetos ("gato" depende de um modelo de visão plugado
  depois, na mesma porta); entrada é arquivo de imagem, ainda não
  é câmera; socket só em 127.0.0.1, sem autenticação; cérebro
  cheio (~507 MiB) + plugin disputam RAM no telefone. Próximo:
  câmera/modelo de visão plugado, porta ACAO com gânglios, página
  do `servir` mostrando a cirurgia (fase 3 do desenho).

## VM fase 1 — 2026-12-12 (local, não publicado; versão continua 0.9.3)

Máquina virtual do cérebro, fase 1 (dentro do processo), pedido
do Sergio: um cérebro funcional que aceita "cirurgia" — plugar
projetos externos (ex.: visão) que mandam sinais para o cérebro,
e desplugar sem parar o núcleo. Desenho em `VM-CEREBRO.md`
(workspace). Módulo novo `vm/` (`vm.c`/`vm.h` +
`visao_falsa.c`/`.h`), comando `abr demo-vm`.

- **Portas por região**: VISAO/AUDICAO (sub-faixas da Ativação),
  LINGUAGEM (região Tokens, a porta de palavras que já existia),
  MEMORIA (episódio direto no hipocampo), ACAO e ESTADO (saídas).
- **Protocolo de sinal esparso**: características NOMEADAS com
  intensidade saturante; plugin nunca recebe ponteiro nem índice
  cru de neurônio — a VM traduz característica→neurônio (hash na
  sub-faixa da porta, mapa persistido) e injeta por `n5_injetar`.
- **Cirurgia**: manifesto validado (porta, esquema, orçamento),
  plugar/desplugar na fronteira do tick sem parar o núcleo;
  desplugar não apaga o aprendido; replugar retoma. Registro em
  `vm-plugins.txt`, fora do `nucleo.bin` (checkpoint antigo
  continua carregando; plugins voltam desplugados ao recarregar).
- **Orçamento/isolamento**: sinais/tick e características/sinal
  por plugin, excedente descartado e contado, quarentena após 3
  violações (reabre com `vm_reabrir`), guarda global de 512 MiB,
  portão do tálamo e energia baixa valendo para plugins.
- **Aprendizado**: co-ocorrência sensorial×palavra no mesmo tick
  cria associação (recordação ordenada por peso); sinal saliente
  vira episódio no hipocampo.
- **Plugin falso de visão** prova o ciclo completo no
  `abr demo-vm`: plugar → {gato:0,9, sofá:0,6} → associação
  gato→gato 0,45 → episódio recuperado pela pista "gato sofá" →
  desplugar → núcleo continua respondendo.
- Testes: 2570 → **2675 ok, 0 falharam**; build 0 erros/0
  warnings. Limites honestos: fase 1 é dentro do processo
  (plugin que trava pode atrasar o tick); sinal é ativação
  nomeada, não pixel — a qualidade é a do plugin. Fase 2:
  transporte por socket local + visão de verdade.

## v0.9.3 — 2026-12-07

Treino autônomo — o que o Sergio pediu ("uma forma de treinar o
modelo para ele continuar sozinho"), nos dois modos que ele
escolheu ("os dois"): aprender das conversas com ele e treinar
sozinho com textos .txt novos numa pasta. O `conversar` e o
`servir` aprendem com as trocas (log em `data/conversas.txt`),
e o comando novo `abr observar <pasta>` treina cada .txt novo
da pasta e move o processado para `<pasta>/treinados/`. O
`servir` também varre `data/novos/` ao iniciar.

### O que foi feito

- **Aprender das conversas** (`training/autonomo.c`,
  `training/autonomo.h` — módulo novo): a troca (fala +
  resposta) fica pendente (`AutoAprendiz`) e só é treinada
  quando a fala seguinte do usuário NÃO a corrige. A correção
  é detectada por marcadores (`auto_eh_correcao`: "não, é 5",
  "errado", "você errou", "o certo é...", "na verdade..." — com
  variante sem acento; "não" sozinho não é correção, e "errei"
  não está na lista). Se corrige, treina só a fala anterior —
  a resposta errada nunca entra no treino. Ao fechar a sessão
  (`/sair`), treina só a última fala (a última resposta nunca
  foi validada). O treino é depois de responder, com 3 épocas
  por troca (`AUTO_TREINO_EPOCAS`), lr reduzida e dedup por
  hash (`cont_train_new_text`); sem modelo, as trocas só vão
  para o log.
- **Log da conversa** (`data/conversas.txt`): cada troca validada
  vai para o log no formato de data/conversa.txt ("Senhor:
  ...\nABR: ...\n", com ponto final) — o log é o corpus futuro.
  A troca corrigida registra só a fala, sem a resposta errada.
- **Observar uma pasta** (`abr observar <pasta> [modelo]
  [epocas]`, padrão conversa.bin, 50 épocas): varre a pasta por
  `.txt` regulares em ordem alfabética, treina cada um com
  `cont_train_new_text` e move o processado para
  `<pasta>/treinados/` — treinado ou já treinado (duplicado,
  pelo hash). Arquivo com erro, vazio ou maior que 1 MB fica na
  pasta. Resumo: encontrados / treinados / já treinados /
  erros / ignorados. Sem vigia em tempo real (sem inotify no
  Termux).
- **Varredura ao iniciar o `servir`**: ao subir, o servidor
  varre `data/novos/` com o modelo já carregado (50 épocas por
  arquivo) e imprime o resumo quando há arquivos. A pasta tem
  um `data/novos/README.md` explicando onde jogar os .txt (o
  `.md` é ignorado — só `.txt` é treinado).
- **Ganchos**: `cmd_conversar` (treina depois de responder,
  fecha a sessão no `/sair`) e `atender_cliente` no servidor
  (treina depois de enviar a resposta) usam o mesmo
  `auto_troca`.
- **Salvamento atômico do modelo** (`cont_save_atomic`,
  `training/continuous.c`): escreve em "<modelo>.tmp" e
  renomeia por cima — se o processo morrer no meio, o modelo
  antigo fica intacto. O checkpoint do treino em blocos
  (`cont_train_ids_chunked`) e os dois salvamentos do
  auto-treino usam ele.
- **A lr do arquivo não cai**: o auto-treino salva de novo com
  a lr original depois de treinar (o `cont_train_new_text`
  salva o checkpoint com a lr reduzida) — mesmo padrão do
  segundo `ar_save` no `continuar`.

### Arquivos

```text
abr/
├── training/autonomo.c, training/autonomo.h   (novo)
├── training/continuous.c, training/continuous.h   (cont_save_atomic)
├── web/server.c   (gancho do auto-treino + varredura de data/novos/ ao iniciar)
├── main.c   (comando `observar`, gancho no `conversar`, versão 0.9.3)
├── tests/teste_unidade.c   (teste_autonomo)
├── data/novos/README.md   (novo)
├── MODELO.md   (§21)
├── README.md   (0.9.3)
└── MELHORIAS-ABR.md   (esta seção)
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.9.3`.
- `make test`: **1227 ok, 0 falharam** (1106 → 1227, +121).
- **Modo (a), conversa roteirizada** (modelo treinado com
  data/conversa-treino.txt, 500 épocas): "oi" → "oi, senhor.";
  "o que é o quokka?" → "Não sei o que é 'quokka', Senhor. Me
  ensina?"; "não, é um animal da austrália" → fato do Gato;
  "tchau" → "tchau.". O log `data/conversas.txt` ficou:
  "Senhor: oi.\nABR: oi, senhor.\nSenhor: o que é o
  quokka?\nSenhor: não, é um animal da austrália.\nABR: O gato
  é...\nSenhor: tchau." — a resposta "não sei" corrigida NÃO
  foi registrada (só a pergunta), e o "tchau." final foi
  registrado sem a resposta (nunca validada). O modelo:
  hashes 1 → 5, vocabulário 369 → 375 ("quokka" e "austrália"
  aprendidos), lr 0.10.
- **Modo (b)**: `data/novos/quokka.txt` (frases repetidas sobre
  o quokka) → `abr observar data/novos conversa.bin`:
  encontrados 1, treinados 1, arquivo movido para
  `data/novos/treinados/`; `abr gerar "o quokka é" 10` → "o
  quokka é um animal simpático. o quokka vive na austrália."
  (conteúdo que o modelo não conhecia antes); `observar` de
  novo → "nenhum .txt novo". O mesmo com a capivara ("a
  capivara é um animal grande.").
- **Servidor**: ao iniciar, varreu `data/novos/` (wombat.txt
  treinado e movido); POST /api/chat "oi, tudo bem?" e "tudo
  bem, e você?" treinaram a troca (hashes 1 → 2, log com a
  troca). Estresse: 5 rodadas de servidor com `kill -9` logo
  depois de mensagens que disparam salvamento — o modelo
  carregou nas 5 rodadas (nunca corrompeu); os treinos em voo
  se perderam quando a morte pegou o salvamento (o registro
  ficou em 6 — o treino da troca é perdido, o modelo não).
- **Correções no caminho**: o log gravava a fala sem o ponto
  ("Senhor: oi") — agora pontua, no formato do corpus; o
  auto-treino deixava a lr do arquivo cair pela metade a cada
  treino (0.10 → 0.05) — agora salva de novo com a lr original;
  e o `conversa.bin` ficou com 0 bytes quando um `pkill` pegou
  o servidor no meio de um `ar_save` — agora o salvamento é
  atômico (`.tmp` + rename), e o `make test` tem checagens
  para os três casos (lr, atômico, correção). Os artefatos de
  demonstração foram limpos e o modelo retreinado do zero
  (500 épocas, 369 palavras, 1 texto, lr 0.10).

### Limites da v0.9.3

- O treino autônomo aprende texto novo, mas NÃO corrige sozinho
  respostas erradas já gravadas; a correção só impede que a
  resposta errada ENTRE no treino.
- A detecção de correção é por marcadores e pode errar nos dois
  sentidos (correção fora da lista não é detectada; pergunta
  com "não é" pode ser lida como correção — lado seguro).
- Treinar com trocas muito curtas ou fora do padrão do corpus
  pode deslocar respostas curtas (observado: "oi" → "sair,
  senhor." depois de vários treinos com frases de teste).
- No `servir`, a última troca da sessão se perde para o treino
  (morre com Ctrl+C sem fechar); no `conversar`, o `/sair`
  salva só a última fala.
- O `observar` treina a rede, não a base de conhecimento.
- O log `data/conversas.txt` cresce sem limite.

### O que ficou para a v1.0.0

- Etapas 12–15: desenvolvimento neural (neurogênese, poda,
  plasticidade), runtime e scheduler, integração geral e testes
  finais.

## v0.9.2 — 2026-12-07

Interface de chat web — o que o Sergio pediu ("ter interface
para o chat"): uma página de chat no navegador do telefone,
como a do luna-lite, em vez do terminal. `abr servir` sobe um
servidor HTTP mínimo em C11 (só stdlib + sockets POSIX) em
127.0.0.1:8080 e serve a página (caixa de texto, histórico da
conversa, pensamentos recolhíveis por mensagem) e o endpoint
POST /api/chat, que roda o mesmo caminho do `conversar`
(motor cognitivo + ambiente mental + geração) e devolve JSON
com resposta, confiança, estado interno e pensamentos. A
conversa pelo navegador usa e alimenta a mesma memória do
`conversar` (salva depois de cada resposta).

### O que foi feito

- **Servidor HTTP** (`web/server.c`, `web/server.h`):
  `srv_servir(porta, memoria, base, modelo)` — carrega
  memória, base e modelo igual ao `conversar` (memória em
  `memoria.txt`, base em `data/conceitos.txt` importada para
  o longo prazo, `conversa.bin` quando existe); `socket` +
  `bind` em 127.0.0.1 + `listen` + loop de `accept`
  sequencial, sem threads, `Connection: close`,
  `SO_REUSEADDR` e `MSG_NOSIGNAL` (o cliente fechar não
  mata o servidor). Porta padrão 8080, validada (1–65535).
- **Rotas**: `GET /` (a página, 2442 bytes, `text/html;
  charset=utf-8`); `POST /api/chat` (corpo `{"mensagem":
  "..."}` → JSON `{"resposta", "confianca", "estado",
  "pensamentos": [{"tipo", "confianca", "texto"}]}`);
  erros honestos em JSON (`{"erro": "..."}` com 400/404/
  500 — mensagem vazia, rota desconhecida, falha ao
  responder).
- **Página de chat** (`srv_chat_page`, embutida no código
  — funciona em qualquer diretório): pt-BR, chama o usuário
  de Senhor, caixa de texto + botão Enviar, histórico com
  "Senhor:" e "ABR:", e por mensagem um `<details>` com os
  pensamentos e o estado ("pensamentos — estado curioso,
  confiança 0.84"). O JS usa `textContent` (nunca
  `innerHTML` com texto do usuário) e `fetch` para
  /api/chat. CSS embutido, simples, pensado para o celular.
- **Lógica testável, sem socket** (`srv_parse_request`,
  `srv_json_escape`, `srv_extract_mensagem`,
  `srv_build_chat_json`): parse tolerante (CRLF ou LF,
  Content-Length sem diferenciar maiúsculas/minúsculas,
  query fora do caminho); escape JSON que preserva o UTF-8
  do português (só `"`, `\` e controles são escapados) e
  `\uXXXX` de volta para UTF-8 na leitura; a resposta é
  montada a partir do `ChatReply` + `MentResult` do
  `ment_reply` (resposta, confiança, estado com
  `ment_state_name`, pensamentos com
  `cog_thought_kind_name`).
- **Comando** (`main.c`, versão 0.9.2): `abr servir
  [porta] [memoria.txt] [conceitos.txt] [modelo.bin]`
  (padrão: 8080, memoria.txt, data/conceitos.txt,
  conversa.bin); `Makefile` (web/server.c no build e nos
  testes); `README.md` (0.9.2, nova seção, comando e
  estrutura); `MODELO.md` (nova §20).
- **Testes**: 1028 → **1106 checagens (+78)**, 0 falhas —
  novo `teste_servidor()`: parse de GET/POST (CRLF e LF,
  Content-Length maiúsculo/minúsculo, query, malformados),
  escape JSON (aspas, barra, quebra de linha, controle,
  UTF-8, sem caber), extração da mensagem (escapes,
  `\u00e9` → "é", chave errada, malformado), montagem do
  JSON (resposta/confiança/estado/pensamentos, escape,
  lista vazia, sem caber) e a página (HTML, fetch,
  /api/chat, "Digite aqui, Senhor").

### Verificação

- `make clean && make` (`-std=c11 -Wall -Wextra`): **0
  erros, 0 warnings**.
- `./abr --version`: `ABR 0.9.2`.
- `make test`: **1106 ok, 0 falharam**.
- **Ao vivo** (servidor em 127.0.0.1:8080, com
  `conversa.bin` treinado): `GET /` → HTTP 200,
  text/html, 2442 bytes, com "conversar com o Senhor",
  "/api/chat" e "Digite aqui, Senhor"; `POST /api/chat`
  "oi" → "oi, senhor." (calmo, 0.95); "eai como vai" →
  "vou bem, senhor." (curioso, 0.84 — a gíria foi
  expandida para "e aí como vai" nos pensamentos); "2+2"
  → "2 + 2 = 4, Senhor." (calmo, 1.00, pensamento "conta
  calculada"); "o que é a Terra?" → o fato completo com
  **29 pensamentos** (curioso, 1.00, incluindo o encadeado
  "Terra se relaciona com poeira (por meio de Marte)");
  `GET /nao-existe` → 404 `{"erro": "não encontrado"}`;
  mensagem vazia → 400 `{"erro": "mensagem vazia"}`.
  A memória foi salva a cada resposta (`memoria-teste-
  web.txt`: 6 conceitos no longo prazo, 14 associações,
  confirmados com `abr memoria`).
- **Correção no caminho**: o teste do POST contava o
  corpo com 27 e depois 30 bytes — o corpo tem 29 ("oi,
  tudo bem?" tem 13 letras); o teste é que estava errado,
  não o parse. E um probe de depuração imprimiu lixo por
  causa da ordem de avaliação dos argumentos do `printf`
  (não era o servidor).

### Limites da v0.9.2

- Servidor sequencial: duas abas ao mesmo tempo atendem
  uma depois da outra; sem streaming — a resposta só
  aparece quando o `ment_reply` termina.
- Sem HTTPS/autenticação: só 127.0.0.1; quem tiver acesso
  ao aparelho fala com o ABR (igual ao `luna serve`).
- A página é estática: recarregar limpa a tela (a memória
  fica no servidor, em `memoria.txt`).
- Resposta JSON limitada a 64 KiB (com 29 pensamentos,
  ainda sobra; se estourar, vira 500).

## v0.9.1 — 2026-12-07

Melhorar a conversa — o que o Sergio pediu depois de testar o
`conversar` no telefone ("não responde"): "eai como vai"
respondia "vou dormir.", "dormir pq?" respondia "sim, senhor,
o vento sopra na praia." (perdia o fio) e "2+2" respondia "oi
oi, senhor, tudo bem?" (não sabia conta). Três frentes:
gírias e abreviações expandidas + corpus maior, memória da
conversa como contexto da geração, e conta simples calculada
por regra no motor cognitivo. A verificação encontrou e
corrigiu mais dois problemas no caminho (o sinal final com
contexto e o conceito identificado por substring).

### O que foi feito

- **Gírias e abreviações** (`language/giria.c`,
  `language/giria.h`): `giria_expandir` expande 31
  abreviações que o Sergio usa — eai → "e aí", pq → "por
  que", ta/tá → "está", vc → "você", blz → "beleza",
  tbm/tmb → "também", q → "que", c → "você", kd → "cadê",
  to/tô → "estou", vlw, obg, td, hj, mto/mt, oq, cm, dps,
  agr, n, s/ss, nn, pfv/pf, flw, né — só palavra inteira
  (com fronteira de palavra) e sem diferenciar
  maiúsculas/minúsculas ("ta" dentro de "tato" não expande);
  idempotente. A expansão acontece no `cog_ask` (antes de
  interpretar a pergunta — `perguntar`, `pensar` e
  `conversar` entendem a gíria) e no `montar_prompt` (o
  prompt casa com o corpus).
- **Corpus maior** (`data/conversa.txt`, `data/conversa-treino.txt`):
  de 376 linhas / 188 trocas para **582 linhas / 291 trocas**
  (+100 trocas, mais 3 variantes de "tchau"): gírias em forma
  expandida e crua, saudações ("e aí como vai?", "beleza?",
  "tudo certo?"), dia a dia ("o que você está fazendo?",
  "cadê você?", "você está aí?"), a hora honesta ("que horas
  são?" → "não sei a hora, Senhor.", 7 ocorrências — sem
  inventar hora), seguimentos ("vou dormir." → "boa noite,
  Senhor, durma bem.", "dormir por que?" → "porque você está
  com sono, Senhor.") e o fallback de conta por extenso
  ("quanto é dois mais dois?" → "não sei fazer conta com
  números por extenso, Senhor. Escreve com dígitos, por
  favor."). O treino é regenerado com o mesmo `sed`
  (`s/^Senhor: //`, `s/^ABR: //`).
- **Memória da conversa como contexto**
  (`cognition/conversa.c`): `ultimo_contexto` pega a última
  palavra de conteúdo da resposta anterior do ABR (episódio
  "abr disse: ..." da memória episódica) e o
  `montar_prompt_contexto` junta "contexto + fala" antes de
  codificar. Só 1 palavra e só para pergunta (a fala termina
  com "?"): 2 palavras deslocavam a fala curta na janela K=4
  e quebravam padrões fortes ("tchau." virava ", senhor.");
  saudação, despedida e afirmação respondem sozinhas. Sem
  "senhor", sem enchimento e sem dígito solto (não carregam
  tópico). O sinal final ("?" ou ".") é decidido pela fala
  (`preparar_fala`), antes de juntar o contexto.
- **Conta simples por regra** (`cognition/calculo.c`,
  `cognition/calculo.h`): `cog_calcular` detecta aritmética
  na pergunta e CALCULA — "2+2" → "2 + 2 = 4, Senhor.",
  "quanto é 3 + 5?" → "3 + 5 = 8, Senhor.", "5 vezes 4" →
  "5 vezes 4 = 20, Senhor.", "10 / 3" → "10 / 3 = 3,33,
  Senhor.". Operadores `+ - * / x ×` e "mais", "menos",
  "vezes", "dividido por", "sobre"; precedência (* e / antes
  de + e -); decimais com vírgula (até 2 casas); divisão por
  zero responde sem inventar número; data não é conta. Se não
  reconhece, cai no comportamento normal. Testada no
  `cog_ask` ANTES de procurar conceito (resposta com
  confiança 1.0 e o pensamento "conta calculada: ...");
  `CogAnswer.conta` / `ChatReply.conta` marcam a resposta e
  o ambiente mental aceita direto, sem hipótese para testar
  ("simulação: nenhuma hipótese para testar (conta calculada
  pela regra).", estado calmo).
- **Correções encontradas na verificação**:
  `identify_concept` (`cognition/thinking.c`) casava
  enchimento por substring — "dormir por que?" virava fato
  do Gato ("que dorme no sofá") — agora a busca pula
  enchimento (`COG_SUBSTRING_SKIP`); o "o que" sozinho saiu
  dos prefixos de pergunta (sem o verbo, "o que você faz?"
  é pergunta de ação, não de definição); o "não sei" de
  O_QUE/QUEM não dispara quando o alvo é "você" ("o que é
  você?" → "eu sou um cérebro artificial, Senhor."); a
  checagem de palavra conhecida ignora só-enchimento ("e o
  morango?" → "não sei", em vez de gerar qualquer coisa);
  e o teste da rejeição mental trocou o gatilho "a" por
  "azul" (a rede treinada só com "a terra é uma estrela
  azul.").

### Arquivos

- Novos: `language/giria.h`, `language/giria.c`,
  `cognition/calculo.h`, `cognition/calculo.c`.
- Mudados: `cognition/conversa.h`, `cognition/conversa.c`
  (contexto, "?" por pergunta, `conta`, stopwords,
  `preparar_fala`); `cognition/thinking.h`,
  `cognition/thinking.c` (expansão + conta no `cog_ask`,
  `COG_SUBSTRING_SKIP`, sem "o que" sozinho);
  `mental/simulation.c` (aceite direto da conta em
  `ment_ask`/`ment_reply`); `data/conversa.txt`,
  `data/conversa-treino.txt` (582 linhas); `main.c`
  (versão 0.9.1); `Makefile` (giria.c, calculo.c);
  `tests/teste_unidade.c` (`teste_giria`, `teste_calculo`,
  conta e seguimento em `teste_conversa`, conta em
  `teste_mental`); `MODELO.md` (§17.1/§17.2/§17.4/§17.5
  atualizados, nova §19); `README.md` (0.9.1, 582 linhas,
  500 épocas).
- Gerados (não publicados): `conversa.bin` e
  `conversa.bin.ckpt` (treinados com o corpus novo, 500
  épocas).

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.9.1`.
- `make test`: **1028 ok, 0 falharam** (915 -> 1028, +113:
  `teste_giria` 36, `teste_calculo` 36, conversa +31,
  mental +10).
- Treino do modelo de conversa: `./abr treinar
  data/conversa-treino.txt 500 conversa.bin` — 1.898.000
  tokens, vocabulário 369 palavras, perda final 0.72,
  ~30 s. Com 100 épocas (perda 0.81) o modelo subtreina e
  com 300 épocas "tchau" ainda sai errado — 500 épocas é
  o ponto usado para o corpus maior.
- `./abr conversar` roteirizado (os casos exatos que
  falharam no telefone, mais sondas):
  "oi" -> "oi, senhor."; "eai como vai" -> "vou bem,
  senhor." (era "vou dormir."); "vou dormir" -> "boa
  noite, senhor."; "dormir pq?" -> "porque você está com
  sono, senhor." (era "sim, senhor, o vento sopra na
  praia."); "2+2" -> "2 + 2 = 4, Senhor." (regra,
  confiança 1.00); "quanto é 3 + 5?" -> "3 + 5 = 8,
  Senhor."; "blz?" -> "olá, senhor."; "que horas são?" ->
  "não sei a hora, senhor."; "quanto é dois mais dois?"
  -> "não sei fazer conta com números por extenso,
  senhor."; "5 vezes 4" -> "5 vezes 4 = 20, Senhor.";
  "o que você está fazendo?" -> "estou conversando com
  você."; "tchau" -> "tchau." (primeira e última fala).
- Correções durante a verificação: o sinal final era
  decidido pelo texto combinado com o contexto ("Sofá casa
  e aí como vai" ganhava "." e a rede gerava "?") — agora
  é decidido pela fala; 6 repetições idênticas de "tchau."
  vazaram "até logo" para todas as respostas — revertidas
  para 3 variantes; as 8 linhas de conta por extenso
  ensinavam número errado (K=4 perde o primeiro operando:
  "dois mais dois" virou "três mais dois são cinco") —
  trocadas pelo fallback honesto; 2 palavras de contexto
  quebravam "tchau." — reduzido para 1 palavra, só para
  pergunta.
- Sem referências a x86/SSE/AVX/Vulkan/CUDA/GPU no código
  novo; só stdlib + libm; nenhum caminho `/tmp/` novo.

### Limites da v0.9.1

- A conta é só aritmética simples com regra, não
  compreensão: sem parênteses, sem potências, sem
  porcentagem, sem conta por extenso; dois operadores
  seguidos ("2 + -3") não são reconhecidos.
- O contexto é 1 palavra, só para pergunta, e só entra na
  janela K=4 quando a fala é curta; seguimento longo usa o
  padrão do corpus. Pode misturar temas como antes.
- Gíria fora do corpus continua desconhecida: a expansão
  cobre a tabela (§19.1 do MODELO.md); palavra nova que
  não está na tabela nem no vocabulário é ignorada na
  geração, e a fala sem palavra conhecida vira "não sei".
- O corpus maior precisa de mais épocas: 100 épocas
  subtreinam e 300 épocas ainda deixam "tchau" errado;
  500 épocas é o ponto usado (perda 0.72). Com 100 épocas,
  "tchau" vira ", senhor." e "que horas são?" deriva.
- A resposta gerada continua gulosa e pode derivar no meio
  da frase; a resposta é cortada na primeira frase completa
  ("não sei fazer conta..." perde a segunda frase,
  "Escreve com dígitos, por favor."). "tchau" responde só
  "tchau." (curto, mas certo como despedida).
- Pendente (não é desta versão): "quem é o Sergio?" e
  "quem te criou?" ainda caem no "não sei" — o Sergio não
  é um conceito da base; "o que você acha?" e outras
  perguntas de opinião geram do corpus, sem opinião de
  verdade.

### O que ficou para a v0.9.2

Interface de chat (o Sergio pediu): página de chat servida
localmente no telefone (`abr servir`, servidor HTTP pequeno
em C11 em localhost, caixa de chat + respostas +
pensamentos), como o chat web do luna-lite. Depois, na
v0.9.3: treino autônomo — aprender das conversas com ele e
de arquivos .txt novos numa pasta (ele escolheu "os dois").

## v0.9.0 — 2026-12-07

Ambiente mental (etapa 11 do plano): simular e testar
pensamentos ANTES de responder, com estados internos. O ABR
gera respostas candidatas (hipóteses), avalia cada uma por
regras simples e documentadas, e só então responde — ou
descarta e tenta outra. Se nenhuma passa, a resposta é o "não
sei" honesto, com o motivo visível. Junto vem o encadeamento
de inferências (R2–R4, que ficaram para depois na v0.7.0) e a
sugestão do modelo virando frase, não só 1 token.

### O que foi feito

- **Regras R2, R3 e R4** (`cognition/reasoning.c`,
  `cognition/reasoning.h`): R2 — categoria compartilhada (0.6,
  "Terra e Marte são da mesma categoria (Planeta)"); R3 —
  relação reversa como fato (0.8, "Terra se relaciona com Marte
  (Marte também se relaciona com Terra)" — a maior confiança
  entre as inferências, porque a relação está escrita na base);
  R4 — propriedade comum (0.6, "Terra e Marte têm solo em
  comum"). Junto com R1 (0.5) e R5 (0.7), o motor agora tem as
  cinco regras.
- **Conceito novo na base** (`data/conceitos.txt`): Marte
  (Planeta, "Marte é um planeta vizinho da Terra.", Solo,
  poeira e crateras, relação Terra) — existe para demonstrar
  R2 (mesma categoria que a Terra), R3 (relaciona a Terra),
  R4 (solo em comum) e o encadeamento. A base agora tem 6
  conceitos.
- **Ambiente mental** (`mental/environment.c`,
  `mental/environment.h`): estados internos derivados
  (calmo/curioso/inseguro/confuso), hipóteses (fato,
  inferência, modelo) e a avaliação por quatro checagens —
  usa_fatos, sem_contradição, confiança_ok, não_vazio — com
  nota e motivo em português. Regra estrita (confiança >= 0.5)
  para perguntas sobre conceitos; regra leve (>= 0.4) para
  conversa livre sem afirmação sobre conceito. Pergunta sobre
  algo que não existe na base nunca passa.
- **Simulação** (`mental/simulation.c`,
  `mental/simulation.h`): `ment_infer_chain` (nível 1 com
  `cog_infer` + nível 2 com R1 sobre as ligações derivadas de
  R2/R3/R4 — "Terra se relaciona com poeira (por meio de
  Marte) — encadeado", confiança 0.4); `ment_model_phrase`
  (gera até 8 tokens com `gen_generate_top3` e corta na
  primeira frase); `ment_ask` (envolve o `cog_ask` e testa as
  hipóteses) e `ment_reply` (envolve o `chat_reply` e testa a
  resposta gerada — se for rejeitada, responde "não sei
  responder isso, Senhor." e registra a rejeição na memória).
- **CLI** (`main.c`, versão 0.9.0): `perguntar`, `pensar` e
  `demo-cognicao` passam pelo ambiente mental (mostram os
  pensamentos, a simulação com as hipóteses e a avaliação, o
  estado interno e a resposta); `conversar` testa a resposta
  antes de dizer; novo `abr demo-mental` (Terra, Marte, Sol,
  abacaxi, senhor + teste de contradição com a hipótese
  inventada "a Terra é uma estrela").

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.9.0`.
- `make test`: **915 ok, 0 falharam** (773 -> 915, +142).
- `./abr demo-mental` (com `conversa.bin` treinado): Terra com
  26 pensamentos (R1–R5 + 2 encadeados + frase do modelo),
  hipótese fato aceita (nota 1.00) e frase do modelo aceita
  ("o que é a lua?", nota 0.90), estado curioso; Marte com a
  frase do modelo aceita ("a terra é um planeta do sistema
  solar", nota 0.90); abacaxi com a frase do modelo testada e
  rejeitada ("não sei, senhor, tudo bem?", nota 0.65 — "não
  usa fatos da base"), estado confuso, resposta "Não encontrei
  'abacaxi' na base de conhecimento."; senhor com a frase
  rejeitada do mesmo jeito; e a hipótese inventada "a Terra é
  uma estrela" rejeitada por contradição (nota 0.40).
- `./abr conversar` (roteirizado): "oi, tudo bem?" -> "tudo
  bem, senhor, e você?" (hipótese aceita pela regra leve, nota
  0.90); "o que é a Terra?" -> fato; "o que é abacaxi?" ->
  "Não sei o que é 'abacaxi', Senhor. Me ensina?"; "tchau" ->
  "tchau, senhor, até logo.".
- Rejeição de ponta a ponta na conversa: com um modelo treinado
  só com "a terra é uma estrela.", a fala "a" gera "terra é uma
  estrela." — testada e rejeitada ("contradiz a base
  ('estrela')"), resposta "não sei responder isso, Senhor." e
  episódio "abr rejeitou a resposta gerada" na memória.
- Comandos antigos continuam iguais: `demo`, `tokens`,
  `gerar -v`, `demo-cognicao`, `demo-memoria` (agora 7 itens no
  longo prazo e 14 associações, com o Marte) e `pensar`.
- Sem referências a x86/SSE/AVX/Vulkan/CUDA/GPU no código novo;
  só stdlib + libm.
- Correções durante a verificação: a checagem de contradição
  marcava "a Terra é um planeta" como contradição porque Marte
  também é Planeta — a categoria do próprio conceito não é
  contradição (é fato); o `ment_reply` sem modelo avaliava a
  resposta honesta do motor como se fosse geração (confiança
  0.00) e a rejeitava — sem modelo não há hipótese para testar;
  o `conversar` imprimia "gerando palavra por palavra:" mesmo
  sem geração. As três com teste de regressão.

### Limites da v0.9.0

- A avaliação confere ancoragem nos fatos e contradição de
  categoria, mas NÃO confere se a frase responde à pergunta:
  "o que é a lua?" é aceita como hipótese para "o que é a
  Terra?" (usa "lua", relação da Terra) — mas perde para o
  fato (nota 1.0) e nunca vira a resposta quando há fato. Sem
  fato, uma frase sobre outra coisa é rejeitada.
- A contradição só enxerga o padrão "<nome> é <categoria de
  outro conceito>": outras formas de contradição passam.
- A frase do modelo é uma continuação da definição (ou da
  pergunta), não uma resposta construída para a pergunta: com
  o modelo de conversa, ela muitas vezes é outra pergunta do
  corpus ("o que é a lua?").
- O encadeamento para no nível 2 por construção (as ligações
  dele apontam para propriedades, que não têm propriedades);
  não há negação, comparação nem contagem.
- Quando a conversa rejeita uma resposta gerada, o episódio
  "abr disse" já foi registrado pelo `chat_reply` com o texto
  gerado; a rejeição é registrada num segundo episódio.
- A sugestão do modelo no `cog_ask` continua sendo 1 token
  (a frase é só no ambiente mental).

### O que ficou para a v1.0.0

Etapas 12–15 do plano: desenvolvimento neural (neurogênese,
poda, plasticidade), runtime e scheduler, integração geral e
testes finais. Depois: transformer com atenção, quando o
vocabulário e o corpus forem maiores.

## v0.8.0 — 2026-12-07

Corpus de dados maior para o modelo pequeno gerar palavras e
conversar — o que o Sergio pediu nas palavras dele: o ABR monta
a resposta palavra por palavra, entende o que o usuário diz e o
que ele mesmo diz, e tem noção do que está processando e
raciocinando antes de responder. Junta a rede autorregressiva
(v0.3.0), o motor cognitivo (v0.7.0) e a memória (v0.6.0) num
modo de conversa que mostra os pensamentos e, palavra por
palavra, as 3 candidatas mais prováveis da rede.

### O que foi feito

- **Corpus de conversa** (`data/conversa.txt`): 376 linhas, 188
  trocas em pt-BR no formato "Senhor: ..." / "ABR: ...",
  escritas para o projeto (nada copiado): saudações e
  despedidas, perguntas e respostas do dia a dia, "quem te
  criou" (Sergio), o que o ABR faz (aprende, lembra, pensa,
  gera), os conceitos da base (Terra, Sol, Lua, gato, café),
  os projetos do Sergio (luna, ABR, Cérebro Neural,
  Minecraft), tempo, comida, casa, dia a dia, animais,
  lugares, sentimentos, pedidos e o "não sei" honesto. As
  respostas chamam o usuário de "Senhor". Os padrões
  principais são repetidos 2–4 vezes com variações (como em
  `data/exemplo.txt`), para o modelo generalizar em vez de
  decorar uma frase só.
- **Treino sem marcadores** (`data/conversa-treino.txt`):
  derivado do diálogo com `sed -e 's/^Senhor: //' -e
  's/^ABR: //'` (376 linhas). Com K=4, os marcadores
  ocupavam 3 dos 4 slots de contexto e a rede quase não via
  o que foi perguntado — com eles, "oi, tudo bem?" gerava
  "sim, senhor, o vento sopra na praia." Sem os marcadores,
  a resposta começa direto depois da pergunta: "oi, tudo
  bem?" -> "tudo bem, senhor, e você?" e "tchau." -> "tchau,
  senhor, até logo.". O arquivo com marcadores continua
  sendo a fonte legível do diálogo; o sem marcadores é só o
  formato de treino. O treino leva ~4 s (100 épocas, perda
  0.73, vocabulário 317 palavras).
- **Geração verbosa** (`language/generation.c`,
  `language/generation.h`): `gen_generate_top3` — a geração
  gulosa da v0.3.0, mas cada passo guarda as 3 palavras mais
  prováveis com as probabilidades (`GenStep`); a escolhida é
  sempre a de maior probabilidade (argmax). `gen_encode_prompt`
  codifica o prompt só com palavras do vocabulário (palavra
  nova é ignorada, não entra no vocabulário nem mexe nos
  pesos). `gen_cut_sentence` corta a geração na primeira
  frase completa (primeiro ".", "?" ou "!" — incluído — ou
  antes de "senhor" ":" / "abr" ":", o próximo turno).
- **Conversa gerativa** (`cognition/conversa.c`,
  `cognition/conversa.h`): `chat_reply` decide a resposta
  nesta ordem — achou conceito, responde com o fato (como o
  `perguntar`); pergunta "o que é / quem é" sem conceito,
  responde "Não sei o que é '<alvo>', Senhor. Me ensina?"
  (a rede, com K=4, não vê a palavra perguntada — gerar
  seria inventar); fala sem nenhuma palavra conhecida,
  responde "Não sei o que é '<fala>', Senhor."; senão, gera
  palavra por palavra com a rede, a partir da fala (terminada
  com ponto, como no treino — sem sinal final, põe um "."
  para não cair no beco); sem rede, fica a resposta honesta
  do motor cognitivo. A resposta (fato, "não sei" ou gerada)
  vira episódio na memória.
- **CLI** (`main.c`): `abr conversar [memoria.txt]
  [conceitos.txt] [modelo.bin]` reescrito — mostra os
  pensamentos do motor e a resposta (fato / "não sei" /
  geração com as 3 candidatas de cada passo); usa
  `conversa.bin` quando existe e nenhum modelo foi passado
  (sem modelo, responde só com fatos). `abr gerar "texto"
  [n] [modelo] -v` mostra as candidatas (o modo verboso que
  o Sergio pediu para VER a geração). Comandos antigos
  (`/memoria`, `/consolidar`, `/episodios`, `/associar`,
  `/sair`) mantidos.
- **Correção junto** (`cognition/thinking.c`): a busca por
  substring do `identify_concept` aceitava palavra de 2
  letras — "oi" casava com "noite" e "oi, tudo bem?" virava
  a Lua. Agora só palavras com 3 ou mais bytes entram na
  busca (`MODELO.md §16.2`).
- **Testes** (`tests/teste_unidade.c`): +123 checagens —
  **773 no total, 0 falhas** (geração verbosa com
  candidatas ordenadas e escolhida = candidata 0, prompt só
  com palavras conhecidas, corte na primeira frase,
  conversa com fato, geração, "não sei" com o alvo e com
  palavra nova, sem rede, corpus com 376 linhas e treino
  sem marcadores).

### Arquivos

```text
abr/
├── data/conversa.txt, data/conversa-treino.txt
├── language/generation.c, language/generation.h
├── cognition/conversa.c, cognition/conversa.h
├── cognition/thinking.c (correção da busca: 3+ bytes)
├── main.c (conversar reescrito, gerar -v, versão 0.8.0)
├── Makefile (generation.c e conversa.c no build e nos testes)
├── tests/teste_unidade.c
├── MODELO.md (§16.2 corrigido, §17 corpus e conversa)
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.8.0`.
- `./abr treinar data/conversa-treino.txt 100 conversa.bin`:
  100 épocas, ~4 s, perda 0.73, vocabulário 317 palavras.
- `abr conversar` (entrada roteirizada, 6 falas):
  - "oi, tudo bem?" -> gerado "tudo bem, senhor, e você?"
    (passo 1: "tudo" 0.39, "oi" 0.26, "<fim>" 0.22);
  - "o que é a Terra?" -> fato ("A Terra é um planeta do
    Sistema Solar. ...", confiança 1.00);
  - "me fala do gato" -> fato ("O gato é um animal
    doméstico que dorme no sofá. ...");
  - "o que é abacaxi?" -> "Não sei o que é 'abacaxi',
    Senhor. Me ensina?";
  - "morango" (palavra realmente nova, 0 ocorrências no
    corpus) -> "Não sei o que é 'morango', Senhor.";
  - "tchau" -> gerado "tchau, senhor, até logo." (passo 1:
    "tchau" 0.42, "quem" 0.27, "tudo" 0.17).
  Memória salva com 12 episódios (pergunta + resposta por
  fala).
- Combinação nova (prova de geração, não cópia): "o sol
  dorme no sofá" tem 0 ocorrências no corpus e o modelo
  continuou ", senhor, o vento sopra na praia." — é
  geração de verdade, mas a continuação mistura temas
  (ver Limites).
- `make test`: **773 ok, 0 falharam**.
- Correções durante a verificação: com os marcadores de
  turno no treino, a saudação gerava "sim, senhor, o vento
  sopra na praia." (o contexto K=4 ficava sem o conteúdo
  da fala — treino passou a ser sem marcadores); sem ponto
  final no prompt, toda fala caía no beco "é de noite a lua
  brilha?" (o prompt agora termina com ponto); "oi, tudo
  bem?" casava com a Lua por causa de "noite" (busca agora
  exige 3+ bytes); 200 épocas pioraram as respostas (o
  modelo afina os padrões genéricos — "bom dia" — e perde
  os específicos; 100 épocas é o ponto); warning
  `-Wformat-truncation` no `copiar_curto` (agora com
  precisão limitada pelo tamanho do destino).

### Limites da v0.8.0

- Contexto K=4 e geração gulosa: o corpus maior dá mais
  variedade e cobertura, mas o modelo NÃO entende de
  verdade como um modelo grande — ele prevê a próxima
  palavra a partir das últimas 4. A "noção do que está
  fazendo" são os pensamentos explícitos do motor cognitivo
  (o que processou), não consciência.
- A resposta gerada é gramatical e no tema do corpus, mas
  pode derivar para outro padrão no meio da frase: "o sol
  dorme no sofá" continua ", senhor, o vento sopra na
  praia.". Frases longas derivam mais; a resposta é cortada
  na primeira frase completa.
- O "não sei" é um texto fixo (modelo), não gerado: é a
  resposta certa quando o ABR não sabe, e o corpus ensina
  a mesma frase ("não sei, Senhor, me ensina o que é.").
- A sugestão do modelo no `perguntar`, com o modelo de
  conversa, aponta muitas vezes para o marcador de turno:
  a definição não está no corpus de diálogo, então a
  sugestão é ruído — ela não entra na resposta.
- O próximo passo é o ambiente mental (etapa 11), onde o
  motor poderá simular e testar pensamentos antes de
  responder.

## v0.7.0 — 2026-12-07

Etapa 10 do plano: motor cognitivo. Fluxo neural de pensamento
sequencial sobre os módulos que já existiam — conhecimento
(v0.5.0), memória (v0.6.0) e rede autorregressiva (v0.3.0) — sem
reescrever nenhum deles: interpreta a pergunta, identifica o
conceito, recupera os conhecimentos, ativa as associações,
produz pensamentos intermediários explícitos, infere coisas
novas (marcadas como inferência, com confiança) e responde em
português.

### O que foi feito

- **Etapa 10 — Motor cognitivo** (`cognition/`):
  - `cognition/thinking.c` — o fluxo (`cog_ask`): interpretar a
    pergunta (`cog_parse_question`: tipo por prefixo — o que é /
    quem é / onde / como / por quê — e alvo, sem artigo nem
    pontuação final; a comparação ignora maiúsculas/minúsculas
    e acentos, mas o alvo guarda o texto original), identificar
    o conceito (alvo inteiro, pares de palavras, palavras
    soltas, busca por substring), recuperar definição,
    propriedades e relações (pensamentos de fato, confiança
    1.0), lembrar da memória (`mem_recall` no nome do conceito,
    confiança 0.9) e lembrar a definição (`mem_remember`, para
    a segunda pergunta já achar na memória), ativar as
    associações, inferir, pedir a sugestão do modelo (quando
    há rede: a definição como contexto, o melhor token não
    especial vira pensamento de modelo, com a probabilidade
    como confiança) e compor a resposta. A pergunta vira
    estímulo e episódio na memória. Sem conceito, a resposta é
    honesta ("Não encontrei 'X' na base de conhecimento") e
    diz quem se relaciona com X, quando houver. Confiança da
    resposta: 1.0 com definição, 0.8 sem definição (mas com
    categoria/propriedades/relações), 0.5 só com o conceito,
    0.3 sem conceito (mas com quem se relaciona), 0.0 sem nada.
  - `cognition/association.c` — `cog_activate`: reversas
    (quem se relaciona com o alvo, profundidade 1, 0.7),
    transitivas (o que os relacionados relacionam,
    profundidade 2, 0.4) e da memória associativa
    (`mem_recall_assoc`, profundidade 1, 0.6). Nomes repetidos
    entram uma só vez, na menor profundidade; o próprio alvo
    nunca aparece como ligação de si mesmo.
  - `cognition/reasoning.c` — `cog_infer`, duas regras
    documentadas: R1, propriedade transitiva (se A se
    relaciona com B e B tem a propriedade P, sugere A–P,
    confiança 0.5; propriedades que A já tem são ignoradas) e
    R5, menção na definição (se a definição de outro conceito
    menciona A, sugere a ligação, confiança 0.7). R2/R3/R4
    ficam para versões futuras. Toda inferência vai para a
    resposta marcada ("Possível inferência: ... — é uma
    sugestão, não um fato.").
  - Tipos de pensamento (`CogThoughtKind`): fato, memória,
    associação, inferência e modelo; cada um com texto (até
    512 bytes) e confiança. Até 64 pensamentos por resposta,
    64 ligações por ativação, 8 inferências por pergunta.
  - Comandos (`main.c`): `abr perguntar "pergunta" [base]
    [memoria.txt] [modelo.bin]` (uma pergunta só, mostra os
    pensamentos numerados e a resposta com a confiança;
    salva a memória se foi passada); `abr pensar [base]
    [memoria.txt] [modelo.bin]` (modo interativo, `/sair`
    salva a memória); `abr demo-cognicao` (demonstração
    roteirizada com 7 perguntas sobre `data/conceitos.txt`:
    Terra, Sol, gato, Lua, "por que a Terra tem água?",
    café e "o que é o senhor?").
- **Testes** (`tests/teste_unidade.c`): +82 checagens — **650
  no total, 0 falhas** (tipo da pergunta e alvo, identificação
  do conceito, fluxo completo com definição/propriedades/
  relações, inferências R1 e R5, resposta honesta sem
  conceito, associação transitiva Alfa -> Beta -> Gama,
  memória com episódio e lembrar na segunda pergunta,
  sugestão do modelo com probabilidade, perguntas inválidas).

### Arquivos

```text
abr/
├── cognition/thinking.c, cognition/thinking.h
├── cognition/reasoning.c, cognition/reasoning.h
├── cognition/association.c, cognition/association.h
├── main.c (perguntar, pensar, demo-cognicao, versão 0.7.0)
├── Makefile (cognition/*.c no build e nos testes)
├── MODELO.md (§16 motor cognitivo)
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-Wall -Wextra`): **0 erros,
  0 warnings**.
- `./abr --version`: `ABR 0.7.0`.
- `./abr demo-cognicao`: 7 perguntas, todas com os fatos
  certos — Terra ("planeta do Sistema Solar", com inferências
  "Terra se relaciona com Luz/calor/energia (por meio de Sol)"
  e "Lua menciona Terra na definição"), Sol ("estrela no centro
  do Sistema Solar", com "Sol lembra vida/água" indireto),
  gato ("animal doméstico que dorme no sofá"), Lua ("satélite
  natural da Terra"), "por que a Terra tem água?" (responde com
  a definição da Terra), café ("bebida forte e quente") e "o
  que é o senhor?" (resposta honesta: "Não encontrei 'senhor'
  na base de conhecimento, mas Gato, Café se relaciona(m) com
  senhor.", confiança 0.30).
- `abr pensar` (entrada roteirizada): café e "o senhor?"
  respondidos igual à demo; `/sair` sai.
- `abr perguntar` com modelo treinado (`treinar
  data/exemplo.txt 100` + `perguntar "o que é a Terra?"
  data/conceitos.txt memoria.txt modelo.bin`): pensamento de
  modelo "o modelo sugere a continuação 'o' (prob. 0.98)" e a
  memória salva com 1 episódio; `abr memoria` mostra o
  episódio "pergunta: o que é a Terra?".
- `make test`: **650 ok, 0 falharam**.
- Correções durante a verificação: o alvo aparecia como
  ligação de si mesmo nas transitivas ("Terra lembra Terra"
  — agora é ignorado); o vetor de probabilidades era
  alocado antes de codificar a definição, mas a codificação
  pode crescer o vocabulário (agora é alocado depois);
  warnings `-Wformat-truncation` em três `snprintf` (agora
  com precisão limitada) e includes que faltavam
  (`tokenizer.h` em `thinking.c`, `stdio.h` em
  `reasoning.c` e `association.c`).

### Limites da v0.7.0

- As inferências são só R1 e R5: não há encadeamento
  (inferência sobre inferência), negação, comparação nem
  contagem.
- O tipo da pergunta não muda a resposta: "onde está a Lua?"
  responde com a definição da Lua, como "o que é a Lua?" — o
  tipo só aparece no pensamento inicial.
- A sugestão do modelo é um token só, não uma frase: ela
  mostra o que a rede prevê depois da definição, mas não
  entra na resposta.
- A pergunta é interpretada por prefixo, não por gramática:
  perguntas fora do padrão ("a Terra é um planeta?") caem em
  `COG_OUTRO` e o alvo vira a pergunta inteira.
- Capacidades fixas: 64 pensamentos por resposta, 64 ligações
  por ativação, 8 inferências por pergunta, 4 conceitos por
  menção no "não encontrei".
- O motor não escreve na base de conhecimento: aprender
  continua sendo `abr aprender` (etapa 8).

## v0.6.0 — 2026-12-07

Etapa 9 do plano: sistema de memória. Seis tipos de memória sobre
a base de conhecimento da v0.5.0 — sensorial (estímulos recentes
com expiração), curto prazo (temporário, consolida com uso), longo
prazo (conhecimentos consolidados), associativa (ligações "A lembra
B" com força), episódica (experiências em ordem) e contextual (a
atividade atual) — com persistência em arquivo.

### O que foi feito

- **Etapa 9 — Sistema de memória** (`memory/memory.c`):
  - Relógio interno de ticks (`mem_tick`): o tempo é um contador,
    não o relógio do sistema — o comportamento é determinístico e
    testável. Estímulo sensorial expira após 5 ticks
    (`MEM_SENSORIAL_TTL`); sensorial guarda os últimos 8 estímulos.
  - Curto prazo (16 itens): texto igual não duplica — conta como
    mais um uso (a comparação não diferencia maiúsculas/minúsculas
    nem acentos, mesma dobra do tokenizador, `MODELO.md §11.2`).
  - Lembrar (`mem_recall`): busca por palavra (substring) no curto
    prazo e depois no longo prazo; cada item devolvido ganha +1 uso
    (relembrar fortalece — é o que alimenta a consolidação).
  - Consolidação (`mem_consolidate`): itens do curto prazo com 3
    ou mais usos vão para o longo prazo (cópia, idempotente —
    consolidar de novo não conta como uso nem consolida de novo).
  - Associações (`mem_associate` / `mem_recall_assoc`): dirigidas
    ("gato" -> "sofá" não cria "sofá" -> "gato"), força 1.0 na
    criação e +1.0 a cada reforço, devolvidas por força (maior
    primeiro).
  - Episódios (`mem_episode`): o que aconteceu, com o tick, em
    ordem (64 no máximo; quando cheio, o mais antigo sai).
  - Contexto (`mem_set_context` / `mem_context`): a atividade
    atual, um texto só.
  - Troca de atividade (`mem_new_activity`): esvazia o sensorial,
    o curto prazo e o contexto; longo prazo, associações e
    episódios ficam.
  - Importar a base (`mem_import_kb`): cada conceito vira um fato
    no longo prazo ("Nome: definição") e cada relação vira uma
    associação (nome -> relação). Importar de novo não duplica.
  - Persistência (`mem_save` / `mem_load`): formato de texto
    versionado `[MEMORIA ABR 1]` com seções `[LONGO]`,
    `[EPISODIO]` e `[ASSOCIACAO]`; só o longo prazo, os episódios
    e as associações são persistidos (sensorial, curto prazo e
    contexto são transitórios por desenho). Ida e volta exata —
    salvar, carregar e salvar de novo não muda nada, byte a byte.
  - Comandos (`main.c`): `abr demo-memoria` (demonstração
    roteirizada: estímulos, lembrar, associações, consolidação,
    episódio, expiração, importar conceitos, persistir/recarregar,
    nova atividade); `abr conversar [memoria.txt]
    [conceitos.txt]` (conversa interativa com memória: cada fala é
    um estímulo e um episódio; o ABR lembra dos fatos e das
    associações que as palavras da frase puxam; comandos
    `/memoria`, `/consolidar`, `/episodios`, `/associar A B`,
    `/sair` — salva ao sair); `abr memoria [memoria.txt]`
    (mostra o estado da memória salva).
  - No `abr conversar`, só palavras com 3 ou mais bytes entram no
    lembrar ("o", "a", "de", "é" batem em quase tudo e só fazem
    barulho) e o mesmo fato não é mostrado duas vezes na mesma
    fala.
- **Testes** (`tests/teste_unidade.c`): +140 checagens — **568 no
  total, 0 falhas** (sensorial com TTL e capacidade, curto prazo
  com dedupe e capacidade, lembrar com usos, consolidação
  idempotente, associações dirigidas e por força, episódios com
  tick, contexto e troca de atividade, importação da base,
  persistência com ida e volta exata e arquivo inválido).

### Arquivos

```text
abr/
├── memory/memory.c, memory/memory.h
├── main.c (demo-memoria, conversar, memoria, versão 0.6.0)
├── Makefile (memory/memory.c no build e nos testes)
├── MODELO.md (§15 sistema de memória)
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-Wall -Wextra`): **0 erros,
  0 warnings**.
- `./abr --version`: `ABR 0.6.0`.
- `./abr demo-memoria`: sensorial com 3 estímulos, lembrar "gato"
  acha o fato, associação "gato -> sofá" com força 2.0,
  consolidação leva 1 item para o longo prazo, sensorial expira
  depois de 6 ticks, 5 conceitos importados (longo prazo com 6),
  persistir/recarregar com 6 no longo prazo, 1 episódio e 13
  associações, nova atividade esvazia os transitórios e mantém os
  duráveis.
- `abr conversar` (entrada roteirizada, com `data/conceitos.txt`):
  lembra "Gato: O gato é um animal doméstico que dorme no sofá."
  e as associações "Gato -> Sofá/casa/senhor" ao falar de gato;
  `/consolidar` leva 2 itens para o longo prazo; ao sair, salva
  com longo prazo 7, episódios 3 e associações 13; `abr memoria`
  mostra o estado salvo (transitórios zerados, duráveis intactos).
- `abr treinar` / `abr gerar` / `abr demo` continuam iguais
  (geração com 10 épocas só como fumaça — a coerência com 100
  épocas já foi verificada na v0.3.0).
- `make test`: **568 ok, 0 falharam**.
- Correções durante a verificação: `dup_str` não usado em
  `memory.c` dava warning `-Wunused-function` (removido);
  `strtok_r` é POSIX, não C11 estrito — a divisão de linhas do
  `mem_load` foi reescrita à mão; a consolidação contava como uso
  quando o item já estava no longo prazo (o teste achou — agora
  é idempotente); o `conversar` repetia o mesmo fato várias vezes
  por fala (palavras curtas como "o" batiam em tudo — agora só
  palavras com 3+ bytes lembram e cada fato aparece uma vez por
  fala).

### Limites da v0.6.0

- O relógio é um contador de ticks, não data/hora: não dá para
  saber quando (no relógio) uma memória foi registrada, só em que
  ordem e há quantos ticks.
- As associações são dirigidas e explícitas: nada cria
  associações sozinho a partir do texto (só `mem_associate` e a
  importação da base).
- A busca é por substring, sem stemming: "dormir" não acha
  "dorme" (mas "gato" acha "gatos", porque é substring).
- Capacidades fixas: sensorial 8, curto prazo 16, longo prazo 256,
  associações 128, episódios 64. Quando cheios, os itens mais
  antigos saem (o longo prazo só cresce até o limite).
- A memória não alimenta a rede autorregressiva ainda: lembrar um
  fato não muda o que o modelo gera — isso é o motor cognitivo
  (etapa 10, v0.7.0).

## v0.5.0 — 2026-12-07

Etapa 8 do plano: sistema de conhecimento. Aprendizagem por textos
explicativos estruturados no formato `[CONCEITO]` do plano §6, com
propriedades, relações, busca e frases de treino que alimentam a rede
autorregressiva.

### O que foi feito

- **Etapa 8 — Sistema de conhecimento** (`knowledge/concept.c`):
  - Parser do formato `[CONCEITO]` (Nome, Categoria, Definição,
    Propriedades, Relações): tolerante a espaços em branco, campos
    ausentes, linhas fora dos blocos e fim de arquivo sem
    `[/CONCEITO]`; só o Nome é obrigatório (bloco sem Nome é
    descartado). Listas separadas por `,` e o último item por ` e `
    (o formato do plano: `"Água, atmosfera e solo."`); o ponto final
    do valor é o ponto da frase, não parte do item.
  - Atualização por mesclagem: reler um conceito com o mesmo nome
    atualiza em vez de duplicar — os campos presentes no novo bloco
    substituem os antigos, os ausentes são mantidos. Nomes não
    diferenciam maiúsculas/minúsculas nem acentos (mesma regra do
    tokenizador, `MODELO.md §11.2`).
  - Relações diretas (Terra —relaciona→ Sol) e reversas (quem
    relaciona a Terra); busca por palavra no nome, na definição e
    nas propriedades (substring, sem diferenciar maiúsculas e
    acentos).
  - Persistência no mesmo formato `[CONCEITO]` (ordem canônica dos
    campos; ida e volta exata — salvar, carregar e salvar de novo
    não muda nada, byte a byte).
  - Frases de treino (`MODELO.md §14.5`): cada conceito gera
    definição + "A categoria de {nome} é {categoria}." + "{nome}
    tem {propriedades}." + "{nome} se relaciona com {relações}."
  - Comandos (`main.c`): `abr aprender <arquivo.txt> [base]`
    (padrão: `conceitos.txt`); `abr conceito <nome> [base]`;
    `abr conceitos [base]`; `abr frases <base> [saida]` (padrão:
    `conceitos-treino.txt`); `abr ensinar <base> [modelo]
    [epocas]` (padrão: `abr.bin`, 50 épocas) — treino inicial se
    o modelo não existe, treino contínuo se existe (com o registro
    de hash da v0.4.0: ensinar duas vezes com a mesma base não
    treina de novo, saída 2).
  - `treinar` e `continuar` foram refatorados para
    `treinar_texto_mem` / `continuar_texto_mem` (o `ensinar`
    reusa o mesmo caminho); o comportamento e as mensagens deles
    não mudaram.
- **Dados** (`data/conceitos.txt`): 5 conceitos de exemplo (Terra,
  Sol, Lua, Gato, Café) com propriedades e relações entre eles.
- **Testes** (`tests/teste_unidade.c`): +76 checagens — **428 no
  total, 0 falhas** (parser, campos ausentes, atualização sem
  duplicar, relações diretas e reversas, busca, salvar/carregar
  com ida e volta exata, frases de treino, CRLF).

### Arquivos

```text
abr/
├── knowledge/concept.c, knowledge/concept.h
├── data/conceitos.txt
├── main.c (aprender, conceito, conceitos, frases, ensinar, versão 0.5.0)
├── Makefile (knowledge/concept.c no build e nos testes)
├── MODELO.md (§14 sistema de conhecimento)
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-Wall -Wextra`): **0 erros,
  0 warnings**.
- `./abr --version`: `ABR 0.5.0`.
- `./abr aprender data/conceitos.txt`: 5 conceitos aprendidos;
  `abr conceitos` lista os 5; `abr conceito Terra` mostra
  categoria, definição, propriedades, relações (Sol, Lua, vida,
  água), "Na base (2)" e "Também relacionado por (2): Sol, Lua".
- `abr aprender` de novo com o mesmo arquivo: 5 aprendidos, total
  continua 5 (atualiza, sem duplicar).
- `./abr frases conceitos.txt treino.txt`: 20 frases de 5 conceitos.
- `./abr ensinar conceitos.txt conc.bin 100`: treino inicial, perda
  0.1582, 58 palavras; "a terra" gera "a terra é um planeta do
  sistema solar." e "o gato" gera "o gato é um animal doméstico que
  dorme no sofá." — o modelo aprendeu os fatos dos conceitos.
- `abr ensinar` de novo com a mesma base: "texto já treinado neste
  modelo — nada feito.", saída 2.
- `treinar` e `continuar` (refatorados) continuam iguais: "o gato"
  gera "o gato brinca com a bola." e o contínuo com replay mantém
  os temas.
- `make test`: **428 ok, 0 falharam**.
- Correções durante a verificação: um `/*` dentro de um comentário
  em `concept.c` dava warning `-Wcomment` (comentário reescrito);
  o teste do parser esperava 4 propriedades na Terra, mas são 3
  ("água" é uma relação, não propriedade — o teste estava errado,
  não o código); o `conceito` mostrava só as relações que existem
  na base e escondia as demais (agora mostra todas pelo nome, mais
  "Na base (N)"); o parser passou a dividir as listas também no
  " e " final e a tirar o ponto da frase, e a atualização passou
  a mesclar em vez de substituir o conceito inteiro.

### Limites da v0.5.0

- As frases de treino são fixas por conceito: o modelo aprende os
  fatos, mas não aprende a responder perguntas sobre eles — isso é
  o motor cognitivo (etapa 10).
- A qualidade do que o modelo aprende com os conceitos depende do
  treino autorregressivo (contexto K = 4, geração gulosa — ver
  `MODELO.md §12.6`): com poucos conceitos, a geração mistura os
  temas.
- Um item de lista não pode conter " e " como parte do item (é
  tratado como separador) nem ',' (é o outro separador).
- Uma frase de treino por conceito é limitada a ~2 KB (definição
  longa ou muitas propriedades podem fazer a geração falhar).
- Os conceitos vivem só na base em arquivo (`conceitos.txt`); não
  há ainda memória de longo prazo nem associação automática entre
  conceitos novos e antigos (etapa 9, v0.6.0).

## v0.4.0 — 2026-12-07

Etapa 7 do plano: treinamento inicial e contínuo. O treino inicial
(`abr treinar`) continua igual; o novo é o contínuo — carregar um
modelo salvo e continuar treinando com textos novos, sem apagar o
que já aprendeu.

### O que foi feito

- **Etapa 7 — Treinamento contínuo** (`training/continuous.c`):
  - `abr continuar <modelo> <novo.txt> [epocas] [saida] [replay.txt]`
    (padrão: 50 épocas, atualiza o modelo no lugar): carrega pesos +
    vocabulário, treina o texto novo com lr reduzida à metade
    (`CONT_LR_FACTOR = 0.5`, restaurada depois) e mistura replay
    opcional (texto antigo concatenado antes do novo, uma sequência
    por época). Palavras novas entram no vocabulário e as matrizes
    crescem junto, sem zerar os pesos antigos.
  - Registro de textos treinados: o hash FNV-1a (64 bits) de cada
    texto fica guardado no modelo e é salvo no arquivo (weights.bin
    v2, abaixo). O `continuar` recusa um texto já treinado (nada
    feito, saída 2 no CLI). O `treinar` também registra o hash do
    texto inicial.
  - Checkpoints: o treino é feito em blocos de 10 épocas e o modelo
    é salvo em `<saída>.ckpt` depois de cada bloco, no treino
    inicial e no contínuo.
  - `abr retomar <checkpoint> <texto.txt> [epocas] [saida]`
    (padrão: 50 épocas): carrega o checkpoint e treina mais épocas
    com o mesmo texto, com a lr do modelo (sem reduzir) e sem
    recusar texto já registrado — é o mesmo treino continuando.
  - `abr info <modelo>`: mostra contexto, dimensão, lr,
    vocabulário, épocas, tokens e textos treinados.
  - Formato weights.bin v2 (`network/autoregressive.c`): a v1 mais o
    registro de hashes no fim (u32 quantidade + u64 por hash). A
    carga aceita v1 e v2: um modelo v1 (da v0.3.0) carrega
    normalmente, com o registro vazio; salvar um v1 carregado o
    regrava como v2. Ver `MODELO.md §13`.
- **Dados** (`data/exemplo2.txt`): 24 frases em português sobre rio,
  mar, praia, pássaro e vento, com padrões repetidos, para demonstrar
  o treino contínuo.
- **Testes** (`tests/teste_unidade.c`): +71 checagens — **352 no
  total, 0 falhas** (hash FNV-1a, registro, codificação com
  `<bos>`/`<fim>`, treino em blocos com checkpoint, duplicata
  recusada, retomada, arquivo v1 antigo carregando e regravado como
  v2, retenção com replay sem contaminação entre os temas).

### Arquivos

```text
abr/
├── training/continuous.c, training/continuous.h
├── network/autoregressive.c, network/autoregressive.h (v2 + registro)
├── data/exemplo2.txt
├── main.c (continuar, retomar, info, checkpoints no treinar, versão 0.4.0)
├── Makefile (training/continuous.c no build e nos testes)
├── MODELO.md (§13 treinamento contínuo)
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.4.0`.
- `./abr treinar data/exemplo.txt 100`: igual à v0.3.0 (21500 tokens,
  vocabulário 56, perda 0.2284), mais checkpoint em `abr.bin.ckpt` e
  `abr info` mostrando 1 texto treinado.
- `./abr continuar abr.bin data/exemplo2.txt 50 abr2.bin
  data/exemplo.txt` (com replay): 150 épocas, vocabulário 85,
  perda 0.4097, 2 textos treinados. Gerações: "o rio é fundo e
  calmo.", "o mar é azul e fundo.", "o gato dorme no sofá." e "o
  café é forte e quente." — tema novo aprendido e tema antigo
  mantido.
- `./abr continuar abr3.bin data/exemplo2.txt 50` (duplicado):
  "texto já treinado neste modelo — nada feito.", saída 2.
- `./abr retomar abr.bin.ckpt data/exemplo.txt 10 retomado.bin`:
  100 -> 110 épocas, perda 0.2173, "o gato dorme no sofá. o gato
  come ração de manhã."
- Modelo v1 da v0.3.0 carrega normal (registro vazio) e gera igual
  ("o gato dorme no sofá. o gato brinca com a bola.").
- `make test`: **352 ok, 0 falharam**.
- Correções durante a verificação: a primeira versão do teste de
  retenção usava textos de 2 frases e esperava "brilha" depois de
  "a lua" — mas "a lua é" também existe no texto, e com corpus tão
  pequeno o modelo gerou "no" (o teste estava errado, não o código:
  os textos do teste passaram a repetir as frases como os arquivos
  `data/exemplo*.txt`, e as checagens passaram a aceitar as duas
  continuações válidas e a proibir contaminação entre os temas).

### Limites da v0.4.0

- **A taxa reduzida sozinha NÃO basta.** Verificado: sem replay,
  depois de continuar com `data/exemplo2.txt`, o modelo misturou os
  temas ("o gato no mar. a chuva cai no rio.", "o café é azul e
  fundo."). Com replay, os dois temas ficam. A recomendação é sempre
  passar o texto antigo como replay no `continuar` (ver
  `MODELO.md §13.6`).
- Com corpus muito pequeno (2 frases por tema), o modelo pode
  misturar os ramos do mesmo prefixo ("a lua" gerou "bonita" em vez
  de "brilha" ou "é") — com os arquivos `data/exemplo*.txt` (padrões
  repetidos) a geração fica coerente.
- O hash detecta só o arquivo byte a byte idêntico: o mesmo conteúdo
  com outra formatação não é detectado como duplicata.
- O checkpoint é um único arquivo (`<saída>.ckpt`): cada bloco
  sobrescreve o anterior (não há histórico de checkpoints).
- O treino contínuo sempre treina o texto inteiro de novo a cada
  chamada (não há treino por partes de um arquivo grande); o arquivo
  de treino continua limitado a 1 MB.
- Sem sistema de conhecimento ainda (etapa 8, v0.5.0) e sem o resto
  do armazenamento híbrido (só weights.bin v2).

## v0.3.0 — 2026-12-07

Etapa 6 do plano: rede autorregressiva (previsão do próximo token
sobre o vocabulário, com treino, geração e salvamento dos pesos). O
tokenizador e o vocabulário da v0.2.0 foram usados como estão.

### O que foi feito

- **Etapa 6 — Rede autorregressiva** (`network/autoregressive.c`):
  modelo log-linear com embeddings treináveis (ver `MODELO.md §12`):
  oculta = média ponderada por recência dos embeddings dos últimos
  K = 4 tokens; logits = W·h + b; softmax; treino por SGD com
  entropia cruzada (um passo por posição do texto). Pesos iniciais
  uniformes em [-0.1, 0.1] com PRNG determinístico (semente fixa) —
  o treino é reproduzível.
  - Tokens especiais `<bos>` (id 0) e `<fim>` (id 1), reservados pelo
    treino; a geração é gulosa (argmax) e para em `<fim>`.
  - Salvamento e carga em formato weights.bin v1 (magic "ABRW",
    versão, K, D, V, contadores, vocabulário e matrizes em float32),
    base do `weights.bin` do plano §13. A carga valida o magic, a
    versão e os limites, e reconstrói a rede e o vocabulário com os
    mesmos ids.
  - A média ponderada por recência (em vez da média simples) foi
    decisão de verificação: com média simples o modelo virava
    saco-de-palavras e confundia "o café" com "o gato"; com o peso
    maior para o token mais recente, todos os prompts do exemplo
    geram frases coerentes.
- **CLI** (`main.c`): `abr --version` mostra "ABR 0.3.0";
  `abr treinar <arquivo.txt> [epocas] [saida]` (padrão: 100 épocas,
  `abr.bin`; arquivo de treino até 1 MB) e
  `abr gerar "texto" [n_tokens] [modelo]` (padrão: 20 tokens,
  `abr.bin`).
- **Dados** (`data/exemplo.txt`): 32 frases em português com padrões
  repetidos (o gato, o café, o abr, a rede, a lua, o sol) para treinar
  e demonstrar.
- **Testes** (`tests/teste_unidade.c`): +58 checagens — **281 no
  total, 0 falhas** (previsão segue o padrão treinado, perda cai com
  as épocas, geração só com ids válidos, salvar/carregar preserva as
  probabilidades e a geração, erros de arquivo).

### Arquivos

```text
abr/
├── network/autoregressive.c, network/autoregressive.h
├── data/exemplo.txt
├── main.c (treinar, gerar, versão 0.3.0)
├── Makefile (network/autoregressive.c no build e nos testes, -lm)
├── MODELO.md (§12 rede autorregressiva)
├── MELHORIAS-ABR.md
└── README.md
```

### Verificação (feita por mim)

- Build do zero (`make clean && make`, `-std=c11 -Wall -Wextra`):
  **0 erros, 0 warnings**.
- `./abr --version`: `ABR 0.3.0`.
- `./abr treinar data/exemplo.txt 100`: 21500 tokens treinados,
  vocabulário 56 palavras, perda média 0.23, modelo salvo em
  `abr.bin`.
- `./abr gerar "o gato" 12`: "o gato dorme no sofá. o gato brinca
  com a bola."; "o café" -> "o café é forte e quente. o café acorda
  o senhor de manhã"; "o abr" -> "o abr aprende com o texto. o abr
  gera texto novo."; "a rede" -> "a rede aprende com os dados. o
  texto ensina a rede."; "a lua" -> "a lua é bonita de noite. o sol
  nasce de manhã."
- `./abr demo` e `./abr demo-vivo`: inalterados.
- `make test`: **281 ok, 0 falharam**.
- Correções durante a verificação: faltava `-lm` no link (expf/log)
  — adicionado ao Makefile; a média simples do contexto confundia
  prompts parecidos — trocada por média ponderada por recência
  (MODELO.md §12.2); o teste da soma das probabilidades usava
  tolerância 1e-9, mas float32 soma com erro ~1e-7 — ajustado para
  1e-6; a janela deslizante da geração era alocada com
  contexto + max_tokens, mas o prompt pode ser maior — corrigido
  para prompt + max_tokens.

### Limites da v0.3.0

- Contexto curto (K = 4): o modelo só vê os últimos 4 tokens — sem
  memória de longo alcance e sem atenção; transformer/atenção ficam
  para versões futuras.
- Geração gulosa: pode repetir trechos e não tem amostragem por
  temperatura; a qualidade depende do corpus (com 32 frases, o
  modelo decora os padrões — com texto variado, a geração mistura
  mais).
- Sem treinamento contínuo ainda: `treinar` sempre começa do zero
  (não carrega um modelo existente para continuar); isso é a etapa 7
  (v0.4.0).
- Sem o resto do armazenamento híbrido: só pesos + vocabulário
  (weights.bin v1); metadata.json, neurons.bin, memory.bin e o
  resto do plano §13 vêm depois.
- A busca no vocabulário continua linear (adequada a vocabulários
  pequenos).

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

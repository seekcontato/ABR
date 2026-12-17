# ABR — Assistente Bioinspirado Reativo

*(Artificial Brain Runtime)*

O ABR é o assistente pessoal do Sergio, inspirado no Jarvis: conhece o próprio nome,
aprende, lembra e conversa — e aprende com cada conversa, gerando as próprias palavras.

Cérebro artificial completo em C11, CPU, baixo consumo de memória,
feito para rodar no Termux/Android. Sem dependências externas — só stdlib.

O plano completo está em [PLANO.md](PLANO.md) (v0.5, 15 etapas).
O modelo matemático está em [MODELO.md](MODELO.md).
O histórico de versões está em [MELHORIAS-ABR.md](MELHORIAS-ABR.md).

## Versão atual: 0.9.3

Etapas 1–11 do plano: especificação, modelo matemático neural,
Núcleo Neural, Sistema Neural Vivo, tokenizador + vocabulário,
rede autorregressiva (previsão do próximo token, treino, geração
e salvamento dos pesos), treinamento contínuo (continuar treinando
um modelo salvo com textos novos, sem apagar o que já aprendeu,
com checkpoints), sistema de conhecimento (aprendizagem por textos
estruturados `[CONCEITO]`, com propriedades, relações, busca e
frases de treino para a rede), sistema de memória (seis tipos de
memória com consolidação, associações, episódios e persistência),
motor cognitivo (interpretar perguntas, identificar conceitos,
recuperar conhecimentos, ativar associações, inferir e responder
em português, mostrando os pensamentos intermediários), conversa
gerativa (corpus de conversa em pt-BR com 582 linhas, geração
palavra por palavra com as 3 candidatas visíveis e resposta com
fato, "não sei" ou texto gerado) e ambiente mental (simular e
testar pensamentos antes de responder, com hipóteses avaliadas
por regras, encadeamento de inferências R2–R4 e estados internos
calmo/curioso/inseguro/confuso). A v0.9.1 melhora a conversa:
gírias e abreviações expandidas (eai, pq, vc, blz), contexto da
conversa como memória (a última palavra da resposta anterior,
só para pergunta), conta simples calculada pela regra ("2+2"
→ "2 + 2 = 4, Senhor.") e corpus com 582 linhas. A v0.9.2 é a
interface de chat web: `abr servir` sobe um servidor HTTP
mínimo em 127.0.0.1:8080 e serve uma página de chat no
navegador do telefone (caixa de texto, histórico, pensamentos
recolhíveis por mensagem), com o mesmo caminho do `conversar`
(motor cognitivo + ambiente mental + geração) por trás do
endpoint POST /api/chat. A v0.9.3 é o treino autônomo: o ABR
aprende sozinho com as conversas (log em `data/conversas.txt`,
treina a troca validada — a resposta corrigida não entra no
treino) e com textos `.txt` novos jogados em `data/novos/`
(`abr observar`, que treina cada um e move para
`data/novos/treinados/`; o `servir` varre a pasta ao iniciar).
Falta o desenvolvimento neural, o
runtime e a integração geral — isso vem nas próximas versões
(ver "O que falta" abaixo).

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

## O que a rede autorregressiva faz

- **Rede** (`network/autoregressive.c`): prevê o próximo token sobre
  o vocabulário. Modelo log-linear (ver `MODELO.md §12`): oculta =
  média ponderada por recência dos embeddings dos últimos 4 tokens;
  logits = W·h + b; softmax. Treino por SGD com entropia cruzada
  (taxa 0.1, pesos iniciais determinísticos). Tokens especiais
  `<bos>` (id 0) e `<fim>` (id 1). Geração gulosa (argmax), parando
  em `<fim>`.
- **Pesos** (weights.bin v3): salva e carrega rede + vocabulário em
  arquivo binário (magic "ABRW"), base do `weights.bin` do plano §13.
  A v3 guarda o modo do modelo (palavras ou caracteres) e o registro
  de hashes dos textos treinados; v1 e v2 continuam carregando
  (sempre modo palavras, v1 com o registro vazio).
- **Modo caracteres** (ver `MODO-CARACTERES.md`): `abr treinar
  <arquivo.txt> [epocas] [saida] --char` treina um modelo que gera
  letra por letra, com vocabulário fixo de 129 tokens (alfabeto de
  127 caracteres: letras com acentos do pt-BR, números, pontuação,
  símbolos matemáticos e 20 emojis, 1 token por codepoint UTF-8).
  Checkpoint antigo do alfabeto de 62 carrega com migração
  automática para 129 (ids antigos intactos). Nos demais comandos (`continuar`, `retomar`, `gerar`,
  `conversar`), `--char` só valida o modo do arquivo — o modo salvo
  é que manda.
- **Geração no cérebro** (ver `CEREBRO-GERACAO.md`): com modelo
  de caracteres, `abr gerar`, `abr conversar` e `abr servir`
  importam o modelo para dentro do núcleo e geram a partir da
  ativação dos neurônios, sem consultar a tabela — é o padrão
  (requisito do Sergio: resposta gerada pelos neurônios).
  `--sem-cerebro` volta para a tabela (comparação/depuração).
  Modo temporal por padrão (`ABR_CEREBRO_MODO=uniforme` alterna).
  Com 129 saídas, a MLP que cabe no bloco de ativação em K=16 é
  H≤16 (`--mlp=16`).
  Veredito medido: com a camada MLP (abaixo), a prova do "kkk"
  passa nos dois modos e o "oi" não vaza mais "risada", mas
  depois da primeira frase cérebro e tabela ainda garbleiam.
- **Camada escondida MLP** (ver `CEREBRO-GERACAO.md` e
  `MODELO.md` §13.5d): `--mlp[=H]` em treinar/continuar/retomar
  ativa uma camada escondida tanh sobre a média de contexto
  (formato v5; sem número, H = dimensão, inicialização
  identidade que parte da função atual). No cérebro, cada
  unidade escondida vira um grupo de neurônios com limiares
  diferentes (escada do tanh) — o modelo continua morando
  inteiro dentro do núcleo. `--dim=N` em treinar cria o modelo
  com outra dimensão (padrão 16 palavras / 64 caracteres).
  `--lr=X` em continuar/retomar troca a taxa do ajuste fino
  (modelo já afiado pede lr bem menor que a do treino original;
  a lr nova fica salva no modelo).
- **Treino e geração** (`main.c`): `abr treinar <arquivo.txt>
  [epocas] [saida]` treina com um texto e salva o modelo (padrão:
  100 épocas, `abr.bin`); `abr gerar "texto" [n_tokens] [modelo]`
  gera texto a partir de um prompt (padrão: 20 tokens). O corpus
  de treino é o dataset do Sergio (`data/dataset-v1.txt`,
  convertido para `data/dataset-v1-treino.txt` por
  `tools/converter_dataset.py`): 2.862 perguntas e respostas em
  pt-BR.

## O que o treinamento contínuo faz

- **Continuar** (`training/continuous.c`): carrega um modelo salvo e
  treina com um texto novo, sem apagar o que já aprendeu (ver
  `MODELO.md §13`). Taxa de aprendizagem reduzida à metade no
  contínuo; mistura (replay) opcional de um texto antigo a cada
  época; o hash (FNV-1a) de cada texto treinado fica registrado no
  modelo e o `continuar` recusa um texto já treinado (nada feito,
  saída 2); checkpoints a cada 10 épocas em `<saída>.ckpt`, e
  `abr retomar <checkpoint> <texto> [epocas] [saida]` continua um
  treino interrompido.
- **Comandos**: `abr continuar <modelo> <novo.txt> [epocas] [saida]
  [replay.txt]` (padrão: 50 épocas, atualiza o modelo); `abr retomar
  <checkpoint> <texto.txt> [epocas] [saida]` (padrão: 50 épocas);
  `abr info <modelo>` mostra contexto, dimensão, lr, vocabulário,
  épocas, tokens e textos treinados.
- **Exemplo**: continuar um modelo com um texto novo usando o
  dataset como replay (`abr continuar conversa.bin novo.txt 50
  conversa2.bin data/dataset-v1-treino.txt`) aprende o tema novo
  e mantém o antigo. Sem replay, o modelo mistura os temas — o
  replay é o que garante a preservação (ver `MODELO.md §13.6`).

## O que o sistema de conhecimento faz

- **Conceitos** (`knowledge/concept.c`): aprendizagem por textos
  explicativos estruturados no formato `[CONCEITO]` (ver `MODELO.md
  §14`): Nome (obrigatório), Categoria, Definição, Propriedades e
  Relações (listas separadas por `,` e o último item por ` e `). O
  parser é tolerante (espaços em branco, campos ausentes, linhas
  fora dos blocos ignoradas); reler um conceito com o mesmo nome
  atualiza (mescla) em vez de duplicar. Nomes não diferenciam
  maiúsculas/minúsculas nem acentos.
- **Relações e busca**: relações diretas (Terra —relaciona→ Sol) e
  reversas (quem relaciona a Terra), e busca por palavra no nome, na
  definição e nas propriedades.
- **Persistência**: a base é salva no mesmo formato `[CONCEITO]`
  (ordem canônica dos campos; ida e volta exata — salvar, carregar e
  salvar de novo não muda nada).
- **Frases de treino**: cada conceito gera frases ("A Terra é um
  planeta do Sistema Solar.", "Terra tem Água, atmosfera e solo.",
  "Terra se relaciona com Sol, Lua, vida e água.") que alimentam a
  rede autorregressiva. `abr frases` salva as frases num arquivo
  (para `abr treinar` / `abr continuar`) e `abr ensinar` treina
  direto com elas — treino inicial se o modelo não existe, treino
  contínuo se existe.
- **Comandos**: `abr aprender <arquivo.txt> [base]` (padrão:
  `conceitos.txt`); `abr conceito <nome> [base]` mostra o conceito
  e suas relações; `abr conceitos [base]` lista a base; `abr frases
  <base> [saida]` (padrão: `conceitos-treino.txt`); `abr ensinar
  <base> [modelo] [epocas]` (padrão: `abr.bin`, 50 épocas).
- **Exemplo**: `data/conceitos.txt` tem 5 conceitos (Terra, Sol, Lua,
  Gato, Café). `abr aprender data/conceitos.txt` aprende os 5;
  `abr ensinar conceitos.txt conc.bin 100` treina a rede com as 20
  frases e "a terra" gera "a terra é um planeta do sistema solar." e
  "o gato" gera "o gato é um animal doméstico que dorme no sofá.".

## O que o sistema de memória faz

- **Seis tipos** (`memory/memory.c`, ver `MODELO.md §15`):
  sensorial (últimos 8 estímulos, expiram após 5 ticks), curto
  prazo (16 itens temporários), longo prazo (256 conhecimentos
  consolidados), associativa (ligações "A lembra B" com força),
  episódica (64 experiências em ordem, com o tick) e contextual
  (a atividade atual).
- **Lembrar**: busca por palavra (substring, sem diferenciar
  maiúsculas/minúsculas) no curto prazo e depois no longo prazo;
  cada item lembrado ganha +1 uso (relembrar fortalece).
- **Consolidação**: itens do curto prazo com 3 ou mais usos vão
  para o longo prazo (cópia, idempotente).
- **Associações**: dirigidas ("gato" -> "sofá" não cria "sofá" ->
  "gato"), força 1.0 na criação e +1.0 a cada reforço, devolvidas
  por força (maior primeiro).
- **Importar a base**: cada conceito vira um fato no longo prazo
  ("Nome: definição") e cada relação vira uma associação.
- **Persistência**: formato de texto versionado `[MEMORIA ABR 1]`
  (só longo prazo, episódios e associações; sensorial, curto prazo
  e contexto são transitórios). Ida e volta exata. Trocar de
  atividade esvazia os transitórios e mantém os duráveis.
- **Comandos**: `abr demo-memoria` (demonstração roteirizada);
  `abr conversar [memoria.txt] [conceitos.txt]` (conversa
  interativa com memória; comandos `/memoria`, `/consolidar`,
  `/episodios`, `/associar A B`, `/sair` — salva ao sair);
  `abr memoria [memoria.txt]` mostra o estado da memória salva.
- **Exemplo**: `abr conversar memoria.txt data/conceitos.txt`
  lembra "Gato: O gato é um animal doméstico que dorme no sofá."
  e "Gato -> Sofá" quando você fala de gato.

## O que o motor cognitivo faz

- **Pensar em passos** (`cognition/thinking.c`, ver
  `MODELO.md §16`): recebe uma pergunta, detecta o tipo
  (o que é / quem é / onde / como / por quê), extrai o conceito
  perguntado, identifica o conceito na base, recupera a definição,
  as propriedades e as relações, lembra da memória, ativa as
  associações, infere e compõe a resposta em português — mostrando
  cada pensamento intermediário com o tipo e a confiança.
- **Tipos de pensamento**: fato (1.0, da base), memória (0.9),
  associação (0.4–0.7), inferência (0.5–0.7, sempre marcada como
  sugestão, nunca como fato) e modelo (probabilidade do token).
- **Associações** (`cognition/association.c`): reversas
  (quem se relaciona com o alvo, 0.7), transitivas (o que os
  relacionados relacionam, 0.4) e da memória associativa (0.6).
- **Inferências** (`cognition/reasoning.c`): R1 — se A se relaciona
  com B e B tem a propriedade P, sugere A–P (0.5); R2 — A e B têm
  a mesma categoria (0.6); R3 — B relaciona A, então A relaciona B
  (0.8); R4 — A e B têm uma propriedade em comum (0.6); R5 — se a
  definição de outro conceito menciona A, sugere a ligação (0.7).
  O encadeamento (nível 2) é o ambiente mental, abaixo.
- **Sugestão do modelo**: com um modelo treinado, a rede prevê o
  próximo token depois da definição (o melhor token não especial,
  com a probabilidade como confiança).
- **Resposta honesta**: sem conceito, responde "Não encontrei 'X'
  na base de conhecimento" — e diz quem se relaciona com X, se
  houver. A pergunta vira estímulo e episódio na memória.
- **Comandos**: `abr perguntar "pergunta" [base] [memoria.txt]
  [modelo.bin]` (uma pergunta só, mostra os pensamentos);
  `abr pensar [base] [memoria.txt] [modelo.bin]` (modo
  interativo, `/sair` salva a memória); `abr demo-cognicao`
  (demonstração roteirizada com 7 perguntas sobre os conceitos).
- **Exemplo**: `abr perguntar "o que é a Terra?"
  data/conceitos.txt` pensa "pergunta do tipo 'o que é' sobre
  'Terra' → conceito encontrado → definição → propriedades →
  relações → Sol e Lua também se relacionam → Terra se relaciona
  com Luz (por meio de Sol)" e responde "A Terra é um planeta do
  Sistema Solar. Terra tem Água, atmosfera e solo. Terra se
  relaciona com Sol, Lua, vida e água. Possível inferência: Terra
  se relaciona com Luz (por meio de Sol) (confiança 0.5 — é uma
  sugestão, não um fato.)"

## O que a conversa gerativa faz

- **Dataset do Sergio** (`data/dataset-v1.txt`): 2.862 exemplos
  em pt-BR no formato `<|PROMPT|>` pergunta / `<|THINK|>`
  pensamento curto / `<|MINIGPT|>` resposta — ciência, corpo,
  natureza, tecnologia, esporte e dia a dia, respostas curtas e
  diretas. Substituiu os datasets de treino anteriores
  (conversa, exemplo, treino-char, treino-pack4), apagados da
  árvore em 2026-12-13 e recuperáveis no histórico do GitHub.
- **Dataset v2** (`data/dataset-v2-treino.txt`, 2026-12-13):
  8.111 pares, 1.056 KiB — o v1 inteiro + diálogo sob medida
  (`data/dialogo-v2.txt`: saudações, identidade, projetos, dia a
  dia) + corpus público amostrado e limpo
  (`data/corpus-v2-pares.txt`: Corpus Carolina C4AI/USP CC-BY-4.0
  e Wikipédia PT CC BY-SA). Composição, fontes e licenças em
  `data/dataset-v2-README.md`; montagem reproduzível por
  `tools/montar_dataset_v2.py`. É o dataset do `conversa.bin`
  atual (atenção 4/3/96, melhor prova segurada 1,2560; o 20/12
  fez 1,2730 no mesmo dado).
- **Dataset v3 com tags em tudo** (`data/dataset-v3-treino.txt`,
  2026-12-14, decisão do Sergio: "Treinar com tags sem tags ele
  fica bagunçado" / "Tudo"): 8.912 blocos, 1.594 KiB — o v2
  inteiro reestruturado em blocos com marcadores de papel
  (`<|PROMPT|>` pergunta, `<|THINK|>` pensamento, `<|ABR|>`
  resposta, `<|FIM|>` fim; corpus `<|TEXTO|>/<|CONTINUA|>`) +
  pensamento original do v1 recuperado + 800 exemplos de visão
  (`<|VISAO|> vermelho, claro, liso` → nomeia as tags). Tags são
  texto literal no alfabeto de 129 (sem maiúsculas: geram
  `<|abr|>`), sem token novo nem migração de pesos; o checkpoint
  marca o formato (modo 2) e modelo antigo sem tags continua
  carregando no formato antigo. Conversar/servir/gerar montam o
  prompt com tags e separam pensamento gerado da resposta;
  `abr visao-nomear <imagem.ppm>` liga o órgão de visão ao
  cérebro de linguagem. Composição em
  `data/dataset-v3-README.md`; montagem reproduzível por
  `tools/montar_dataset_v3.py`. Treino 4/3/96: prova segurada
  **0,8889** (tokens diferentes do v2 — tags são previsíveis;
  comparação decisiva é sonda/harness, não o número cru).
- **Dataset v4 significado e honestidade** (`data/dataset-v4-treino.txt`,
  2026-12-14, lobo temporal T1+T2 do plano por lobos; local, não
  publicado): 12.118 blocos = v3 inteiro + significado 2.176
  (68 temas de fato simples e verificável, 8 formulações de
  pergunta × 4 de resposta da mesma verdade, incl. Brasília) +
  honestidade 796 ("não sei/não conheço X, Senhor" para tema
  fora do conhecimento, com capitais conhecidas como contraste)
  + identidade 144 + conversa 90. Sem dado de modelo externo.
  Composição em `data/dataset-v4-README.md`; montagem por
  `tools/montar_dataset_v4.py` (falha se pergunta gerada igualar
  sonda). Junto: gate de ancoragem factual (pergunta factual cuja
  resposta gerada não ancora em palavra da pergunta vira "não
  sei"), filtro de tag crua no pensamento/resposta + geração
  para no `<|fim|>`, base de conceitos 7 → 33 e `conversar` sem
  argumento passa a carregar `data/conceitos.txt`. Sondas
  ampliadas para 53 (`data/sondas.txt`); harness mede também
  tag-leak e atratores de fuga (ambos 0). Matriz antes/depois e
  limites em `MELHORIAS-ABR.md`. Modelo local `conversa.bin` =
  época 8 do ajuste fino no v4 (prova 0,7082; época 10 teve
  prova menor, 0,6965, mas conversa pior nas sondas).
- **Dataset v5 correção pós-telefone** (`data/dataset-v5-treino.txt`,
  2026-12-14; local, não publicado): v4 inteiro + lote
  conversa/identidade anti-recusa (12.723 blocos), porque no
  Galaxy A32 a honestidade vazou para saudação/conversa ("oi"
  respondido com "não conheço"). Junto: verbo genérico não
  dispara conceito ("fazer algo" não vira Fotossíntese), rota
  de identidade aceita "mas que é vc"/"quem te criou", harness
  anexa a identidade formalizada. Matriz 57 sondas: conversa
  10/14 → 13/14, identidade 2/9 → 6/9, fato/fato_fora iguais.
  Modelo local = ajuste fino v5 época 2. Detalhes em
  `MELHORIAS-ABR.md` e `data/dataset-v5-README.md`.
- **Treino sem marcadores** (`data/dataset-v1-treino.txt`):
  convertido por `tools/converter_dataset.py` para linhas
  alternadas pergunta/resposta, sem marcadores. Com K=4,
  marcadores ocupariam os slots de contexto e a rede quase não
  veria o que foi perguntado; sem eles, a resposta começa direto
  depois da pergunta. O `<|THINK|>` não entra no treino: como
  linha do meio, o modelo geraria o pensamento como primeira
  frase e a resposta seria cortada fora (a geração corta no fim
  da primeira frase). Ele fica guardado no arquivo original.
- **Pensar antes de responder** (`cognition/conversa.c`):
  cada fala passa pelo motor cognitivo, que mostra os
  pensamentos — o que entendeu, qual conceito, o que lembrou
  da memória, que inferência fez. É a "noção do que está
  processando": pensamentos explícitos, não consciência.
- **Três tipos de resposta** (mais a conta): fato da base, quando acha o
  conceito ("o que é a Terra?" → a definição); conta calculada
  pela regra, quando a pergunta é aritmética simples ("2+2" →
  "2 + 2 = 4, Senhor."); "não sei" honesto, quando a pergunta é
  "o que é / quem é" sem conceito ("o que é abacaxi?" → "Não
  sei o que é 'abacaxi', Senhor. Me ensina?") ou a fala não tem
  nenhuma palavra conhecida de conteúdo ("morango" → "Não sei
  o que é 'morango', Senhor."); e texto gerado palavra por
  palavra com a rede, quando é conversa livre.
- **Geração verbosa** (`language/generation.c`): cada palavra
  gerada mostra as 3 candidatas mais prováveis com as
  probabilidades — dá para VER a rede escolhendo ("tudo"
  0.39, "oi" 0.26, "<fim>" 0.22). A escolhida é sempre a de
  maior probabilidade (argmax). Também em `abr gerar "texto"
  [n] [modelo] -v`.
- **Limite honesto (medido em 2026-12-13)**: o modelo de
  conversa é de caracteres (K=16, MLP H=16, geração nos
  neurônios), treinado no dataset do Sergio: 250 épocas a
  lr 0,10 (perda 2,0644; 15m19s) + 250 a lr 0,01 (perda
  1,8944; 13m03s), 143.020.000 tokens. Mesmo assim a geração
  livre ainda sai como sopa de letras com atratores
  ("atzea atzegad nagegaa...") e a avaliação mental rejeita —
  o conversar responde "Não entendi, Senhor. Pode
  reformular?" em vez de dizer a sopa. O gargalo é a
  arquitetura (média de contexto, saco de caracteres): ela
  não aprende 2.862 perguntas e respostas diversas. O modelo
  de palavras (K=4, vocabulário 7.116, 80 épocas, perda
  2,0313) foi medido e também gerava lixo com atratores
  ("seguro"). Identidade, conta, fato da base e "não
  conheço X" funcionam; geração de conhecimento do dataset,
  ainda não. Ver MELHORIAS-ABR.md.
- **Comandos**: `abr treinar data/dataset-v1-treino.txt 250
  conversa.bin --char --mlp=16` e depois `abr retomar
  conversa.bin data/dataset-v1-treino.txt 250 conversa.bin
  --lr=0.01` (treina o modelo de conversa); `abr
  conversar [memoria.txt] [conceitos.txt] [modelo.bin]`
  (usa `conversa.bin` quando existe; sem modelo, responde só
  com fatos); `abr gerar "texto" [n] [modelo] -v` (geração
  verbosa avulsa).

## O que o ambiente mental faz

- **Simular antes de responder** (`mental/simulation.c`, ver
  `MODELO.md §18`): cada resposta candidata vira uma hipótese —
  a resposta com fatos da base (sempre aceita, nota 1.0) e a
  frase do modelo (até 8 tokens, a partir da definição ou da
  pergunta). A melhor hipótese aceita vira a resposta; se
  nenhuma passa, a resposta é o "não sei" honesto, com o motivo
  da rejeição — nunca uma invenção.
- **Avaliar hipóteses** (`mental/environment.c`): quatro
  checagens — usa fatos da base? contradiz algum fato conhecido
  ("a Terra é uma estrela" é rejeitada)? tem confiança
  suficiente (0.5 estrito, 0.4 conversa livre)? está vazia?
  Nota = 0.5 + 0.25·usa_fatos + 0.15·confiança − 0.5·contradição
  − 0.3·vazio; aceita com nota >= 0.7. Pergunta sobre algo que
  não existe na base nunca passa; conversa livre sem afirmação
  sobre conceito usa a regra leve.
- **Encadear inferências**: nível 1 (R1–R5 direto dos fatos) e
  nível 2 (R1 sobre as ligações derivadas de R2/R3/R4 — ex.:
  Terra–Marte por R3 + Marte tem poeira → "Terra se relaciona
  com poeira (por meio de Marte) — encadeado", confiança 0.4).
- **Estados internos**: calmo (fatos, confiança >= 0.9, nada
  rejeitado), curioso (usou inferência ou confiança média),
  inseguro (alguma hipótese rejeitada, mas respondeu) e confuso
  (nada passou — "não sei"). Derivados do resultado, não
  guardados — não é fingimento.
- **Comandos**: `abr perguntar "pergunta" [base] [memoria.txt]
  [modelo.bin]` e `abr pensar` passam pelo ambiente mental;
  `abr conversar` testa a resposta gerada antes de dizer (se for
  rejeitada, responde "não sei responder isso, Senhor." e registra
  a rejeição na memória); `abr demo-mental` (demonstração
  roteirizada: Terra, Marte, Sol, abacaxi, senhor, e um teste de
  contradição com a hipótese inventada "a Terra é uma estrela").
- **Limite honesto**: a avaliação confere ancoragem nos fatos e
  contradição de categoria, mas não confere se a frase responde
  à pergunta — e a contradição só enxerga o padrão "<nome> é
  <categoria de outro conceito>".

## Os sistemas do cérebro humano (grande atualização)

O cérebro não é uma rede homogênea: são sistemas especializados
em escalas de tempo diferentes. `cognition/cerebro_humano.c`
traz esses sistemas para o ABR (desenho e medições em
`CEREBRO-HUMANO.md`), todos visíveis na árvore do `conversar`:

- **Neuromoduladores + amígdala**: dopamina (correção/erro de
  previsão), acetilcolina (novidade), noradrenalina (surpresa),
  serotonina (calma). A saliência da troca modula a força do
  treino autônomo — rotina treina fraco, correção treina forte,
  nunca zero (o aprendizado continua ligado).
- **Hipocampo**: cada troca vira episódio endereçável por
  conteúdo, gravado em uma exposição, com os neurônios do padrão
  estimulados na região de Memória do núcleo compacto; pista
  parcial recupera o episódio inteiro. Persiste em
  `hipocampo.bin`, ao lado do `nucleo.bin`.
- **Sono** (`abr dormir`, `/dormir` no conversar, ou
  `ABR_DORMIR_AO_SAIR=1`): replay dos episódios mais salientes
  treinando a rede lenta, consolidação da memória e poda de
  sinapses fracas do núcleo.
- **Gânglios da base**: valor por erro de previsão para pares
  (fala, resposta) na seleção de hipóteses; resposta repetida e
  bem-sucedida vira hábito (caminho rápido, marcado na árvore;
  correção derruba o valor).
- **Tálamo + homeostase**: portão de atenção (poucos sinais de
  reforço por vez) e variáveis internas (energia, necessidade
  de sono) que sugerem dormir.

## O que a interface de chat faz

- **Servidor HTTP mínimo** (`web/server.c`, ver `MODELO.md
  §20`): só stdlib + sockets POSIX, sem dependência externa.
  Ouve só em 127.0.0.1 (nunca exposto na rede), porta padrão
  8080, sequencial (um cliente por vez, sem threads), sem
  HTTPS e sem autenticação — a proteção é o endereço local,
  como o `luna serve`.
- **Página de chat** (HTML + CSS + JS embutida no código,
  em pt-BR): caixa de texto para digitar, histórico da
  conversa ("Senhor:" e "ABR:") e, por mensagem, os
  pensamentos do ABR recolhíveis (tipo, confiança e texto)
  com o estado interno ("pensamentos — estado curioso,
  confiança 0.84").
- **Endpoint de chat**: POST /api/chat com
  `{"mensagem": "..."}` roda o mesmo caminho do `conversar`
  (motor cognitivo + ambiente mental + geração, com a base,
  a memória e o modelo conversa.bin) e devolve JSON com a
  resposta, a confiança, o estado interno e os pensamentos.
  A conversa pelo navegador usa e alimenta a mesma memória
  do `conversar` (salva depois de cada resposta).
- **Comandos**: `abr servir [porta] [memoria.txt]
  [conceitos.txt] [modelo.bin]` (padrão: 8080, memoria.txt,
  data/conceitos.txt, conversa.bin). No navegador do
  telefone, abra http://127.0.0.1:8080 (o servidor tem que
  estar rodando no Termux).
- **Cirurgia da VM (fase 3)**: o mesmo `servir` hospeda a
  máquina virtual do cérebro: plugins plugam por socket em
  127.0.0.1:(porta+1) — padrão 8081 — com o protocolo de
  linhas (`PLUGAR`/`SINAL`/`CANDIDATO`/`ACAO`/`RECOMPENSA`/
  `ESTADO`/`DESPLUGAR`/`REPLUGAR`/`PING`), e a página
  http://127.0.0.1:8080/cirurgia mostra ao vivo (polling de
  1 s) plugins plugados, orçamento usado/limite, quarentena,
  sinais recentes, associações aprendidas, ações e estado
  interno (neuromoduladores, homeostase, portão do tálamo).
  O JSON cru fica em GET /api/vm. Sinal sensorial ensina as
  palavras das características no mesmo tick (co-ocorrência).
- **Porta ACAO com gânglios da base (fase 3)**: plugins (e o
  impulso interno da associação sensorial mais forte) propõem
  candidatos (contexto, ação, impulso); a seleção competitiva
  soma impulso + valor aprendido por erro de previsão + bônus
  de associação; a vencedora vai para os plugins ACAO e a
  recompensa que volta atualiza o valor — repetindo, a seleção
  converge para a ação recompensada (hábito). Demo:
  `abr demo-vm3` (visão de verdade + atuador falso: aproximar
  escolhido 11/12, 10/10 nas últimas 10 rodadas).
- **Limite honesto**: sem streaming — a resposta só aparece
  quando o `ment_reply` termina e a cirurgia atualiza por
  polling; recarregar a página limpa a tela (a memória fica
  no servidor). Seleção por valor aprendido não é
  planejamento; o atuador da demo é falso, sem hardware real;
  tudo só em 127.0.0.1, sem autenticação.

## Identidade, autobiografia e SGC (portados da v1.0.0 local)

Em 2026-12-13, a identidade/autobiografia e o SGC da v1.0.0
local foram portados para esta base e adaptados — sem publicar,
versão continua 0.9.3:

- **Identidade persistente** (`identity/identity.c`): nome,
  criador, propósito, 10 princípios e história em
  `identidade.txt`, no mesmo formato da v1.0.0
  (`[IDENTIDADE ABR 1]` — arquivo antigo carrega sem migração).
  "Quem é você?" no `conversar`, no `servir`, no `perguntar` e
  no `pensar` responde com a identidade formalizada, não com o
  corpus. Comandos: `abr identidade [arquivo]` e `/identidade`
  no conversar e no chat web. É um registro de dados — não
  experiência subjetiva nem consciência.
- **Autobiografia sobre o hipocampo real**
  (`identity/autobiografia.c`): "o que você lembra de mim?" e
  `abr autobiografia [hipocampo.bin] [log] [vm-plugins.txt]`
  resumem os episódios REAIS do hipocampo (anel de 512,
  incluindo os sensoriais que a VM grava), com contagem,
  primeiro/último episódio, temas recorrentes, falas do log e
  associações aprendidas pela VM. `/autobiografia` no conversar
  e no chat web. É contagem e recuperação — não memória vivida,
  e o anel só guarda os 512 episódios mais recentes.
- **SGC — Sistema de Geração Contínua** (`language/sgc.c`):
  várias frases em sequência com estado (a janela avança frase
  a frase, inclusive nas rejeitadas), checagem de coerência
  pelo ambiente mental (frase contraditória como "o gato é uma
  estrela" é descartada), anti-repetição de frase e de padrão
  (3 primeiras palavras) e via estrutural na saída. Funciona
  com a geração atual: tabela em palavras, tabela em
  caracteres e geração no cérebro (`cg_gerar`); fonte inválida
  é recusada com erro, sem fingir. Sem planejamento de
  conteúdo: a coerência é checagem, não plano.
- **Duas vias da linguagem**: a semântica
  (`language/semantic.c`, o que dizer — conceito, fatos,
  associações sobre o motor cognitivo) e a estrutural
  (`language/structural.c`, como dizer — maiúscula inicial,
  pontuação, espaçamento; regras de superfície, não gramática).
- **Demo**: `abr demo-integracao` mostra as duas vias, o SGC
  nas três fontes (com rejeição de contradição e
  anti-repetição), a identidade persistente, a autobiografia
  sobre o hipocampo e a conversa respondendo "quem é você?" e
  "o que você lembra de mim?".

- **Acerto de tags adaptativo** (`visao/tags.c`): o cérebro
  olha uma imagem e nomeia o que vê, só com o sinal visual +
  associações aprendidas (nenhum modelo externo; o próprio
  ABR é o modelo). O dataset vive em arquivos editáveis:
  manifestos `*.tags.txt` em `data/tags/` ligando imagem
  PPM/PGM às tags certas (`treino vermelho.ppm vermelho
  escuro liso`; par `antes.ppm>depois.ppm` para movimento;
  formato completo em `data/tags/README.md`). O demo gera o
  dataset inicial (17 cenas de treino + 17 variações de
  teste: cores, claro/escuro, xadrez/listras, metade clara,
  movimento/direção) sem sobrescrever dataset editado.
  Ensino por co-ocorrência imagem+tags no mesmo tick; prova
  com visão sozinha, medindo precisão/revocação/top-1 contra
  o gabarito. Ensino puro vota em quase tudo (precisão
  ~0,14); a correção adaptativa conserta: imagem errada
  volta (tag errada recordada enfraquece, tag certa
  esquecida reforça, correção marca dopamina/saliência),
  imagem dominada não é reensinada, e o cérebro fica com o
  melhor ponto medido no treino (o teste nunca decide a
  parada — sem gabarito vazando). Medido no demo: teste
  (variações) precisão 0,932, revocação 0,804, top-1 1,000;
  treino precisão 0,958, revocação 0,902, top-1 1,000.
  Dataset novo na pasta é incorporado por dedup de hash
  (`abr tags-treinar`): só o manifesto novo/editado ensina
  (reforçado, 3 apresentações, em cérebro já treinado), a
  correção prova todo o treino da pasta (replay: aprender o
  novo sem esquecer o antigo — manter os manifestos antigos
  na pasta) e o já incorporado não retreina. Limite honesto:
  as tags são do vocabulário clássico do órgão (cor, brilho,
  borda, movimento) — acertar tag não é reconhecer objeto
  ("gato" continua fora); imagem gerada é mais limpa que
  foto de câmera (luz/ruído derrubam o acerto), e acerto
  medido aqui não é acerto garantido no telefone.

## Atenção causal (geração com ordem)

A média de contexto do modelo anterior apagava a ordem dos
caracteres: 500 épocas no dataset do Sergio estacionaram a
perda em 1,8944 e a geração saía sopa de letras. A atenção
causal (`network/atencao.c`, transformer pequeno do zero, sem
biblioteca externa e sem modelo externo) põe a ordem no
cálculo: 4 cabeças, dim 96, 3 camadas, contexto 448
caracteres (expandido de 224 em 2026-12-14 com pesos preservados
e posicionais interpolados — `--contexto=448` no continuar),
391.233 parâmetros (1,49 MiB de pesos, cache KV
0,98 MiB), formato de checkpoint v6 (v1–v5 continuam
carregando). Criar: `./abr treinar data/dataset-v1-treino.txt
60 conversa.bin --atencao`. A escala é configurável
(`--cabecas=N --camadas=N --dim=N --contexto=N --ff=N`,
gravada no checkpoint); a escala 20 cabeças/12 camadas/dim 160
foi treinada e medida no mesmo conjunto de prova: melhor
perda 1,2470 contra 1,1985 do padrão 4/3/96 — com o dataset
atual (~300 KB) o modelo maior decorou e não generalizou
melhor, então o `conversa.bin` continua o 4/3/96 e o 20/12
fica guardado para quando o dataset crescer. Conversar/
servir/gerar usam a atenção por padrão quando o modelo a tem;
identidade, conta, fato e o gate mental continuam valendo.
Desenho, números e limites honestos em `ATENCAO.md`.

## Quatro modelos pequenos ligados no turno

Pensamento, linguagem (`conversa.bin`), cálculo e imaginação são
peças próprias, cada uma com seu checkpoint. No `conversar` e no
`servir`, os hosts carregam `pensamento.bin`, `calculo.bin` e
`imaginacao.bin` da pasta do modelo de linguagem ou do diretório
atual (no telefone, a raiz do `~/ABR`) e imprimem quais peças
ligaram; ausente/corrompida = desligada honesta, nunca fingida.
`ABR_MODELOS=0` desliga as três (ablação).

Em cada turno: o **pensamento** roda sempre antes da geração e o
sinal rota/estilo/plano aparece na árvore do `conversar` e no JSON
do `servir`. A rota vira código, não prompt — o sinal não é
injetado na linguagem (o v9 não treinou com ele; injetar
degradaria a geração, e o estilo por enquanto é só exibido).
Rota `conta` com conta na fala força a peça de **cálculo** a
responder; rota `imaginacao` dispara a grade 24x24, que o host
salva/exibe em `imaginacao.txt` (conceito fora do vocabulário da
peça é admitido, não inventado). No fim do turno, antes de
registrar memória, o cálculo confere a resposta gerada: número
errado é corrigido, conta que ele não sabe conferir rejeita a
geração no gate sem segunda chance.

Medição com/sem: `./abr-harness data/sondas.txt
data/dataset-v10-treino.txt conversa.bin data/conceitos.txt
--modelos` (ou `--sem-modelos`; sem flag vale `ABR_MODELOS`).
Com os modelos, a matriz de 78 sondas manteve todas as células e
conta subiu de 5/6 para 6/6.

## Compilar

```sh
make
```

Só precisa de um compilador C11 (`cc`/`gcc`/`clang`) e `make`.
Compila com `-std=c11 -Wall -Wextra`, 0 erros e 0 warnings.

## Rodar

```sh
./abr --version   # ABR 0.9.3
./abr demo        # demonstra o Núcleo Neural
./abr demo-vivo   # demonstra o Sistema Neural Vivo
./abr tokens "Olá, mundo!"  # codifica e decodifica um texto
./abr treinar data/dataset-v1-treino.txt 60 conversa.bin --atencao  # treina o modelo de conversa (atenção causal, neurônios com ordem)
./abr gerar "o que é um buraco negro?" 20 conversa.bin  # gera a partir do prompt
./abr gerar "o que é DNA?" 20 conversa.bin -v  # geração verbosa (3 candidatas por palavra)
./abr continuar conversa.bin novo.txt 50 conversa2.bin data/dataset-v1-treino.txt  # continua com replay
./abr info conversa2.bin  # dados do modelo continuado
./abr aprender data/conceitos.txt  # aprende os conceitos em conceitos.txt
./abr conceito Terra  # mostra o conceito e suas relações
./abr conceitos  # lista a base de conhecimento
./abr frases conceitos.txt  # gera as frases de treino em conceitos-treino.txt
./abr ensinar conceitos.txt conc.bin 100  # treina a rede com os conceitos
./abr gerar "a terra" 12 conc.bin  # gera com o modelo ensinado
./abr demo-memoria  # demonstra o sistema de memória
./abr conversar memoria.txt data/conceitos.txt conversa.bin  # conversa gerativa (pensa e gera)
./abr servir  # chat em http://127.0.0.1:8080 + cirurgia da VM em /cirurgia (plugins em 127.0.0.1:8081)
./abr demo-vm3  # VM fase 3: página da cirurgia + porta ACAO com gânglios (convergência por recompensa)
./abr demo-vm4  # VM fase 4: visão clássica em fluxo (movimento/direção, limiar anti-inundação) — sem modelo externo
./abr visao 8081 --fluxo quadros  # visão em fluxo observando quadros PPM/PGM (câmera do telefone: CAMERA.md)
./abr demo-integracao  # identidade + autobiografia (hipocampo) + SGC multi-frase
./abr demo-tags  # acerto de tags: gera data/tags/ se preciso, ensina, corrige adaptativo e prova nas variações (curva por rodada)
./abr tags-treinar  # incorpora dataset novo/editado de data/tags/ (dedup por hash) e salva associações em vm-plugins.txt
./abr tags-provar  # prova visão sozinha no conjunto de teste, com as associações salvas
./abr identidade  # mostra a identidade (identidade.txt; salva a padrão se não existir)
./abr autobiografia  # resume a história a partir do hipocampo real
./abr observar data/novos  # treino autônomo: treina os .txt novos da pasta e move para data/novos/treinados/
./abr memoria memoria.txt  # mostra o estado da memória salva
./abr perguntar "o que é a Terra?" data/conceitos.txt  # pensa e responde
./abr pensar data/conceitos.txt  # modo interativo do motor cognitivo
./abr demo-cognicao  # demonstra o motor cognitivo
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

A demo-memoria registra estímulos, lembra de "gato", associa "gato
-> sofá", consolida o fato repetido no longo prazo, mostra o
sensorial expirando, importa os 5 conceitos, persiste e recarrega,
e troca de atividade (transitórios esvaziam, duráveis ficam).

## Testes

```sh
make test
```

Suíte em C sem framework externo (`tests/teste_unidade.c`), com
checagens contadas: neurônio (ativação/limiar/fadiga/energia),
sinapse (peso/plasticidade), rede (propagação/regiões), cérebro
(passo completo/Hebb/regulação), SNL (repouso/manutenção/poda),
scheduler (ordem das fases/fila), tokenizador/vocabulário
(codificação/decodificação/limite), rede autorregressiva (previsão
do padrão treinado, perda caindo com as épocas, geração, salvar e
carregar) e treinamento contínuo (hash, registro, duplicata recusada,
checkpoint, retomada, v1 antigo carregando, retenção com replay),
sistema de conhecimento (parser, campos ausentes, atualização sem
duplicar, relações diretas e reversas, busca, salvar/carregar com ida
e volta exata, frases de treino) e sistema de memória (sensorial
com TTL, curto prazo com dedupe, lembrar com usos, consolidação
idempotente, associações dirigidas e por força, episódios com tick,
contexto e troca de atividade, importação da base, persistência com
ida e volta exata), motor cognitivo (tipo da pergunta e alvo,
identificação do conceito, fluxo completo com
definição/propriedades/relações, inferências R1 e R5, resposta
honesta sem conceito, associação transitiva, memória com episódio
e lembrar na segunda pergunta, sugestão do modelo com
probabilidade) e conversa gerativa (geração verbosa com as 3
candidatas de cada passo e corte na primeira frase, prompt só com
palavras conhecidas, resposta com fato, "não sei" ou texto gerado,
corpus de conversa com 582 linhas e treino sem marcadores),
ambiente mental (hipóteses avaliadas, encadeamento de
inferências, estados internos, rejeição honesta), conversa
melhorada (gírias, contexto da conversa, conta por regra) e
interface de chat web (parse HTTP, escape JSON, endpoint
/api/chat, página de chat) e treino autônomo (aprender das
conversas com validação por não-correção, `abr observar`
para .txt novos, salvamento atômico do modelo), cérebro
humano (neuromoduladores, hipocampo, sono, gânglios,
tálamo/homeostase) e VM fases 1–4 (cirurgia de plugins,
transporte por socket, visão clássica, página da cirurgia
no servir, porta ACAO com seleção por recompensa, visão em
fluxo com movimento/direção e limiar anti-inundação) e
integração portada da v1.0.0 local (identidade persistente e
formato antigo, "quem é você?", autobiografia sobre episódios
reais do hipocampo, SGC multi-frase coerente com rejeição de
contradição e anti-repetição nas três fontes, via estrutural,
comandos no conversar e no chat web) e acerto de tags
adaptativo (dataset em arquivos sem sobrescrever edição,
medição antes/ensino/correção, generalização nas variações,
correção enfraquecendo tag errada, dedup de incorporação por
hash, tag nova aprendida com replay sem esquecer o antigo,
registro salva/recarrega mantendo o acerto).
**3370 checagens, 0 falhas.**

## No telefone (Termux)

```sh
pkg install clang make
cd ~/ABR
make
./abr demo
./abr demo-vivo
./abr tokens "Olá, mundo!"
./abr treinar data/dataset-v1-treino.txt 250 conversa.bin --char --mlp=16
./abr gerar "o que é um buraco negro?" 20 conversa.bin
./abr aprender data/conceitos.txt
./abr ensinar conceitos.txt conc.bin 100
./abr gerar "a terra" 12 conc.bin
./abr demo-memoria
./abr conversar memoria.txt data/conceitos.txt conversa.bin
./abr servir  # interface de chat web — depois abra http://127.0.0.1:8080 no navegador
./abr perguntar "o que é a Terra?" data/conceitos.txt
./abr pensar data/conceitos.txt
./abr demo-cognicao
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
│   ├── vocabulary.c / vocabulary.h  Vocabulário
│   ├── generation.c / generation.h  Geração verbosa (top-3) (v0.8.0)
│   ├── giria.c / giria.h            Gírias e abreviações (v0.9.1)
│   ├── structural.c / structural.h  Via estrutural: regras de superfície (portada da v1.0.0 local)
│   ├── semantic.c / semantic.h      Via semântica sobre o motor cognitivo (portada da v1.0.0 local)
│   └── sgc.c / sgc.h                SGC: geração multi-frase com coerência e anti-repetição (portado da v1.0.0 local)
├── identity/
│   ├── identity.c / identity.h      Identidade persistente em identidade.txt (portada da v1.0.0 local)
│   └── autobiografia.c / .h         Autobiografia sobre o hipocampo real (portada da v1.0.0 local, adaptada)
├── network/
│   ├── autoregressive.c / autoregressive.h  Rede autorregressiva (formatos v1–v6)
│   └── atencao.c / atencao.h      Atenção causal do zero (transformer pequeno, ver ATENCAO.md)
├── training/
│   ├── continuous.c / continuous.h  Treinamento contínuo (v0.4.0) e salvamento atômico (v0.9.3)
│   └── autonomo.c / autonomo.h      Treino autônomo: aprender das conversas e observar pasta (v0.9.3)
├── knowledge/
│   └── concept.c / concept.h  Sistema de conhecimento (v0.5.0)
├── memory/
│   └── memory.c / memory.h    Sistema de memória (v0.6.0)
├── cognition/
│   ├── thinking.c / thinking.h      Motor cognitivo: interpretar, recuperar, compor (v0.7.0)
│   ├── reasoning.c / reasoning.h    Inferências R1–R5 (v0.7.0, R2–R4 na v0.9.0)
│   ├── association.c / association.h  Ativação de associações (v0.7.0)
│   ├── conversa.c / conversa.h      Conversa gerativa: fato, conta, "não sei" ou geração (v0.8.0, v0.9.1)
│   ├── calculo.c / calculo.h        Conta simples por regra (v0.9.1)
│   └── cerebro_humano.c / .h        Sistemas do cérebro humano: neuromoduladores, hipocampo, sono, gânglios da base, tálamo/homeostase (ver CEREBRO-HUMANO.md)
├── mental/
│   ├── environment.c / environment.h  Ambiente mental: estados, hipóteses, avaliação (v0.9.0)
│   └── simulation.c / simulation.h    Simulação: encadeamento, frase do modelo, ment_ask/ment_reply (v0.9.0)
│   └── conversa.c / conversa.h      Conversa gerativa: fato, "não sei" ou geração (v0.8.0)
├── data/
│   ├── dataset-v1.txt               Dataset do Sergio (2.862 exemplos <|PROMPT|>/<|THINK|>/<|MINIGPT|>)
│   ├── dataset-v1-treino.txt        Convertido p/ treino: pergunta/resposta sem marcadores (tools/converter_dataset.py)
│   ├── conceitos.txt                Conceitos de exemplo [CONCEITO] (base de conhecimento, não é corpus de treino)
│   ├── novos/                       Pasta de .txt novos para o treino autônomo (v0.9.3; tem README.md)
│   └── tags/                        Dataset de tags: manifestos *.tags.txt + imagens PPM/PGM gerados pelo demo-tags (tem README.md com o formato; edite/adicione manifestos para ensinar tags novas)
├── tests/
│   └── teste_unidade.c         Suíte de testes (1227 checagens)
├── web/
│   └── server.c / server.h     Interface web + hospedeiro da VM: HTTP mínimo em 127.0.0.1:8080, página de chat, POST /api/chat, página da cirurgia GET /cirurgia + GET /api/vm, plugins da VM em 127.0.0.1:8081 (v0.9.2 + VM fase 3)
├── vm/
│   ├── vm.c / vm.h             Máquina virtual do cérebro: portas por região (VISAO/AUDICAO/LINGUAGEM/MEMORIA/ACAO/ESTADO), sinais esparsos com características nomeadas, registro de plugins com orçamento/quarentena, cirurgia na fronteira do tick, candidatos/seleção/recompensa da porta ACAO nos gânglios da base (demos: `abr demo-vm`, `abr demo-vm3`)
│   ├── transporte.c / .h       Transporte por socket local (127.0.0.1, protocolo de linhas PLUGAR/SINAL/CANDIDATO/ACAO/RECOMPENSA/DESPLUGAR/REPLUGAR/ESTADO/PING) — plugins fora do processo, isolamento de verdade (demos: `abr demo-vm2`, `abr demo-vm3`)
│   ├── cliente.c / .h          Biblioteca do plugin para falar com o cérebro pelo socket
│   └── visao_falsa.c / .h      Plugin falso de visão (sinais roteirizados) que prova o ciclo plugar→associar→episódio→desplugar
├── visao/
│   ├── visao.c / visao.h       Plugin de visão clássica, código próprio (VM fases 2+4): PPM/PGM, características dos pixels e modo fluxo `--fluxo <pasta>` com limiar anti-inundação (`abr visao <porta> ...`)
│   ├── movimento.c / .h        Movimento/mudança/direção entre quadros por diferença de pixels (VM fase 4)
│   └── tags.c / tags.h         Acerto de tags adaptativo: dataset em arquivos (data/tags/*.tags.txt), ensino co-ocorrência, prova visão sozinha (precisão/revocação/top-1), correção focada no erro com replay, incorporação de dataset novo por dedup de hash (demos: `abr demo-tags`, `abr tags-treinar`, `abr tags-provar`)
├── tools/
│   └── converter_dataset.py     Converte data/dataset-v1.txt p/ o formato de treino (sem marcadores, sem o <|THINK|>)
├── camera-termux.sh            Captura de câmera no Termux: termux-camera-photo em laço → PPM na pasta de quadros (VM fase 4; ver CAMERA.md)
├── CAMERA.md                   Passo a passo da câmera no telefone (Termux:API, conversor, limites honestos)
├── main.c                      CLI (--version, demo, demo-vivo, tokens, treinar, gerar [-v], continuar, retomar, info, aprender, conceito, conceitos, frases, ensinar, demo-memoria, conversar, memoria, perguntar, pensar, demo-cognicao, demo-mental, demo-vm, demo-vm2, demo-vm3, demo-vm4, demo-integracao, demo-tags, tags-treinar, tags-provar, identidade, autobiografia, visao, servir, observar)
├── Makefile
├── PLANO.md                    Especificação v0.5 (15 etapas)
├── MODELO.md                   Modelo matemático (equações)
├── MELHORIAS-ABR.md            Histórico de versões
└── README.md                   Este arquivo
```

## O que falta (próximas versões)

- **v1.0.0** (etapas 12–15): desenvolvimento neural
  (neurogênese, poda, plasticidade), runtime e scheduler,
  integração geral e testes finais.
- Depois: contexto de conversa de verdade no prompt da
  atenção (turnos anteriores), opiniões próprias a partir das
  preferências aprendidas e dataset maior.

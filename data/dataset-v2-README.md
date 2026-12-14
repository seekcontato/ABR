# Dataset v2 do ABR — composição, fontes e licenças

Montado em 2026-12-13 (autorização do Sergio: "Vc tá autorizado para
fazer esse modelo sem mim"), porque o dataset-v1 (300 KB só de
pergunta-definição) ensinava formato, não conversa: "oi" respondia
"o que é um alergo de projetos?" no telefone.

## Composição (8.111 pares, 1.056 KiB, linhas alternadas)

| Parte | Arquivo | Pares | Tamanho |
|---|---|---|---|
| Conhecimento do Sergio (v1 inteiro) | `data/dataset-v1-treino.txt` | 2.861 | 292 KiB |
| Diálogo sob medida (saudações, identidade, projetos, dia a dia, "não sei" honesto; gerado por `tools/gerar_dialogo_v2.py`) | `data/dialogo-v2.txt` | 2.405 | 217 KiB |
| Corpus público amostrado e limpo (frases consecutivas) | `data/corpus-v2-pares.txt` | 2.845 | 547 KiB |

- `data/dataset-v2.txt`: partes agrupadas, legível.
- `data/dataset-v2-treino.txt`: pares deduplicados e embaralhados
  (semente fixa) por `tools/montar_dataset_v2.py`; é o arquivo de
  treino. A prova segurada é cada 10º exemplo, então o embaralho
  mistura as fontes na prova.
- Alfabeto: 101/127 caracteres usados, nenhum caractere fora do
  alfabeto fixo do ABR.

Abaixo, a procedência detalhada da parte de corpus público.

---

# Corpus público amostrado — procedência e limpeza

Pares de frases consecutivas em pt-BR para o dataset v2 do ABR
(`corpus-pares.txt`: linha ímpar = frase, linha par = frase seguinte do
mesmo parágrafo; sem linha vazia; UTF-8).

## Fontes baixadas (URLs exatas)

### 1. Corpus Carolina (C4AI/USP)

- Dataset: https://huggingface.co/datasets/carolina-c4ai/corpus-carolina
- Arquivos baixados (tamanhos conferidos antes com `curl -I`, campo
  `X-Linked-Size`):
  - `https://huggingface.co/datasets/carolina-c4ai/corpus-carolina/resolve/main/corpus/wikis/pt-BR/WIKa.xml.gz` — 1.691.630 bytes (gaveta wikis, subpasta pt-BR)
  - `https://huggingface.co/datasets/carolina-c4ai/corpus-carolina/resolve/main/corpus/university_domains/UNIa.xml.gz` — 5.541.387 bytes (gaveta university_domains)
  - `https://huggingface.co/datasets/carolina-c4ai/corpus-carolina/resolve/main/corpus/social_media/SOCa.xml.gz` — 4.629.633 bytes (gaveta social_media)
- Total Carolina baixado: 11.862.650 bytes (~11,9 MB).
- Gavetas legislativo/judiciário **não** foram usadas (juridiquês).
- **Licença: CC-BY-4.0** (metadados do dataset no Hugging Face:
  `license: cc-by-4.0`). Atribuição: **Corpus Carolina, C4AI — Center for
  Artificial Intelligence, Universidade de São Paulo (USP)**. Ressalva do
  próprio corpus, registrada nos cabeçalhos TEI: os textos reunidos vêm de
  repositórios diversos com licenças múltiplas, que devem ser observadas no
  uso; os cabeçalhos do Carolina são CC-BY-4.0.

### 2. Wikipédia PT limpa

- Arquivo: `https://huggingface.co/datasets/marcos-j-leemes/wikipedia-pt-clean/resolve/main/saida.txt`
  (2.731.272.394 bytes no total; `Accept-Ranges: bytes` confirmado).
- Baixado só um trecho de **12.000.000 bytes** com
  `curl -r 1200000000-1211999999` (offset longe do início, que é verbete de
  aldeia portuguesa). O primeiro e o último artigo do trecho, cortados pelo
  offset, foram descartados.
- **Licença: CC BY-SA** (texto da Wikipédia em português; atribuição aos
  contribuidores da Wikipédia PT, compartilhamento pela mesma licença).

Total baixado das duas fontes: ~23,9 MB.

## Extração

- Carolina: só o texto dos `<p>...</p>` dentro de `<body>...</body>`;
  cabeçalhos TEI/metadados descartados; tags internas removidas.
- Wikipédia: artigos separados por `<|endoftext|>`; parágrafos por linha em
  branco; títulos de artigo/seção e blocos de lista descartados; ao encontrar
  seção final (Referências, Ver também, Ligações externas, Bibliografia,
  Fontes, Notas, Discografia etc.), o resto do artigo é descartado.

## Limpeza e filtros de frase

- Normalização para o alfabeto do ABR (127 chars): travessão/hífens variantes
  → `-`; aspas curvas/angulares → `"`; apóstrofo curvo → `'`; reticências
  `…` → `...`; espaços especiais → espaço; caractere fora do alfabeto tenta
  perder o diacrítico (ex.: `ā` → `a`) e, se não mapear, é removido (emojis
  incluídos — removidos por não sabermos quais são os 20 do alfabeto).
  Maiúsculas mantidas (o tokenizador dobra).
- Frases quebradas em `. ! ?` protegendo abreviaturas (Sr., Dr., etc.),
  iniciais e decimais/milhares (3.14, 1.000).
- Fica frase de **25 a 170 caracteres**, começando com letra (maiúscula ou
  minúscula natural), terminando em `.`, `!` ou `?` (com `"`/`)` opcional),
  com pelo menos 5 palavras e pelo menos 2 stopwords do português.
- Fora: URLs/e-mail/`@`, ISBN/DOI/citação `[n]`/`(ano)` solto, `pp.`/`vol.`
  de referência, marcação (`_ | < > { } [ ] ^ ~ \ =` etc.), parênteses ou
  aspas desbalanceados, mais de 2 `;` ou 7 `,`, **mais de 15% de
  dígitos/símbolos**, mais de 40% de letras maiúsculas (título), palavra com
  mais de 25 letras, média de palavra acima de 12 letras, texto provavelmente
  em inglês (stopwords inglesas ≥ 3 e mais que as portuguesas), repetição de
  4+ caracteres iguais, palavrão forte/conteúdo sexual explícito, placeholder de fanfic (`S/n`),
  menção a wiki* (meta-conversa da gaveta wikis), `#`, codificação quebrada
  (`ent?o`, `??`), item de lista numerada, verbete de desambiguação
  (`Nome (coisa) - ...`) e apelido de chat no início. Frase começando com
  minúscula só fica se for natural (sem `;`/`:` e sem começar por
  conjunção/preposição de fragmento).
- Fora pt-PT óbvio: freguesia, concelho, autocarro, telemóvel, casa de
  banho, ecrã, comboio, pequeno-almoço, equipa, desporto, autarquia,
  ortografia antiga (facto, actual, acção, projecto, óptimo, recepção,
  excepção, adoptar, baptismo, arquitecto, percentagem, Roménia,
  `a sul/norte de`), construção `está/estão/estava a + infinitivo`
  e fórmulas de verbete-aldeia (povoação portuguesa, sede da freguesia,
  densidade populacional).

## Pareamento e seleção

- Par = frase N + frase N+1 **do mesmo parágrafo**, as duas aprovadas nos
  filtros; nenhuma frase se repete entre pares (avanço de 2 em 2 quando o par
  fecha).
- Deduplicação: pares idênticos fora; além disso nenhuma frase (em
  minúsculas) se repete no corpus final e o prefixo de 4 palavras da primeira
  frase aparece no máximo 3 vezes (corta verbete-modelo repetido).
- Amostragem determinística: candidatos embaralhados com semente fixa
  (20261213) antes do corte por meta de tamanho, e o conjunto final
  embaralhado de novo com a mesma semente — não vem tudo do mesmo artigo em
  sequência. Metas: Carolina wikis/pt-BR 80 KB, university 130 KB,
  social 130 KB, Wikipédia 220 KB.

## Contagens finais

| Fonte | Parágrafos | Pares candidatos | Pares no arquivo | Tamanho |
|---|---|---|---|---|
| Carolina wikis/pt-BR | 17104 | 2680 | 413 | 79982 bytes (80.0 KB) |
| Carolina university_domains | 34992 | 11394 | 598 | 129988 bytes (130.0 KB) |
| Carolina social_media | 49311 | 11132 | 814 | 129986 bytes (130.0 KB) |
| **Carolina (total)** | — | — | **1825** | **339956 bytes (340.0 KB)** |
| Wikipédia PT limpa | 20088 | 10897 | 1020 | 220000 bytes (220.0 KB) |
| **Total** | — | — | **2845 pares (5690 linhas)** | **559956 bytes (560.0 KB)** |

## Exemplos reais (5 pares de cada gaveta/fonte)

### Carolina

- `Tivemos uma conversa produtiva, que durou 2 horas.`
  `A equipe Elos estava atarefada com as preparações do programa Guerreiros Sem Armas, que acontece em Santos neste mês e acontece a cada dois anos.`
- `Já atualizei o código de todos e compartilho aqui essa lista na tabela abaixo.`
  `Informo que quando formos atualizar os dados desses parques nas listas estaduais eles não serão atualizados automaticamente nos outros estados.`
- `TSBr: Para mim, essa reunião via IRC parece ser a mais eficiente, pois viabiliza que qq voluntário participe e depois fica um histórico das conversas.`
  `Claro que será importante continuar realizando encontros presenciais, mas podemos aproveitá-los para conversar mais livres e soltas.`
- `Proposta de organização dos programas de educação.`
  `Levantamento de mais de 180 programas, mais de 18 instituições e vários educadores que já atuaram em programas de educação.`
- `E o que o Brasil tem a ver com isso?`
  `Muitos sites estão hospedados em servidores norte-americanos e sites como Facebook, Google, Twitter estariam submetidos ao SOPA.`

Wikis/pt-BR são os 5 acima. University_domains e social_media abaixo:

- `A figura do "presente ausente", por outro lado, é representada por presentes, físicos ou virtuais, cuja presença é ilusória, pois não se efetiva enquanto tal.`
  `A pessoa está presente (no ambiente físico ou virtual), mas ela de fato não está ali, uma vez que sua presença não é produtora de sentido epistemológico.`
- `Isso tende a consolidar as inovações.`
  `Assim, após a pandemia, certamente esses setores deverão fundir, sobrepor ou equilibrar as novas práticas com as antigas.`
- `O professor Pedro Dallari fala esta semana de Cidadania e do Dia Internacional da Mulher.`
  `O Dia da Mulher ocorreu, como todos sabem, na última sexta feira, 8 de março.`
- `No que se refere à segurança, destaque para o agravamento da situação na Coreia do Norte, sem falar que, na Síria, a crise humanitária parece não ter fim.`
  `Na América do Sul, a situação da Venezuela também é preocupante.`
- `Vieses de aversão à incerteza podem ser ativados e levar à paralisia.`
  `Alguns dos exemplos citados aqui anteriormente se encaixam nessa fase, como as frases do presidente dos Estados Unidos, Donald Trump.`

Social_media:

- `Ele deu comida a um de seus irmãos apesar de quase não ter nada para si.`
  `Desde aquele dia ele prometeu visitar você e seus irmãos todos os dias.`
- `A gente precisava desse tempo para amadurecer,aprender com os nossos erros longe um do outro.`
  `Tínhamos que mudar algumas coisas para que pudéssemos voltar a ficar juntos.`
- `Ajeitei meu óculos escuro nos olhos e peguei minha bolsa no banco ao lado.`
  `Antes de descer, guardei meu celular e conferi meus documentos.`
- `Para ir até a cobertura de Wanda, optei por ir de moto.`
  `Ainda era o meu meio de transporte favorito e eu duvidava muito que isso um dia iria mudar.`
- `O vício acabou completamente com a minha vida, destruiu os meus sonhos e me deixou incapaz de conviver com outras pessoas.`
  `Eu tinha muitos amigos antes de comprovarem a minha compulsão, mas todos se afastaram com medo de que eu os agarrasse ou tentasse algo do tipo.`

### Wikipédia PT

- `Em novembro do mesmo ano, Yoani recebeu respostas de Obama.`
  `Yoani enviou as perguntas para o presidente cubano, Raúl Castro sobre o mesmo tema.`
- `No entanto, os megalossaurídeos têm várias condições de dentadura específicas que os diferenciam de outros terópodes basais.`
  `Uma condição dentária presente em Megalosauridae são múltiplas rugas de esmalte perto da carina, a borda afiada ou fileira de serrilhas do dente.`
- `Além disso, foram construídas novas lojas e instalado um sistema de ar condicionado centralizado.`
  `O Aeroporto Jardines del Rey conseguiu reabrir no início de novembro de 2017, a tempo para o início da temporada turística de inverno.`
- `Em cada grupo, As 4 equipes que mais somarem pontos nessa etapa classificam-se para a segunda fase, e os dois últimos colocados são rebaixados para a Série A3 de 2007.`
  `Segunda fase: Os 8 classificados são divididos em 2 grupos de 4 equipes.`
- `Tops soltos estampados ou tricotados estavam na moda com calças ou shorts.`
  `Eles também usavam biquínis para treinamento esportivo.`

## Limites honestos

- O filtro de pt-PT é por marcadores lexicais fortes; frases de Portugal sem
  esses marcadores podem ter restado na parte da Wikipédia (a Wikipédia PT
  mistura pt-BR e pt-PT). A parte do Carolina é pt-BR por construção do
  corpus.
- Pares são frases consecutivas de texto corrido, não diálogo: ensinam
  continuação e português natural, não formato de pergunta/resposta.
- Social_media e university_domains podem trazer registro informal ou
  acadêmico e algum ruído (nomes próprios, termos técnicos); os filtros
  cortam o pior, não tudo.
- Emojis foram removidos na normalização.

## Reprodução

```bash
bash baixar_fontes.sh   # baixa as fontes para fontes/ (~23,9 MB)
python3 limpar_corpus.py  # gera corpus-pares.txt, corpus-stats.json e este arquivo
```

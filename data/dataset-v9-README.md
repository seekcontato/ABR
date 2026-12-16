# Dataset v9 — peça das emoções nomeadas (2026-12-15)

Quebra-cabeça peça 6: o estado interno do ABR ganha nome da
lista de 29 sentimentos do Sergio e entra no prompt como
`<|EMOCAO|>` quando a fala pede o estado ou a intensidade é
forte. O mapa número → nome é regra transparente em
`cognition/emocao.c` (neuromoduladores, saliência, energia,
resultado do turno); este lote ensina os neurônios a
**verbalizar** o estado injetado, sem template de runtime e
sem fingir sentimento humano.

## Composição

`dataset-v9-treino.txt` = dataset v8 inteiro + lote de emoção
(`lote-v9-emocao.txt`, gerado por `tools/montar_dataset_v9.py`):

- estado injetado (bloco curto `<|EMOCAO|> estado: X` —
  motivo/intensidade ficam na árvore e no histórico, fora
  do prompt, porque nome perto da resposta copia melhor) →
  resposta curta nomeando o estado;
- pergunta por estado específico com estado real outro →
  nega e nomeia o real (não ecoa a pergunta);
- significado das palavras de sentimento (nostalgia,
  ansiedade, calma, medo, alegria, tristeza, raiva, tédio,
  surpresa, interesse, confusão, satisfação, alívio, anseio,
  admiração, estranhamento) — os conceitos correspondentes
  entraram em `data/conceitos.txt` (33 → 43);
- fala triste do Senhor → dor empática acolhedora;
  elogio → admiração/satisfação;
- anti-despejo: bloco de emoção presente mas fala comum →
  responde a fala, sem nomear estado.

## Fontes

- Lista de 29 sentimentos do Sergio
  (`abr-sentimentos/01_lista_de_Sergio.txt`): manda ela — são
  os nomes do mapa. Cinco nomes sem regra de entrada neste
  sistema (adoração, desejo sexual, inveja, nojo, romance)
  são só vocabulário, nunca estado próprio nomeado.
- Dicio, lista de sentimentos (107 positivos / 107 negativos,
  https://www.dicio.com.br/lista-de-sentimentos/): vocabulário
  de apoio para reconhecer/nomear; positivo/negativo é
  categoria da fonte, não regra. Definições dos conceitos
  escritas para o ABR, não copiadas da fonte.
- Nenhum dado de modelo externo.

## Reprodução e medição

`python3 tools/montar_dataset_v9.py` (falha se sonda vazar ou
sobrar tag fora do sistema). Sondas novas categoria `emocao`
em `data/sondas.txt` (66 → 72); harness antes/depois com
modelo congelado em cópia, nunca sobre o checkpoint
preservado.

## Medição (2026-12-15)

Antes (código novo + modelo v8 congelado): emocao 3/6
(significado via conceito; perguntas de estado caíam em
saudação genérica/sopa), demais categorias iguais ao v8,
atratores 1. Depois (vencedor `conversa-v9.bin`): emocao
4/6, fato 15/16, fato_fora 10/12, identidade 6/9, conta
5/6, conversa 15/23 → 14/23, tag-leak/atratores 0.

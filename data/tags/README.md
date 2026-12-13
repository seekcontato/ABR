# Dataset de tags do ABR

Cada manifesto `*.tags.txt` desta pasta liga imagem a
tags certas, uma por linha:

    treino vermelho.ppm vermelho escuro liso
    teste  vermelho-var.ppm vermelho escuro liso
    treino antes.ppm>depois.ppm movimento movimento-direita

- `treino` ensina; `teste` só mede (variação não
  idêntica: outro tom, tamanho ou posição).
- Imagens são PPM/PGM nesta mesma pasta (caminho
  relativo). O par `antes>depois` é para movimento.
- Tags são palavras sem espaço do vocabulário clássico
  do órgão de visão (cor, claro/escuro, contraste,
  bordas, borda-vertical/horizontal, claro-direita
  etc., movimento e direção) — ou palavra nova sua:
  o cérebro aprende a associação do mesmo jeito.
- Linha começando com `#` é comentário.

## Ensinar tag nova (adaptativo)

1. Ponha as imagens PPM/PGM nesta pasta.
2. Crie um arquivo novo, ex. `minhas.tags.txt`, com as
   linhas `treino ...` (e `teste ...` se quiser medir).
3. Rode `./abr tags-treinar` — só o manifesto novo (ou
   editado) é incorporado, por dedup de hash; o que já
   foi incorporado não retreina.
4. Confira com `./abr tags-provar`.

O ensino é adaptativo: imagem que ele erra volta nas
rodadas de correção; a que ele domina não é reensinada.
Limite honesto: tag clássica não é reconhecer objeto;
foto de câmera (luz/ruído) acerta menos que imagem
gerada.

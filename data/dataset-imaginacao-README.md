# Dataset de imaginação — cenas próprias

Frente imaginação+sonho dos quatro modelos pequenos (2026-12-16).
Nenhuma imagem externa, nenhum modelo externo: as cenas são
desenhadas por código próprio com verdade conhecida, e o modelo
aprende a **redesenhar por dentro** a partir dos conceitos.

## O que é

- Grade visual **24×24** (plano B declarado no desenho; 32×32
  custaria ~1,8× o tempo de geração por turno no A32), cada célula
  um código de **paleta própria de 16 cores**: preto, azul-noite,
  azul, ciano, verde-escuro, verde, amarelo, laranja, vermelho,
  rosa, roxo, marrom, cinza, branco, areia, azul-claro.
- **16 conceitos** imagináveis: gato, janela, noite, dia, sol, lua,
  estrela, casa, arvore, mar, flor, coracao, montanha, chuva,
  fogo, peixe. Conceito fora disso = limite honesto declarado
  ("não sei imaginar isso"), nunca invenção.
- Cada cena é um par **texto → grade** (`gato janela noite` →
  grade), com combinações sorteadas de uma gramática de
  compatibilidade (sol não combina com noite, peixe pede mar...)
  e variação de posição (±1 célula). As regras de desenho vivem
  só no gerador (`tools/treinar_imaginacao.py`); o modelo em C não
  desenha por regra — gera célula a célula, autoregressivamente.

## Como treinar

```sh
python3 tools/treinar_imaginacao.py --saida imaginacao.bin \
    --cenas 3600 --cenas-teste 600 --epocas 16 --seed 20261216
```

O script gera as cenas (treino e teste com sementes distintas —
teste é cena nunca vista), exporta no formato `ABRIMAGD`, compila
e chama o treinador próprio em C (`tools/treinar_imaginacao.c`,
Adam em lote, rede 132→128→128→16 tanh, entrada one-hot de
conceitos+posição+4 cores anteriores), grava `imaginacao.bin` e
mede o reconhecimento das grades geradas. O treinador em C é
C11 só stdlib: compila e roda no Termux também.

Dois detalhes de treino que a medição impôs:

- **Dropout do contexto anterior (30%)**: sem ele o modelo se
  apoia nas células já geradas e na geração greedy nunca "entra"
  na forma (sol/flor/gato somiam, fração esperada 0%).
- **Peso por classe rara**: cor rara (amarelo do sol, rosa da
  flor) pesa mais na perda, senão o fundo dominante engole.

## Checkpoint

`imaginacao.bin` (~142 KB, 35.600 pesos float32): magic
`ABRIMAG1`, versão, dimensões, cenas de treino, perda/acerto de
teste, pesos, checksum FNV-1a. Ausente = peça desligada e honesta;
corrompido = erro declarado. Não toca em `conversa.bin`.

## Sonho

`imaginacao_sonhar` remonta até 3 fragmentos de memória vivida
(texto + valência da emoção + saliência) em quadros que deformam
de um fragmento pro outro e formam a palavra do conceito
principal no fim. Valência média negativa = **pesadelo**: mais
escuro, mais vermelho/roxo, mais deformado, fragmentado —
diferença medida nos quadros, não só nome. O resumo volta pra
memória como episódio de origem "sonho" e
`imaginacao_sonho_aprender` consolida a forma sonhada com passo
pequeno em lote + replay de cenas-âncora (sem replay, o
esquecimento catastrófico apaga o resto — medido).

Honestidade: imaginação aqui é grade gerada a partir do que ele
aprendeu; sonho é remontagem interna de fragmentos. Não é ver,
não é sonhar humano, não é consciência — e a resposta declara
isso.

## Limites honestos

- Cena sintética limpa não é foto; reconhecer a própria grade por
  cor/forma não é reconhecer objeto no mundo ("gato" na câmera
  continua fora).
- A visão clássica mede cor **média global**: o céu azul-claro
  apaga o amarelo do sol na média. Ela reconhece bem
  brilho/cor dominante e bordas; cor local quem mede é a métrica
  própria da peça.
- Combinação nunca treinada pode sair misturada; o vocabulário é
  fechado (16 conceitos) até crescer com medição.
- Tempo de geração/sonho no Galaxy A32 ainda não medido no
  telefone.

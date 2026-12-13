# Câmera no telefone — VM fase 4

Como alimentar a porta VISAO do ABR com a câmera do celular
(Galaxy A32, Termux), usando só código próprio: captura por
foto em laço → quadros PPM numa pasta → `abr visao --fluxo`
extrai características clássicas + movimento dos pixels e
manda sinais para o cérebro.

> **Regra do Sergio (2026-12-13): não misturar modelos.** O
> próprio ABR é o modelo. Nenhum modelo externo (GGUF, LLM,
> modelo de visão pronto) pluga no ABR. A câmera é um órgão
> sensorial de código próprio; a inteligência mora no ABR.

> **Estado honesto:** este caminho foi construído e a parte de
> fluxo/movimento foi testada fora do telefone (quadros
> gerados, `abr demo-vm4`). A captura com a câmera de verdade
> **ainda não foi testada no aparelho** — só o teste no
> telefone confirma.

## Limites honestos

- Foto em laço **não é vídeo 30fps**: o `termux-camera-photo`
  leva alguns segundos por foto. Cadência real: ~1 quadro a
  cada poucos segundos.
- A visão é clássica (cores, brilho, contraste, bordas,
  movimento/direção por diferença de pixels). Não reconhece
  objetos: ela não sabe dizer "gato". Luz mudando na cena
  conta como movimento.
- Quadro repetido não inunda o cérebro: o fluxo só manda
  sinal quando a mudança passa do limiar (`--limiar`, padrão
  0,01 = 1% dos pixels mudaram).
- RAM: cérebro cheio ≈ 507 MiB só de núcleo. No A32
  (~1,2 GB livres), prefira semeadura menor para sobrar
  espaço para câmera + conversão + visão.

## Passo a passo no telefone

### 1. Instalar o Termux:API (app + pacote)

1. Instale o app **Termux:API** da **mesma fonte** do seu
   Termux (F-Droid ou GitHub — misturar fontes quebra a
   assinatura e o app não conversa com o Termux).
2. No Termux:

   ```sh
   pkg update
   pkg install termux-api
   ```

3. Dê permissão de câmera ao Termux:API:
   **Configurações → Apps → Termux:API → Permissões →
   Câmera → Permitir**.
4. Teste uma foto:

   ```sh
   termux-camera-photo -c 0 teste.jpg && ls -l teste.jpg
   ```

   `-c 0` é a câmera traseira; `-c 1` costuma ser a frontal.
   Se falhar, confira a permissão e se o app Termux:API está
   instalado da mesma fonte.

### 2. Instalar um conversor JPEG → PPM (escolha um)

O plugin de visão lê PPM/PGM (sem biblioteca externa). A foto
sai em JPEG, então precisa converter. O script detecta o que
existir, nesta ordem: `ffmpeg`, ImageMagick (`convert`/
`magick`), Python com Pillow. Instale um:

```sh
pkg install ffmpeg
# ou
pkg install imagemagick
# ou
pkg install python && pip install pillow
```

Se nenhum existir, o script para e diz exatamente isso —
nunca falha em silêncio.

### 3. Rodar os três processos

Em três sessões do Termux (ou com `&`), na pasta do ABR:

```sh
# 1) o cérebro (chat/cirurgia em 8080, plugins em 8081)
./abr servir

# 2) a visão em fluxo observando a pasta de quadros
./abr visao 8081 --fluxo quadros

# 3) a câmera fotografando para a pasta (a cada 3 s)
sh camera-termux.sh quadros 3 0
```

Depois abra `http://127.0.0.1:8080/cirurgia` no navegador do
telefone: o plugin `visao-classica` aparece plugado, com os
sinais recentes (características + movimento) chegando a cada
quadro com mudança suficiente.

Opções úteis:

- `./abr visao 8081 --fluxo quadros --limiar 0.03` — limiar
  maior = menos sinais (cena com luz tremendo).
- `./abr visao 8081 --fluxo quadros --intervalo-ms 1000` —
  varre a pasta 1×/s (padrão: a cada 500 ms).
- `sh camera-termux.sh quadros 5 1` — foto a cada 5 s com a
  câmera frontal.

Encerre cada processo com Ctrl+C. Desplugar a visão não apaga
o que o cérebro aprendeu (associações e episódios ficam).

## Como funciona por dentro

- `camera-termux.sh`: laço `termux-camera-photo` → converte
  para PPM reduzido (320 px de largura, para caber no tempo/
  RAM do telefone) → grava `quadros/qNNNNNN.ppm` com rename
  atômico (o fluxo nunca lê quadro pela metade).
- `abr visao --fluxo <pasta>`: varre a pasta em ordem de nome,
  processa só quadros novos, compara com o último quadro
  enviado e calcula movimento (fração de pixels que mudou),
  apareceu/sumiu (massa que clareou/escureceu) e direção
  (deslocamento do centro de massa da mudança). Abaixo do
  limiar, pula sem atualizar a referência — mudança lenta
  acumula até passar.
- O sinal vai pelo socket da VM (127.0.0.1) com orçamento e
  quarentena da fase 1: plugin que estoura é contido, e se o
  processo da visão cair, o cérebro despluga sozinho e
  continua.

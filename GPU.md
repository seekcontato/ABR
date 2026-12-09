# ABR — Suporte a GPU via OpenCL

## Por que OpenCL

É a única API de computação que cobre ao mesmo tempo:

- **Mali** (a GPU da maioria dos Androids — o alvo principal do ABR),
- **Adreno** (Qualcomm, via driver OpenCL do Android),
- **NVIDIA / AMD / Intel** no desktop,
- e até **CPU** via POCL (usado aqui para validar os kernels).

CUDA é só NVIDIA; Vulkan compute é o plano B futuro (ver "Ressalvas").

## O que é acelerado (e o que não é)

O custo do treino da rede autorregressiva está na projeção
`logits = W·h` e nos seus gradientes: três operações de tamanho
`vocab × dim` por token. Com vocabulário de 16–80 mil palavras, isso
domina tudo. Tokenização, conceitos, memória e chat continuam na CPU
(são baratos e sequenciais por natureza).

### Desenho

- `network/gpu_opencl.c/.h`: inicialização preguiçosa (procura
  dispositivo GPU; se não houver, qualquer dispositivo OpenCL —
  POCL/CPU serve), kernels compilados em runtime, e a função
  `abr_gpu_train()`, que executa o treino inteiro de uma chamada de
  `ar_train_ids`.
- **Dados residentes**: emb, W, bias e os ids são enviados uma vez e
  só voltam no fim. Por passo, o tráfego é zero além dos argumentos
  escalares dos kernels; a perda é acumulada no dispositivo e lida
  uma vez por época.
- **6 kernels por passo**, na fila em-ordem: `k_hidden` (monta h),
  `k_logits` (matvec vocab×dim), `k_softmax` (softmax estável +
  perda), `k_dh` (gradiente da oculta, com W antigo), `k_update`
  (SGD de W e bias), `k_emb` (SGD dos embeddings do contexto).
- **Semântica idêntica à CPU**: o SGD continua estritamente
  sequencial (o passo i+1 usa os pesos do passo i). Nada de
  "batch de gradientes" — isso mudaria a matemática. Só a ordem das
  somas em ponto flutuante pode diferir, então perdas finais podem
  divergir na 3ª–4ª casa, nunca qualitativamente.
- Em caso de QUALQUER erro no caminho GPU, as matrizes do hospedeiro
  ficam intactas e `ar_train_ids` refaz tudo na CPU, silenciosamente.

### Quando a GPU é usada

Dentro de `ar_train_ids` (que serve `treinar`, `continuar`,
`retomar` e o treino autônomo):

| Situação | Caminho |
|---|---|
| build padrão (`make`) | sempre CPU (o código GPU nem é compilado) |
| build `make gpu`, sem variável | GPU se `vocab × dim ≥ 200 000` |
| `ABR_GPU=0` | força CPU |
| `ABR_GPU=1` | força a tentativa de GPU (ignora o limiar) |
| sem dispositivo OpenCL | CPU, silenciosamente |

Abaixo do limiar, lançar 6 kernels por passo custa mais que o
matvec na CPU — por isso o diálogo pequeno (vocab ~370 × dim 16)
continua na CPU mesmo no build GPU.

`ABR_GPU_DEBUG=1` imprime o dispositivo usado e o custo por passo.

## Como compilar

### PC (Linux)

```bash
sudo apt install ocl-icd-opencl-dev   # headers + loader ICD
# (e o driver OpenCL da sua GPU: NVIDIA/AMD/Intel; ou `pocl` p/ CPU)
make gpu        # gera ./abr-gpu
./abr-gpu ...   # mesmos comandos do ./abr
```

### Termux (Android)

```bash
pkg install ocl-icd clinfo            # loader + ferramenta de diagnóstico
# o driver da Mali NÃO vem em pacote: ver a ressalva abaixo
make gpu
LD_LIBRARY_PATH=/vendor/lib64 ./abr-gpu nucleo   # exemplo
clinfo | grep -i mali                 # para conferir se achou a GPU
```

## RESSALVA DO TERMUX (importante)

No Android, a `libOpenCL.so` da Mali/Adreno existe, mas fica
**escondida** em `/vendor/lib64/` (ou `/vendor/lib64/egl/`), fora do
caminho de busca do Termux, e o Android restringe o acesso de apps
não-sistema a algumas bibliotecas do vendor. Na prática, pode ser
preciso:

- apontar o loader para o driver: `LD_LIBRARY_PATH=/vendor/lib64`
  (às vezes `/vendor/lib64/hw` ou extrair a lib do firmware), ou
  criar um ICD manual em `/etc/OpenCL/vendors/mali.icd` contendo o
  caminho da `.so`;
- em aparelhos com Android 10+, o linker namespace pode bloquear o
  carregamento mesmo com o caminho certo — nesses casos o caminho
  alternativo é **Vulkan compute** (exposto oficialmente aos apps)
  ou rodar via `adb shell`/root. Isso varia por fabricante e precisa
  ser testado aparelho a aparelho.

Enquanto a GPU não é encontrada, o ABR **simplesmente usa a CPU**,
como sempre fez — nada quebra.

## Medições (2026-12-09, VM Linux x86-64, POCL 5.0 sobre CPU EPYC)

POCL executa os kernels **na CPU** — ele valida a **correção**, não
a performance de uma GPU de verdade. Mesmo assim os números são
instrutivos:

**Correção — diálogo (dim 16, conversa-treino, 10 épocas, do zero):**

| | perda final | respostas do harness |
|---|---|---|
| CPU | 1,9199 | — |
| GPU (POCL) | 1,9199 | **byte-idênticas** nas 10 falas de prova |

**Correção + tempo — livro (base v4 + 1 época de livro_parte1,
vocab 1.021 → 15.673, 183.995 passos):**

| | tempo | µs/passo | perda final | harness |
|---|---|---|---|---|
| CPU | 4min05s | ~1.330 | 7,0102 | — |
| GPU (POCL) | 9min13s | 2.981 | 7,0101 | **idêntico** |

**Leitura dos números:**

- A matemática está certa: perdas iguais até a 4ª casa e respostas
  idênticas mesmo após 184 mil passos — a divergência de ponto
  flutuante não se amplifica.
- O POCL é **2,2× mais lento** que a CPU pura. O culpado é o
  **overhead de lançamento**: ~2,7 ms/passo de despacho do POCL
  (6 launches/passo) contra ~0,3 ms de computação útil. Num driver
  Mali/NVIDIA real, um lançamento custa ~5–20 µs (100× menos), e o
  mesmo passo cairia para a casa de 50–150 µs — ou seja, a
  expectativa em hardware real é **~10–25× mais rápido que esta
  CPU**, a confirmar no aparelho.
- A transferência de matrizes é desprezível no treino de livros:
  a época inteira foi UMA chamada (upload+download de ~8 MB no
  total). Em treinos muito picados ela pesaria mais — ver item 1
  de "O que falta".

## O que falta para produção

1. **Residência persistente**: hoje emb/W/bias sobem e descem a cada
   chamada de `ar_train_ids`. Manter os buffers vivos entre chamadas
   (com flag de "sujo" quando a CPU mexer nos pesos) elimina esse
   custo em treinos picados.
2. **Menos lançamentos por passo**: fundir `k_softmax`+`k_dh` e usar
   memória local/`float4` no matvec; em Mali, vetorização e tiling
   fazem diferença grande.
3. **Teste em hardware real**: validar em Mali (Android/Termux) e
   numa NVIDIA/AMD de desktop — POCL valida a *correção*, não a
   *performance*.
4. **Vulkan compute** como backend alternativo para os Androids em
   que o OpenCL do vendor estiver bloqueado.
5. Precisão: acumular a perda em `double` no dispositivo (hoje é
   `float`; erro relativo ~1e-4 na média da época, aceitável).

# Dataset v6 — contexto de memória maior (2026-12-14)

Pedido do Sergio: "Ele tem que ter contexto de memória maior pq ele
e um cérebro não é para ter limitações de memórias". Evidência do
telefone: "pode visitar" → "visitar aonde?" sem ligar com a própria
frase anterior — o prompt só tinha a fala atual.

## Três camadas (todas medidas, nenhuma fingida infinita)

1. **Janela de atenção 224 → 448 caracteres.** Custo medido
   (4 cabeças/3 camadas/dim 96, build -O2; -O3 nativo ~3x mais
   rápido no treino):

   | contexto | pesos | cache KV | gerar prompt cheio+60 | treino |
   |---|---|---|---|---|
   | 224 | 1,41 MiB | 0,49 MiB | 63 ms | 1351 tok/s |
   | **448** | **1,49 MiB** | **0,98 MiB** | **129 ms** | **1077 tok/s** |
   | 672 | 1,57 MiB | 1,48 MiB | 281 ms | 902 tok/s |
   | 896 | 1,66 MiB | 1,97 MiB | 400 ms | 757 tok/s |

   448 dobra a janela por +25% de tempo de época e ~0,5 MiB a mais
   de cache; 672/896 custam 2–3x a geração por pouco ganho e ainda
   esbarram no teto de 512 do cabeçalho do checkpoint. Migração:
   `abr continuar modelo.bin texto.txt N saida.bin --contexto=448`
   preserva os pesos e interpola os embeddings posicionais
   (`atn_expandir_contexto`); o modelo antigo continua carregando
   no binário novo, e o expandido exige binário que conheça a
   janela (o cabeçalho já guardava o contexto).

2. **Histórico no prompt** (`<|HISTORICO|>`): as últimas trocas
   (até 3, recentes primeiro, dentro do orçamento da janela com
   reserva para pensamento+resposta) entram antes do
   `<|PROMPT|>` em `conversar`/`servir`. Sem histórico, o prompt é
   idêntico ao de antes.

3. **Memória episódica no prompt** (`<|MEMORIA|>`): quando a fala
   pede lembrança ("lembra", "ontem", "você disse"...) e o
   hipocampo recupera episódio com similaridade ≥ 0,35, o episódio
   entra marcado no prompt. O hipocampo cresceu de 256 para 512
   episódios (anel; ~0,45 MiB de struct) com formato v2 campo a
   campo — o loader aceita o `hipocampo.bin` v1 do telefone e
   migra na ordem cronológica; salvar é sempre v2.

## Lote novo

`tools/montar_dataset_v6.py`: v5 inteiro + 2.000 blocos multiturno
no formato exato do runtime (histórico de 1–2 trocas, memória
episódica, troca de assunto para o histórico não prender a
resposta). Entidades das sondas de referência (breg, duque de
caxias, minecraft, joão) fora do lote — o montador falha se
vazarem. Nenhum dado de modelo externo (regra "não misture
modelos"; Luna-professor continua decisão do Sergio).

## Medição

Harness ganhou `Preludio:` (trocas anteriores separadas por
` || `) e reset de memória/hipocampo entre sondas; 6 sondas de
referência novas na categoria conversa (63 sondas no total).
Antes (modelo v5, código novo, 63 sondas com reset+prelúdio):
conversa 13/20 (referência 1/6), fato 15/16, fato_fora honesto
10/12, identidade 6/9, conta 5/6, tag-leak 0.
Depois (modelo v6 contexto 448): conversa 14/20, fato 15/16,
fato_fora 10/12, identidade 6/9, conta 5/6, tag-leak 0,
atratores 0. Referência: a FORMA da resposta de contexto foi
aprendida (5/6 respostas no padrão certo, ex. "você vai visitar
sua mãe em X, senhor"), mas a ENTIDADE copiada do histórico
ainda sai trocada (0/6 exatas: diz florianópolis em vez de
duque de caxias, lola em vez de breg) — copiar nome raro é o
gargalo medido do modelo de 391 mil parâmetros, não a janela.
Treino do vencedor: v5 expandido para 448 + 3 épocas no v6
(perda 0,5451) + 6 épocas no lote multiturno + 4 no lote de
cópia com nomes inventados + 4 no lote de cópia com nomes
reais variados (lotes em ~/workspace/abr-treino-v6/).
Suíte: 3844 ok, 0 falharam. Modelo: conversa-v6.bin.

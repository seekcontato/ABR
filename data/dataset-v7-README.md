# Dataset v7 — correção do atrator de gato (2026-12-14)

Evidência do Galaxy A32 com o v6: "oi" → pensamento "lembro do
gato que o senhor mencionou" → "o pipoca deve estar bem, senhor,
dormindo na janela como sempre." Depois "quer???" e "quem é a
luna?" com o mesmo template e nome trocado.

## Diagnóstico medido

- O histórico entrava no prompt de **toda** fala, sem checar se a
  fala pedia referência.
- O lote focado de cópia do v6 super-representou o template
  gato/nome/"deve estar bem... dormindo": no harness, o v6
  respondia saudação, tchau, obrigado e até conta com gato
  dormindo — e vários "acertos" de conversa eram esse atrator
  contando pelo critério fraco "senhor" (conversa 14/23 com o
  atrator; sem ele, 9/23 e 8 não-sei).

## Correção (código + treino)

1. **Histórico só com referência**: saudação e assunto novo não
   recebem `<|HISTORICO|>`; entra com pedido de lembrança,
   pronome/elipse de seguimento ou palavra de conteúdo repetida
   de uma troca recente (`fala_pede_historico`).
2. **Gate de ancoragem de entidade**: geração que nomeia
   entidade/atrator sem âncora na fala/contexto é retentada até
   3 vezes; se persistir, o gate mental rejeita e vira honesto.
   "Quem é/o que é X" entrou no gate factual ancorado.
3. **Rebalanceamento**: `dataset-v7-treino.txt` = v6 filtrado
   (fora 159 blocos do template) + lote anti-atrator
   (`lote-v7-antiatrator.txt`, 285 blocos únicos): saudação/
   conversa sem histórico, troca de assunto, "quem é X"
   desconhecido honesto e referência variada sem o template
   dormindo. Perguntas das sondas fora do lote (montador falha
   se coincidir). Nenhum dado de modelo externo.

Reprodução: `python3 tools/montar_dataset_v7.py`

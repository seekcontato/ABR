# Dataset v5 — correção pós-telefone (2026-12-14)

Evidência do Galaxy A32: a honestidade do v4 vazou para saudação e conversa ("oi" e "oq vc faz" respondidos com "não conheço"). O v5 é o v4 inteiro mais um lote de conversa/identidade (872 blocos gerados, 267 duplicatas removidas): saudações, função, identidade e conversa curta em formulações variadas, ensinando que recusa é só para fato desconhecido. Perguntas das sondas nunca entram (o montador falha se coincidir). Nenhum dado de modelo externo.

Total v5: 12723 blocos (v4: 12118). Formato idêntico ao v3/v4 (tags de papel). `dataset-v5-treino.txt` embaralhado com semente fixa; prova segurada = cada 10º bloco.

Reprodução: `python3 tools/montar_dataset_v5.py`

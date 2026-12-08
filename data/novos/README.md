# data/novos/ — textos novos para o treino autônomo (v0.9.3)

Jogue arquivos `.txt` aqui para o ABR treinar sozinho com eles.

- `abr observar data/novos` — treina cada `.txt` novo e move o
  processado para `data/novos/treinados/`.
- `abr servir` — ao iniciar, varre esta pasta sozinho.
- Só arquivos `.txt` são treinados; outros arquivos (como este
  README.md) são ignorados.
- Arquivo vazio ou maior que 1 MB fica na pasta (não é treinado).
- Um arquivo com o mesmo conteúdo de um já treinado é reconhecido
  (hash) e movido sem treinar de novo.
- O treino é da rede, não da base de conhecimento: um `.txt` com
  `[CONCEITO]` vira texto de treino da rede, não conceito da base
  (para conceitos, use `abr aprender`).

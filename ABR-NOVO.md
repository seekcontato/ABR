# ABR novo — cérebro de verdade

Refeito do zero em 2026-12-11, por decisão do Sergio: *"o projeto tá muito
simulado, não quero isso, refaça ele todo"*.

## O que foi descartado do projeto antigo, e por quê

| No projeto antigo | Por que saiu |
|---|---|
| Órgãos como fórmulas (dopamina, saliência, valor como escalares calculados em código) | Fórmula fingindo ser órgão. Se um sinal modula o aprendizado, ele tem que nascer da atividade da rede (erro de previsão dela mesma), não de um cálculo por fora. |
| Cérebro "realizando" uma tabela de pesos (MLP importado para neurônios) | A inteligência morava na tabela; os neurônios eram encenação. Aqui não há tabela: o que o cérebro sabe está nas sinapses dele, e só nelas. |
| Base de conceitos respondendo verbatim | Memória declarativa sem passar pela geração. Aqui lembrar é reativar padrão de neurônios. |
| Regra de matemática | Conta por regra não é cérebro gerando. Se ele um dia souber somar, será porque aprendeu. |
| Fallbacks prontos de assistente | Sem respostas prontas. A única frase fixa é a recusa mínima de honestidade (ver abaixo), porque ela é o convite ao ensino. |
| Maquinaria de simulação de hipóteses | Hipótese testada por código externo é simulação. Aqui quem compete são os neurônios (inibição lateral, fileira ativa). |

O projeto antigo continua preservado e publicado em `~/workspace/abr-dev`.
Esta árvore é nova e não toca nele.

## Princípios (visão do Sergio)

1. **O núcleo É o cérebro, um único modo.** Não há dois cérebros, não há
   tabela atrás dos neurônios.
2. **Neurônios nascem.** Quando entra conteúdo novo que a rede não
   reconhece, neurônios novos são recrutados para aquele padrão. Neurônio
   fraco, no teto, é substituído por um novo que herda o lugar e as
   conexões de saída.
3. **Ativação esparsa — a fileira ativa.** Igual à gaveta de arquivos: só um
   fragmento da rede dispara por vez. Inibição lateral escolhe os
   vencedores; o resto cala.
4. **Reconstrução dentro dos neurônios.** Antes de responder, a ativação se
   espalha pela rede; os melhores neurônios criam a melhor palavra. O
   processamento é visível (fileira, disparos, candidatos) e não-instantâneo
   (ritmo letra a letra no terminal).
5. **Aprende conversando, gera as próprias palavras.** Sem respostas prontas
   de assistente. O que ele diz nasce da ativação chegando aos neurônios de
   saída.
6. **Honestidade e ensino por experiência.** Se nenhum padrão completa —
   atividade fraca nos neurônios de saída — ele diz que não sabe e pede
   ensino. A explicação do Sergio vira padrão gravado nos neurônios e é
   reproduzida depois.
7. **Alimentação gradual, em grupos pequenos.** Um arquivo por vez, pares
   linha a linha, como o livro no liquidificador: picar, mastigar, guardar.
8. **Simples e direto.** C sem dependências, roda no Termux (Galaxy A32,
   ~1 GB livre). Teto configurado (referência 5 milhões de neurônios),
   semeadura de 2.000, crescimento gradual.

## Anatomia

Uma única população de neurônios que disparam (potencial, limiar, período
refratário, traço de elegibilidade), ligada por sinapses de verdade — cada
sinapse tem origem, destino, peso e **atraso** (em passos). O atraso é como
a rede enxerga o tempo: um caractere de 3 passos atrás só alcança o destino
3 passos depois, então contexto é anatomia, não janela calculada.

Regiões (conectividade e plasticidade diferentes = anatomia, não simulação):

- **Entrada** — 64 neurônios, um por token do alfabeto do Sergio
  (`" \n.,!?;:-'"()0123456789abcdefghijklmnopqrstuvwxyzáàâãéêíóôõúüç`,
  mais `<bos>` e `<fim>`), e 1 neurônio tônico que dispara sempre (o viés
  vivo da rede). Quem fala estimula estes neurônios.
- **Associação** — a população semeada. Cada neurônio recebe sinapses de
  entrada com atrasos variados (seletivo a padrões temporais) e sinapses
  recorrentes de outros neurônios de associação. Compete na fileira ativa.
- **Memória** — neurônios recrutados quando um padrão novo aparece. Nasce
  ligado aos neurônios de entrada do contexto que o provocou (com os
  atrasos certos), então o mesmo contexto o faz disparar de novo:
  separação de padrões por nascimento, completação por reativação.
- **Saída** — 64 neurônios, um por token. O próximo caractere é o neurônio
  de saída que a ativação mais empurrou. Não há argmax sobre tabela de
  outro modelo: há potencial acumulado por sinapses.

Não há pontes simuladas por código fora da rede: toda influência de um
neurônio sobre outro passa por uma sinapse com peso e atraso, e pode ser
enfraquecida, podada ou herdada.

### Um passo do cérebro

1. Potenciais decaem; refratários contam.
2. Entregas agendadas (sinapses cujo atraso venceu) somam nos destinos.
3. O caractere atual estimula seu neurônio de entrada, que dispara.
4. Associação e memória competem: os `k` de maior potencial acima do limiar
   disparam (a fileira ativa); os perdedores sofrem inibição lateral.
5. Os disparos da fileira chegam à saída; o potencial de cada neurônio de
   saída é a previsão do próximo caractere.
6. Se há um caractere-alvo (ensino/alimento), a plasticidade age (abaixo).

## Plasticidade — só local, só nas sinapses coativas

- **Saída (delta local):** cada sinapse que chega a um neurônio de saída
  muda conforme o traço de elegibilidade do neurônio de origem e o erro
  daquele neurônio de saída (alvo menos ativação). É local: origem, destino
  e o sinal de ensino que clampou a saída.
- **Associação/memória (Hebb/STDP):** sinapse cuja origem disparou pouco
  antes do destino fortalece; o traço de elegibilidade carrega o "pouco
  antes" no tempo.
- **Surpresa modula:** o erro de previsão é da própria rede — se ela já
  previa o caractere, quase nada muda; se errou feio, a plasticidade é
  maior naquele passo. Nenhum escalar de "dopamina" calculado fora: é a
  diferença entre o que a rede previu e o que aconteceu.
- **Ensino por experiência:** quando o Sergio ensina, o par (pergunta,
  explicação) é apresentado repetidas vezes com plasticidade alta e recruta
  neurônios de memória para o padrão. Uma exposição já grava; repetição e
  replay consolidam.
- **Sono/replay:** os episódios vividos ficam como sequências de disparos de
  entrada (anel de episódios). Dormir reapresenta os episódios à rede com
  plasticidade baixa e poda sinapses fracas. Consolidação é reativação,
  não um relatório.

## Honestidade

Se o maior potencial de saída fica abaixo do limiar de honestidade, nenhum
padrão completou: o cérebro diz a frase mínima fixa
*"não sei, senhor. me ensina?"* e a próxima fala do Sergio é tratada como
ensino. É a única frase pronta do sistema, documentada aqui: ela não finge
conhecimento, é o convite para aprender. Todo o resto é gerado.

## Persistência

O cérebro inteiro — neurônios, sinapses, episódios, contadores — salva num
arquivo só (`cerebro.bin`) e recarrega idêntico. Não há modelo separado do
cérebro: o arquivo É o cérebro.

## Como medir

- Sonda de conversa real, sessão limpa por fala: "oi", "tchau", "kkk",
  "como você funciona", "quem é você", "quantos olhos nós temos".
- Comparação honesta com o campeão do projeto antigo (mlp2: "oi" e "kkk"
  certos, resto garbleia). Espera-se começar mais fraco: o critério aqui é
  ser real e aprender, não vencer a tabela no primeiro dia.
- Testes próprios desde o início (`make test`): disparo/refratário,
  fileira esparsa, aprendizado de padrão ensinado, recrutamento,
  substituição com herança, persistência, honestidade com atividade fraca.

## Medições da primeira versão (2026-12-11)

Receita: exemplos_conversa_v3 15 épocas → exemplos_foco_v3 10 →
conversa 10 → foco 10, pares embaralhados, gradual.
Acerto de próximo caractere na resposta: conversa 0,48 → 0,67;
foco 0,77 → 0,96. População: 2.000 semeados → 9.006 neurônios
(7.006 nascidos de memória), 714.972 sinapses, cérebro de 11,6 MB.
Testes: 27 ok, 0 falhas, sem warnings.

Sonda no conversar real, sessão limpa por fala, lado a lado com o
campeão do projeto antigo (mlp2, tabela MLP realizada em neurônios):

| fala | mlp2 (antigo) | abr-novo (este) |
|---|---|---|
| oi | **oi, senhor.** | a oitcoi, senhor, tudo bem? |
| tchau | garble | te, senhor, tudo bem? |
| kkk | **kk é risado, senhor.** | **kkk é risada, senhor.** |
| como você funciona | garble | ou senhor, até logo. |
| quem é você | garble | **eu processo palavras, senhor.** |
| quantos olhos nós temos | garble | **dois olhos, senhor.** |
| obrigado / bom dia / você aprende / gato | garble (gato via base de conceitos) | garble |

Ensino por experiência, cérebro recém-semeado: "o que é python?" →
"não sei, senhor. me ensina?" → ensinado → reproduz exato
"python é uma linguagem de programação, senhor." (força 0,87).

Sono: replay leve de 256 episódios + poda de recorrentes fracas
preserva kkk/quem/olhos; poda agressiva das sinapses para a saída
quebrava a geração e foi revertida — sinapse fraca para a saída soma
em conjunto.

O que falta: primeiro caractere de fala curta ("oi" ainda não sai
limpo), ortografia geral abaixo da tabela antiga, crescimento de
memória rápido demais (recrutamento ainda generoso), sinapses em
float (compactar para INT8+índice local é etapa futura, medindo a
fidelidade), e comida maior (dialogos_v4 ainda não entrou).

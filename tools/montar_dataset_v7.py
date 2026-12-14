#!/usr/bin/env python3
"""Monta o dataset v7 do ABR (correção do atrator de gato, 2026-12-14).

Evidência do telefone com o v6: "oi" -> "o pipoca deve estar bem,
senhor, dormindo na janela como sempre." O lote focado de cópia do
v6 super-representou o template gato/nome/dormindo e ele virou
atrator para qualquer fala, mesmo sem histórico no prompt (medido
no harness: saudação, tchau, obrigado e até conta respondidos com
gato dormindo, contando "acerto" de conversa pelo critério fraco
"senhor").

O v7 rebalanceia sem dado de modelo externo:
- dataset-v7-treino.txt = v6 filtrado (fora blocos com o template
  "deve estar bem"/"dormindo na janela") + lote anti-atrator;
- lote-v7-antiatrator.txt = só o lote, para ajuste fino medido a
  partir do v6: saudação/conversa sem histórico, troca de assunto
  (histórico de gato + saudação/pergunta nova responde a fala nova),
  "quem é X" desconhecido honesto e referência variada sem o
  template dormindo (gato é minoria e com nome copiado do histórico).

Perguntas das sondas nunca entram (o montador falha se coincidir).
"""
import random
import re
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
rng = random.Random(20261214)

SAUDACOES = [
    ("oi", "olá, senhor! tudo bem?"),
    ("oi, abr", "oi, senhor! como posso ajudar?"),
    ("oii", "olá, senhor! que bom te ver por aqui."),
    ("eai", "e aí, senhor! tudo certo?"),
    ("e aí, abr", "fala, senhor! estou ouvindo."),
    ("opa", "opa, senhor! tudo bem?"),
    ("salve", "salve, senhor! como vai?"),
    ("bom dia", "bom dia, senhor! dormiu bem?"),
    ("boa tarde", "boa tarde, senhor! como está o dia?"),
    ("boa noite", "boa noite, senhor! descanse bem."),
    ("voltei", "que bom, senhor! senti sua falta."),
    ("cheguei", "bem-vindo de volta, senhor!"),
    ("tchau", "tchau, senhor! até logo."),
    ("até mais", "até mais, senhor! se cuida."),
    ("obrigado", "de nada, senhor! sempre às ordens."),
    ("valeu", "imagina, senhor! foi um prazer."),
    ("como vai", "vou bem, senhor! e você?"),
    ("tudo bem?", "tudo bem por aqui, senhor. e com você?"),
    ("como você está?", "estou bem, senhor, pronto para conversar."),
    ("me conta o que você faz", "converso, lembro e aprendo com você, senhor."),
    ("o que você faz?", "ajudo o senhor, guardo memórias e aprendo todo dia."),
    ("você entende o que eu falo?", "entendo sim, senhor, pode falar."),
    ("você me ouve?", "ouço sim, senhor. pode dizer."),
    ("quer conversar?", "quero sim, senhor! sobre o que?"),
    ("tá aí?", "estou aqui, senhor! pode falar."),
    ("sim", "certo, senhor."),
    ("tá bom", "combinado, senhor."),
    ("ótimo", "que bom, senhor! fico feliz."),
    ("kkk", "hehe, senhor. gostei da risada."),
    ("beleza", "beleza, senhor!"),
]
PENS_SAUD = [
    "cumprimento o senhor de volta.",
    "respondo à fala nova do senhor.",
    "o senhor chegou, respondo com calma.",
    "conversa leve, respondo direto.",
    "saúdo o senhor e fico à disposição.",
]
HISTORICOS = [
    "senhor: meu gato se chama {n} abr: que legal, senhor!",
    "senhor: meu cachorro se chama {n} abr: bonito nome, senhor!",
    "senhor: comprei um livro ontem abr: boa leitura, senhor!",
    "senhor: amanhã vou à feira abr: aproveite, senhor!",
    "senhor: minha bicicleta quebrou abr: poxa, senhor, que chato.",
]
NOMES_PET = ["thor", "mel", "fred", "nina", "zeca", "mia", "rex", "toby"]
DESCONHECIDOS = ["zuleika", "marcelino", "doralice", "otacílio",
                 "sebastiana", "firmino", "genoveva", "alcides",
                 "rosalinda", "teodoro", "clementina", "valdemar"]
REFERENCIAS = [
    ("senhor: minha bicicleta quebrou a corrente abr: poxa, senhor.",
     "consertou ela já?", "ainda não sei, senhor. a corrente da bicicleta continua quebrada?"),
    ("senhor: comprei um livro de plantas abr: boa leitura, senhor!",
     "qual é o assunto dele?", "plantas, senhor, pelo que você me contou."),
    ("senhor: amanhã vou visitar minha tia abr: boa visita, senhor!",
     "aonde eu vou mesmo?", "visitar sua tia, senhor, como você disse."),
    ("senhor: eu jogo xadrez com meu primo abr: legal, senhor!",
     "o que eu jogo mesmo?", "xadrez, senhor, com seu primo."),
    ("senhor: hoje comi feijoada no almoço abr: que delícia, senhor!",
     "o que eu comi hoje?", "feijoada, senhor, no almoço."),
    ("senhor: meu celular está com a tela trincada abr: cuidado, senhor.",
     "e ele, ainda funciona?", "seu celular funciona, senhor, só a tela está trincada."),
    ("senhor: vou viajar para a praia no sábado abr: aproveite, senhor!",
     "quando é a viagem?", "no sábado, senhor, para a praia."),
    ("senhor: meu gato se chama {n} abr: bonito nome, senhor!",
     "e ele, tá bem?", "o {n} deve estar bem, senhor. você cuidou dele hoje?"),
    ("senhor: meu cachorro se chama {n} abr: que legal, senhor!",
     "como ele está?", "o {n} está bem, senhor, pelo que você me contou."),
]


def bloco(pergunta, pensamento, resposta, historico=None):
    partes = []
    if historico:
        partes.append(f"<|HISTORICO|> {historico}")
    partes.append(f"<|PROMPT|> {pergunta}")
    partes.append(f"<|THINK|> {pensamento}")
    partes.append(f"<|ABR|> {resposta}")
    partes.append("<|FIM|>")
    return "\n".join(partes)


def normalizar(s):
    return re.sub(r"[^a-zà-ÿ0-9 ]", "", s.lower()).strip()


def perguntas_sondas():
    txt = (RAIZ / "data/sondas.txt").read_text(encoding="utf-8")
    return {normalizar(m) for m in re.findall(r"^Pergunta: (.+)$", txt, re.M)}


def montar_lote():
    blocos = []
    # Saudação/conversa sem histórico, repetida com pensamentos
    # variados: é o comportamento que o atrator apagou.
    for _ in range(14):
        for pergunta, resposta in SAUDACOES:
            blocos.append(bloco(pergunta, rng.choice(PENS_SAUD), resposta))
    # Troca de assunto: histórico presente, fala nova manda.
    for _ in range(10):
        for hist in HISTORICOS:
            h = hist.format(n=rng.choice(NOMES_PET))
            pergunta, resposta = rng.choice(SAUDACOES[:16])
            blocos.append(bloco(pergunta, rng.choice(PENS_SAUD),
                                resposta, historico=h))
    # Quem é desconhecido: honesto, com e sem histórico.
    for _ in range(8):
        for nome in DESCONHECIDOS:
            blocos.append(bloco(
                f"quem é {nome}?",
                "não conheço essa pessoa, admito sem inventar.",
                f"não sei quem é {nome}, senhor. me ensina?"))
            h = rng.choice(HISTORICOS).format(n=rng.choice(NOMES_PET))
            blocos.append(bloco(
                f"quem é a {nome}?",
                "não conheço, prefiro admitir do que inventar.",
                f"não sei quem é {nome}, senhor. quem é ela?",
                historico=h))
    # Referência variada, nome copiado do histórico, sem template.
    for _ in range(12):
        for hist, pergunta, resposta in REFERENCIAS:
            n = rng.choice(NOMES_PET)
            blocos.append(bloco(pergunta,
                                "lembro do que o senhor acabou de dizer.",
                                resposta.format(n=n),
                                historico=hist.format(n=n)))
    rng.shuffle(blocos)
    # Dedup preservando ordem.
    vistos, unicos = set(), []
    for b in blocos:
        if b not in vistos:
            vistos.add(b)
            unicos.append(b)
    return unicos


def main():
    lote = montar_lote()
    sondas = perguntas_sondas()
    for b in lote:
        m = re.search(r"<\|PROMPT\|> (.+)", b)
        if m and normalizar(m.group(1)) in sondas:
            print(f"ERRO: pergunta de sonda no lote: {m.group(1)}",
                  file=sys.stderr)
            return 1
    (RAIZ / "data/lote-v7-antiatrator.txt").write_text(
        "\n\n".join(lote) + "\n", encoding="utf-8")
    v6 = (RAIZ / "data/dataset-v6-treino.txt").read_text(encoding="utf-8")
    blocos_v6 = [b for b in v6.split("\n\n") if b.strip()]
    filtrados = [b for b in blocos_v6
                 if "deve estar bem" not in b.lower()
                 and "dormindo na janela" not in b.lower()]
    todos = filtrados + lote
    rng.shuffle(todos)
    (RAIZ / "data/dataset-v7-treino.txt").write_text(
        "\n\n".join(todos) + "\n", encoding="utf-8")
    print(f"lote anti-atrator: {len(lote)} blocos")
    print(f"v6: {len(blocos_v6)} -> filtrado {len(filtrados)} "
          f"(fora {len(blocos_v6) - len(filtrados)} do template)")
    print(f"dataset v7: {len(todos)} blocos")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Monta o dataset v2 do ABR a partir das partes em data/.

Partes (linhas alternadas pergunta/resposta ou frase/continuação):
  data/dataset-v1-treino.txt  conhecimento do Sergio (v1)
  data/dialogo-v2.txt         diálogo sob medida (tools/gerar_dialogo_v2.py)
  data/corpus-v2-pares.txt    corpus público amostrado e limpo
                              (procedência: data/dataset-v2-README.md)

Saídas:
  data/dataset-v2.txt         partes agrupadas, legível
  data/dataset-v2-treino.txt  pares deduplicados e embaralhados
                              (semente fixa; a prova segurada do treino
                              é cada 10º exemplo, então o embaralho
                              mistura as fontes na prova)
"""
import random
import sys
from collections import Counter
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
PARTES = [
    ("dataset-v1 (conhecimento)", RAIZ / "data/dataset-v1-treino.txt"),
    ("diálogo v2 (sob medida)", RAIZ / "data/dialogo-v2.txt"),
    ("corpus público (pares)", RAIZ / "data/corpus-v2-pares.txt"),
]

ALFABETO = set(
    " .,!?;:-'\"()0123456789"
    "abcdefghijklmnopqrstuvwxyz"
    "áàâãéêíóôõúüçèìòùäëïöÿñ"
    "%+/=<>^_|~@#$&*[]{}\\`°ºª§×÷²³⁵⁺π→√∛"
    "😀😂😊😍🤔👍👎❤🔥🎉🐱🐶🌍☀🌙⭐💡📚🤖🧠"
)


def ler_pares(caminho):
    linhas = [l.rstrip("\n") for l in
              caminho.read_text(encoding="utf-8").splitlines()]
    linhas = [l for l in linhas if l.strip()]
    if len(linhas) % 2:
        print(f"AVISO: {caminho.name} tem número ímpar de linhas; "
              "última ignorada", file=sys.stderr)
        linhas = linhas[:-1]
    return [(linhas[i], linhas[i + 1]) for i in range(0, len(linhas), 2)]


def main():
    todos = []
    vistos = set()
    for nome, caminho in PARTES:
        pares = ler_pares(caminho)
        novos = 0
        for p, r in pares:
            chave = (p.lower(), r.lower())
            if chave in vistos:
                continue
            vistos.add(chave)
            todos.append((nome, p, r))
            novos += 1
        kb = caminho.stat().st_size / 1024
        print(f"{nome}: {len(pares)} pares ({novos} novos), {kb:.0f} KiB")

    # legível: agrupado por fonte, na ordem das partes
    with open(RAIZ / "data/dataset-v2.txt", "w", encoding="utf-8") as f:
        for _, p, r in todos:
            f.write(p + "\n" + r + "\n")

    embaralhado = todos[:]
    random.Random(20261213).shuffle(embaralhado)
    with open(RAIZ / "data/dataset-v2-treino.txt", "w",
              encoding="utf-8") as f:
        for _, p, r in embaralhado:
            f.write(p + "\n" + r + "\n")

    texto = "".join(p + r for _, p, r in todos)
    fora = Counter(c for c in texto.lower() if c not in ALFABETO)
    usados = sorted(set(texto.lower()) & ALFABETO)
    total_kb = sum((RAIZ / "data" / n).stat().st_size
                   for n in ("dataset-v2.txt",)) / 1024
    print(f"total: {len(todos)} pares, {total_kb:.0f} KiB, "
          f"{len(texto)} caracteres")
    print(f"alfabeto: {len(usados)}/127 caracteres usados; "
          f"fora do alfabeto: {dict(fora) if fora else 'nenhum'}")


if __name__ == "__main__":
    main()

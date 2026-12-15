#!/usr/bin/env python3
"""Monta o dataset v8: mesmo conteúdo do v7, tags próprias do ABR.

Conversão (ver data/tags-README.md):
    <|PROMPT|> -> <|FALA|>
    <|THINK|>  -> <|PENSAMENTO|>
As demais tags já eram nomes convencionais em português e ficam:
    <|ABR|> <|FIM|> <|VISAO|> <|TEXTO|> <|CONTINUA|>
    <|HISTORICO|> <|MEMORIA|>

Falha se alguma pergunta de data/sondas.txt aparecer como linha
<|FALA|> do corpus (dedup do harness) ou se sobrar tag antiga.
"""
from pathlib import Path
import re
import sys

RAIZ = Path(__file__).resolve().parent.parent
ENTRADA = RAIZ / "data" / "dataset-v7-treino.txt"
SAIDA = RAIZ / "data" / "dataset-v8-treino.txt"
SONDAS = RAIZ / "data" / "sondas.txt"

CONVERSAO = {
    "<|PROMPT|>": "<|FALA|>",
    "<|THINK|>": "<|PENSAMENTO|>",
}
TAGS_PROPRIAS = {
    "<|FALA|>", "<|PENSAMENTO|>", "<|ABR|>", "<|FIM|>",
    "<|VISAO|>", "<|TEXTO|>", "<|CONTINUA|>",
    "<|HISTORICO|>", "<|MEMORIA|>",
}


def normalizar(texto: str) -> str:
    return re.sub(r"\s+", " ", texto.strip().lower())


def main() -> int:
    texto = ENTRADA.read_text(encoding="utf-8")
    for antiga, propria in CONVERSAO.items():
        texto = texto.replace(antiga, propria)

    encontradas = set(re.findall(r"<\|[A-Z]+\|>", texto))
    desconhecidas = encontradas - TAGS_PROPRIAS
    if desconhecidas:
        print(f"erro: tags fora do sistema próprio: {sorted(desconhecidas)}",
              file=sys.stderr)
        return 1

    falas = {
        normalizar(linha[len("<|FALA|>"):])
        for linha in texto.splitlines()
        if linha.startswith("<|FALA|>")
    }
    perguntas = [
        normalizar(linha.split(":", 1)[1])
        for linha in SONDAS.read_text(encoding="utf-8").splitlines()
        if linha.startswith("Pergunta:")
    ]
    vazadas = [p for p in perguntas if p in falas]
    if vazadas:
        print(f"erro: sondas vazadas no corpus: {vazadas}", file=sys.stderr)
        return 1

    SAIDA.write_text(texto, encoding="utf-8")
    contagem = {tag: texto.count(tag) for tag in sorted(TAGS_PROPRIAS)}
    print(f"{SAIDA.relative_to(RAIZ)}: {len(texto.encode('utf-8'))} bytes")
    for tag, n in contagem.items():
        print(f"  {tag} {n}")
    print(f"sondas conferidas: {len(perguntas)}, vazadas: 0")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

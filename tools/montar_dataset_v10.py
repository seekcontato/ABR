#!/usr/bin/env python3
"""Monta o dataset v10: v9 inteiro + lote da peça da opinião.

Peça 7 do quebra-cabeça (2026-12-15, lobo frontal F1+F2): a
preferência aprendida da experiência (valência+confiança por
tema, cognition/preferencia.c) entra no prompt como
<|OPINIAO|> tema: X; posicao: Y; emocao: Z; porque: episódio
só na pergunta de opinião. Este lote ensina os neurônios a
VERBALIZAR a posição injetada — gosto, não gosto, neutro e o
honesto "ainda não tenho opinião" sem experiência — nunca a
inventar posição sem contexto. A posição vem da experiência;
a frase, dos neurônios. Nenhum dado de modelo externo.

Falha se alguma pergunta de data/sondas.txt aparecer como
linha <|FALA|> do corpus ou se sobrar tag fora do sistema.
"""
from pathlib import Path
import re
import sys

RAIZ = Path(__file__).resolve().parent.parent
ENTRADA = RAIZ / "data" / "dataset-v9-treino.txt"
LOTE = RAIZ / "data" / "lote-v10-opiniao.txt"
SAIDA = RAIZ / "data" / "dataset-v10-treino.txt"
SONDAS = RAIZ / "data" / "sondas.txt"

TAGS = {
    "<|FALA|>", "<|PENSAMENTO|>", "<|ABR|>", "<|FIM|>",
    "<|VISAO|>", "<|TEXTO|>", "<|CONTINUA|>",
    "<|HISTORICO|>", "<|MEMORIA|>", "<|EMOCAO|>", "<|OPINIAO|>",
}

# (tema normalizado, forma na pergunta, episódio "porque" como
# o runtime injeta: fala guardada do hipocampo, minúsculas)
TEMAS = [
    ("gato", "gatos", "meu gato breg dorme no sofá comigo"),
    ("cachorro", "cachorros", "o cachorro do vizinho late de noite"),
    ("futebol", "futebol", "jogamos futebol no campinho domingo"),
    ("chuva", "chuva", "a chuva molhou a roupa no varal"),
    ("café", "café", "o senhor tomou café comigo de manhã"),
    ("livro", "livros", "o senhor leu um livro de astronomia"),
    ("música", "música", "ouvimos música enquanto o senhor programava"),
    ("praia", "praia", "o senhor contou da praia de copacabana"),
    ("bicicleta", "bicicleta", "a bicicleta quebrou a corrente ontem"),
    ("minecraft", "minecraft", "o senhor jogou minecraft com o joão"),
    ("sono", "dormir cedo", "dormi e consolidei os episódios da conversa"),
    ("barulho", "barulho", "o barulho da rua acordou todo mundo"),
    ("calor", "calor", "fez muito calor na tarde de ontem"),
    ("computador", "computador", "o senhor programou no computador a noite toda"),
    ("bolo", "bolo", "a vizinha trouxe bolo de cenoura pra gente"),
    ("ônibus", "ônibus", "o ônibus atrasou e o senhor chegou tarde"),
]

EMOCOES = ["calma", "interesse", "satisfação", "nostalgia",
           "alegria", "confusão"]

PERGUNTAS = [
    "o que você acha de {forma}?",
    "você gosta de {forma}?",
    "qual sua opinião sobre {forma}?",
    "me fala, você curte {forma}?",
    "e aí, gosta de {forma}?",
    "o que acha de {forma}, abr?",
]

PENSAMENTOS = [
    "Leio minha preferência aprendida e digo minha posição.",
    "Minha opinião vem do que vivi com esse tema.",
    "Digo o que acho, com o motivo da minha memória.",
    "Verbalizo a posição que minha experiência formou.",
]

RESP_GOSTO = [
    "Eu gosto de {forma}, senhor. {porque_cap} e isso ficou marcado em mim.",
    "Gosto de {forma}, senhor: minha experiência com isso foi boa.",
    "Minha opinião: gosto de {forma}, senhor. Lembro que {porque}.",
    "Curto {forma}, senhor. É gosto aprendido do que vivi.",
]
RESP_NAO_GOSTO = [
    "Não gosto de {forma}, senhor. {porque_cap} e isso pesou contra.",
    "Não curto {forma}, senhor: minha experiência com isso foi ruim.",
    "Minha opinião: não gosto de {forma}, senhor. Lembro que {porque}.",
    "Evito {forma}, senhor. É desgosto aprendido do que vivi.",
]
RESP_NEUTRO = [
    "Sou neutro sobre {forma}, senhor: vivi os dois lados e não pende pra nenhum.",
    "Minha opinião sobre {forma} é neutra, senhor, sem gosto nem desgosto formado.",
]
RESP_SEM = [
    "Ainda não tenho opinião sobre {forma}, senhor. Não vivi experiência suficiente com isso.",
    "Não tenho opinião formada sobre {forma}, senhor. Me conta mais?",
    "Ainda não formei opinião sobre {forma}, senhor: prefiro admitir do que inventar gosto.",
]
# Discordância honesta: posição dele oposta à aprendida.
RESP_DISCORDA_GOSTO = [
    "Eu gosto de {forma}, senhor, mesmo o senhor não gostando: {porque} e isso formou meu gosto.",
    "Sei que o senhor não gosta, mas eu gosto de {forma}, senhor. É o que minha experiência diz.",
]
RESP_DISCORDA_NAO = [
    "Eu não gosto de {forma}, senhor, mesmo o senhor gostando: {porque} e isso pesou contra.",
    "Sei que o senhor gosta, mas eu não gosto de {forma}, senhor. Minha experiência foi outra.",
]
# Preferência entre dois temas.
PARES = [
    ("gato", "gatos", "cachorro", "cachorros"),
    ("café", "café", "bolo", "bolo"),
    ("praia", "praia", "futebol", "futebol"),
    ("livro", "livros", "música", "música"),
    ("minecraft", "minecraft", "futebol", "futebol"),
    ("chuva", "chuva", "calor", "calor"),
]
RESP_PREFERE = [
    "Prefiro {forma}, senhor: é onde minha experiência foi melhor.",
    "Entre os dois, prefiro {forma}, senhor. Gosto mais do que vivi com isso.",
]


def bloco(tema, posicao, emocao, porque, fala, pensamento, resp,
          senhor=None):
    extra = f"; porque: {porque}" if porque else ""
    if senhor:
        extra += f"; senhor: {senhor}"
    return (
        f"<|OPINIAO|> tema: {tema}; posicao: {posicao}; "
        f"emocao: {emocao}{extra}\n"
        f"<|FALA|> {fala}\n"
        f"<|PENSAMENTO|> {pensamento}\n"
        f"<|ABR|> {resp}\n"
        f"<|FIM|>\n"
    )


def gerar_lote() -> str:
    blocos = []
    for i, (tema, forma, porque) in enumerate(TEMAS):
        porque_cap = porque[0].upper() + porque[1:]
        posicoes = [
            ("gosto", RESP_GOSTO),
            ("não gosto", RESP_NAO_GOSTO),
            ("neutro", RESP_NEUTRO),
            ("ainda não tenho opinião", RESP_SEM),
        ]
        for j, (posicao, respostas) in enumerate(posicoes):
            for k, pergunta in enumerate(PERGUNTAS):
                if (i + j + k) % 2:
                    continue  # metade das combinações
                resp = respostas[(i + j + k) % len(respostas)].format(
                    forma=forma, porque=porque, porque_cap=porque_cap)
                blocos.append(bloco(
                    tema, posicao, EMOCOES[(i + j + k) % len(EMOCOES)],
                    porque if posicao != "ainda não tenho opinião"
                    or k % 3 == 0 else "",
                    pergunta.format(forma=forma),
                    PENSAMENTOS[(i + j + k) % len(PENSAMENTOS)], resp))
        # Discordância nos dois sentidos.
        for k, pergunta in enumerate(PERGUNTAS[:3]):
            resp = RESP_DISCORDA_GOSTO[(i + k) % 2].format(
                forma=forma, porque=porque)
            blocos.append(bloco(
                tema, "gosto", EMOCOES[(i + k) % len(EMOCOES)],
                porque, pergunta.format(forma=forma),
                PENSAMENTOS[(i + k) % len(PENSAMENTOS)], resp,
                senhor="não gosto"))
            resp = RESP_DISCORDA_NAO[(i + k) % 2].format(
                forma=forma, porque=porque)
            blocos.append(bloco(
                tema, "não gosto", EMOCOES[(i + k + 1) % len(EMOCOES)],
                porque, pergunta.format(forma=forma),
                PENSAMENTOS[(i + k + 1) % len(PENSAMENTOS)], resp,
                senhor="gosto"))
    # Prefere X ou Y: posição injetada é o tema escolhido.
    porque_de = {t: p for t, _, p in TEMAS}
    for i, (tema, forma, tema2, forma2) in enumerate(PARES):
        for k in range(3):
            fala = (f"você prefere {forma} ou {forma2}?" if k % 2 == 0
                    else f"prefere {forma2} ou {forma}?")
            resp = RESP_PREFERE[(i + k) % 2].format(forma=forma)
            blocos.append(bloco(
                tema, "gosto", EMOCOES[(i + k) % len(EMOCOES)],
                porque_de[tema], fala,
                PENSAMENTOS[(i + k) % len(PENSAMENTOS)], resp))
    vistos = []
    for b in blocos:
        if b not in vistos:
            vistos.append(b)
    return "\n".join(vistos)


def normalizar(texto: str) -> str:
    return re.sub(r"\s+", " ", texto.strip().lower())


def main() -> int:
    base = ENTRADA.read_text(encoding="utf-8")
    lote = gerar_lote()
    blocos_lote = lote.split("\n\n")
    repetido = []
    for volta in range(4):
        repetido.extend(blocos_lote[volta:] + blocos_lote[:volta])
    texto = base.rstrip() + "\n\n" + "\n\n".join(repetido)

    encontradas = set(re.findall(r"<\|[A-Z]+\|>", texto))
    desconhecidas = encontradas - TAGS
    if desconhecidas:
        print(f"erro: tags fora do sistema próprio: "
              f"{sorted(desconhecidas)}", file=sys.stderr)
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
        print(f"erro: sondas vazadas no corpus: {vazadas}",
              file=sys.stderr)
        return 1

    LOTE.write_text(lote, encoding="utf-8")
    SAIDA.write_text(texto, encoding="utf-8")
    print(f"{LOTE.relative_to(RAIZ)}: {lote.count('<|FALA|>')} blocos")
    print(f"{SAIDA.relative_to(RAIZ)}: "
          f"{len(texto.encode('utf-8'))} bytes, "
          f"{texto.count('<|FALA|>')} falas, "
          f"{texto.count('<|OPINIAO|>')} blocos de opinião")
    print(f"sondas conferidas: {len(perguntas)}, vazadas: 0")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

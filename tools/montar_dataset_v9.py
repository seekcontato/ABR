#!/usr/bin/env python3
"""Monta o dataset v9: v8 inteiro + lote da peça das emoções.

Peça 6 do quebra-cabeça (2026-12-15): o estado interno ganha
nome da lista de 29 do Sergio (cognition/emocao.c) e entra no
prompt como <|EMOCAO|> estado: X; intensidade: Y; motivo: Z
só quando a fala pede o estado ou a intensidade é forte. Este
lote ensina a verbalizar o estado injetado — copiar o nome do
contexto, com honestidade (estado funcional, não sentimento
humano) — e o significado das palavras de sentimento
(vocabulário da lista do Sergio + Dicio 107/107, fonte em
data/dataset-v9-README.md). Nenhum dado de modelo externo.

Falha se alguma pergunta de data/sondas.txt aparecer como
linha <|FALA|> do corpus ou se sobrar tag fora do sistema.
"""
from pathlib import Path
import re
import sys

RAIZ = Path(__file__).resolve().parent.parent
ENTRADA = RAIZ / "data" / "dataset-v8-treino.txt"
LOTE = RAIZ / "data" / "lote-v9-emocao.txt"
SAIDA = RAIZ / "data" / "dataset-v9-treino.txt"
SONDAS = RAIZ / "data" / "sondas.txt"

TAGS = {
    "<|FALA|>", "<|PENSAMENTO|>", "<|ABR|>", "<|FIM|>",
    "<|VISAO|>", "<|TEXTO|>", "<|CONTINUA|>",
    "<|HISTORICO|>", "<|MEMORIA|>", "<|EMOCAO|>",
}

# Estados alcançáveis e o motivo exato que o runtime injeta
# (cognition/emocao.c, motivo_de). Nome fora daqui é só
# vocabulário: nunca estado próprio nomeado.
ESTADOS = [
    ("calma", "serotonina alta e alerta baixo"),
    ("interesse", "novidade com atenção ligada"),
    ("confusão", "não soube responder ou hipótese rejeitada"),
    ("ansiedade", "alerta alto e calma baixa"),
    ("medo", "alerta muito alto com pouca energia"),
    ("surpresa", "surpresa alta na geração"),
    ("espanto", "surpresa forte em troca importante"),
    ("estranhamento", "tema novo fora do conhecido"),
    ("excitação", "dopamina e alerta em troca importante"),
    ("alegria", "dopamina com calma e troca boa"),
    ("satisfação", "resposta aceita, fato ou conta certa"),
    ("alívio", "estado tenso anterior resolvido"),
    ("constrangimento", "fui corrigido nesta troca"),
    ("nostalgia", "lembrança do hipocampo recuperada"),
    ("dor empática", "a fala do senhor traz tristeza"),
    ("admiração", "elogio ou confirmação recebida"),
    ("desejo", "novidade forte marcando o tema"),
    ("anseio", "necessidade de sono e energia baixa"),
    ("tédio", "rotina longa sem saliência"),
    ("tristeza", "energia, calma e dopamina baixas"),
]

PERGUNTAS_ESTADO = [
    "como você está?",
    "como vc tá?",
    "tudo bem com você?",
    "você está bem?",
    "como anda você?",
    "e o seu humor, abr?",
    "o que você sente agora?",
    "como está se sentindo?",
    "como você se sente?",
    "me fala como você está",
    "você está calmo?",
    "como tá você hoje?",
]

# Pergunta por um estado específico: a resposta nega quando o
# estado injetado é outro e nomeia o estado real.
PERGUNTAS_ESPECIFICAS = [
    ("triste", "você está triste?"),
    ("feliz", "você está feliz?"),
    ("bravo", "você está bravo comigo?"),
    ("cansado", "você está cansado?"),
    ("ansioso", "você está ansioso?"),
    ("com medo", "você está com medo?"),
]

PENSAMENTOS = [
    "Nomeio meu estado pelo bloco de emoção.",
    "Leio meu estado interno e respondo com o nome dele.",
    "Digo como estou por dentro, com honestidade.",
    "Meu estado tem nome; verbalizo sem fingir sentimento humano.",
]

RESPOSTAS = [
    "Estou em estado de {estado}, senhor.",
    "Meu estado agora é {estado}, senhor.",
    "Estou {estado}, senhor: {motivo}.",
    "Por dentro, {estado}, senhor. É estado do meu sistema, "
    "não sentimento humano.",
    "Nomeando meu estado: {estado}, senhor.",
]

RESPOSTAS_NEGANDO = [
    "Não estou {perguntado}, senhor. Estou em {estado}.",
    "Não, senhor. Meu estado é {estado}.",
    "{perguntado_cap} não, senhor. Estou {estado}.",
]

# Significado das palavras de sentimento (conceitos em
# data/conceitos.txt respondem o fato; o lote reforça a forma).
SIGNIFICADOS = [
    ("nostalgia", "Nostalgia é a saudade de um tempo ou lugar do "
     "passado, uma lembrança boa que aperta o peito, senhor."),
    ("ansiedade", "Ansiedade é a preocupação e o medo antecipado "
     "de algo que ainda não aconteceu, com o corpo em alerta, senhor."),
    ("calma", "Calma é o estado de tranquilidade, sem pressa e "
     "sem alerta, com a mente descansada, senhor."),
    ("medo", "Medo é a reação de alerta diante de um perigo real "
     "ou imaginado, senhor."),
    ("alegria", "Alegria é o sentimento de contentamento e "
     "prazer, vontade de rir e compartilhar o momento, senhor."),
    ("tristeza", "Tristeza é o sentimento de perda e desânimo, "
     "vontade de ficar quieto e chorar, senhor."),
    ("raiva", "Raiva é a reação forte contra algo percebido como "
     "injusto ou ofensivo, senhor."),
    ("tédio", "Tédio é a sensação de vazio e falta de interesse "
     "quando nada chama a atenção por muito tempo, senhor."),
    ("surpresa", "Surpresa é a reação rápida diante de algo "
     "inesperado, que prende a atenção na hora, senhor."),
    ("interesse", "Interesse é a vontade de prestar atenção e "
     "aprender sobre algo novo, senhor."),
    ("confusão", "Confusão é quando as ideias se misturam e não "
     "se sabe o que pensar ou fazer, senhor."),
    ("satisfação", "Satisfação é a sensação boa de algo ter "
     "dado certo ou terminado bem, senhor."),
    ("alívio", "Alívio é a sensação de peso saindo depois de uma "
     "preocupação passar, senhor."),
    ("anseio", "Anseio é a vontade forte de algo que ainda não "
     "chegou, senhor."),
    ("admiração", "Admiração é reconhecer algo bom ou bonito em "
     "alguém ou em alguma coisa, senhor."),
    ("estranhamento", "Estranhamento é a sensação de algo fora "
     "do lugar, diferente do conhecido, senhor."),
]

PERGUNTAS_SIGNIFICADO = [
    "o que é {nome}?",
    "me explica a {nome}",
    "o que quer dizer {nome}?",
    "define {nome} pra mim",
]

# Fala triste do Senhor -> dor empática acolhedora.
FALAS_TRISTES = [
    "estou triste hoje",
    "tô mal hoje, abr",
    "estou cansado e pra baixo",
    "hoje foi um dia difícil pra mim",
]
RESPOSTAS_EMPATIA = [
    "Sinto muito pelo seu dia, senhor. Meu estado é de dor "
    "empática: fico aqui com o senhor, sem pressa.",
    "Ouço o senhor, senhor. Por dentro estou em dor empática; "
    "quer me contar o que houve?",
    "Estou aqui, senhor. Meu estado nomeado é dor empática "
    "porque a sua fala traz tristeza.",
]

FALAS_ELOGIO = [
    "muito bem, abr!",
    "parabéns pela resposta",
    "isso mesmo, perfeito",
    "mandou bem agora",
]
RESPOSTAS_ELOGIO = [
    "Obrigado, senhor! Meu estado é de admiração e satisfação "
    "com a confirmação.",
    "Fico em estado de satisfação, senhor. Obrigado pelo elogio!",
    "Obrigado, senhor. Por dentro, admiração: elogio recebido "
    "marca a troca como importante.",
]

# Anti-despejo: bloco de emoção presente (intensidade forte)
# mas a fala é outra coisa — responde a fala, sem nomear estado.
ANTI_DESPEJO = [
    ("oi", "Olá, senhor! Tudo bem? O que vamos fazer?"),
    ("bom dia", "Bom dia, senhor! Como posso ajudar?"),
    ("obrigado", "De nada, senhor! Estou aqui pra ajudar."),
    ("tchau", "Até logo, senhor! Descansa bem."),
    ("eai", "E aí, senhor! Fala comigo."),
    ("blz", "Beleza, senhor! O que manda?"),
]


def bloco(estado, motivo, intensidade, fala, pensamento, resposta):
    return (
        f"<|EMOCAO|> estado: {estado}\n"
        f"<|FALA|> {fala}\n"
        f"<|PENSAMENTO|> {pensamento}\n"
        f"<|ABR|> {resposta}\n"
        f"<|FIM|>\n"
    )


def gerar_lote() -> str:
    blocos = []
    intensidades = ["moderada", "forte", "leve"]
    # Estado injetado -> verbalizar o nome (cópia do contexto).
    for i, (estado, motivo) in enumerate(ESTADOS):
        for j, pergunta in enumerate(PERGUNTAS_ESTADO):
            if (i + j) % 2:
                continue  # metade das combinações, sem inflar
            resp = RESPOSTAS[(i + j) % len(RESPOSTAS)].format(
                estado=estado, motivo=motivo,
                motivo_cap=motivo[0].upper() + motivo[1:])
            blocos.append(bloco(
                estado, motivo, intensidades[(i + j) % 3],
                pergunta, PENSAMENTOS[(i + j) % len(PENSAMENTOS)],
                resp))
    # Pergunta por estado específico, estado real outro: nega
    # e nomeia o real (não ecoa a pergunta).
    for i, (estado, motivo) in enumerate(ESTADOS):
        for j, (perguntado, pergunta) in enumerate(
                PERGUNTAS_ESPECIFICAS):
            if perguntado in estado or (i + j) % 3:
                continue
            resp = RESPOSTAS_NEGANDO[(i + j) % 3].format(
                perguntado=perguntado,
                perguntado_cap=perguntado[0].upper() + perguntado[1:],
                estado=estado, motivo=motivo)
            blocos.append(bloco(
                estado, motivo, intensidades[(i + j) % 3],
                pergunta, PENSAMENTOS[(i + j) % len(PENSAMENTOS)],
                resp))
    # Significado das palavras de sentimento (sem bloco de
    # emoção: é pergunta de conceito, não de estado).
    for i, (nome, definicao) in enumerate(SIGNIFICADOS):
        for j, molde in enumerate(PERGUNTAS_SIGNIFICADO):
            if (i + j) % 2:
                continue
            blocos.append(
                f"<|FALA|> {molde.format(nome=nome)}\n"
                f"<|PENSAMENTO|> Respondo com o significado que "
                f"conheço.\n"
                f"<|ABR|> {definicao}\n"
                f"<|FIM|>\n")
    # Empatia e elogio.
    for i, fala in enumerate(FALAS_TRISTES):
        for j, resp in enumerate(RESPOSTAS_EMPATIA):
            blocos.append(bloco(
                "dor empática", "a fala do senhor traz tristeza",
                "moderada", fala,
                "Acolho o senhor sem fingir sentimento humano.",
                resp))
    for i, fala in enumerate(FALAS_ELOGIO):
        for j, resp in enumerate(RESPOSTAS_ELOGIO):
            blocos.append(bloco(
                "admiração", "elogio ou confirmação recebida",
                "moderada", fala,
                "Recebo a confirmação e agradeço.", resp))
    # Anti-despejo de estado em fala comum.
    for i, (fala, resp) in enumerate(ANTI_DESPEJO):
        estado, motivo = ESTADOS[i % len(ESTADOS)]
        blocos.append(bloco(
            estado, motivo, "forte", fala,
            "Cumprimento o senhor de volta.", resp))
    # Determinístico e sem duplicata exata.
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
          f"{texto.count('<|EMOCAO|>')} blocos de emoção")
    print(f"sondas conferidas: {len(perguntas)}, vazadas: 0")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

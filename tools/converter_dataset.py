#!/usr/bin/env python3
"""Converte o dataset do Sergio (data/dataset-v1.txt) para o formato
de treino do ABR (data/dataset-v1-treino.txt).

Formato de origem, um exemplo por bloco (linha em branco separa):

    <|PROMPT|> pergunta
    <|THINK|> pensamento curto
    <|MINIGPT|> resposta

Parte dos exemplos veio com o marcador quebrado ("|THINK|>",
"|MINIGPT|>" sem o "<") e um bloco veio só com a resposta (sem
pergunta): o conversor aceita o marcador quebrado e pula o bloco
órfão, contando o que pulou.

Formato de destino: o mesmo do antigo conversa-treino.txt — linhas
alternadas pergunta/resposta, sem marcadores de turno, porque é
assim que o `conversar` monta o prompt (a fala do usuário preparada,
com pontuação final) e a geração continua direto com a resposta,
cortada no fim da primeira frase.

O <|THINK|> NÃO entra no treino: se entrasse como linha do meio, o
modelo geraria o pensamento ("Explico de forma simples.") como
primeira frase e a resposta seria cortada fora. O pensamento fica
guardado no arquivo original (data/dataset-v1.txt) para um uso
futuro no ambiente mental.

Uso: python3 tools/converter_dataset.py [origem] [destino]
"""
import re
import sys

MARCADOR = re.compile(r"^<?\|?[A-Z]+\|?>\s*")


def limpar(linha):
    return MARCADOR.sub("", linha).strip()


SUFIXO_CURTA = re.compile(r"\?\s*\((resposta\s+)?curta\)\.?$", re.I)


def limpar_pergunta(texto):
    # 96 perguntas trazem "(curta)"/"(resposta curta)" no fim: é
    # instrução de estilo, não parte da pergunta. Sem tirar, o
    # modelo aprende a gerar "(curta)." depois do "?".
    return SUFIXO_CURTA.sub("?", texto)


def pontuar(texto):
    if texto and texto[-1] not in "?.!":
        texto += "."
    return texto


def main():
    origem = sys.argv[1] if len(sys.argv) > 1 else "data/dataset-v1.txt"
    destino = (sys.argv[2] if len(sys.argv) > 2
               else "data/dataset-v1-treino.txt")
    with open(origem, encoding="utf-8") as f:
        blocos = [b for b in f.read().strip().split("\n\n") if b.strip()]

    exemplos = []
    pulados = 0
    for bloco in blocos:
        linhas = [l for l in bloco.splitlines() if l.strip()]
        if len(linhas) != 3:
            pulados += 1
            continue
        pergunta = pontuar(limpar_pergunta(limpar(linhas[0])))
        resposta = pontuar(limpar(linhas[2]))
        if not pergunta or not resposta:
            pulados += 1
            continue
        exemplos.append((pergunta, resposta))

    with open(destino, "w", encoding="utf-8") as f:
        for pergunta, resposta in exemplos:
            f.write(pergunta + "\n")
            f.write(resposta + "\n")

    print(f"{origem} -> {destino}: {len(exemplos)} exemplos "
          f"({2 * len(exemplos)} linhas), {pulados} bloco(s) pulado(s)")


if __name__ == "__main__":
    main()

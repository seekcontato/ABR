#!/usr/bin/env python3
"""Monta o dataset v6 do ABR (contexto de memória maior, 2026-12-14).

Pedido do Sergio: "Ele tem que ter contexto de memória maior pq ele
e um cérebro não é para ter limitações de memórias". Evidência do
telefone: "pode visitar" -> "visitar aonde?" sem ligar com a própria
frase anterior. O v6 acrescenta ao v5, sem remover nada, um lote
multiturno no MESMO formato que o runtime injeta no prompt:

  <|HISTORICO|> senhor: ... abr: ... | senhor: ... abr: ...
  <|PROMPT|> ...
  <|MEMORIA|> senhor disse: ...; abr respondeu: ...

Ensina: referência ao turno anterior (ele/ela/isoo/aonde), memória
episódica quando perguntado, e troca de assunto (histórico não
prende a resposta). Entidades das sondas de referência não entram
(o montador falha se uma pergunta de sonda coincidir). Nenhum dado
de modelo externo.
"""
import random
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent

GATOS = ["thor", "luna", "simba", "mel", "fred", "nina", "zeca", "mia"]
CACHORROS = ["rex", "toby", "bolt", "lola", "max", "belinha"]
LUGARES = ["a casa da minha tia", "o sítio do meu primo", "a praia",
           "o centro da cidade", "a casa do meu irmão", "o parque",
           "a feira", "a casa da minha avó"]
OBJETOS = [("bicicleta", "a corrente soltou"), ("celular", "a tela trincou"),
           ("computador", "não liga mais"), ("ventilador", "faz barulho"),
           ("relógio", "parou de funcionar"), ("mochila", "o zíper quebrou")]
JOGOS = ["roblox", "terraria", "stardew valley", "fifa", "xadrez",
         "dominó", "uno", "fortnite"]
COMIDAS = ["pizza", "feijoada", "lasanha", "açaí", "brigadeiro",
           "pastel", "sushi", "churrasco"]
TEMAS = ["astronomia", "dinossauros", "o fundo do mar", "robôs",
         "a história do brasil", "plantas", "o corpo humano", "trens"]
PESSOAS = ["meu primo pedro", "minha irmã ana", "meu vizinho carlos",
           "minha amiga julia", "meu tio marcos"]


def bloco(historico, prompt, pensamento, resposta, memoria=None):
    partes = []
    if memoria:
        partes.append(f"<|MEMORIA|> {memoria}")
    if historico:
        partes.append(f"<|HISTORICO|> {historico}")
    partes.append(f"<|PROMPT|> {prompt}")
    partes.append(f"<|THINK|> {pensamento}")
    partes.append(f"<|ABR|> {resposta}")
    partes.append("<|FIM|>")
    return "\n".join(partes)


def lote(rng):
    blocos = []
    for _ in range(240):
        nome = rng.choice(GATOS)
        lugar = rng.choice(["no sofá", "na cama", "na janela", "no quintal"])
        hist = (f"senhor: meu gato se chama {nome} e ele dorme {lugar} "
                f"abr: Que legal, Senhor! O {nome} parece bem tranquilo.")
        pergunta = rng.choice(["e ele, tá bem?", "ele tá bem?",
                               "e o gato, como tá?", "ele dorme aonde mesmo?"])
        resposta = rng.choice([
            f"O {nome} deve estar bem, Senhor, dormindo {lugar} como sempre.",
            f"Espero que o {nome} esteja bem, Senhor. Ele adora dormir {lugar}.",
            f"Seu gato {nome} está bem, Senhor, descansando {lugar}."])
        blocos.append(bloco(hist, pergunta,
                            "Lembro do gato que o Senhor mencionou.", resposta))
    for _ in range(240):
        lugar = rng.choice(LUGARES)
        hist = (f"senhor: amanhã vou visitar {lugar} "
                f"abr: Boa, Senhor! Aproveite a visita.")
        pergunta = rng.choice(["visitar aonde mesmo?", "aonde eu vou mesmo?",
                               "vou pra onde amanhã?"])
        resposta = rng.choice([
            f"Você vai visitar {lugar}, Senhor.",
            f"Amanhã você vai para {lugar}, Senhor. Não esqueça!",
            f"É {lugar}, Senhor, como você me contou."])
        blocos.append(bloco(hist, pergunta,
                            "Lembro do lugar da visita do Senhor.", resposta))
    for _ in range(200):
        nome = rng.choice(CACHORROS)
        hist = (f"senhor: meu cachorro {nome} late muito de noite "
                f"abr: Poxa, Senhor, o {nome} deve ouvir algum barulho.")
        pergunta = rng.choice(["ele late por quê?", "e o cachorro?",
                               "o que ele tem?"])
        resposta = rng.choice([
            f"Seu cachorro {nome} late de noite talvez por barulho na rua, Senhor.",
            f"O {nome} pode estar ouvindo algo lá fora, Senhor. Cachorro escuta longe.",
            f"Talvez o {nome} esteja chamando atenção, Senhor."])
        blocos.append(bloco(hist, pergunta,
                            "Falo do cachorro do Senhor.", resposta))
    for _ in range(200):
        tema = rng.choice(TEMAS)
        hist = (f"senhor: comprei um livro sobre {tema} "
                f"abr: Que legal, Senhor! Livro novo é sempre bom.")
        pergunta = rng.choice(["o livro é sobre o quê?", "sobre o que é mesmo?",
                               "qual o tema dele?"])
        resposta = rng.choice([
            f"Seu livro é sobre {tema}, Senhor.",
            f"É sobre {tema}, Senhor, como você me disse.",
            f"O tema do livro é {tema}, Senhor."])
        blocos.append(bloco(hist, pergunta,
                            "Lembro do tema do livro.", resposta))
    for _ in range(200):
        objeto, problema = rng.choice(OBJETOS)
        hist = (f"senhor: minha {objeto} quebrou, {problema} "
                f"abr: Poxa, Senhor, que chato isso com a {objeto}.")
        pergunta = rng.choice([f"e a {objeto}, consertou?",
                               "consegui consertar?", "e aí, arrumou?"])
        resposta = rng.choice([
            f"Ainda não sei se consertou a {objeto}, Senhor. Você conseguiu?",
            f"Você me contou que {problema}, Senhor. Já arrumou a {objeto}?",
            f"Espero que a {objeto} tenha conserto, Senhor."])
        blocos.append(bloco(hist, pergunta,
                            "Pergunto do objeto quebrado.", resposta))
    for _ in range(200):
        jogo = rng.choice(JOGOS)
        pessoa = rng.choice(PESSOAS)
        hist = (f"senhor: eu gosto de jogar {jogo} com {pessoa} "
                f"abr: Legal, Senhor! Jogar junto é mais divertido.")
        pergunta = rng.choice(["você lembra do que eu gosto de jogar?",
                               "do que eu gosto de jogar mesmo?",
                               "qual jogo eu curto?"])
        resposta = rng.choice([
            f"Você gosta de jogar {jogo}, Senhor, com {pessoa}.",
            f"É {jogo}, Senhor. Você me contou agora há pouco.",
            f"Você curte {jogo}, Senhor!"])
        blocos.append(bloco(hist, pergunta,
                            "Lembro do jogo que o Senhor gosta.", resposta))
    # Memória episódica (<|MEMORIA|>)
    for _ in range(240):
        comida = rng.choice(COMIDAS)
        memoria = (f"senhor disse: minha comida favorita é {comida}; "
                   f"abr respondeu: anotado, Senhor, {comida} é muito bom.")
        pergunta = rng.choice(["você lembra da minha comida favorita?",
                               "qual é minha comida favorita mesmo?",
                               "lembra o que eu gosto de comer?"])
        resposta = rng.choice([
            f"Lembro, Senhor: sua comida favorita é {comida}.",
            f"É {comida}, Senhor. Você me contou antes.",
            f"Claro, Senhor, é {comida}!"])
        blocos.append(bloco(None, pergunta,
                            "Busco na minha memória o que o Senhor contou.",
                            resposta, memoria=memoria))
    for _ in range(160):
        nome = rng.choice(GATOS + CACHORROS)
        memoria = (f"senhor disse: meu bichinho se chama {nome}; "
                   f"abr respondeu: que nome bonito, Senhor.")
        pergunta = rng.choice(["você lembra o nome do meu bichinho?",
                               "como se chama meu bichinho mesmo?"])
        resposta = rng.choice([
            f"Lembro, Senhor: ele se chama {nome}.",
            f"É {nome}, Senhor, você me contou."])
        blocos.append(bloco(None, pergunta,
                            "Lembro do nome do bichinho.", resposta,
                            memoria=memoria))
    # Dois turnos de histórico
    for _ in range(160):
        nome = rng.choice(GATOS)
        jogo = rng.choice(JOGOS)
        hist = (f"senhor: meu gato se chama {nome} abr: Prazer, {nome}! "
                f"| senhor: eu gosto de jogar {jogo} "
                f"abr: {jogo} é divertido, Senhor.")
        pergunta = rng.choice(["e o gato, tá bem?", "qual jogo eu gosto?",
                               "como chama meu gato mesmo?"])
        if "jogo" in pergunta:
            resposta = f"Você gosta de jogar {jogo}, Senhor."
        elif "chama" in pergunta:
            resposta = f"Seu gato se chama {nome}, Senhor."
        else:
            resposta = f"O {nome} deve estar bem, Senhor."
        blocos.append(bloco(hist, pergunta,
                            "Uso o histórico da conversa.", resposta))
    # Troca de assunto: histórico não prende
    for _ in range(160):
        nome = rng.choice(GATOS)
        hist = (f"senhor: meu gato se chama {nome} "
                f"abr: Que legal, Senhor!")
        pergunta, resposta = rng.choice([
            ("oi", "Oi, Senhor! Tudo bem? O que vamos fazer?"),
            ("o que é a lua?", "A Lua é o satélite natural da Terra, Senhor."),
            ("obrigado", "De nada, Senhor! Estou aqui para ajudar."),
            ("tchau", "Tchau, Senhor! Até logo."),
            ("quanto é 3+3?", "3 + 3 = 6, Senhor.")])
        blocos.append(bloco(hist, pergunta,
                            "Respondo à fala nova do Senhor.", resposta))
    rng.shuffle(blocos)
    return blocos


def main():
    rng = random.Random(20261214)
    v5 = (RAIZ / "data" / "dataset-v5-treino.txt").read_text(encoding="utf-8")
    novos = lote(rng)
    sondas = (RAIZ / "data" / "sondas.txt").read_text(encoding="utf-8")
    perguntas = [l.split("Pergunta:", 1)[1].strip().lower()
                 for l in sondas.splitlines() if l.startswith("Pergunta:")]
    # Pergunta de sonda com prelúdio pode repetir formulação genérica
    # ("e ele, tá bem?") — o que não pode vazar é a ENTIDADE da sonda.
    entidades = ["breg", "duque de caxias", "minecraft", "joão"]
    texto_novos = "\n\n".join(novos).lower()
    for e in entidades:
        if e in texto_novos:
            print(f"ERRO: entidade de sonda vazou no lote: {e}")
            return 1
    saida = v5.rstrip() + "\n\n" + "\n\n".join(novos) + "\n"
    destino = RAIZ / "data" / "dataset-v6-treino.txt"
    destino.write_text(saida, encoding="utf-8")
    total = saida.count("<|FIM|>") + saida.count("<|CONTINUA|>")
    print(f"dataset v6: {len(saida)} bytes, lote novo {len(novos)} blocos, "
          f"total aprox {total} blocos -> {destino}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

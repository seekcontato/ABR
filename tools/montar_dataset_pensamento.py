#!/usr/bin/env python3
"""Monta o dataset do modelo de pensamento (ABR quatro modelos pequenos).

Fonte: data/dataset-v9-treino.txt (12.892 blocos <|PENSAMENTO|>;
o v8 tinha 12.004 e o v9 o contém acrescido do lote de emoção).
Cada bloco FALA->PENSAMENTO vira um exemplo do modelo pensamento:

    [<|EMOCAO|>/<|MEMORIA|>/<|HISTORICO|>/<|VISAO|> contexto]
    <|FALA|> fala
    <|PENSAMENTO|> rota: R. estilo: E. plano: <pensamento original>
    <|FIM|>

A rota é classificada por regra transparente sobre fala+pensamento
(conta, identidade, emocao, memoria, imaginacao, opiniao, fato,
conversa) — nenhuma dado de modelo externo. Lotes sintéticos por
template próprio equilibram rotas raras (conta, imaginacao, opiniao)
e ensinam os estilos elegante-1988/brincalhao/tecnico, que o dataset
v9 não tem (lá tudo é estilo normal). Divisão treino/prova 90/10 por
hash determinístico da fala: a prova é held-out de verdade (a fala
nunca aparece no treino).

Uso: python3 tools/montar_dataset_pensamento.py [raiz]
Saída: data/dataset-pensamento-treino.txt, data/dataset-pensamento-prova.txt
       (prova com cabeçalho "# rota-esperada: X estilo-esperado: Y"
        antes de cada bloco, para o avaliador medir rota certa)
"""
import hashlib
import os
import random
import re
import sys
from collections import Counter

ROTAS = ["conversa", "fato", "conta", "memoria", "emocao",
         "identidade", "imaginacao", "opiniao"]
ESTILOS = ["normal", "elegante-1988", "brincalhao", "tecnico"]


def norm(s):
    return s.lower().strip()


def classificar_rota(fala, pensamento):
    f, p = norm(fala), norm(pensamento)
    if re.search(r"\d\s*[+\-x×*/]\s*\d", f) or re.search(
            r"quanto (é|e|dá|da|fica)\b.*\d|soma de \d|some \d|"
            r"subtra|multiplic|divid[ae] \d|raiz de \d", f):
        return "conta"
    if re.search(r"quem (é|e) você|seu nome|quem te criou|quem criou você|"
                 r"o que (é|e) você|o que você (é|e)|quem (é|e) o abr|o que significa abr|seu criador|"
                 r"sua identidade|você é (um|uma|o|a)\b.*\?", f) or \
            "digo meu nome" in p or "falo de quem eu sou" in p or "quem me criou" in p:
        return "identidade"
    if re.search(r"sentimento|se sentindo|como você (está|esta|anda)|"
                 r"tudo bem com você|está (triste|feliz|calmo|calma|bravo)|"
                 r"você (sente|tem medo|fica triste|fica feliz)|seu humor|"
                 r"como (anda|vai) você", f) or \
            "estado pelo bloco de emoção" in p or \
            "como estou por dentro" in p:
        return "emocao"
    if re.search(r"imagina|imagine|desenha na (sua )?cabeça|visualiza|"
                 r"como seria (um|uma|se)|sonha com|sonhou", f):
        return "imaginacao"
    if re.search(r"o que você acha|qual (é )?sua opinião|você prefere|"
                 r"você gosta (mais )?de|na sua opinião|prefere .* ou ", f):
        return "opiniao"
    if re.search(r"lembra|recorda|o que eu (te )?(contei|disse|falei)|"
                 r"meu nome|nome do meu|nome da minha|meu gato|minha gata|"
                 r"meu cachorro|onde eu (moro|trabalho|estudo)|"
                 r"o que você sabe sobre mim|guardou na memória", f) or \
            re.search(r"lembro d|busco na minha memória|na memória o que o senhor",
                      p):
        return "memoria"
    if re.search(r"^(o que|quem|qual|quais|por ?que|como|onde|quando|"
                 r"pra que|para que|me explica|explica|resume|define|"
                 r"me ensina|ensina|me conta|conta sobre|fala sobre|"
                 r"você conhece|conhece o|conhece a)\b", f) or \
            re.search(r"não sei|não invento|admito|honest|fato que conheço|"
                      r"significado|explico|definição", p):
        return "fato"
    return "conversa"


def parse_v9(texto):
    """Blocos (contexto, fala, pensamento) do dataset com tags próprias."""
    blocos = []
    ctx = []
    fala = pensamento = None
    for linha in texto.splitlines():
        linha = linha.strip()
        if linha.startswith(("<|EMOCAO|>", "<|MEMORIA|>", "<|HISTORICO|>",
                             "<|VISAO|>", "<|OPINIAO|>")):
            ctx.append(linha)
        elif linha.startswith("<|FALA|>"):
            fala = linha[len("<|FALA|>"):].strip()
        elif linha.startswith("<|PENSAMENTO|>"):
            pensamento = linha[len("<|PENSAMENTO|>"):].strip()
        elif linha.startswith("<|FIM|>"):
            if fala and pensamento:
                blocos.append(("\n".join(ctx), fala, pensamento))
            ctx, fala, pensamento = [], None, None
        elif linha.startswith("<|ABR|>"):
            pass
        elif linha == "":
            pass
        else:
            ctx, fala, pensamento = [], None, None
    return blocos


def bloco_saida(ctx, fala, rota, estilo, plano):
    plano = plano.strip().rstrip(".")
    partes = []
    if ctx:
        partes.append(ctx[:220])
    partes.append(f"<|FALA|> {fala}")
    partes.append(f"<|PENSAMENTO|> rota: {rota}. estilo: {estilo}. "
                  f"plano: {plano}.")
    partes.append("<|FIM|>")
    return "\n".join(partes)


# ---- lotes sintéticos próprios (template, sem modelo externo) ----

TEMAS = ["o mar", "a chuva", "um gato na janela", "a lua", "um robô",
         "a cidade à noite", "uma floresta", "o céu de manhã", "um livro",
         "a praia", "um trem", "as estrelas", "um jardim", "a montanha",
         "um rio", "o inverno", "uma casa no campo", "o vento"]
FATOS = ["a gravidade", "a fotossíntese", "o coração", "a vacina",
         "o buraco negro", "a eletricidade", "o cérebro", "a lua",
         "o arco-íris", "a maré", "o vulcão", "a nuvem", "o ímã",
         "a célula", "o dna", "a atmosfera", "o oxigênio", "a energia"]
SAUD = ["oi", "olá", "bom dia", "boa tarde", "boa noite", "e aí",
        "tudo bem?", "como vai?", "fala comigo", "cheguei"]


def sinteticos(rng):
    ex = []  # (ctx, fala, rota, estilo, plano)
    # conta: números variados, rota rara no v9
    for _ in range(700):
        a, b = rng.randint(2, 999), rng.randint(2, 999)
        op = rng.choice(["+", "-", "x"])
        forma = rng.choice([
            f"quanto é {a} {op} {b}?", f"{a} {op} {b} dá quanto?",
            f"me calcula {a}{op}{b}", f"some {a} com {b}" if op == "+"
            else f"quanto fica {a} {op} {b}?"])
        ex.append(("", forma, "conta", "normal",
                   "calcular com calma e responder o resultado direto"))
    # imaginacao / opiniao: rotas do desenho sem lote no v9
    for _ in range(500):
        t = rng.choice(TEMAS)
        forma = rng.choice([f"imagina {t}", f"imagine {t} pra mim",
                            f"desenha na sua cabeça {t}",
                            f"como seria {t}?", f"visualiza {t} aí dentro"])
        ex.append(("", forma, "imaginacao", "normal",
                   "redesenhar por dentro e descrever o que imaginei"))
    for _ in range(500):
        t = rng.choice(TEMAS + FATOS)
        forma = rng.choice([f"o que você acha de {t}?",
                            f"você gosta de {t}?",
                            f"qual é sua opinião sobre {t}?",
                            f"você prefere {t} ou outra coisa?"])
        ex.append(("", forma, "opiniao", "normal",
                   "dar minha posição aprendida, sem ecoar a do senhor"))
    # estilos: o pedido de estilo vem na fala; conteúdo/rota variam
    pedidos = {
        "elegante-1988": ["responde de forma elegante", "fala que nem antigamente",
                          "responde com elegância, como em 1988",
                          "usa uma linguagem formal e elegante",
                          "responde como um cavalheiro de 1984"],
        "brincalhao": ["responde brincando", "fala de um jeito brincalhão",
                       "responde com humor", "fala zoando um pouco",
                       "responde de forma divertida"],
        "tecnico": ["explica tecnicamente", "responde de forma técnica",
                    "fala em termos técnicos", "explica com precisão técnica",
                    "responde como um engenheiro"],
    }
    planos_estilo = {
        "elegante-1988": "responder com vocabulário formal e construção elegante",
        "brincalhao": "responder leve, com humor, sem perder o conteúdo",
        "tecnico": "responder preciso, com termos técnicos e ordem clara",
    }
    for estilo, formas in pedidos.items():
        for _ in range(650):
            pedido = rng.choice(formas)
            tipo = rng.random()
            if tipo < 0.45:
                fala = f"{pedido}: o que é {rng.choice(FATOS)}?"
                rota, plano = "fato", "explicar o fato que conheço"
            elif tipo < 0.75:
                fala = f"{rng.choice(SAUD)}, {pedido}"
                rota, plano = "conversa", "cumprimentar e puxar conversa"
            elif tipo < 0.9:
                fala = f"{pedido} e me conta: quem é você?"
                rota, plano = "identidade", "dizer meu nome e meu papel"
            else:
                fala = f"{pedido}: como você está se sentindo?"
                rota, plano = "emocao", "nomear meu estado com honestidade"
            ex.append(("", fala, rota, estilo,
                       plano + "; " + planos_estilo[estilo]))
    # memoria / emocao: dedup colapsa as repetições do v9, lote próprio equilibra
    nomes = ["pipoca", "luna", "cacau", "breg", "rafaely", "mateus", "murilo"]
    coisas = [("meu gato", "gato"), ("minha gata", "gata"),
              ("meu cachorro", "cachorro"), ("meu livro", "livro"),
              ("meu jogo", "jogo"), ("minha cidade", "cidade")]
    for _ in range(650):
        coisa, _c = rng.choice(coisas)
        nome = rng.choice(nomes)
        forma = rng.choice([
            f"você lembra o nome d{'a' if coisa.startswith('minha') else 'o'} {coisa.split()[1]}?",
            f"como se chama {coisa} mesmo?",
            f"o que eu te contei sobre {coisa}?",
            f"lembra d{'a' if coisa.startswith('minha') else 'o'} {coisa.split()[1]} {nome}?",
            f"e {coisa}, como tá?"])
        ctx = f"<|MEMORIA|> {coisa} se chama {nome}" if rng.random() < 0.6 else ""
        ex.append((ctx, forma, "memoria", "normal",
                   "buscar na memória o que o senhor contou e responder certo"))
    estados = ["calma", "alegria", "curiosidade", "cansaço", "diversão"]
    for _ in range(450):
        est = rng.choice(estados)
        forma = rng.choice(["como você está se sentindo?", "você tem sentimentos?",
                            "como anda seu humor?", "tá tudo bem aí dentro?",
                            "como você está agora?", "você está bem?"])
        ex.append((f"<|EMOCAO|> estado: {est}", forma, "emocao", "normal",
                   "nomear meu estado pelo bloco de emoção, com honestidade"))
    return ex


def main():
    raiz = sys.argv[1] if len(sys.argv) > 1 else "."
    caminho = os.path.join(raiz, "data", "dataset-v9-treino.txt")
    with open(caminho, encoding="utf-8") as fh:
        brutos = parse_v9(fh.read())
    vistos, exemplos = set(), []
    for ctx, fala, pensamento in brutos:
        chave = (norm(fala), norm(pensamento))
        if chave in vistos or len(fala) > 160:
            continue
        vistos.add(chave)
        rota = classificar_rota(fala, pensamento)
        exemplos.append((ctx, fala, rota, "normal", pensamento))
    rng = random.Random(20261216)
    exemplos += sinteticos(rng)
    # teto por rota no treino: fato/conversa não afogam as rotas raras
    rng.shuffle(exemplos)
    treino, prova = [], []
    conta_treino = Counter()
    TETO = 3200
    for ctx, fala, rota, estilo, plano in exemplos:
        h = int(hashlib.sha256(norm(fala).encode()).hexdigest()[:8], 16)
        if h % 10 == 0:
            prova.append((ctx, fala, rota, estilo, plano))
        elif conta_treino[rota] < TETO:
            conta_treino[rota] += 1
            treino.append((ctx, fala, rota, estilo, plano))
    rng.shuffle(treino)
    rng.shuffle(prova)
    saida_t = os.path.join(raiz, "data", "dataset-pensamento-treino.txt")
    saida_p = os.path.join(raiz, "data", "dataset-pensamento-prova.txt")
    with open(saida_t, "w", encoding="utf-8") as fh:
        fh.write("\n\n".join(bloco_saida(*e) for e in treino) + "\n")
    with open(saida_p, "w", encoding="utf-8") as fh:
        for e in prova:
            fh.write(f"# rota-esperada: {e[2]} estilo-esperado: {e[3]}\n")
            fh.write(bloco_saida(*e) + "\n\n")
    print(f"blocos v9 lidos: {len(brutos)}  exemplos únicos: {len(exemplos)}")
    print(f"treino: {len(treino)}  prova held-out: {len(prova)}")
    print("treino por rota:", dict(Counter(e[2] for e in treino)))
    print("prova por rota:", dict(Counter(e[2] for e in prova)))
    print("treino por estilo:", dict(Counter(e[3] for e in treino)))
    print("prova por estilo:", dict(Counter(e[3] for e in prova)))
    print(saida_t, os.path.getsize(saida_t), "bytes")
    print(saida_p, os.path.getsize(saida_p), "bytes")


if __name__ == "__main__":
    main()

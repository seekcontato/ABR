#!/usr/bin/env python3
"""Monta o dataset v3 do ABR, com tags estruturais, a partir de data/.

Decisão do Sergio (2026-12-14): treinar com tags em tudo. Cada exemplo
é um bloco de linhas, blocos separados por linha em branco:

    <|PROMPT|> pergunta
    <|THINK|> pensamento curto
    <|ABR|> resposta
    <|FIM|>

Corpus (frases consecutivas de texto corrido):

    <|TEXTO|> frase 1
    <|CONTINUA|> frase 2
    <|FIM|>

Visão (características do órgão de visão clássico):

    <|VISAO|> vermelho, claro, liso
    <|THINK|> Nomeio o que o órgão de visão percebeu.
    <|ABR|> Vejo vermelho, claro e liso, Senhor.
    <|FIM|>

Fontes:
  data/dataset-v1.txt       conhecimento do Sergio no formato original
                            dele (<|PROMPT|>/<|THINK|>/<|MINIGPT|>):
                            o pensamento original é RECUPERADO (no v2
                            ele ficou de fora) e a resposta vira
                            <|ABR|>. Marcadores quebrados ("|THINK|>"
                            sem "<") são tolerados, o bloco órfão (só
                            resposta) é pulado e o sufixo "(curta)"
                            sai da pergunta — mesmo tratamento de
                            tools/converter_dataset.py. Um bloco veio
                            com a pergunta marcada <|MINIGPT|>: vale a
                            posição da linha, como no conversor.
  data/dialogo-v2.txt       diálogo sob medida (linhas alternadas
                            pergunta/resposta). O pensamento é gerado
                            aqui: frase curta e honesta por categoria
                            inferida (saudação, despedida, identidade,
                            projetos, não-sei, correção, dia a dia,
                            genérico), com várias frases por categoria
                            escolhidas deterministicamente pelo hash do
                            par — uma frase única repetida viraria
                            atrator.
  data/corpus-v2-pares.txt  corpus público amostrado e limpo (frases
                            consecutivas) -> <|TEXTO|>/<|CONTINUA|>.
                            Procedência e licenças:
                            data/dataset-v2-README.md.
  visão gerada              combinações plausíveis do vocabulário real
                            do órgão de visão clássico (visao/visao.c,
                            visao/movimento.c, visao/tags.c), 1 a 4
                            características ordenadas por intensidade
                            simulada; ~15% no formato <|PROMPT|>.
                            Determinístico (semente fixa), sem
                            duplicatas exatas. Nenhum modelo externo:
                            são só as tags que o próprio órgão emite,
                            nomeadas em frase.

Saídas:
  data/dataset-v3.txt         blocos agrupados por fonte, legível
  data/dataset-v3-treino.txt  blocos deduplicados e embaralhados
                              (semente fixa; a prova segurada do
                              treino é cada 10º bloco, então o
                              embaralho mistura as fontes na prova;
                              o bloco inteiro é a unidade, linhas do
                              bloco nunca se separam)
  data/dataset-v3-README.md   formato, composição e validação

Alfabeto: 127 caracteres (language/tokenizer.c) + <bos>/<fim> = 129
tokens. Não há letras maiúsculas no alfabeto: o tokenizador dobra
maiúsculas para minúsculas, então as tags codificam como
"<|prompt|>" etc. ("<", "|" e ">" estão no alfabeto). Todo caractere
das fontes é conferido; o que estiver fora é normalizado (aspas
curvas, travessão, reticências) ou perde o diacrítico, e o que não
mapear é removido — tudo contado no relatório impresso.
"""
import hashlib
import random
import re
import sys
import unicodedata
from collections import Counter
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
SEMENTE = 20261214
N_VISAO = 800
FRACAO_VISAO_PROMPT = 0.15

# Os 127 caracteres de language/tokenizer.c (CHAR_ALPHABET).
ALFABETO = set(
    " \n.,!?;:-'\"()0123456789"
    "abcdefghijklmnopqrstuvwxyz"
    "áàâãéêíóôõúüçèìòùäëïöÿñ"
    "%+/=<>^_|~@#$&*[]{}\\`°ºª§×÷²³⁵⁺π→√∛"
    "😀😂😊😍🤔👍👎❤🔥🎉🐱🐶🌍☀🌙⭐💡📚🤖🧠"
)

TROCAS = {
    "—": "-", "–": "-", "―": "-", "“": '"', "”": '"', "«": '"',
    "»": '"', "‘": "'", "’": "'", "…": "...", " ": " ",
    "​": "", "﻿": "",
}

normalizados = Counter()  # caractere original -> vezes normalizado/removido


def normalizar(texto):
    """Uma linha só, dentro do alfabeto (maiúsculas ficam: o
    tokenizador dobra). Conta o que precisou mexer."""
    saida = []
    for c in texto.replace("\t", " ").replace("\r", " "):
        if c.lower() in ALFABETO and c != "\n":
            saida.append(c)
            continue
        if c in TROCAS:
            normalizados[c] += 1
            saida.append(TROCAS[c])
            continue
        base = "".join(d for d in unicodedata.normalize("NFKD", c)
                       if not unicodedata.combining(d))
        if base and all(b.lower() in ALFABETO for b in base):
            normalizados[c] += 1
            saida.append(base)
        else:
            normalizados[c] += 1  # removido
    return re.sub(r" {2,}", " ", "".join(saida)).strip()


def pontuar(texto):
    if texto and texto[-1] not in "?.!":
        texto += "."
    return texto


def bloco(*linhas):
    """linhas: (tag, conteudo) ou (tag, None) para <|FIM|>."""
    partes = []
    for tag, conteudo in linhas:
        if conteudo is None:
            partes.append(f"<|{tag}|>")
        else:
            partes.append(f"<|{tag}|> {conteudo}")
    return "\n".join(partes)


# ---------------------------------------------------------------- v1
MARCADOR = re.compile(r"^<?\|?[A-Z]+\|?>\s*")
SUFIXO_CURTA = re.compile(r"\?\s*\((resposta\s+)?curta\)\.?$", re.I)


def ler_v1(caminho):
    texto = caminho.read_text(encoding="utf-8")
    brutos = [b for b in texto.strip().split("\n\n") if b.strip()]
    blocos, pulados = [], 0
    for bruto in brutos:
        linhas = [l for l in bruto.splitlines() if l.strip()]
        if len(linhas) != 3:
            pulados += 1
            continue
        pergunta, pensamento, resposta = (
            MARCADOR.sub("", l).strip() for l in linhas)
        pergunta = pontuar(normalizar(SUFIXO_CURTA.sub("?", pergunta)))
        pensamento = pontuar(normalizar(pensamento))
        resposta = pontuar(normalizar(resposta))
        if not pergunta or not pensamento or not resposta:
            pulados += 1
            continue
        blocos.append(bloco(("PROMPT", pergunta), ("THINK", pensamento),
                            ("ABR", resposta), ("FIM", None)))
    return blocos, pulados


# ------------------------------------------------------------- diálogo
def sem_acento(texto):
    return "".join(d for d in unicodedata.normalize("NFKD", texto.lower())
                   if not unicodedata.combining(d))


PENSAMENTOS = {
    "saudacao": [
        "Cumprimento o Senhor de volta.",
        "Respondo à saudação com alegria.",
        "Saúdo o Senhor e fico à disposição.",
        "Recebo a saudação e respondo curto.",
        "Cumprimento e pergunto como ajudar.",
        "Respondo ao oi do Senhor.",
        "Saudação recebida; respondo com atenção.",
        "Cumprimento o Senhor, pronto para conversar.",
    ],
    "despedida": [
        "Me despeço do Senhor com carinho.",
        "Encerro a conversa por agora.",
        "Desejo um bom descanso ao Senhor.",
        "Me despeço e fico aguardando.",
        "Fecho a conversa de forma gentil.",
        "Digo até logo ao Senhor.",
        "Despedida curta e respeitosa.",
        "Me despeço, pronto para quando voltar.",
    ],
    "identidade": [
        "Falo de quem eu sou.",
        "Respondo sobre a minha identidade.",
        "Conto quem me criou.",
        "Explico o que eu sou, sem inventar.",
        "Falo de mim com honestidade.",
        "Respondo sobre a minha origem.",
        "Digo meu nome e meu papel.",
        "Explico quem sou para o Senhor.",
    ],
    "projetos": [
        "Penso nos projetos do Senhor.",
        "Falo do projeto que conheço.",
        "Lembro do que o Senhor constrói.",
        "Respondo sobre o projeto citado.",
        "Penso no código e no treino.",
        "Falo da construção do Senhor.",
        "Lembro dos projetos que estudo.",
        "Respondo sobre a obra do Senhor.",
    ],
    "nao-sei": [
        "Não sei isso ainda; digo com honestidade.",
        "Admito que ainda não aprendi.",
        "Não invento: confesso que não sei.",
        "Isso eu ainda não sei responder.",
        "Reconheço meu limite e peço ensino.",
        "Não tenho essa resposta ainda.",
        "Sou honesto sobre o que não sei.",
        "Ainda não aprendi isso; admito.",
    ],
    "correcao": [
        "Aceito a correção do Senhor.",
        "Ouço a correção e aprendo.",
        "Reconheço o erro sem discutir.",
        "Agradeço a correção e ajusto.",
        "Penso no erro apontado.",
        "Recebo a bronca e aprendo.",
        "Admito a falha e peço o certo.",
        "Corrijo meu rumo com a ajuda do Senhor.",
    ],
    "dia-a-dia": [
        "Respondo sobre o dia a dia.",
        "Converso sobre a rotina do Senhor.",
        "Penso no momento do Senhor.",
        "Respondo de forma leve e próxima.",
        "Acompanho o dia do Senhor.",
        "Converso sobre coisas simples.",
        "Respondo com atenção ao Senhor.",
        "Falo do cotidiano sem complicar.",
    ],
    "generico": [
        "Penso na pergunta e respondo direto.",
        "Respondo o que aprendi sobre isso.",
        "Explico de forma simples e curta.",
        "Busco na memória o que sei.",
        "Respondo com o que conheço.",
        "Penso um pouco e explico.",
        "Dou a resposta que aprendi.",
        "Explico sem rodeio.",
    ],
}

RE_CORRECAO = re.compile(
    r"\b(errou|errado|errada|nao gostei|nao foi isso|nao e assim|"
    r"ta errado|esta errado|corrige|corrija|desculpe|desculpa|"
    r"nao gostou|resposta ruim|falou errado)\b")
RE_NAOSEI_RESP = re.compile(
    r"(nao sei|ainda nao sei|nao conheco|nao aprendi|nao tenho certeza|"
    r"ainda nao aprendi|nao faco ideia)")
RE_IDENTIDADE = re.compile(
    r"(quem (e|es) (voce|tu)|qual (e )?o seu nome|seu nome|"
    r"quem (te|o) criou|quem criou voce|seu criador|criador|"
    r"voce e (humano|robo|uma ia|inteligente|real|vivo|consciente)|"
    r"vc e (humano|robo|inteligente)|o que (voce|vc) e\b|"
    r"o que significa abr|sigla abr|quantos anos voce|"
    r"sua idade|onde voce (mora|vive)|que lingua|"
    r"(voce|vc) (tem|possui) (memoria|consciencia|sentimentos|opiniao|familia)|"
    r"(voce|vc) (lembra|sonha|dorme|pensa)|como (voce|vc) (aprende|funciona|pensa|gera)|"
    r"como (voce|vc) se chama|abr significa|de onde (voce|vc) veio|"
    r"(voce|vc) fala portugues|quem te (construiu|programou|fez)|"
    r"quando (voce|vc) nasceu|quantos anos (voce|vc)|"
    r"(voce|vc) mora|mora onde|seu proposito|seu dono|"
    r"(voce|vc) usa outro modelo|me ajuda|"
    r"seus neuronios|seu cerebro|voce quer ser humano|"
    r"o que (voce|vc) faz\b|para que voce serve|pra que voce serve|"
    r"voce pode (ver|ouvir|falar|aprender)|pode me ajudar)")
RE_PROJETOS = re.compile(
    r"\b(luna|minecraft|termux|github|gguf|colab|tinygpt|minigpt|"
    r"cerebro neural|projeto|projetos|codigo|programar|programacao|"
    r"treinar|treino|treinamento|modelo|checkpoint|dataset|"
    r"o que o sergio cria|sergio cria|seu codigo|meu codigo)\b")
RE_DESPEDIDA = re.compile(
    r"^(tchau|ate mais|ate logo|ate amanha|ate depois|preciso ir|vou sair|"
    r"vou dormir|vou descansar|fui\b|boa noite$|boa noite,? abr$|"
    r"abr,? boa noite$|ate\b.*\b(logo|mais|amanha)\b)")
RE_SAUDACAO = re.compile(
    r"^(oi|ola|eai|eae|opa|fala|salve|hey|bom dia|boa tarde|"
    r"boa noite|tudo bem|como vai|como voce esta|como vc esta|"
    r"beleza|e ai)\b|"
    r"\b(tudo bem|tudo tranquilo|como vai|como voce esta)\s*\??$")
RE_DIAADIA = re.compile(
    r"\b(estou|to|tou|cansado|cansada|feliz|triste|comi|comer|"
    r"cafe|almoco|janta|fome|sono|hoje|amanha|ontem|praia|anime|"
    r"musica|jogo|jogar|gato|gatos|celular|chuva|sol|calor|frio|"
    r"trabalho|escola|casa|rua|filme|serie|desenho|obrigado|valeu|gostei|voce gosta|"
    r"vc gosta|o que voce acha|acha de|gostou|mexer|mexendo)\b")


def categoria_dialogo(pergunta, resposta):
    p, r = sem_acento(pergunta), sem_acento(resposta)
    p_limpa = re.sub(r"^(abr|ei abr|o abr)[, ]+", "", p.strip(" ?.!,"))
    if RE_CORRECAO.search(p):
        return "correcao"
    if RE_NAOSEI_RESP.search(r):
        return "nao-sei"
    if RE_IDENTIDADE.search(p):
        return "identidade"
    if RE_PROJETOS.search(p) or RE_PROJETOS.search(r):
        return "projetos"
    if RE_DESPEDIDA.search(p_limpa):
        return "despedida"
    if RE_SAUDACAO.search(p_limpa):
        return "saudacao"
    if RE_DIAADIA.search(p):
        return "dia-a-dia"
    return "generico"


def ler_pares(caminho):
    linhas = [l for l in caminho.read_text(encoding="utf-8").splitlines()
              if l.strip()]
    if len(linhas) % 2:
        print(f"AVISO: {caminho.name} tem número ímpar de linhas; "
              "última ignorada", file=sys.stderr)
        linhas = linhas[:-1]
    return [(linhas[i], linhas[i + 1])
            for i in range(0, len(linhas), 2)]


def ler_dialogo(caminho):
    blocos, categorias = [], Counter()
    for pergunta, resposta in ler_pares(caminho):
        pergunta, resposta = normalizar(pergunta), normalizar(resposta)
        cat = categoria_dialogo(pergunta, resposta)
        categorias[cat] += 1
        opcoes = PENSAMENTOS[cat]
        indice = int(hashlib.sha256(
            (pergunta + "\n" + resposta).encode("utf-8")
        ).hexdigest(), 16) % len(opcoes)
        blocos.append(bloco(("PROMPT", pergunta),
                            ("THINK", opcoes[indice]),
                            ("ABR", resposta), ("FIM", None)))
    return blocos, categorias


def ler_corpus(caminho):
    return [bloco(("TEXTO", normalizar(a)), ("CONTINUA", normalizar(b)),
                  ("FIM", None))
            for a, b in ler_pares(caminho)]


# --------------------------------------------------------------- visão
# Vocabulário real de visao/visao.c (lista de características) e
# visao/movimento.c. "largo/alto/quadrado" também são do órgão.
CORES = ["vermelho", "verde", "azul", "amarelo", "ciano", "magenta",
         "cinza"]
LUZ = ["claro", "escuro"]
CLARO_DIR = ["claro-esquerda", "claro-direita", "claro-cima",
             "claro-baixo"]
ESTRUTURA = ["contraste", "bordas", "borda-vertical",
             "borda-horizontal", "liso"]
FORMA = ["largo", "alto", "quadrado"]
MOV_DIR = ["movimento-esquerda", "movimento-direita",
           "movimento-cima", "movimento-baixo"]
EVENTOS = ["movimento", "apareceu", "sumiu"] + MOV_DIR

FRASE_TAG = {
    "borda-vertical": "bordas verticais",
    "borda-horizontal": "bordas horizontais",
    "claro-esquerda": "claro à esquerda",
    "claro-direita": "claro à direita",
    "claro-cima": "claro em cima",
    "claro-baixo": "claro embaixo",
}
PENSAMENTOS_VISAO = [
    "Nomeio o que o órgão de visão percebeu.",
    "Leio as características da visão e nomeio.",
    "Descrevo só o que a visão percebeu.",
    "Transformo as tags da visão em frase.",
    "Nomeio cor, luz e forma percebidas.",
    "Digo o que percebi, sem inventar objeto.",
    "Junto as características e descrevo.",
    "Relato a percepção do órgão de visão.",
]
VERBOS_VISAO = ["Vejo", "Percebo", "Observo", "Noto"]
PERGUNTAS_VISAO = [
    "O que você está vendo: {tags}?",
    "Descreva a cena: {tags}.",
    "O que a sua visão percebeu: {tags}?",
    "Que características você vê: {tags}?",
    "Descreva o que percebeu: {tags}.",
]
DIRECAO_FRASE = {
    "movimento-esquerda": "para a esquerda",
    "movimento-direita": "para a direita",
    "movimento-cima": "para cima",
    "movimento-baixo": "para baixo",
}


def plausivel(tags):
    t = set(tags)
    if len(t) != len(tags) or not 1 <= len(tags) <= 4:
        return False
    if "claro" in t and "escuro" in t:
        return False
    if len(t & set(CLARO_DIR)) > 1:
        return False
    if t & set(CLARO_DIR) and t & {"claro", "escuro"}:
        return False  # direção da luz já diz o gradiente
    if "liso" in t and t & {"bordas", "borda-vertical",
                            "borda-horizontal"}:
        return False
    if len(t & set(FORMA)) > 1:
        return False
    if len(t & set(MOV_DIR)) > 1:
        return False
    if "apareceu" in t and "sumiu" in t:
        return False
    if t & {"apareceu", "sumiu"} and not t & ({"movimento"}
                                              | set(MOV_DIR)):
        return False  # apareceu/sumiu vem do órgão de movimento
    if len(t & set(CORES)) > 1:
        return False
    return True


def sortear_cena(rng):
    """Uma cena plausível, no espírito das combinações de
    visao/tags.c (cor+claro/escuro+liso; bordas+contraste+cinza;
    claro-direção+contraste+cinza; movimento+direção+apareceu)."""
    tipo = rng.random()
    if tipo < 0.30:        # superfície colorida lisa
        tags = [rng.choice(CORES), rng.choice(LUZ), "liso"]
        if rng.random() < 0.25:
            tags.remove(rng.choice(tags[1:]))
        if rng.random() < 0.20:
            tags.append(rng.choice(FORMA))
    elif tipo < 0.50:      # estrutura / listras / xadrez
        tags = [rng.choice(["bordas", "borda-vertical",
                            "borda-horizontal"])]
        if rng.random() < 0.75:
            tags.append("contraste")
        if rng.random() < 0.60:
            tags.append(rng.choice(CORES))
        if "bordas" not in tags and rng.random() < 0.45:
            tags.append("bordas")
        if rng.random() < 0.20:
            tags.append(rng.choice(LUZ))
    elif tipo < 0.65:      # gradiente de luz
        tags = [rng.choice(CLARO_DIR)]
        if rng.random() < 0.75:
            tags.append("contraste")
        if rng.random() < 0.55:
            tags.append(rng.choice(CORES))
        if rng.random() < 0.25:
            tags.append(rng.choice(FORMA))
    elif tipo < 0.90:      # movimento
        tags = ["movimento"]
        if rng.random() < 0.85:
            tags.append(rng.choice(MOV_DIR))
        if rng.random() < 0.65:
            tags.append(rng.choice(["apareceu", "apareceu", "sumiu"]))
        if rng.random() < 0.45 and len(tags) < 4:
            tags.append(rng.choice(CORES + LUZ))
    else:                  # mistura livre constrangida / tag única
        universo = CORES + LUZ + CLARO_DIR + ESTRUTURA + FORMA + EVENTOS
        tags = rng.sample(universo, rng.choice([1, 1, 2, 2, 3, 4]))
    # ordem por intensidade simulada (maior primeiro)
    tags = [t for _, t in sorted(
        ((rng.random(), t) for t in tags), reverse=True)]
    return tags


def juntar(itens):
    if len(itens) == 1:
        return itens[0]
    return ", ".join(itens[:-1]) + " e " + itens[-1]


def resposta_visao(tags, rng):
    estaticas = [FRASE_TAG.get(t, t) for t in tags if t not in EVENTOS]
    direcao = next((DIRECAO_FRASE[t] for t in tags if t in MOV_DIR),
                   None)
    evento = None
    if "apareceu" in tags and direcao:
        evento = f"algo apareceu e se moveu {direcao}"
    elif "sumiu" in tags and direcao:
        evento = f"algo se moveu {direcao} e sumiu"
    elif direcao:
        evento = f"algo se moveu {direcao}"
    elif "apareceu" in tags:
        evento = "algo apareceu"
    elif "sumiu" in tags:
        evento = "algo sumiu"
    elif "movimento" in tags:
        evento = "há movimento"
    verbo = rng.choice(VERBOS_VISAO)
    if estaticas and evento:
        forma = rng.random()
        if forma < 0.45:
            return (f"{verbo} {juntar(estaticas)}, Senhor. "
                    f"{evento.capitalize()}.")
        if forma < 0.80:
            return (f"{verbo} {juntar(estaticas)}. "
                    f"{evento.capitalize()}, Senhor.")
        return (f"{evento.capitalize()}, Senhor. "
                f"Também {verbo.lower()} {juntar(estaticas)}.")
    if estaticas:
        return f"{verbo} {juntar(estaticas)}, Senhor."
    return f"{evento.capitalize()}, Senhor."


def gerar_visao(n=N_VISAO):
    rng = random.Random(SEMENTE)
    n_prompt = round(n * FRACAO_VISAO_PROMPT)
    blocos, vistos, conjuntos = [], set(), Counter()
    feitos_prompt = 0
    tentativas = 0
    while len(blocos) < n:
        tentativas += 1
        if tentativas > n * 100:
            raise RuntimeError("visão: tentativas demais sem fechar")
        tags = sortear_cena(rng)
        if not plausivel(tags):
            continue
        # mesmo conjunto de tags no máximo 3 vezes (ordem/resposta
        # variam); duplicata exata de bloco, nunca
        if conjuntos[tuple(sorted(tags))] >= 3:
            continue
        quer_prompt = feitos_prompt < n_prompt and (
            rng.random() < FRACAO_VISAO_PROMPT
            or n - len(blocos) <= n_prompt - feitos_prompt)
        pensamento = rng.choice(PENSAMENTOS_VISAO)
        resposta = resposta_visao(tags, rng)
        if quer_prompt:
            pergunta = rng.choice(PERGUNTAS_VISAO).format(
                tags=", ".join(tags))
            b = bloco(("PROMPT", pergunta), ("THINK", pensamento),
                      ("ABR", resposta), ("FIM", None))
        else:
            b = bloco(("VISAO", ", ".join(tags)),
                      ("THINK", pensamento), ("ABR", resposta),
                      ("FIM", None))
        if b.lower() in vistos:
            continue
        vistos.add(b.lower())
        conjuntos[tuple(sorted(tags))] += 1
        feitos_prompt += 1 if quer_prompt else 0
        blocos.append(b)
    return blocos, feitos_prompt


# ------------------------------------------------------------ validação
PADROES = {
    ("PROMPT", "THINK", "ABR", "FIM"),
    ("TEXTO", "CONTINUA", "FIM"),
    ("VISAO", "THINK", "ABR", "FIM"),
}
LINHA = re.compile(r"^<\|(PROMPT|THINK|ABR|TEXTO|CONTINUA|VISAO|FIM)\|>"
                   r"(?: (.*))?$")


def validar(blocos, nome):
    erros = []
    for i, b in enumerate(blocos):
        tags = []
        for linha in b.splitlines():
            m = LINHA.match(linha)
            if not m:
                erros.append(f"{nome} bloco {i}: linha malformada "
                             f"{linha[:60]!r}")
                continue
            tags.append(m.group(1))
            if m.group(1) == "FIM" and m.group(2):
                erros.append(f"{nome} bloco {i}: <|FIM|> com conteúdo")
            if m.group(1) != "FIM" and not (m.group(2) or "").strip():
                erros.append(f"{nome} bloco {i}: <|{m.group(1)}|> vazio")
            if m.group(2) and "<|" in m.group(2):
                erros.append(f"{nome} bloco {i}: tag dentro do conteúdo")
        if tuple(tags) not in PADROES:
            erros.append(f"{nome} bloco {i}: padrão {tuple(tags)}")
        fora = [c for c in b.lower() if c not in ALFABETO]
        if fora:
            erros.append(f"{nome} bloco {i}: fora do alfabeto "
                         f"{Counter(fora)}")
    return erros


def kib(n):
    return f"{n / 1024:.0f} KiB"


def main():
    fontes = []  # (nome, arquivo-fonte, blocos, detalhe)
    v1, pulados_v1 = ler_v1(RAIZ / "data/dataset-v1.txt")
    fontes.append(("conhecimento do Sergio (v1, pensamento recuperado)",
                   "data/dataset-v1.txt", v1,
                   f"{pulados_v1} bloco(s) pulado(s)"))
    dialogo, categorias = ler_dialogo(RAIZ / "data/dialogo-v2.txt")
    fontes.append(("diálogo v2 (pensamento gerado por categoria)",
                   "data/dialogo-v2.txt", dialogo,
                   "categorias: " + ", ".join(
                       f"{c}={n}" for c, n in
                       sorted(categorias.items(), key=lambda x: -x[1]))))
    corpus = ler_corpus(RAIZ / "data/corpus-v2-pares.txt")
    fontes.append(("corpus público (frases consecutivas)",
                   "data/corpus-v2-pares.txt", corpus, ""))
    visao, visao_prompt = gerar_visao()
    fontes.append(("visão gerada (tags do órgão clássico)",
                   "(gerada por este script)", visao,
                   f"{len(visao) - visao_prompt} <|VISAO|> + "
                   f"{visao_prompt} <|PROMPT|>"))

    erros = []
    for nome, _, blocos, _ in fontes:
        erros += validar(blocos, nome)
    if erros:
        print("\n".join(erros[:50]), file=sys.stderr)
        raise SystemExit(f"{len(erros)} erro(s) de validação; nada "
                         "foi escrito")

    todos = [b for _, _, blocos, _ in fontes for b in blocos]
    # legível: agrupado por fonte, na ordem das fontes
    caminho_v3 = RAIZ / "data/dataset-v3.txt"
    caminho_v3.write_text("\n\n".join(todos) + "\n", encoding="utf-8")

    # treino: deduplicado (bloco exato, sem caixa) e embaralhado
    vistos, unicos = set(), []
    for b in todos:
        if b.lower() in vistos:
            continue
        vistos.add(b.lower())
        unicos.append(b)
    embaralhado = unicos[:]
    random.Random(SEMENTE).shuffle(embaralhado)
    caminho_treino = RAIZ / "data/dataset-v3-treino.txt"
    caminho_treino.write_text("\n\n".join(embaralhado) + "\n",
                              encoding="utf-8")
    erros = validar(embaralhado, "treino")
    if erros:
        print("\n".join(erros[:50]), file=sys.stderr)
        raise SystemExit("treino inválido")

    texto = "\n\n".join(todos)
    usados = sorted(set(texto.lower()) & ALFABETO)
    print(f"dataset v3 (semente {SEMENTE}):")
    inicio = 1
    faixas = []
    for nome, fonte, blocos, detalhe in fontes:
        tamanho = len(("\n\n".join(blocos) + "\n").encode("utf-8"))
        faixas.append((inicio, inicio + len(blocos) - 1))
        inicio += len(blocos)
        print(f"  {nome}: {len(blocos)} blocos, {kib(tamanho)}"
              + (f" [{detalhe}]" if detalhe else ""))
    print(f"  total agrupado: {len(todos)} blocos, "
          f"{kib(caminho_v3.stat().st_size)} "
          f"({caminho_v3.stat().st_size} bytes)")
    print(f"  treino: {len(unicos)} blocos "
          f"({len(todos) - len(unicos)} duplicata(s) exata(s) fora), "
          f"{kib(caminho_treino.stat().st_size)} "
          f"({caminho_treino.stat().st_size} bytes), embaralhado")
    print(f"  alfabeto: {len(usados)}/127 caracteres usados; "
          f"fora do alfabeto: nenhum; normalizados/removidos: "
          f"{dict(normalizados) if normalizados else 'nenhum'}")
    print("  formato: todos os blocos válidos "
          "(PROMPT/THINK/ABR/FIM, TEXTO/CONTINUA/FIM ou "
          "VISAO/THINK/ABR/FIM)")

    escrever_readme(fontes, faixas, categorias, visao_prompt,
                    len(todos), len(unicos), caminho_v3,
                    caminho_treino, len(usados))
    print("  README: data/dataset-v3-README.md")


def escrever_readme(fontes, faixas, categorias, visao_prompt, total,
                    total_treino, caminho_v3, caminho_treino,
                    n_alfabeto):
    linhas_fontes = []
    for (nome, fonte, blocos, detalhe), (a, b) in zip(fontes, faixas):
        tamanho = len(("\n\n".join(blocos) + "\n").encode("utf-8"))
        linhas_fontes.append(
            f"| {nome} | `{fonte}` | {len(blocos)} | {kib(tamanho)} "
            f"| blocos {a}–{b} |")
    linhas_cat = "\n".join(
        f"- {c}: {n} (ex.: \"{PENSAMENTOS[c][0]}\")"
        for c, n in sorted(categorias.items(), key=lambda x: -x[1]))
    # um exemplo real de cada fonte (primeiro bloco; no diálogo, o
    # primeiro de saudação, para mostrar a categoria)
    exemplos = []
    for nome, _, blocos, _ in fontes:
        escolhido = blocos[0]
        if nome.startswith("diálogo"):
            for b in blocos:
                if any(p in b for p in PENSAMENTOS["saudacao"]):
                    escolhido = b
                    break
        exemplos.append(f"### {nome}\n\n```\n{escolhido}\n```")
    readme = f"""# Dataset v3 do ABR — com tags estruturais

Decisão do Sergio (2026-12-14): "Treinar com tags sem tags ele fica
bagunçado" — "Tudo". O v3 recupera o formato original dele
(`<|PROMPT|>/<|THINK|>` + resposta, agora `<|ABR|>`), de modo que o
pensamento treina sem contaminar a resposta, e integra as tags da
visão clássica à linguagem. Montado por
`tools/montar_dataset_v3.py` (reproduzível, semente fixa {SEMENTE});
nenhum modelo externo foi usado — a parte de visão nomeia só as
características que o próprio órgão de visão do ABR emite.

## Formato

Cada exemplo é um bloco de linhas; blocos separados por linha em
branco. Três padrões:

```
<|PROMPT|> pergunta
<|THINK|> pensamento curto
<|ABR|> resposta
<|FIM|>
```

```
<|TEXTO|> frase 1
<|CONTINUA|> frase 2
<|FIM|>
```

```
<|VISAO|> vermelho, claro, liso
<|THINK|> Nomeio o que o órgão de visão percebeu.
<|ABR|> Vejo vermelho, claro e liso, Senhor.
<|FIM|>
```

- `data/dataset-v3.txt`: {total} blocos agrupados por fonte, legível
  ({kib(caminho_v3.stat().st_size)}).
- `data/dataset-v3-treino.txt`: {total_treino} blocos deduplicados
  (bloco exato, sem caixa; {total - total_treino} duplicata(s) fora)
  e embaralhados com semente fixa ({kib(caminho_treino.stat().st_size)}).
  É o arquivo de treino: a prova segurada é cada 10º bloco, então o
  embaralho mistura as fontes na prova. O bloco inteiro é a unidade;
  linhas de um bloco nunca se separam.
- Alfabeto: {n_alfabeto}/127 caracteres usados, nenhum fora do
  alfabeto fixo do ABR (127 caracteres + `<bos>`/`<fim>` = 129
  tokens, `language/tokenizer.c`). Não há maiúsculas no alfabeto: o
  tokenizador dobra maiúsculas para minúsculas, então as tags
  codificam como `<|prompt|>`, `<|think|>`, `<|abr|>`, `<|fim|>` etc.
  (`<`, `|` e `>` estão no alfabeto). Quem for ler a geração precisa
  esperar as tags em minúsculas.

## Composição por fonte

| Parte | Fonte | Blocos | Tamanho | No arquivo agrupado |
|---|---|---|---|---|
{chr(10).join(linhas_fontes)}
| **Total** | | **{total}** | **{kib(caminho_v3.stat().st_size)}** | |

### 1. Conhecimento do Sergio (v1, pensamento recuperado)

`data/dataset-v1.txt` no formato original dele. O `<|THINK|>`
original, que no v2 ficou de fora (viraria a primeira frase gerada),
volta ao treino agora que as tags separam pensamento de resposta; a
resposta `<|MINIGPT|>` vira `<|ABR|>`. Marcadores quebrados
(`|THINK|>` sem `<`) tolerados, 1 bloco órfão (só resposta) pulado,
sufixo "(curta)"/"(resposta curta)" removido da pergunta (96 casos) e
pontuação final garantida — mesmo tratamento de
`tools/converter_dataset.py`. Um bloco veio com a pergunta marcada
`<|MINIGPT|>` ("O que é a relatividade restrita?"): vale a posição da
linha, como no conversor.

### 2. Diálogo v2 (pensamento gerado por categoria)

`data/dialogo-v2.txt` (linhas alternadas pergunta/resposta) ganha um
`<|THINK|>` curto e honesto por categoria inferida da pergunta e da
resposta. Cada categoria tem {len(PENSAMENTOS["generico"])} frases
variadas, escolhidas deterministicamente pelo hash do par — uma
frase única repetida milhares de vezes viraria atrator. Contagens:

{linhas_cat}

A inferência é por padrões de texto (saudações, despedidas,
identidade/criador, projetos citados, "não sei" na resposta,
correção apontada, dia a dia); o que não casa cai em genérico. É
heurística de rotulagem do pensamento, não muda pergunta nem
resposta.

### 3. Corpus público (frases consecutivas)

`data/corpus-v2-pares.txt` vira `<|TEXTO|>/<|CONTINUA|>`: ensina
continuação e português natural, sem fingir que é diálogo (por isso
não ganha `<|THINK|>`). Procedência, limpeza e licenças herdadas do
v2: ver `data/dataset-v2-README.md` (Corpus Carolina C4AI/USP,
CC-BY-4.0; Wikipédia PT limpa, CC BY-SA).

### 4. Visão gerada (tags do órgão clássico)

Vocabulário real de `visao/visao.c` e `visao/movimento.c`: cores
vermelho/verde/azul/amarelo/ciano/magenta/cinza; claro/escuro;
contraste; bordas, borda-vertical, borda-horizontal; liso;
claro-esquerda/direita/cima/baixo; largo/alto/quadrado; movimento,
movimento-esquerda/direita/cima/baixo, apareceu, sumiu.

Combinações plausíveis no espírito de `visao/tags.c` (superfície
colorida lisa; estrutura com contraste; gradiente de luz;
movimento com direção e apareceu/sumiu; mistura livre constrangida),
1 a 4 características por exemplo, ordenadas por intensidade
simulada, sem contradições (claro+escuro, liso+bordas, duas cores,
duas direções, apareceu+sumiu...). Determinístico (semente
{SEMENTE}), sem duplicatas exatas e com no máximo 3 repetições do
mesmo conjunto de tags. {visao_prompt} exemplos (~15%) vêm no formato
`<|PROMPT|>` ("O que você está vendo: vermelho, claro?"), o resto em
`<|VISAO|>`. As respostas nomeiam as tags com verbos variados
("Vejo/Percebo/Observo/Noto X, Y e Z, Senhor.") e movimento ganha
frase própria ("Algo se moveu para a direita, Senhor."). Limite
honesto: isto ensina a *nomear características percebidas*, não a
reconhecer objetos — o pensamento diz isso ("sem inventar objeto").

## Exemplos reais (um de cada fonte)

{chr(10).join(exemplos)}

## Validação

O montador valida antes de escrever e falha sem escrever se algo
estiver errado: toda linha começa com tag conhecida, todo bloco
segue um dos três padrões e termina em `<|FIM|>` sem conteúdo,
nenhum conteúdo vazio nem com tag dentro, e todo caractere dentro do
alfabeto de 127 (maiúsculas dobradas pelo tokenizador). Caractere de
fonte fora do alfabeto seria normalizado (aspas curvas, travessão,
reticências) ou perderia o diacrítico, com contagem impressa; nas
fontes atuais não houve nenhum.

## Reprodução

```bash
python3 tools/montar_dataset_v3.py
```

Regenera `data/dataset-v3.txt`, `data/dataset-v3-treino.txt` e este
README a partir das fontes em `data/`, imprimindo as estatísticas
por fonte.
"""
    (RAIZ / "data/dataset-v3-README.md").write_text(
        readme, encoding="utf-8")


if __name__ == "__main__":
    main()

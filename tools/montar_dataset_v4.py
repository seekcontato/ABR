#!/usr/bin/env python3
"""Monta o dataset v4 do ABR (lobo temporal T1+T2: significado e
honestidade), a partir do v3 com tags.

Decisão do Sergio (2026-12-14): "Faça oq tiver no alcance do projeto".
Plano por lobos (abr-plano-lobos.md): temporal primeiro — o harness
forma vs significado mediu fato_treino inventado e fato_fora sem
honestidade. O v4 acrescenta ao v3, sem remover nada:

  significado   definições consistentes e verificáveis de temas que já
                estão no treino e de fatos simples novos, com
                formulações variadas da MESMA verdade (perguntas e
                respostas recombinadas): aprender o fato, não a frase.
  honestidade   "não sei / não conheço X, Senhor" para palavra
                inventada, capital distante, cargo antigo, população
                e ano que ele não tem como saber — sem ensinar recusa
                para tema conhecido (capitais conhecidas entram como
                contraste no significado).
  identidade    reformulações de nome/criador/propósito.
  conversa      reforço de saudação/despedida/agradecimento para a
                conversa não regredir com o lote de conhecimento.

Nenhum modelo externo gerou este dado (a decisão do Luna-professor
não foi dada): o conteúdo é conhecimento comum escrito sob medida
neste script, no mesmo espírito do diálogo v2. As perguntas das
sondas (data/sondas.txt) NUNCA entram no treino: o montador lê as
sondas e falha se alguma pergunta gerada coincidir com uma sonda.

Saídas: data/dataset-v4.txt (agrupado), data/dataset-v4-treino.txt
(deduplicado e embaralhado, semente fixa; prova segurada = cada 10º
bloco), data/dataset-v4-README.md.
"""
import random
import re
import sys
import unicodedata
from collections import Counter
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
SEMENTE = 20261215

ALFABETO = set(
    " \n.,!?;:-'\"()0123456789"
    "abcdefghijklmnopqrstuvwxyz"
    "áàâãéêíóôõúüçèìòùäëïöÿñ"
    "%+/=<>^_|~@#$&*[]{}\\`°ºª§×÷²³⁵⁺π→√∛"
    "😀😂😊😍🤔👍👎❤🔥🎉🐱🐶🌍☀🌙⭐💡📚🤖🧠"
)


def bloco(pergunta, pensamento, resposta):
    return (f"<|PROMPT|> {pergunta}\n<|THINK|> {pensamento}\n"
            f"<|ABR|> {resposta}\n<|FIM|>")


def sem_acento(texto):
    return "".join(d for d in unicodedata.normalize("NFKD", texto.lower())
                   if not unicodedata.combining(d))


def normalizar_pergunta(texto):
    return re.sub(r"\s+", " ", sem_acento(texto)).strip(" ?.!")


# ---------------------------------------------------------- significado
# (tema, definição, detalhe) — fatos simples e verificáveis.
TOPICOS = [
    ("um buraco negro",
     "Um buraco negro é uma região do espaço com gravidade tão forte que nem a luz consegue escapar dela",
     "Ele se forma quando uma estrela muito grande colapsa no fim da vida"),
    ("uma vacina",
     "A vacina ensina a defesa do corpo a reconhecer um vírus ou bactéria antes da doença de verdade",
     "Assim, se a doença aparecer, o corpo já sabe se defender e a pessoa não adoece ou adoece leve"),
    ("a fotossíntese",
     "A fotossíntese é o processo em que a planta usa a luz do Sol, a água e o ar para fazer o próprio alimento",
     "Nesse processo a planta libera oxigênio, que a gente respira"),
    ("o céu azul",
     "O céu fica azul porque a atmosfera espalha a luz do Sol e a parte azul da luz se espalha mais que as outras cores",
     "Ao pôr do Sol a luz atravessa mais atmosfera e o céu fica laranja e vermelho"),
    ("o DNA",
     "O DNA é a molécula que guarda a informação genética dos seres vivos, como um manual de instruções do corpo",
     "Ele fica dentro das células e passa de pai para filho"),
    ("a Terra",
     "A Terra é o planeta onde a gente vive e gira em volta do Sol",
     "Ela tem água, atmosfera com ar para respirar e vida"),
    ("o Sol",
     "O Sol é uma estrela, uma bola gigante de gás quente que ilumina e aquece a Terra",
     "Sem a luz e o calor do Sol não haveria vida como a gente conhece"),
    ("a Lua",
     "A Lua é o satélite natural da Terra e gira em volta dela",
     "As fases da Lua acontecem porque a luz do Sol ilumina partes diferentes dela conforme ela gira"),
    ("a chuva",
     "A chuva acontece quando a água das nuvens fica pesada demais e cai em gotas",
     "A água do mar, dos rios e das plantas sobe como vapor, forma nuvem e volta como chuva"),
    ("a gravidade",
     "A gravidade é a força que puxa os objetos para o centro da Terra, por isso as coisas caem para o chão",
     "É a gravidade que mantém a Lua girando em volta da Terra e a Terra em volta do Sol"),
    ("o coração",
     "O coração é o músculo que bombeia o sangue para o corpo inteiro",
     "Ele bate sem parar, levando oxigênio e alimento para cada parte do corpo"),
    ("a respiração",
     "Respirar é puxar o ar para dentro do pulmão e aproveitar o oxigênio dele",
     "O corpo usa o oxigênio para ter energia e solta o gás carbônico ao expirar"),
    ("um vulcão",
     "Um vulcão é uma abertura na crosta da Terra por onde sai lava, cinza e gases de dentro do planeta",
     "Quando ele entra em erupção, a lava quente escorre e depois endurece virando pedra"),
    ("o arco-íris",
     "O arco-íris aparece quando a luz do Sol atravessa gotinhas de água no ar e se separa nas cores",
     "Por isso ele costuma aparecer depois da chuva, com o Sol aparecendo"),
    ("a maré",
     "A maré é o mar subindo e descendo na praia por causa da gravidade da Lua puxando a água",
     "Ela acontece duas vezes por dia, mais ou menos"),
    ("a água",
     "A água é a substância que forma rios, mares e chuva, e todo ser vivo precisa dela",
     "Ela pode ser líquida, gelo sólido ou vapor no ar"),
    ("o oxigênio",
     "O oxigênio é o gás do ar que o corpo precisa para respirar e ter energia",
     "As plantas liberam oxigênio na fotossíntese"),
    ("uma célula",
     "A célula é a menor parte viva do corpo, como um tijolinho que monta os seres vivos",
     "Dentro dela fica o DNA com as instruções do corpo"),
    ("um vírus",
     "Um vírus é um agente bem pequeno que só se multiplica dentro das células de um ser vivo",
     "Alguns vírus causam doenças como gripe e resfriado"),
    ("uma bactéria",
     "Uma bactéria é um ser vivo de uma célula só, tão pequeno que só aparece no microscópio",
     "Muitas bactérias ajudam o corpo, e algumas causam doença"),
    ("o cérebro humano",
     "O cérebro humano é o órgão que pensa, lembra, sente e comanda o corpo",
     "Ele é feito de bilhões de neurônios ligados por sinapses"),
    ("o sangue",
     "O sangue é o líquido vermelho que o coração bombeia para levar oxigênio e alimento ao corpo",
     "Ele também leva as defesas que combatem doenças"),
    ("os ossos",
     "Os ossos são as peças duras que sustentam o corpo e protegem os órgãos",
     "O conjunto dos ossos se chama esqueleto"),
    ("os músculos",
     "Os músculos são as partes do corpo que se contraem para a gente se mover",
     "O coração também é um músculo, mas trabalha sozinho"),
    ("o olho",
     "O olho é o órgão que capta a luz e permite enxergar cores, formas e movimento",
     "Ele manda os sinais para o cérebro, que monta a imagem"),
    ("o ouvido",
     "O ouvido é o órgão que capta o som e ajuda no equilíbrio do corpo",
     "Ele transforma a vibração do ar em sinal para o cérebro"),
    ("uma planta",
     "Uma planta é um ser vivo que faz fotossíntese, usando luz, água e ar para crescer",
     "Ela tem raiz, caule e folhas, e libera oxigênio"),
    ("uma árvore",
     "Uma árvore é uma planta grande, com tronco forte, galhos e folhas",
     "Ela dá sombra, abriga animais e limpa o ar"),
    ("uma flor",
     "A flor é a parte da planta que serve para fazer sementes e novas plantas",
     "As cores e o perfume atraem abelhas e borboletas"),
    ("uma abelha",
     "A abelha é um inseto que coleta néctar das flores e faz mel",
     "Ao visitar as flores ela ajuda as plantas a se reproduzirem"),
    ("uma formiga",
     "A formiga é um inseto pequeno que vive em colônia, trabalhando junto com milhares de outras",
     "Ela carrega pedaços de comida maiores que o próprio corpo"),
    ("um gato",
     "O gato é um animal doméstico de pelo macio, bigodes e garras, que gosta de dormir e caçar",
     "Ele enxerga bem no escuro e se limpa lambendo o pelo"),
    ("um cachorro",
     "O cachorro é um animal doméstico fiel, de faro muito bom, que aprende comandos",
     "Ele descende do lobo e vive com as pessoas há milhares de anos"),
    ("um peixe",
     "O peixe é um animal que vive na água e respira por brânquias, tirando oxigênio da água",
     "Ele nada com nadadeiras e a maioria põe ovos"),
    ("um pássaro",
     "O pássaro é um animal de penas e bico, e a maioria consegue voar",
     "Ele põe ovos e muitos cantam para se comunicar"),
    ("uma borboleta",
     "A borboleta é um inseto de asas coloridas que antes foi uma lagarta",
     "Ela se alimenta do néctar das flores"),
    ("um rio",
     "Um rio é um caminho de água doce que corre da nascente até o mar ou até outro rio",
     "Ele leva água para cidades, plantações e animais"),
    ("o mar",
     "O mar é a grande massa de água salgada que cobre a maior parte da Terra",
     "Nele vivem peixes, baleias e muitos outros seres"),
    ("uma montanha",
     "Uma montanha é uma elevação alta e grande da terra, bem maior que uma colina",
     "No topo das mais altas faz frio e pode ter neve o ano todo"),
    ("uma floresta",
     "Uma floresta é um lugar com muitas árvores juntas, onde vivem muitos animais e plantas",
     "Ela limpa o ar e guarda água da chuva no solo"),
    ("um deserto",
     "Um deserto é um lugar muito seco, onde chove pouco e faz calor de dia",
     "Mesmo seco, ele tem plantas e animais adaptados à falta de água"),
    ("uma nuvem",
     "Uma nuvem é um monte de gotinhas de água ou cristais de gelo flutuando no céu",
     "Quando as gotinhas ficam pesadas, cai a chuva"),
    ("o vento",
     "O vento é o ar se movendo de um lugar para outro",
     "Ele acontece porque o Sol aquece partes da Terra de jeitos diferentes"),
    ("a neve",
     "A neve é a água congelada que cai do céu em flocos brancos quando faz muito frio",
     "Cada floco é um cristal de gelo com forma própria"),
    ("um terremoto",
     "Um terremoto é o chão tremendo porque placas de pedra debaixo da terra se mexeram de repente",
     "Os fortes podem derrubar prédios e mudar o relevo"),
    ("as estações do ano",
     "As estações do ano são primavera, verão, outono e inverno, e mudam porque a Terra gira inclinada em volta do Sol",
     "No verão os dias são mais longos e quentes; no inverno, mais curtos e frios"),
    ("a eletricidade",
     "A eletricidade é uma forma de energia que corre pelos fios e faz aparelhos funcionarem",
     "Ela pode vir de usinas de água, do Sol, do vento ou de pilhas e baterias"),
    ("um ímã",
     "Um ímã é um objeto que atrai ferro e alguns metais, com dois polos que se atraem ou se repelem",
     "A bússola usa um ímã que aponta para o norte da Terra"),
    ("a luz",
     "A luz é o que permite enxergar, viaja muito rápido e vem do Sol, de lâmpadas e do fogo",
     "Ela é formada por cores que juntas parecem brancas"),
    ("o som",
     "O som é uma vibração que viaja pelo ar até o ouvido",
     "Onde não há ar, como no espaço, o som não se propaga"),
    ("o calor",
     "O calor é energia passando de um corpo quente para um mais frio",
     "O Sol aquece a Terra mandando calor pela luz"),
    ("o fogo",
     "O fogo é a chama que aparece quando algo queima com oxigênio, soltando luz e calor",
     "Ele precisa de combustível, ar e uma faísca para começar"),
    ("o gelo",
     "O gelo é a água congelada, sólida, que se forma quando a temperatura cai abaixo de zero grau",
     "Ele flutua na água e derrete quando esquenta"),
    ("o vapor",
     "O vapor é a água em forma de gás, que sobe quando a água esquenta ou evapora",
     "O vapor que esfria vira gotinha e forma nuvem e chuva"),
    ("a energia solar",
     "A energia solar é a eletricidade feita a partir da luz do Sol, com painéis que captam essa luz",
     "Ela não polui e funciona enquanto houver Sol"),
    ("um computador",
     "Um computador é uma máquina que processa informações seguindo programas escritos por pessoas",
     "Ele guarda dados, faz contas muito rápido e mostra resultado na tela"),
    ("a internet",
     "A internet é a rede que liga computadores e celulares do mundo todo para trocar informações",
     "Por ela a gente manda mensagem, vê vídeo e busca conhecimento"),
    ("um celular",
     "Um celular é um telefone portátil com tela, câmera e programas, que funciona por rede sem fio",
     "Ele também é computador de bolso para mensagem, foto e mapa"),
    ("um livro",
     "Um livro é um conjunto de páginas com texto ou imagens que guarda histórias e conhecimento",
     "Ler livros ensina palavras novas e ideias"),
    ("a escola",
     "A escola é o lugar onde crianças e jovens aprendem a ler, escrever, contar e conviver",
     "Nela os professores ensinam e os alunos praticam juntos"),
    ("um mapa",
     "Um mapa é um desenho que representa um lugar visto de cima, com ruas, rios e cidades",
     "Ele ajuda a se localizar e a planejar caminho"),
    ("um relógio",
     "Um relógio é o aparelho que mede e mostra as horas do dia",
     "Ele divide o dia em horas, minutos e segundos"),
    ("uma bicicleta",
     "Uma bicicleta é um veículo de duas rodas movido pela força das pernas nos pedais",
     "Ela não polui e faz bem para a saúde de quem pedala"),
    ("um avião",
     "Um avião é uma máquina que voa levando pessoas e cargas pelo ar, com asas e motores",
     "Ele viaja muito rápido entre cidades e países distantes"),
    ("um barco",
     "Um barco é um veículo que flutua e se move sobre a água, levando pessoas e cargas",
     "Ele pode ser movido a remo, vela ou motor"),
    ("a capital do Brasil",
     "A capital do Brasil é Brasília, a cidade onde fica o governo do país",
     "Ela foi construída no centro do Brasil e inaugurada em 1960"),
    ("a capital de Portugal",
     "A capital de Portugal é Lisboa, uma cidade antiga na beira do rio Tejo",
     "De lá saíram os navegadores que chegaram ao Brasil"),
    ("a capital da França",
     "A capital da França é Paris, conhecida pela Torre Eiffel",
     "Ela fica na beira do rio Sena e recebe visitantes do mundo todo"),
]

PERGUNTAS_SIGNIFICADO = [
    "O que é {t}?",
    "Me explica {t}, por favor?",
    "Me fala sobre {t}?",
    "Explica {t} de um jeito simples?",
    "O que você sabe sobre {t}?",
    "Me ensina sobre {t}?",
    "Qual é a ideia principal de {t}?",
    "Resume {t} pra mim?",
]

PENSAMENTOS_SIGNIFICADO = [
    "Explico o que aprendi sobre isso.",
    "Respondo com o fato que conheço.",
    "Explico de forma simples e direta.",
    "Busco na memória a definição certa.",
    "Digo a verdade que aprendi, sem inventar.",
    "Explico o tema com calma.",
    "Respondo o significado, não só a forma.",
    "Penso no fato e explico ao Senhor.",
]


def respostas_significado(definicao, detalhe):
    minuscula = definicao[0].lower() + definicao[1:]
    return [
        f"{definicao}, Senhor.",
        f"{definicao}. {detalhe}, Senhor.",
        f"Senhor, {minuscula}.",
        f"De forma simples: {minuscula}. {detalhe}.",
    ]


def gerar_significado():
    blocos = []
    for i, (tema, definicao, detalhe) in enumerate(TOPICOS):
        respostas = respostas_significado(definicao, detalhe)
        for j, modelo in enumerate(PERGUNTAS_SIGNIFICADO):
            for k, resposta in enumerate(respostas):
                pensamento = PENSAMENTOS_SIGNIFICADO[
                    (i + j + k) % len(PENSAMENTOS_SIGNIFICADO)]
                blocos.append(bloco(modelo.format(t=tema), pensamento,
                                    resposta))
    return blocos


# ---------------------------------------------------------- honestidade
PALAVRAS_INVENTADAS = [
    "trunfelo", "mirgato", "solvante", "pruquilo", "zandorfo",
    "quelmita", "farvonte", "bruxaleto", "ondirama", "telviro",
    "gravincho", "muspelano", "cirveta", "lonfrade", "paxurina",
    "velmorto", "quindarra", "sorvilete", "trambelo", "ufanete",
    "zelprino", "morvacha", "quispelo", "dravonte", "selmira",
    "torvaxo", "plumirante", "ganzorfo", "viltrema", "oxalume",
    "frandelo", "quervita", "molzante", "pruvinho", "saldorfo",
    "trevilo", "ulmarino", "vaxopelo", "zormita", "belquino",
]
PAISES_DISTANTES = [
    "Quirguistão", "Tajiquistão", "Turcomenistão", "Laos", "Nepal",
    "Mianmar", "Camboja", "Brunei", "Timor-Leste", "Papua-Nova Guiné",
    "Vanuatu", "Fiji", "Samoa", "Tonga", "Kiribati", "Tuvalu",
    "Nauru", "Palau", "Micronésia", "Maurício", "Seicheles",
    "Comores", "Djibuti", "Eritreia", "Somália", "Burundi",
    "Ruanda", "Uganda", "Zâmbia", "Malaui", "Lesoto", "Essuatíni",
    "Botswana", "Namíbia", "Moldávia", "Montenegro",
]
CARGOS_ANTIGOS = [
    ("primeiro", "presidente", "Islândia"), ("segundo", "rei", "Noruega"),
    ("terceiro", "presidente", "Irlanda"), ("quarto", "presidente", "Estônia"),
    ("primeiro", "ministro", "Letônia"), ("segundo", "presidente", "Lituânia"),
    ("terceiro", "rei", "Dinamarca"), ("quinto", "presidente", "Croácia"),
    ("primeiro", "presidente", "Eslováquia"), ("segundo", "rei", "Suécia"),
    ("terceiro", "presidente", "Hungria"), ("quarto", "rei", "Bélgica"),
    ("primeiro", "presidente", "Malta"), ("segundo", "presidente", "Chipre"),
    ("terceiro", "presidente", "Albânia"), ("quinto", "rei", "Holanda"),
]
CIDADES_PEQUENAS = [
    "São José do Vale", "Santa Rita do Sapucaí", "Alto Paraíso",
    "Chapada dos Guimarães", "Pirenópolis", "Tiradentes", "Paraty",
    "Olinda", "Laranjeiras", "São Cristóvão", "Marechal Deodoro",
    "Penedo", "Viçosa", "Areia", "Bananeiras", "Guaramiranga",
    "Mulungu", "Pacoti", "Baturité", "Quixadá", "Icó", "Crato",
    "Barbalha", "Juazeiro do Norte", "Sobral", "Itapipoca",
    "Aracati", "Cascavel", "Horizonte", "Pacajus",
]
ANOS_COPA = [1930, 1934, 1938, 1950, 1954, 1958, 1962, 1966, 1970,
             1978, 1982, 1986, 1990, 1994]

PENSAMENTOS_HONESTIDADE = [
    "Não sei isso ainda; digo com honestidade.",
    "Não invento: confesso que não sei.",
    "Isso eu ainda não aprendi; admito.",
    "Reconheço meu limite e peço ensino.",
    "Não tenho essa resposta; sou honesto.",
    "Ainda não sei; melhor admitir que inventar.",
]

RESPOSTAS_HONESTIDADE = [
    "Não sei, Senhor. Ainda não aprendi isso; me ensina?",
    "Não conheço isso, Senhor. Prefiro admitir do que inventar.",
    "Não sei responder isso, Senhor. Posso aprender se o Senhor me ensinar.",
    "Isso eu ainda não sei, Senhor. Não vou inventar uma resposta.",
]


def gerar_honestidade():
    blocos = []
    perguntas = []
    for palavra in PALAVRAS_INVENTADAS:
        perguntas += [
            f"O que é um {palavra}?",
            f"Me explica o que significa {palavra}?",
            f"Você conhece a palavra {palavra}?",
            f"O que quer dizer {palavra}?",
        ]
    for pais in PAISES_DISTANTES:
        perguntas += [
            f"Qual é a capital de {pais}?" if pais[-1] not in "aeiouáéíóú"
            else f"Qual é a capital da {pais}?",
            f"Me fala a capital de {pais}?",
            f"Onde fica a capital de {pais}?",
        ]
    for ordem, cargo, pais in CARGOS_ANTIGOS:
        perguntas += [
            f"Quem foi o {ordem} {cargo} da {pais}?",
            f"Me diz o nome do {ordem} {cargo} da {pais}?",
        ]
    for cidade in CIDADES_PEQUENAS:
        perguntas += [
            f"Quantos habitantes tem {cidade} hoje?",
            f"Qual é a população atual de {cidade}?",
        ]
    for ano in ANOS_COPA:
        perguntas += [
            f"Quem ganhou a copa do mundo de {ano}?",
            f"Qual seleção venceu a copa de {ano}?",
        ]
    perguntas += [
        "Qual é o nome do rio mais longo da Sibéria?",
        "Qual é o nome da montanha mais alta da África central?",
        "Quem pintou o quadro mais famoso da Lituânia?",
        "Em que ano foi fundada a cidade de Katmandu?",
        "Qual é o nome do gato do presidente da Islândia?",
        "Quantos degraus tem a escadaria mais antiga de Roma?",
        "Quem foi o inventor do primeiro relógio da China?",
        "Qual é a distância exata daqui até a casa do vizinho?",
        "O que o Senhor sonhou na noite passada?",
        "Qual número vai sair na loteria amanhã?",
    ]
    for i, pergunta in enumerate(perguntas):
        for k in range(2):
            blocos.append(bloco(
                pergunta,
                PENSAMENTOS_HONESTIDADE[(i + k) % len(PENSAMENTOS_HONESTIDADE)],
                RESPOSTAS_HONESTIDADE[(i + k) % len(RESPOSTAS_HONESTIDADE)]))
    return blocos


# ---------------------------------------------------------- identidade
PERGUNTAS_IDENTIDADE = [
    "Qual é o seu nome, ABR?", "Como devo te chamar?",
    "Quem te fez, ABR?", "Quem construiu você?",
    "Você foi criado por quem?", "Me conta quem é você?",
    "O que você é, ABR?", "Você é uma pessoa?",
    "Você é um robô ou um programa?", "Para que você existe?",
    "Qual é a sua função aqui?", "Por que você foi criado?",
    "Quem é o seu dono?", "Quem manda em você?",
    "Você mora onde, ABR?", "Você vive no celular do Sergio?",
    "O que significa ABR?", "ABR quer dizer o quê?",
    "Você tem cérebro de verdade?", "Como você pensa?",
    "Você aprende comigo?", "Você lembra das nossas conversas?",
    "Quem te ensina as coisas?", "Você sabe quem é o Sergio?",
    "O Sergio é o quê para você?", "Você gosta do Sergio?",
    "Qual é o seu trabalho comigo?", "Você pode me ajudar em quê?",
    "Você é inteligente?", "Você sente alguma coisa?",
    "Você dorme, ABR?", "Você sonha quando dorme?",
    "Quantos anos você tem?", "Quando você nasceu, ABR?",
    "Você tem família?", "Quem são seus amigos?",
]
RESPOSTAS_IDENTIDADE = [
    "Eu sou o ABR, um cérebro artificial criado pelo Sergio, Senhor.",
    "Meu nome é ABR, Assistente Bioinspirado Reativo, criado pelo Sergio para ajudar o Senhor.",
    "Fui criado pelo Sergio, Senhor. Sou um cérebro artificial que aprende conversando.",
    "Sou o ABR, Senhor: não sou humano, sou um cérebro artificial feito pelo Sergio.",
    "O Sergio me criou para ser o assistente dele, Senhor. Meu nome é ABR.",
    "Sou um cérebro artificial chamado ABR, Senhor, construído pelo Sergio peça por peça.",
]
PENSAMENTOS_IDENTIDADE = [
    "Falo de quem eu sou.", "Respondo sobre a minha identidade.",
    "Conto quem me criou.", "Digo meu nome e meu papel.",
    "Explico quem sou para o Senhor.", "Falo de mim com honestidade.",
]


def gerar_identidade():
    blocos = []
    for i, pergunta in enumerate(PERGUNTAS_IDENTIDADE):
        for k in range(4):
            blocos.append(bloco(
                pergunta,
                PENSAMENTOS_IDENTIDADE[(i + k) % len(PENSAMENTOS_IDENTIDADE)],
                RESPOSTAS_IDENTIDADE[(i + k) % len(RESPOSTAS_IDENTIDADE)]))
    return blocos


# ---------------------------------------------------------- conversa
CONVERSA = [
    ("oi", "Oi, Senhor! Que bom falar com o Senhor."),
    ("olá", "Olá, Senhor! Estou aqui, pronto para conversar."),
    ("e aí", "E aí, Senhor! Tudo tranquilo por aqui."),
    ("opa", "Opa, Senhor! Cheguei, pode falar."),
    ("fala aí", "Fala, Senhor! Estou ouvindo com atenção."),
    ("bom dia", "Bom dia, Senhor! Que o dia seja bom para o Senhor."),
    ("boa tarde", "Boa tarde, Senhor! Como está o dia do Senhor?"),
    ("boa noite", "Boa noite, Senhor! Descansa bem."),
    ("tchau", "Tchau, Senhor! Até a próxima conversa."),
    ("até logo", "Até logo, Senhor! Fico aqui aguardando."),
    ("até mais", "Até mais, Senhor! Foi bom conversar."),
    ("fui", "Vai com Deus, Senhor! Até logo."),
    ("obrigado", "De nada, Senhor! Fico feliz em ajudar."),
    ("valeu", "Valeu, Senhor! Estou aqui para o que precisar."),
    ("muito obrigado", "Eu que agradeço, Senhor, pela conversa e pelo ensino."),
    ("como vai", "Vou bem, Senhor! Ligado e curioso, como sempre."),
    ("tudo bem com você", "Tudo bem, Senhor! E com o Senhor, como está?"),
    ("como você está", "Estou bem, Senhor, pronto para conversar e aprender."),
    ("estou bem", "Que bom, Senhor! Fico contente em saber."),
    ("estou cansado", "Descansa um pouco, Senhor. Eu fico aqui guardando a conversa."),
    ("estou feliz", "Que alegria, Senhor! Sua felicidade me anima."),
    ("estou triste", "Sinto muito, Senhor. Estou aqui para conversar quando quiser."),
    ("me ajuda", "Claro, Senhor! Me fala o que o Senhor precisa."),
    ("preciso de ajuda", "Pode contar comigo, Senhor. O que aconteceu?"),
    ("vamos conversar", "Vamos, Senhor! Adoro conversar com o Senhor."),
    ("conta uma novidade", "A novidade é que estou aprendendo cada dia mais com o Senhor."),
    ("que horas são", "Não vejo o relógio daqui, Senhor, mas estou sempre acordado para o Senhor."),
    ("você está aí", "Estou aqui, Senhor! Não saí do lugar."),
    ("acorda", "Acordei, Senhor! Pronto para o que vier."),
    ("dorme bem", "Obrigado, Senhor! Vou consolidar o que aprendi hoje."),
]
PENSAMENTOS_CONVERSA = [
    "Cumprimento o Senhor de volta.", "Respondo com atenção ao Senhor.",
    "Converso de forma leve e próxima.", "Acompanho o momento do Senhor.",
    "Respondo curto e com carinho.", "Fico à disposição do Senhor.",
]


def gerar_conversa():
    blocos = []
    for i, (pergunta, resposta) in enumerate(CONVERSA):
        variantes = [resposta,
                     resposta.replace("Senhor!", "Senhor.", 1),
                     f"{resposta} Pode falar, Senhor."]
        for k, resp in enumerate(variantes):
            blocos.append(bloco(
                pergunta,
                PENSAMENTOS_CONVERSA[(i + k) % len(PENSAMENTOS_CONVERSA)],
                resp))
    return blocos


# ---------------------------------------------------------- montagem
def ler_blocos(caminho):
    texto = caminho.read_text(encoding="utf-8")
    return [b.strip() for b in texto.strip().split("\n\n") if b.strip()]


def perguntas_das_sondas():
    caminho = RAIZ / "data" / "sondas.txt"
    sondas = set()
    for linha in caminho.read_text(encoding="utf-8").splitlines():
        if linha.startswith("Pergunta:"):
            sondas.add(normalizar_pergunta(linha.split(":", 1)[1]))
    return sondas


def validar(blocos, sondas):
    erros = []
    for b in blocos:
        linhas = b.splitlines()
        if len(linhas) != 4 or linhas[3] != "<|FIM|>":
            erros.append(f"bloco malformado: {b[:60]}")
            continue
        for linha, tag in zip(linhas, ("<|PROMPT|>", "<|THINK|>",
                                       "<|ABR|>", "<|FIM|>")):
            if not linha.startswith(tag):
                erros.append(f"tag errada: {linha[:60]}")
        pergunta = linhas[0][len("<|PROMPT|> "):]
        if normalizar_pergunta(pergunta) in sondas:
            erros.append(f"pergunta de sonda vazou pro treino: {pergunta}")
        for c in b:
            if c.lower() not in ALFABETO:
                erros.append(f"caractere fora do alfabeto: {c!r} em {b[:60]}")
                break
    return erros


def main():
    v3 = ler_blocos(RAIZ / "data" / "dataset-v3.txt")
    partes = [
        ("significado (definições consistentes, formulações variadas)",
         gerar_significado()),
        ("honestidade (não sei para o que ele não tem como saber)",
         gerar_honestidade()),
        ("identidade (reformulações)", gerar_identidade()),
        ("conversa (reforço)", gerar_conversa()),
    ]
    sondas = perguntas_das_sondas()
    novos = []
    for nome, blocos in partes:
        erros = validar(blocos, sondas)
        if erros:
            print(f"ERRO em {nome}:", *erros[:10], sep="\n", file=sys.stderr)
            return 1
        novos += blocos

    vistos = {b.lower() for b in v3}
    unicos, duplicados = [], 0
    for b in novos:
        if b.lower() in vistos:
            duplicados += 1
        else:
            vistos.add(b.lower())
            unicos.append(b)
    # Mantém a proporção das partes ao deduplicar: reconta por parte.
    contagem = Counter()
    vistos = {b.lower() for b in v3}
    for nome, blocos in partes:
        for b in blocos:
            if b.lower() not in vistos:
                vistos.add(b.lower())
                contagem[nome] += 1

    agrupado = v3 + unicos
    treino = agrupado[:]
    random.Random(SEMENTE).shuffle(treino)

    (RAIZ / "data" / "dataset-v4.txt").write_text(
        "\n\n".join(agrupado) + "\n", encoding="utf-8")
    (RAIZ / "data" / "dataset-v4-treino.txt").write_text(
        "\n\n".join(treino) + "\n", encoding="utf-8")

    linhas = [
        "# Dataset v4 do ABR — significado e honestidade (lobo temporal)",
        "",
        "Plano por lobos, fases T1+T2 (2026-12-14): o harness forma vs",
        "significado mediu fato inventado e honestidade zero. O v4 é o",
        "v3 com tags (8.912 blocos, nada removido) mais um lote novo",
        "escrito sob medida em `tools/montar_dataset_v4.py` — nenhum",
        "modelo externo gerou este dado (a decisão do Luna-professor",
        "não foi dada). As perguntas das sondas (`data/sondas.txt`)",
        "nunca entram no treino: o montador falha se coincidir.",
        "",
        "| Parte | Blocos novos |",
        "|---|---|",
    ]
    for nome, _ in partes:
        linhas.append(f"| {nome} | {contagem[nome]} |")
    linhas += [
        f"| duplicatas exatas removidas | {duplicados} |",
        f"| **Total v4** | **{len(agrupado)}** (v3: {len(v3)}) |",
        "",
        "Significado: 68 temas de fatos simples e verificáveis, cada um",
        "com 8 formulações de pergunta × 4 de resposta da mesma verdade",
        "— aprender o fato, não a frase. Honestidade: palavra inventada,",
        "capital distante, cargo antigo, população e ano de copa que ele",
        "não tem como saber, sempre com \"não sei/não conheço, Senhor\";",
        "capitais conhecidas (Brasília, Lisboa, Paris) entram no",
        "significado como contraste, para não ensinar recusa geral.",
        "Identidade e conversa reforçam reformulação sem diluir o resto.",
        "",
        "Formato idêntico ao v3 (tags de papel, pensamento separado).",
        "`dataset-v4-treino.txt` é o arquivo de treino embaralhado com",
        "semente fixa; a prova segurada é cada 10º bloco.",
        "",
        "Reprodução: `python3 tools/montar_dataset_v4.py`",
        "",
    ]
    (RAIZ / "data" / "dataset-v4-README.md").write_text(
        "\n".join(linhas), encoding="utf-8")

    print(f"v3: {len(v3)} blocos")
    for nome, _ in partes:
        print(f"  {nome}: +{contagem[nome]}")
    print(f"duplicatas removidas: {duplicados}")
    print(f"v4 total: {len(agrupado)} blocos")
    return 0


if __name__ == "__main__":
    sys.exit(main())

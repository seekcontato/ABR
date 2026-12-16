#!/usr/bin/env python3
# ABR — Assistente Bioinspirado Reativo
# tools/treinar_imaginacao.py — treino do modelo de imaginação
# (quatro modelos pequenos, frente imaginação+sonho, 2026-12-16).
#
# O que faz, sem modelo externo nenhum:
#   1. Gera cenas próprias por código (formas/cores/posições com
#      verdade conhecida) em grade 24x24 com paleta própria de
#      16 cores. Cada cena é um par texto->grade, ex.:
#      "gato janela noite" -> grade desenhada pelas regras abaixo.
#      As regras de desenho vivem SÓ aqui (gerador de dados); o
#      modelo em C (cognition/modelo_imaginacao.c) não desenha por
#      regra — ele gera célula a célula, autoregressivamente,
#      condicionado nos conceitos e nas células anteriores.
#   2. Exporta as cenas e chama o treinador próprio em C
#      (tools/treinar_imaginacao.c, Adam em lote, rede
#      132->128->128->16 tanh), que treina do zero e grava o
#      checkpoint. Nenhum dado de imagem externa.
#   3. Mede: perda/acurácia teacher-forced em cenas de teste
#      (semente diferente, nunca treinadas) e reconhecimento das
#      grades GERADAS (greedy) por métrica própria de cor/forma
#      (fração da cor esperada, dominante, metade da grade).
#   4. Grava imaginacao.bin no formato que o C lê (magic, versão,
#      dimensões, pesos float32, checksum FNV-1a 64).
#
# Uso:
#   python3 tools/treinar_imaginacao.py [--saida imaginacao.bin]
#       [--cenas 4200] [--epocas 18] [--seed 20261216]
#
# Limite honesto: cena sintética limpa não é foto; reconhecer a
# própria grade por cor/forma não é reconhecer objeto no mundo.
import argparse
import json
import math
import struct
import sys
import time

import numpy as np

GRADE = 24
PALETA_N = 16
# Paleta própria (índice: nome, RGB). O C usa a MESMA tabela.
PALETA = [
    ("preto",       (10, 10, 18)),
    ("azul-noite",  (20, 30, 90)),
    ("azul",        (40, 90, 200)),
    ("ciano",       (80, 200, 220)),
    ("verde-escuro", (20, 90, 40)),
    ("verde",       (60, 180, 80)),
    ("amarelo",     (240, 210, 60)),
    ("laranja",     (240, 140, 40)),
    ("vermelho",    (220, 50, 50)),
    ("rosa",        (240, 150, 180)),
    ("roxo",        (130, 70, 180)),
    ("marrom",      (120, 75, 45)),
    ("cinza",       (140, 140, 150)),
    ("branco",      (245, 245, 240)),
    ("areia",       (230, 190, 140)),
    ("azul-claro",  (150, 210, 240)),
]
(PRETO, AZUL_NOITE, AZUL, CIANO, VERDE_ESC, VERDE, AMARELO, LARANJA,
 VERMELHO, ROSA, ROXO, MARROM, CINZA, BRANCO, AREIA, AZUL_CLARO) = range(16)

CONCEITOS = ["gato", "janela", "noite", "dia", "sol", "lua", "estrela",
             "casa", "arvore", "mar", "flor", "coracao", "montanha",
             "chuva", "fogo", "peixe"]
CID = {c: i for i, c in enumerate(CONCEITOS)}

OCULTO = 128
OCULTO2 = 128
# entrada one-hot: conceitos(16) + posx(24) + posy(24) +
# 4 cores anteriores x 17 (16 cores + "fora da grade") = 132.
# One-hot (sem embedding) deixa o sonho interpolar a condicao
# entre fragmentos como vetor de pesos, e o C fica simples.
ENTRADA = 16 + GRADE + GRADE + 4 * (PALETA_N + 1)

# ------------------------------------------------------------------
# Gerador de cenas próprias (verdade conhecida)
# ------------------------------------------------------------------

def _grade_base(rng, conceitos):
    g = np.empty((GRADE, GRADE), dtype=np.uint8)
    noite = "noite" in conceitos
    mar = "mar" in conceitos
    if noite:
        g[:] = AZUL_NOITE
        g[19:, :] = PRETO
    elif mar:
        g[:] = AZUL_CLARO
        g[13:, :] = AZUL
        # ondas: fileiras alternadas de ciano
        for y in range(14, GRADE, 3):
            off = int(rng.integers(0, 4))
            for x in range(GRADE):
                if (x + off) % 4 in (0, 1):
                    g[y, x] = CIANO
    else:
        g[:] = AZUL_CLARO
        g[18:, :] = VERDE
        g[18, :] = VERDE_ESC
    return g


_YY, _XX = np.mgrid[0:GRADE, 0:GRADE]


def _circulo(g, cx, cy, r, cor):
    g[(_XX - cx) ** 2 + (_YY - cy) ** 2 <= r * r + 0.5] = cor


def _elipse(g, cx, cy, rx, ry, cor):
    g[((_XX - cx) / rx) ** 2 + ((_YY - cy) / ry) ** 2 <= 1.0] = cor


def _retangulo(g, x0, y0, x1, y1, cor):
    x0, x1 = max(0, x0), min(GRADE - 1, x1)
    y0, y1 = max(0, y0), min(GRADE - 1, y1)
    if x1 >= x0 and y1 >= y0:
        g[y0:y1 + 1, x0:x1 + 1] = cor


def _triangulo(g, cx, topo, base, meia_base, cor):
    for y in range(max(0, topo), min(GRADE, base + 1)):
        t = (y - topo) / max(1, base - topo)
        meia = int(round(meia_base * t))
        _retangulo(g, cx - meia, y, cx + meia, y, cor)


def desenhar(rng, conceitos):
    """Desenha a cena dos conceitos (ordem fixa de camadas)."""
    cs = set(conceitos)
    jx = int(rng.integers(-1, 2))
    jy = int(rng.integers(-1, 2))
    g = _grade_base(rng, cs)

    if "montanha" in cs:
        _triangulo(g, 6 + jx, 7, 18, 7, CINZA)
        _triangulo(g, 17 - jx, 5, 18, 8, CINZA)
        _triangulo(g, 17 - jx, 5, 8, 2, BRANCO)
        _triangulo(g, 6 + jx, 7, 10, 2, BRANCO)
    if "casa" in cs:
        _retangulo(g, 7 + jx, 12, 16 + jx, 19, AREIA)
        _triangulo(g, 11 + jx, 6, 12, 6, VERMELHO)
        _retangulo(g, 10 + jx, 15, 12 + jx, 19, MARROM)      # porta
        _retangulo(g, 14 + jx, 13, 15 + jx, 14, CIANO)       # janela
        _retangulo(g, 8 + jx, 13, 9 + jx, 14, CIANO)
    if "arvore" in cs:
        cx = 5 + jx if "casa" in cs else 12 + jx
        _retangulo(g, cx - 1, 13, cx + 1, 19, MARROM)
        _circulo(g, cx, 8 + jy, 5, VERDE_ESC)
        _circulo(g, cx - 3, 11, 3, VERDE)
        _circulo(g, cx + 3, 11, 3, VERDE)
        _circulo(g, cx, 7 + jy, 3, VERDE)
    if "janela" in cs:
        vidro = AZUL_NOITE if "noite" in cs else AZUL_CLARO
        _retangulo(g, 5, 3, 18, 18, MARROM)
        _retangulo(g, 6, 4, 17, 17, vidro)
        _retangulo(g, 11, 4, 12, 17, MARROM)   # travessa vertical
        _retangulo(g, 6, 10, 17, 11, MARROM)   # travessa horizontal
        if "noite" in cs:
            for (sx, sy) in [(8, 6), (15, 5), (9, 14), (16, 13)]:
                g[sy, sx] = AMARELO
    if "sol" in cs:
        _circulo(g, 18 + jx, 5 + jy, 4, LARANJA)
        _circulo(g, 18 + jx, 5 + jy, 3, AMARELO)
    if "lua" in cs:
        _circulo(g, 6 + jx, 5 + jy, 4, AMARELO)
        fundo = AZUL_NOITE if "noite" in cs else AZUL_CLARO
        _circulo(g, 8 + jx, 4 + jy, 4, fundo)
    if "estrela" in cs:
        base = [(4, 4), (10, 3), (16, 6), (20, 3), (7, 9), (14, 10),
                (20, 11), (3, 13)]
        for (sx, sy) in base:
            sx = min(GRADE - 2, max(1, sx + jx))
            sy = min(GRADE - 2, max(1, sy + jy))
            for dx, dy in [(0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)]:
                g[sy + dy, sx + dx] = AMARELO
            g[sy, sx] = BRANCO
    if "chuva" in cs:
        _circulo(g, 8 + jx, 4, 4, CINZA)
        _circulo(g, 13 + jx, 3, 5, CINZA)
        _circulo(g, 17 + jx, 4, 4, CINZA)
        _retangulo(g, 5 + jx, 4, 20 + jx, 6, CINZA)
        for i in range(14):
            x = int(rng.integers(2, 22))
            y = int(rng.integers(8, 17))
            g[y, x] = CIANO
            if y + 1 < GRADE and x > 0:
                g[y + 1, x - 1] = CIANO
    if "flor" in cs:
        cx, cy = 12 + jx, 9 + jy
        _retangulo(g, cx, cy + 3, cx, 20, VERDE_ESC)
        _circulo(g, cx - 2, 16, 2, VERDE)
        for dx, dy in [(0, -4), (0, 4), (-4, 0), (4, 0),
                       (-3, -3), (3, -3), (-3, 3), (3, 3)]:
            _circulo(g, cx + dx, cy + dy, 2, ROSA)
        _circulo(g, cx, cy, 2, AMARELO)
    if "coracao" in cs:
        cx, cy = 12 + jx, 11 + jy
        mascara = [
            ".XX...XX.",
            "XXXX.XXXX",
            "XXXXXXXXX",
            "XXXXXXXXX",
            ".XXXXXXX.",
            "..XXXXX..",
            "...XXX...",
            "....X....",
        ]
        for dy, linha in enumerate(mascara):
            for dx, ch in enumerate(linha):
                if ch == 'X':
                    # escala 2x na horizontal, 1x vertical (largo)
                    for s in (0, 1):
                        x, y = cx - 9 + dx * 2 + s, cy - 4 + dy
                        if 0 <= x < GRADE and 0 <= y < GRADE:
                            g[y, x] = VERMELHO
    if "fogo" in cs:
        cx = 12 + jx
        _retangulo(g, cx - 5, 20, cx + 5, 21, MARROM)
        for (larg, y0, y1, cor) in [(5, 15, 20, VERMELHO),
                                    (4, 12, 19, LARANJA),
                                    (2, 10, 18, AMARELO)]:
            for y in range(y0, y1 + 1):
                t = (y - y0) / max(1, y1 - y0)
                meia = max(0, int(round(larg * t)))
                _retangulo(g, cx - meia, y, cx + meia, y, cor)
    if "peixe" in cs:
        cx, cy = 11 + jx, 17 + jy
        _elipse(g, cx, cy, 5.0, 2.5, LARANJA)
        _triangulo(g, cx - 7, cy - 3, cy + 3, 0, LARANJA)
        for dy in range(-3, 4):
            _retangulo(g, cx - 7 - (3 - abs(dy)), cy + dy,
                       cx - 6, cy + dy, LARANJA)
        g[cy - 1, cx + 3] = PRETO
    if "gato" in cs:
        # sentado, de frente; na janela ele fica no peitoril
        cx = 12 + jx
        base = 17 if "janela" in cs else 20
        corpo = PRETO if "janela" in cs and "noite" in cs else LARANJA
        _elipse(g, cx, base - 3, 4.5, 3.5, corpo)
        _circulo(g, cx, base - 8, 3, corpo)                    # cabeça
        _triangulo(g, cx - 3, base - 12, base - 9, 1, corpo)   # orelha
        _triangulo(g, cx + 3, base - 12, base - 9, 1, corpo)   # orelha
        for i in range(6):                                     # rabo
            x, y = cx + 5 + (i // 3), base - i
            if 0 <= x < GRADE and 0 <= y < GRADE:
                g[y, x] = corpo
        olho = VERDE if corpo == PRETO else PRETO
        g[base - 8, cx - 1] = olho
        g[base - 8, cx + 1] = olho
    return g


ELEMENTOS = ["gato", "janela", "sol", "lua", "estrela", "casa",
             "arvore", "flor", "coracao", "montanha", "chuva",
             "fogo", "peixe"]
# combinações que fazem sentido juntas (gramática das cenas)
COMPATIVEIS = {
    "sol": {"dia", "arvore", "casa", "montanha", "mar", "flor", "gato"},
    "lua": {"noite", "estrela", "gato", "janela", "casa"},
    "estrela": {"noite", "lua", "gato", "janela"},
    "gato": {"janela", "noite", "dia", "casa", "arvore", "lua"},
    "janela": {"gato", "noite", "dia", "lua", "estrela"},
    "casa": {"arvore", "sol", "dia", "montanha", "gato", "noite"},
    "arvore": {"casa", "sol", "dia", "gato", "montanha"},
    "mar": {"peixe", "sol", "dia", "lua", "noite"},
    "peixe": {"mar", "dia"},
    "flor": {"dia", "sol", "arvore"},
    "coracao": {"noite", "dia", "flor"},
    "montanha": {"sol", "dia", "casa", "arvore", "noite", "lua"},
    "chuva": {"dia", "casa", "arvore", "montanha"},
    "fogo": {"noite", "dia", "montanha"},
    "noite": {"lua", "estrela", "gato", "janela", "casa", "fogo",
              "coracao", "mar", "montanha"},
    "dia": {"sol", "casa", "arvore", "flor", "gato", "mar", "peixe",
            "montanha", "chuva", "janela", "coracao", "fogo"},
}


def sortear_conceitos(rng):
    r = rng.random()
    if r < 0.30:
        n = 1
    elif r < 0.70:
        n = 2
    elif r < 0.92:
        n = 3
    else:
        n = 4
    todos = CONCEITOS[:]
    primeiro = todos[int(rng.integers(0, len(todos)))]
    escolhidos = [primeiro]
    tentativas = 0
    while len(escolhidos) < n and tentativas < 40:
        tentativas += 1
        cand = todos[int(rng.integers(0, len(todos)))]
        if cand in escolhidos:
            continue
        if cand in ("noite", "dia") and any(
                c in ("noite", "dia") for c in escolhidos):
            continue
        if cand == "mar" and "janela" in escolhidos:
            continue
        if all(cand in COMPATIVEIS.get(c, set()) or
               c in COMPATIVEIS.get(cand, set()) for c in escolhidos):
            escolhidos.append(cand)
    return escolhidos


def gerar_dataset(n_cenas, seed):
    rng = np.random.default_rng(seed)
    grades = np.empty((n_cenas, GRADE, GRADE), dtype=np.uint8)
    conds = []
    for i in range(n_cenas):
        cs = sortear_conceitos(rng)
        conds.append([CID[c] for c in cs])
        grades[i] = desenhar(rng, cs)
    return grades, conds


# ------------------------------------------------------------------
# Dataset -> treinador em C -> medição do checkpoint
# ------------------------------------------------------------------

def exportar_dataset(caminho, grades, conds):
    with open(caminho, "wb") as f:
        f.write(struct.pack("<8sII", b"ABRIMAGD", len(conds), GRADE))
        for grade, ids in zip(grades, conds):
            pad = list(ids) + [255] * (4 - len(ids))
            f.write(struct.pack("<B4B", len(ids), *pad[:4]))
            f.write(grade.astype(np.uint8).tobytes())


def carregar_pesos(caminho):
    with open(caminho, "rb") as f:
        dados = f.read()
    assert dados[:8] == b"ABRIMAG1", "checkpoint invalido"
    _v, _g, _p, _c, n_pesos, cenas, perda, acerto = struct.unpack(
        "<IIIIIIff", dados[8:40])
    pesos = np.frombuffer(dados[40:40 + 4 * n_pesos],
                          dtype=np.float32).astype(np.float64)
    tamanhos = [ENTRADA * OCULTO, OCULTO, OCULTO * OCULTO2, OCULTO2,
                OCULTO2 * PALETA_N, PALETA_N]
    formas = [(ENTRADA, OCULTO), (OCULTO,), (OCULTO, OCULTO2),
              (OCULTO2,), (OCULTO2, PALETA_N), (PALETA_N,)]
    partes, ini = {}, 0
    for nome, tam, forma in zip(["W1", "b1", "W2", "b2", "W3", "b3"],
                                tamanhos, formas):
        partes[nome] = pesos[ini:ini + tam].reshape(forma)
        ini += tam
    return partes, cenas, perda, acerto


def gerar(p, conceitos):
    """Geração autoregressiva greedy, célula a célula (como o C)."""
    ids = [CID[c] for c in conceitos]
    g = np.zeros((GRADE, GRADE), dtype=np.uint8)
    for y in range(GRADE):
        for x in range(GRADE):
            prev = [PALETA_N] * 4
            if x > 0:
                prev[0] = int(g[y, x - 1])
            if y > 0:
                prev[1] = int(g[y - 1, x])
            if x > 0 and y > 0:
                prev[2] = int(g[y - 1, x - 1])
            if x < GRADE - 1 and y > 0:
                prev[3] = int(g[y - 1, x + 1])
            entrada = np.zeros(ENTRADA)
            for i in ids:
                entrada[i] = 1.0 / math.sqrt(len(ids))
            entrada[16 + x] = 1.0
            entrada[16 + GRADE + y] = 1.0
            base = 16 + 2 * GRADE
            for j, t in enumerate(prev):
                entrada[base + j * (PALETA_N + 1) + t] = 1.0
            h1 = np.tanh(entrada @ p["W1"] + p["b1"])
            h2 = np.tanh(h1 @ p["W2"] + p["b2"])
            logits = h2 @ p["W3"] + p["b3"]
            g[y, x] = int(np.argmax(logits))
    return g


# sondas de reconhecimento: conceito -> (cores esperadas, fração mínima)
SONDAS = [
    (["gato", "janela", "noite"], [PRETO, MARROM, AZUL_NOITE], 0.45),
    (["sol", "dia"], [AMARELO, LARANJA], 0.03),
    (["lua", "noite", "estrela"], [AZUL_NOITE, AMARELO], 0.40),
    (["casa", "arvore", "dia"], [VERMELHO, AREIA, VERDE, VERDE_ESC], 0.15),
    (["mar", "peixe"], [AZUL, CIANO, LARANJA], 0.25),
    (["flor", "dia"], [ROSA, AMARELO], 0.04),
    (["coracao", "noite"], [VERMELHO], 0.05),
    (["montanha", "sol"], [CINZA, BRANCO], 0.12),
    (["chuva", "dia"], [CINZA, CIANO], 0.08),
    (["fogo", "noite"], [VERMELHO, LARANJA, AMARELO], 0.04),
    (["arvore", "dia"], [VERDE, VERDE_ESC, MARROM], 0.15),
    (["gato", "dia"], [LARANJA], 0.04),
]


def reconhecer(p):
    resultados = []
    for conceitos, cores, minimo in SONDAS:
        g = gerar(p, conceitos)
        fracao = float(np.isin(g, cores).mean())
        contagem = np.bincount(g.ravel(), minlength=PALETA_N)
        dominante = PALETA[int(np.argmax(contagem))][0]
        ok = fracao >= minimo
        resultados.append({
            "conceitos": " ".join(conceitos),
            "cores_esperadas": [PALETA[c][0] for c in cores],
            "fracao": round(fracao, 4), "minimo": minimo,
            "dominante": dominante, "ok": bool(ok),
        })
        print(f"sonda {' '.join(conceitos):22s} fracao-esperada "
              f"{fracao * 100:5.1f}% (min {minimo * 100:.0f}%) "
              f"dominante {dominante:12s} {'OK' if ok else 'FALHOU'}")
    return resultados


def main():
    import os
    import re
    import subprocess
    import tempfile
    ap = argparse.ArgumentParser()
    ap.add_argument("--saida", default="imaginacao.bin")
    ap.add_argument("--cenas", type=int, default=4200)
    ap.add_argument("--cenas-teste", type=int, default=600)
    ap.add_argument("--epocas", type=int, default=18)
    ap.add_argument("--seed", type=int, default=20261216)
    args = ap.parse_args()

    t0 = time.time()
    raiz = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    print(f"gerando {args.cenas} cenas de treino + "
          f"{args.cenas_teste} de teste (sementes distintas)...")
    grades, conds = gerar_dataset(args.cenas, args.seed)
    grades_t, conds_t = gerar_dataset(args.cenas_teste, args.seed + 777)
    with tempfile.TemporaryDirectory() as tmp:
        treino_bin = os.path.join(tmp, "treino.bin")
        teste_bin = os.path.join(tmp, "teste.bin")
        exportar_dataset(treino_bin, grades, conds)
        exportar_dataset(teste_bin, grades_t, conds_t)
        treinador = os.path.join(tmp, "treinar_imaginacao")
        print("compilando o treinador em C (tools/treinar_imaginacao.c)...")
        subprocess.run(
            ["cc", "-std=c11", "-Wall", "-Wextra", "-O3",
             "-ffast-math", "-I", raiz,
             "-o", treinador,
             os.path.join(raiz, "tools", "treinar_imaginacao.c"),
             os.path.join(raiz, "cognition", "modelo_imaginacao.c"),
             "-lm"], check=True)
        print("treinando de verdade (Adam em lote, do zero)...")
        proc = subprocess.run(
            [treinador, treino_bin, teste_bin, args.saida,
             str(args.epocas), str(args.seed)],
            check=True, capture_output=True, text=True)
        print(proc.stdout, end="")
        saida_treino = proc.stdout
    p, cenas, perda_t, acerto_t = carregar_pesos(args.saida)
    print("reconhecimento das grades geradas (greedy):")
    sondas = reconhecer(p)
    n_ok = sum(1 for s in sondas if s["ok"])
    print(f"sondas de reconhecimento: {n_ok}/{len(sondas)}")
    tamanho = os.path.getsize(args.saida)
    print(f"checkpoint {args.saida}: {tamanho} bytes, "
          f"tempo total {time.time() - t0:.0f}s")
    relatorio = {
        "cenas_treino": args.cenas, "cenas_teste": args.cenas_teste,
        "epocas": args.epocas, "seed": args.seed,
        "perda_teste_depois": perda_t, "acerto_teste_depois": acerto_t,
        "saida_treinador_c": saida_treino,
        "sondas": sondas, "sondas_ok": n_ok, "bytes": tamanho,
        "tempo_s": round(time.time() - t0, 1),
    }
    with open(args.saida + ".treino.json", "w", encoding="utf-8") as f:
        json.dump(relatorio, f, ensure_ascii=False, indent=1)
    print(f"relatorio de treino: {args.saida}.treino.json")
    return 0 if n_ok >= len(sondas) - 2 else 1


if __name__ == "__main__":
    sys.exit(main())

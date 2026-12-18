#!/usr/bin/env python3
"""Gera cognition/lexico_conhecido.h: palavras conhecidas do ABR
(freq >= 2 e 3+ letras no corpus de treino data/dataset-v10-treino.txt).
Usado SO pelo gate anti-sopa (conversa.c) para detectar palavra
inventada na geracao -- nunca como texto de resposta.
Uso: python3 tools/gerar_lexico.py [corpus] [saida]"""
import collections, re, sys
corpus = sys.argv[1] if len(sys.argv) > 1 else 'data/dataset-v10-treino.txt'
saida = sys.argv[2] if len(sys.argv) > 2 else 'cognition/lexico_conhecido.h'
txt = open(corpus, encoding='utf-8', errors='ignore').read().lower()
c = collections.Counter(re.findall(r'[a-zà-ÿ]+', txt))
palavras = sorted(w for w, k in c.items() if k >= 2 and len(w) >= 3)
blob = ' ' + ' '.join(palavras) + ' '
linhas = [blob[i:i+100] for i in range(0, len(blob), 100)]
with open(saida, 'w', encoding='utf-8') as f:
    f.write('/* Gerado por tools/gerar_lexico.py a partir de\n')
    f.write(' * data/dataset-v10-treino.txt (freq >= 2, 3+ letras):\n')
    f.write(' * %d palavras conhecidas. So o gate anti-sopa usa\n' % len(palavras))
    f.write(' * (detectar palavra inventada); nao e texto de resposta. */\n')
    f.write('#ifndef ABR_LEXICO_CONHECIDO_H\n#define ABR_LEXICO_CONHECIDO_H\n\n')
    f.write('static const char ABR_LEXICO_CONHECIDO[] =\n')
    for l in linhas:
        f.write('    "%s"\n' % l)
    f.write('    ;\n\n#endif /* ABR_LEXICO_CONHECIDO_H */\n')
print(len(palavras), 'palavras ->', saida)

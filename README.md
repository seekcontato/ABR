# ABR novo

Cérebro de verdade, refeito do zero: uma única rede de neurônios que
disparam. Aprender, lembrar e gerar acontece nas sinapses — sem tabela,
sem órgãos simulados por fórmula, sem respostas prontas.
Desenho completo em [ABR-NOVO.md](ABR-NOVO.md).

## Compilar e testar

```bash
make
make test
```

## Usar

```bash
./abr-novo conversar            # conversa (raciocínio sempre visível)
./abr-novo treinar dados/exemplos_conversa_v3.txt 15
./abr-novo treinar dados/exemplos_foco_v3.txt 10
./abr-novo gerar "oi, senhor" 40
./abr-novo info
./abr-novo dormir               # replay dos episódios + poda
```

O cérebro inteiro mora em `cerebro.bin` (neurônios, sinapses, episódios).
Sem o arquivo, ele semeia 2.000 neurônios e aprende do zero conversando:
se não sabe, diz que não sabe e pede ensino — a explicação vira padrão
nos neurônios.

Comida em `dados/`: exemplos de conversa e foco (pares fala/resposta,
uma linha cada) e `dialogos_v4.txt` do projeto antigo.

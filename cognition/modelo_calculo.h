/* ABR — Artificial Brain Runtime
 * cognition/modelo_calculo.h — Modelo de cálculo (quatro modelos
 * pequenos, fase 1: cálculo primeiro).
 *
 * Função única: receber qualquer conta que apareça — na fala ou
 * DENTRO da resposta gerada pela linguagem — e devolver resultado
 * e veredito pro gate (confere / corrige / não sei). É o modelo
 * que o Sergio descreveu: "receber cálculos da resposta".
 *
 * Duas camadas honestas (desenho em abr-modelos-pequenos.md §3):
 *  1. REDE NEURAL pequena própria, treinável, que calcula dígito
 *     a dígito da unidade pra cima, com o vai-um (carry/borrow)
 *     explícito como estado entre um dígito e o próximo. Cada
 *     passo é uma decisão da rede: entra (operação, dígito x,
 *     dígito y, vai-um que entra) e sai (dígito do resultado,
 *     vai-um que sai). Multiplicação de vários dígitos vira
 *     produtos parciais (multi-dígito × um dígito) somados pela
 *     própria rede; divisão é divisão longa dígito a dígito com
 *     resto explícito. A rede aprende o PROCEDIMENTO local e
 *     compõe pra qualquer comprimento — não decora expressões.
 *  2. CONFERENTE EXATO por regra (int64 com checagem de overflow):
 *     compara o resultado da rede e o número que a linguagem
 *     escreveu. Divergiu → veredito CORRIGE com o texto corrigido;
 *     nunca deixa número errado sair calado. A rede é o modelo;
 *     a regra é o freio (mesmo padrão do gate de ancoragem).
 *
 * Alcance declarado da rede (fora dele ela admite, não inventa):
 *   + e - : operandos de até 9 dígitos (resultado pode ser
 *           negativo na subtração);
 *   *     : operandos de até 6 dígitos cada (parciais + somas);
 *   /     : divisor de 1 dígito (1..9), dividendo até 9 dígitos,
 *           quociente + resto (divisão não exata declara o resto).
 * Divisor de 2+ dígitos: a rede diz "fora do alcance" e quem
 * responde é só o conferente exato, marcado como tal no veredito.
 * Divisão por zero: impossível, declarado — nunca um número.
 *
 * Checkpoint próprio `calculo.bin`: magic, versão, dimensões,
 * metadados de treino e checksum CRC32 do payload. Ausente =
 * peça desligada e honesta (mc_carregar devolve NULL com erro
 * MC_ERRO_AUSENTE e a conta volta pra rota de regra atual);
 * corrompido = avisa pelo código de erro e desliga, nunca
 * derruba a conversa. Nenhum modelo externo, nenhum dado de fora:
 * o treino é 100% sintético, gerado por código próprio.
 *
 * Integração (gate / conversa): ver assinaturas abaixo e o
 * relatório da frente. Resumo: mc_carregar uma vez na subida;
 * a cada resposta candidata, mc_verificar_resposta() extrai a
 * conta, a rede calcula, o conferente confere e o veredito diz
 * se a resposta sai como está (CONFERE / SEM_CONTA), sai
 * corrigida (CORRIGE, com texto_corrigido pronto) ou se o gate
 * deve admitir incerteza (NAO_SEI).
 */
#ifndef ABR_MODELO_CALCULO_H
#define ABR_MODELO_CALCULO_H

#include <stddef.h>

/* ---------------- operações e vereditos ---------------- */

typedef enum {
    MC_OP_SOMA = 0,
    MC_OP_SUB  = 1,
    MC_OP_MUL  = 2,
    MC_OP_DIV  = 3
} McOperacao;

typedef enum {
    MC_VEREDITO_CONFERE  = 0, /* número da resposta está certo      */
    MC_VEREDITO_CORRIGE  = 1, /* número errado: usar texto_corrigido */
    MC_VEREDITO_NAO_SEI  = 2, /* conta presente mas sem veredito     */
    MC_VEREDITO_SEM_CONTA = 3 /* nada pra conferir na resposta       */
} McVeredito;

typedef enum {
    MC_ERRO_NENHUM    = 0,
    MC_ERRO_AUSENTE   = 1, /* arquivo não existe: peça desligada */
    MC_ERRO_CORROMPIDO = 2, /* magic/versão/tamanho/checksum ruim */
    MC_ERRO_MEMORIA   = 3
} McErro;

/* ---------------- rede neural ---------------- */

typedef struct ModeloCalculo ModeloCalculo; /* opaco */

/* Estatísticas de um treino (preenchidas por mc_treinar). */
typedef struct {
    int    epocas;
    long   exemplos;       /* passos de dígito apresentados      */
    double perda_final;    /* entropia cruzada média, última época */
    double acuracia_passo; /* acerto dígito+vai-um no conjunto
                              completo de passos, ao fim do treino */
} McTreinoStats;

/* Cria rede com pesos aleatórios (semente determinística).
 * Rede recém-criada NÃO sabe calcular: só depois de mc_treinar
 * ou mc_carregar. NULL em falta de memória. */
ModeloCalculo *mc_criar(unsigned semente);
void mc_liberar(ModeloCalculo *mc);

/* Treina a rede nos passos de dígito sintéticos (todas as
 * combinações locais possíveis de +, -, × dígito e ÷ longa,
 * embaralhadas por época). É treino de verdade: backprop + Adam
 * sobre os pesos da rede. `epocas` <= 0 usa o padrão medido.
 * Retorna 1 em sucesso. Nunca toca em conversa.bin nem em
 * nenhum outro checkpoint — só nos pesos em memória. */
int mc_treinar(ModeloCalculo *mc, int epocas, double taxa,
               unsigned semente, McTreinoStats *stats);

/* Número de parâmetros treináveis da rede. */
long mc_parametros(const ModeloCalculo *mc);

/* ---------------- checkpoint calculo.bin ---------------- */

/* Salva pesos + metadados com checksum. Retorna 1 em sucesso. */
int mc_salvar(const ModeloCalculo *mc, const char *caminho);

/* Carrega checkpoint. NULL + *erro (se erro != NULL) quando
 * ausente/corrompido — a peça desliga honesta, sem derrubar
 * quem chamou. Checkpoint de versão futura também é recusado
 * como corrompido (nunca lido pela metade). */
ModeloCalculo *mc_carregar(const char *caminho, McErro *erro);

/* ---------------- cálculo pela rede ---------------- */

typedef struct {
    int       dentro_do_alcance; /* 0 = rede admite que não sabe   */
    long long resultado;         /* válido se dentro_do_alcance    */
    long long resto;             /* só divisão; 0 nas outras       */
    char      passo_a_passo[1024]; /* dígitos e vai-um, em pt-BR   */
} McResultado;

/* Calcula a (op) b SÓ pela rede, dígito a dígito.
 * op: '+', '-', '*', 'x', '/' (aceita também MC_OP_* via
 * mc_calcular_op). Retorna 1 se calculou; 0 se fora do alcance
 * declarado ou mc == NULL (peça desligada) — nesse caso
 * resultado->dentro_do_alcance == 0 e passo_a_passo explica. */
int mc_calcular(const ModeloCalculo *mc, long long a, char op,
                long long b, McResultado *resultado);
int mc_calcular_op(const ModeloCalculo *mc, long long a,
                   McOperacao op, long long b, McResultado *resultado);

/* ---------------- conferente exato ---------------- */

/* Aritmética exata por regra (o freio). Retorna 1 e preenche
 * *resultado (e *resto na divisão) ou 0 se impossível:
 * divisão por zero ou overflow de int64. Ponteiros podem ser
 * NULL se só interessa saber se dá. */
int mc_conferir_exato(long long a, McOperacao op, long long b,
                      long long *resultado, long long *resto);

/* ---------------- extração e veredito ---------------- */

typedef struct {
    int         achou;            /* há conta no texto            */
    long long   a, b;
    McOperacao  op;
    int         tem_alegado;      /* há "= número" depois da conta */
    long long   alegado;          /* número que a resposta afirmou */
    int         alegado_decimal;  /* alegado tinha vírgula decimal */
    double      alegado_valor;    /* alegado com a parte decimal   */
    int         alegado_casas;    /* casas decimais do alegado     */
    size_t      inicio, fim;      /* trecho da conta no texto      */
    size_t      inicio_alegado, fim_alegado; /* trecho do número */
} McContaExtraida;

/* Extrai a primeira conta de um texto livre: "37+48=85",
 * "37 + 48 = 86", "5 vezes 4 = 20", "10 dividido por 2 = 5",
 * "quanto é 3+5?" (sem alegado). Retorna 1 se achou. Não
 * confunde data/hora solta nem número sozinho com conta:
 * exige operando operador operando. Operandos são inteiros:
 * conta com decimal nos operandos (2,5 + 1,5) NÃO é extraída
 * (fica pra rota de regra atual, que já trata decimal) — nunca
 * é lida como inteira e "corrigida" errado. O número alegado
 * pode ser decimal (10 / 4 = 2,5 confere, com arredondamento
 * na última casa declarada). */
int mc_extrair_conta(const char *texto, McContaExtraida *conta);

typedef struct {
    McVeredito veredito;
    McContaExtraida conta;
    int        rede_calculou;     /* rede dentro do alcance       */
    long long  resultado_rede;
    long long  resto_rede;
    int        exato_calculou;    /* conferente conseguiu         */
    long long  resultado_exato;
    long long  resto_exato;
    int        rede_concordou;    /* rede == exato (se ambos)     */
    char       explicacao[512];   /* por que esse veredito, pt-BR */
    char       texto_corrigido[1024]; /* resposta com número certo
                                         (só em CORRIGE)          */
} McVerificacao;

/* O veredito completo pro gate: extrai a conta da resposta
 * candidata, a rede calcula dígito a dígito, o conferente
 * exato confere os dois (rede e número alegado).
 *  - sem conta no texto            -> SEM_CONTA (sai como está)
 *  - alegado == exato              -> CONFERE
 *  - alegado != exato              -> CORRIGE + texto_corrigido
 *  - divisão por zero alegada      -> CORRIGE admitindo que não dá
 *  - conta sem alegado             -> CONFERE se rede==exato
 *    (nada errado foi afirmado), NAO_SEI se nem o exato fecha
 *  - overflow / impossível         -> NAO_SEI (admite, não inventa)
 * mc pode ser NULL (peça desligada): o veredito sai só pelo
 * conferente exato, e a explicação declara isso. */
McVeredito mc_verificar_resposta(const ModeloCalculo *mc,
                                 const char *resposta,
                                 McVerificacao *verificacao);

#endif /* ABR_MODELO_CALCULO_H */

/* ABR — modelo de pensamento (quatro modelos pequenos, 2026-12-16).
 *
 * O pensamento é o modelo principal, sempre ativo: recebe a fala +
 * contexto das peças (<|HISTORICO|>/<|MEMORIA|>/<|EMOCAO|>) e gera o
 * sinal <|PENSAMENTO|> com rota, estilo e plano curto para o modelo
 * de linguagem transformar em resposta. Não fala com o Sergio; fala
 * com a linguagem. Rede própria: atenção causal (network/atencao.c),
 * dim 64, 2 camadas, contexto 256, alfabeto fixo de 129 — a menor
 * dos quatro modelos, porque pensamento é curto.
 *
 * Saída estruturada (texto próprio, tags próprias v8):
 *   <|PENSAMENTO|> rota: conta. estilo: normal. plano: somar e responder direto.
 * Rotas: conversa, fato, conta, memoria, emocao, identidade,
 *        imaginacao, opiniao.
 * Estilos (sinal pensamento->linguagem): normal, elegante-1988,
 *        brincalhao, tecnico. Mesmo plano, roupas diferentes.
 *
 * Checkpoint próprio pensamento.bin (magic+versão+checksum).
 * Desplugar = honestidade: sem checkpoint (ou corrompido, ou sinal
 * ilegível) o sinal vem com disponivel=0 e plano declarando o
 * fallback — a linguagem volta a pensar e falar no mesmo modelo,
 * como hoje. Nunca inventa rota fingindo que pensou.
 *
 * Palavra inventada (inventamento com freio): palavra nova que a
 * linguagem compõe e o gate aceita (soa pt-BR, sem dígito) entra no
 * vocabulário aprendido com origem marcada (inventada/ensinada,
 * estilo, turno), pode ser reusada e explicada; nunca vira fato.
 */
#ifndef ABR_MODELO_PENSAMENTO_H
#define ABR_MODELO_PENSAMENTO_H

#include <stddef.h>
#include "network/atencao.h"

#define MP_DIM 64
#define MP_CAMADAS 2
#define MP_CABECAS 4
#define MP_CONTEXTO 256
#define MP_FF 256
#define MP_VOCAB 129

typedef enum {
    MP_ROTA_CONVERSA = 0, MP_ROTA_FATO, MP_ROTA_CONTA, MP_ROTA_MEMORIA,
    MP_ROTA_EMOCAO, MP_ROTA_IDENTIDADE, MP_ROTA_IMAGINACAO,
    MP_ROTA_OPINIAO, MP_ROTA_DESCONHECIDA
} MpRota;

typedef enum {
    MP_ESTILO_NORMAL = 0, MP_ESTILO_ELEGANTE_1988, MP_ESTILO_BRINCALHAO,
    MP_ESTILO_TECNICO
} MpEstilo;

typedef struct {
    int disponivel;          /* 1 = sinal veio dos neurônios do pensamento */
    MpRota rota;
    MpEstilo estilo;
    char rota_txt[24];
    char estilo_txt[24];
    char plano[288];
    /* bloco pronto para colar no prompt da linguagem:
     * "<|PENSAMENTO|> rota: X. estilo: Y. plano: Z." */
    char sinal[512];
} MpSinal;

typedef struct {
    AtencaoNet net;
    int carregado;           /* 1 = pesos válidos em memória */
} ModeloPensamento;

const char *mp_rota_nome(MpRota rota);
const char *mp_estilo_nome(MpEstilo estilo);
MpRota mp_rota_de_texto(const char *txt);     /* DESCONHECIDA se fora da lista */
MpEstilo mp_estilo_de_texto(const char *txt); /* NORMAL se fora da lista */

/* Cria rede nova (pesos iniciais, sem treino) na configuração padrão. */
int mp_init_novo(ModeloPensamento *mp);
void mp_liberar(ModeloPensamento *mp);

/* Checkpoint pensamento.bin. Salvar: 0 ou -1. Carregar: 0 ok;
 * 1 = arquivo ausente (peça desligada, honesta); -1 = corrompido/
 * incompatível (avisa quem chama e desliga, nunca derruba). */
int mp_salvar(const ModeloPensamento *mp, const char *caminho);
int mp_carregar(ModeloPensamento *mp, const char *caminho);

/* Treina no dataset de pensamento (texto com tags) por N épocas.
 * Retorna a perda média da última época ou -1. */
double mp_treinar_arquivo(ModeloPensamento *mp, const char *dataset,
                          int epocas, double lr);
double mp_perda_arquivo(ModeloPensamento *mp, const char *dataset);

/* O turno do pensamento: fala + contexto (pode ser NULL/vazio) ->
 * sinal. Retorna 0 = sinal dos neurônios; 1 = fallback honesto
 * (sem modelo, corrompido ou sinal ilegível: disponivel=0);
 * -1 = erro de argumento. Geração gulosa e determinística. */
int mp_pensar(ModeloPensamento *mp, const char *contexto,
              const char *fala, MpSinal *out);

/* Parse de um sinal gerado ("rota: X. estilo: Y. plano: Z.").
 * 0 = rota e estilo válidos; -1 = ilegível. Exposto para teste. */
int mp_parse_sinal(const char *texto, MpSinal *out);

/* ---- vocabulário de palavra inventada (origem marcada) ---- */
#define MP_VOCAB_MAX 256
typedef struct {
    char palavra[48];
    char significado[192];
    char origem[32];         /* "inventada" | "ensinada" | ... */
    char estilo[24];
    long turno;
} MpPalavra;

typedef struct {
    MpPalavra itens[MP_VOCAB_MAX];
    size_t n;
} MpVocabulario;

/* Registra palavra nova. Gate de forma: 3..24 letras pt-BR com
 * vogal, sem dígito nem símbolo — inventar forma pode, inventar
 * fato/entidade não (quem chama barra entidade antes). Retorna
 * 0 = entrou; 1 = já existia (não duplica); -1 = rejeitada. */
int mp_vocab_registrar(MpVocabulario *v, const char *palavra,
                       const char *significado, const char *origem,
                       const char *estilo, long turno);
const MpPalavra *mp_vocab_buscar(const MpVocabulario *v,
                                 const char *palavra);
/* Explicação honesta da origem ("inventei essa palavra: ...").
 * 0 ok, -1 palavra não está no vocabulário. */
int mp_vocab_explicar(const MpVocabulario *v, const char *palavra,
                      char *out, size_t out_size);
/* Persistência em texto (uma palavra por linha, campos com tab). */
int mp_vocab_salvar(const MpVocabulario *v, const char *caminho);
int mp_vocab_carregar(MpVocabulario *v, const char *caminho);

#endif /* ABR_MODELO_PENSAMENTO_H */

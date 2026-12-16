/* ABR — sistema próprio de tags de treinamento (2026-12-15).
 *
 * Pedido do Sergio: "faça ele ter a sua própria tag de
 * treinamento", com a correção expressa de NÃO usar nome de pessoa nas
 * tags. A fala é <|FALA|>, totalmente neutra. Todas as tags são texto comum
 * dentro do alfabeto fixo de 129 caracteres; nenhum token novo e
 * nenhuma migração de pesos são necessários.
 *
 * Formato próprio (formato_tags = 2, modo 3 no checkpoint):
 *   <|FALA|> fala de entrada
 *   <|PENSAMENTO|> pensamento gerado pelos neurônios
 *   <|ABR|> resposta gerada
 *   <|FIM|>
 * Contexto: <|HISTORICO|> trocas recentes, <|MEMORIA|> episódio
 * recuperado. Leitura: <|TEXTO|> trecho, <|CONTINUA|> continuação.
 * Sentido: <|VISAO|> características do órgão de visão.
 *
 * Formato antigo (formato_tags = 1, modo 2) continua suportado:
 * <|PROMPT|>/<|THINK|>/<|HISTORICO|>/<|MEMORIA|>/<|VISAO|>/
 * <|TEXTO|>. O runtime escolhe as tags pelo formato gravado no
 * checkpoint; o parser e o filtro aceitam os dois sistemas.
 */
#ifndef ABR_TAGS_ABR_H
#define ABR_TAGS_ABR_H

#define ABR_TAGS_NENHUM 0
#define ABR_TAGS_ANTIGAS 1
#define ABR_TAGS_PROPRIAS 2

#define TAG_ANTIGA_FALA "<|PROMPT|>"
#define TAG_ANTIGA_PENSAMENTO "<|THINK|>"
#define TAG_ANTIGA_PASSADO "<|HISTORICO|>"
#define TAG_ANTIGA_LEMBRANCA "<|MEMORIA|>"
#define TAG_ANTIGA_OLHOS "<|VISAO|>"
#define TAG_ANTIGA_LEITURA "<|TEXTO|>"

#define TAG_PROPRIA_FALA "<|FALA|>"
#define TAG_PROPRIA_PENSAMENTO "<|PENSAMENTO|>"
#define TAG_PROPRIA_PASSADO "<|HISTORICO|>"
#define TAG_PROPRIA_LEMBRANCA "<|MEMORIA|>"
#define TAG_PROPRIA_OLHOS "<|VISAO|>"
#define TAG_PROPRIA_EMOCAO "<|EMOCAO|>"
#define TAG_PROPRIA_OPINIAO "<|OPINIAO|>"
#define TAG_PROPRIA_LEITURA "<|TEXTO|>"

#define TAG_ABR_RESPOSTA "<|ABR|>"
#define TAG_ABR_FIM "<|FIM|>"
#define TAG_ABR_CONTINUA "<|CONTINUA|>"

static inline const char *abr_tag_fala(int formato)
{
    return formato == ABR_TAGS_PROPRIAS ? TAG_PROPRIA_FALA
                                        : TAG_ANTIGA_FALA;
}
static inline const char *abr_tag_pensamento(int formato)
{
    return formato == ABR_TAGS_PROPRIAS ? TAG_PROPRIA_PENSAMENTO
                                        : TAG_ANTIGA_PENSAMENTO;
}
static inline const char *abr_tag_passado(int formato)
{
    return formato == ABR_TAGS_PROPRIAS ? TAG_PROPRIA_PASSADO
                                        : TAG_ANTIGA_PASSADO;
}
static inline const char *abr_tag_lembranca(int formato)
{
    return formato == ABR_TAGS_PROPRIAS ? TAG_PROPRIA_LEMBRANCA
                                        : TAG_ANTIGA_LEMBRANCA;
}
static inline const char *abr_tag_emocao(int formato)
{
    /* Só o sistema próprio tem tag de emoção; no antigo o
     * bloco não entra (modelo antigo não a conhece). */
    return formato == ABR_TAGS_PROPRIAS ? TAG_PROPRIA_EMOCAO : NULL;
}
static inline const char *abr_tag_opiniao(int formato)
{
    /* Só o sistema próprio tem tag de opinião (peça 7). */
    return formato == ABR_TAGS_PROPRIAS ? TAG_PROPRIA_OPINIAO : NULL;
}
static inline const char *abr_tag_olhos(int formato)
{
    return formato == ABR_TAGS_PROPRIAS ? TAG_PROPRIA_OLHOS
                                        : TAG_ANTIGA_OLHOS;
}

#endif /* ABR_TAGS_ABR_H */

# ABR — Artificial Brain Runtime
# Makefile (C11, só stdlib, sem dependências externas)
#
#   make        compila o abr
#   make test   compila e roda a suíte de testes
#   make clean  remove os binários e objetos

CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -O2 -I.
LDLIBS = -lm
SRC = main.c core/neuron.c core/synapse.c core/neural_web.c core/brain.c core/life.c core/reconstrucao.c core/nucleo5.c core/nucleo_memoria.c core/cerebro_geracao.c runtime/scheduler.c language/tokenizer.c language/vocabulary.c language/generation.c language/giria.c language/structural.c language/semantic.c language/sgc.c identity/identity.c identity/autobiografia.c network/autoregressive.c network/atencao.c training/continuous.c training/autonomo.c knowledge/concept.c memory/memory.c cognition/thinking.c cognition/reasoning.c cognition/association.c cognition/conversa.c cognition/cerebro_humano.c cognition/emocao.c cognition/preferencia.c cognition/modelo_pensamento.c cognition/modelo_calculo.c cognition/modelo_imaginacao.c cognition/modelos_ligacao.c cognition/copia_cabeca.c cognition/aprendizado.c cognition/emocao_dashboard.c mental/environment.c mental/simulation.c web/server.c vm/vm.c vm/visao_falsa.c vm/transporte.c vm/cliente.c visao/visao.c visao/movimento.c visao/tags.c
OBJ = $(SRC:.c=.o)
BIN = abr
TEST_BIN = tests/teste_unidade
TEST_SRC = tests/teste_unidade.c avaliacao/harness.c core/neuron.c core/synapse.c core/neural_web.c core/brain.c core/life.c core/reconstrucao.c core/nucleo5.c core/nucleo_memoria.c core/cerebro_geracao.c runtime/scheduler.c language/tokenizer.c language/vocabulary.c language/generation.c language/giria.c language/structural.c language/semantic.c language/sgc.c identity/identity.c identity/autobiografia.c network/autoregressive.c network/atencao.c training/continuous.c training/autonomo.c knowledge/concept.c memory/memory.c cognition/thinking.c cognition/reasoning.c cognition/association.c cognition/conversa.c cognition/cerebro_humano.c cognition/emocao.c cognition/preferencia.c cognition/modelo_pensamento.c cognition/modelo_calculo.c cognition/modelo_imaginacao.c cognition/modelos_ligacao.c cognition/copia_cabeca.c cognition/aprendizado.c cognition/emocao_dashboard.c mental/environment.c mental/simulation.c web/server.c vm/vm.c vm/visao_falsa.c vm/transporte.c vm/cliente.c visao/visao.c visao/movimento.c visao/tags.c

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Build OPCIONAL com aceleração OpenCL (ver GPU.md): compila tudo de
# uma vez (sem reutilizar .o do build normal) para o binário abr-gpu.
# O build padrão (make) NÃO muda em nada.
gpu:
	$(CC) $(CFLAGS) -DABR_HAVE_OPENCL -o abr-gpu $(SRC) network/gpu_opencl.c -lOpenCL $(LDLIBS)

# Build OPCIONAL com aceleração Vulkan compute (ver GPU.md, seção
# Vulkan): mesmo espírito do alvo gpu, backend alternativo para os
# aparelhos em que o OpenCL do vendor está bloqueado.
vulkan:
	$(CC) $(CFLAGS) -DABR_HAVE_VULKAN -o abr-vulkan $(SRC) network/gpu_vulkan.c -lvulkan $(LDLIBS)

# Regenera network/gpu_vulkan_shaders.h a partir dos .comp
# (requer glslangValidator; o header gerado já vai no repositório,
# então este alvo só é necessário ao mexer nos shaders).
shaders:
	sh network/shaders/gen_shaders.sh

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): $(TEST_SRC)
	$(CC) $(CFLAGS) -DABR_NUCLEO_MEMORIA_TESTING -DABR_AUTONOMO_TESTING -o $@ $(TEST_SRC) $(LDLIBS)

# Harness forma vs significado (medição, sem treino): sondas com
# gabarito contra o corpus de treino vigente e o modelo vencedor.
HARNESS_SRC = avaliacao/harness_main.c avaliacao/harness.c avaliacao/harness_glue.c $(filter-out main.c,$(SRC))
abr-harness: $(HARNESS_SRC)
	$(CC) $(CFLAGS) -o $@ $(HARNESS_SRC) $(LDLIBS)

harness: abr-harness
	./abr-harness data/sondas.txt data/dataset-v10-treino.txt conversa.bin data/conceitos.txt

clean:
	rm -f $(OBJ) $(BIN) $(TEST_BIN) abr-gpu abr-vulkan abr-harness

.PHONY: all test clean gpu vulkan shaders harness

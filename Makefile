# ABR — Artificial Brain Runtime
# Makefile (C11, só stdlib, sem dependências externas)
#
#   make        compila o abr
#   make test   compila e roda a suíte de testes
#   make clean  remove os binários e objetos

CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -O2 -I.
LDLIBS = -lm
SRC = main.c core/neuron.c core/synapse.c core/neural_web.c core/brain.c core/life.c runtime/scheduler.c language/tokenizer.c language/vocabulary.c language/generation.c language/giria.c network/autoregressive.c training/continuous.c training/autonomo.c knowledge/concept.c memory/memory.c cognition/thinking.c cognition/reasoning.c cognition/association.c cognition/conversa.c cognition/calculo.c mental/environment.c mental/simulation.c web/server.c
OBJ = $(SRC:.c=.o)
BIN = abr
TEST_BIN = tests/teste_unidade
TEST_SRC = tests/teste_unidade.c core/neuron.c core/synapse.c core/neural_web.c core/brain.c core/life.c runtime/scheduler.c language/tokenizer.c language/vocabulary.c language/generation.c language/giria.c network/autoregressive.c training/continuous.c training/autonomo.c knowledge/concept.c memory/memory.c cognition/thinking.c cognition/reasoning.c cognition/association.c cognition/conversa.c cognition/calculo.c mental/environment.c mental/simulation.c web/server.c

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): $(TEST_SRC)
	$(CC) $(CFLAGS) -o $@ $(TEST_SRC) $(LDLIBS)

clean:
	rm -f $(OBJ) $(BIN) $(TEST_BIN)

.PHONY: all test clean

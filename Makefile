# ABR — Artificial Brain Runtime
# Makefile (C11, só stdlib, sem dependências externas)
#
#   make        compila o abr
#   make test   compila e roda a suíte de testes
#   make clean  remove os binários e objetos

CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -O2 -I.
SRC = main.c core/neuron.c core/synapse.c core/neural_web.c core/brain.c core/life.c runtime/scheduler.c language/tokenizer.c language/vocabulary.c
OBJ = $(SRC:.c=.o)
BIN = abr
TEST_BIN = tests/teste_unidade
TEST_SRC = tests/teste_unidade.c core/neuron.c core/synapse.c core/neural_web.c core/brain.c core/life.c runtime/scheduler.c language/tokenizer.c language/vocabulary.c

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): $(TEST_SRC)
	$(CC) $(CFLAGS) -o $@ $(TEST_SRC)

clean:
	rm -f $(OBJ) $(BIN) $(TEST_BIN)

.PHONY: all test clean

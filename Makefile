CC = cc
CFLAGS = -O2 -std=c11 -Wall -Wextra

abr-novo: main.c cerebro.c cerebro.h
	$(CC) $(CFLAGS) -o $@ main.c cerebro.c -lm

test: tests/teste
	./tests/teste

tests/teste: tests/teste.c cerebro.c cerebro.h
	$(CC) $(CFLAGS) -o $@ tests/teste.c cerebro.c -lm

clean:
	rm -f abr-novo tests/teste

.PHONY: test clean

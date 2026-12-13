# Host tests for the portable core. No QNX needed.
CC ?= cc
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined

test: ../build/test_core
	../build/test_core

../build/test_core: $(wildcard src/*.c) tests/test_core.c include/bx/bx.h
	@mkdir -p ../build
	$(CC) $(CFLAGS) -Iinclude src/*.c tests/test_core.c -o $@ -lm

.PHONY: test

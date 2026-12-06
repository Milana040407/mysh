CC ?= cc
CFLAGS ?= -std=c2x -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -O2
LDFLAGS ?=
SOURCES = src/main.c src/lexer.c src/parser.c src/executor.c src/redirections.c src/builtins.c src/jobs.c
OBJECTS = $(SOURCES:.c=.o)

.PHONY: all debug clean
all: mysh

mysh: $(OBJECTS)
	$(CC) $(LDFLAGS) -o $@ $(OBJECTS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

debug: CFLAGS = -std=c2x -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -O1 -fsanitize=address,undefined
debug: LDFLAGS = -fsanitize=address,undefined
debug: clean mysh

clean:
	rm -f $(OBJECTS) mysh

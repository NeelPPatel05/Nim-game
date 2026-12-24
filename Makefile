CC = gcc
CFLAGS = -g -Wall -std=c99 -fsanitize=address,undefined -pthread

all: nimd nim

# server
nimd: nimd.o protocol.o game_logic.o
	$(CC) $(CFLAGS) -o $@ $^

# client
nim: nim.o protocol.o
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c protocol.h game_logic.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f nimd nim *.o

.PHONY: all clean

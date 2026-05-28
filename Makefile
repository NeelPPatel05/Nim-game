CC = gcc
CFLAGS = -g -Wall -std=c99 -fsanitize=address,undefined -pthread

# Source files for your server
SRCS = nimd.c protocol.c game_logic.c
OBJS = $(SRCS:.c=.o)

# Build nimd
nimd: $(OBJS)
	$(CC) $(CFLAGS) -o nimd $(OBJS)



# Generic rule for .o files
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Clean
clean:
	rm -f nimd *.o

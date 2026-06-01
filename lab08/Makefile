CC = gcc
CFLAGS = -Wall -Wextra -g -pthread
LIBS = -lpthread

all: myserver myclient

myserver: server.c
	$(CC) $(CFLAGS) -o myserver server.c $(LIBS)

myclient: client.c
	$(CC) $(CFLAGS) -o myclient client.c

clean:
	rm -f myserver myclient server client

.PHONY: all clean
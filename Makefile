CC = gcc
CFLAGS = -Wall -Wextra

.PHONY: all test clean

all: myps

myps: src/myps.c
	$(CC) $(CFLAGS) src/myps.c -o myps

test: myps
	bash tests/test.sh

clean:
	rm -f myps

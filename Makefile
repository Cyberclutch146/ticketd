CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c11 -Wall -Wextra -D_POSIX_C_SOURCE=200809L
LDLIBS   = -lsqlite3 -lcrypto

SRC = src/main.c src/db.c src/util.c
LIB = src/db.c src/util.c

all: ticketd

ticketd: $(SRC) $(wildcard src/*.h)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

test_db: tests/test_db.c $(LIB) $(wildcard src/*.h)
	$(CC) $(CFLAGS) -Isrc -o $@ tests/test_db.c $(LIB) $(LDLIBS)

test: test_db
	./test_db

run: ticketd
	./ticketd

clean:
	rm -f ticketd test_db ticketd.db

.PHONY: all test run clean

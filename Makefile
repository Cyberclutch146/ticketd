CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c11 -Wall -Wextra -D_POSIX_C_SOURCE=200809L
LDLIBS   = -lmicrohttpd -lsqlite3 -lcrypto

SRC = src/main.c src/http.c src/handlers.c src/auth.c src/json.c src/db.c src/util.c
LIB = src/db.c src/util.c

all: ticketd

ticketd: $(SRC) $(wildcard src/*.h)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

test_db: tests/test_db.c $(LIB) $(wildcard src/*.h)
	$(CC) $(CFLAGS) -Isrc -o $@ tests/test_db.c $(LIB) $(LDLIBS)

test: test_db
	./test_db

apitest: ticketd
	bash tests/api_test.sh

run: ticketd
	./ticketd

clean:
	rm -f ticketd test_db ticketd.db

.PHONY: all test apitest run clean windows

# Self-contained Windows package (ticketd.exe + site files) built from Linux / WSL: dist/ticketd-windows.zip
windows:
	bash scripts/build-windows.sh

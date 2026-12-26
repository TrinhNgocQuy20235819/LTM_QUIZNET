CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O2 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -Iinclude -Ilib
SQLITE_SO := $(wildcard /usr/lib/x86_64-linux-gnu/libsqlite3.so.0)
SQLITE_LINK := $(if $(SQLITE_SO),$(SQLITE_SO),-lsqlite3)
LDFLAGS = -lpthread $(SQLITE_LINK) -lm

SRC_FILES = $(wildcard src/*.c) $(wildcard lib/*.c)
OBJ_FILES = $(patsubst %.c, build/%.o, $(notdir $(SRC_FILES)))
TARGET = quiznet_server

VPATH = src:lib

all: $(TARGET)

$(TARGET): $(OBJ_FILES)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

build/%.o: %.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

clean:
	rm -rf build $(TARGET)
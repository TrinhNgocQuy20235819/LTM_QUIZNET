CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O2 -D_DEFAULT_SOURCE -I.
SQLITE_LIB = /usr/lib/x86_64-linux-gnu/libsqlite3.so.0
LDFLAGS = -lpthread $(SQLITE_LIB) -lm

# Nhánh riêng của Thành viên 1 (Trịnh Ngọc Quý): Socket Core, Stream I/O, Auth, Question Bank & Admin DB
SRCS = server_core.c stream_io.c auth_question.c cJSON.c
OBJS = $(SRCS:.c=.o)
TARGET = quiznet_server

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

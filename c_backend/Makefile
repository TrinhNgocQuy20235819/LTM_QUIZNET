CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O2 -D_DEFAULT_SOURCE -I.
SQLITE_LIB = /usr/lib/x86_64-linux-gnu/libsqlite3.so.0
LDFLAGS = -lpthread $(SQLITE_LIB) -lm

# Phân chia module theo đúng 3 Thành viên (Đã Merge):
# - Thành viên 1: server_core.c, stream_io.c, auth_question.c, cJSON.c
# - Thành viên 2: logger.c, room_manager.c
# - Thành viên 3: exam_engine.c, analytics.c
SRCS = server_core.c stream_io.c auth_question.c logger.c room_manager.c exam_engine.c analytics.c cJSON.c
OBJS = $(SRCS:.c=.o)
TARGET = quiznet_server

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

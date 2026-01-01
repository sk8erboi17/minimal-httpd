TARGET = httpd

SRCS = httpd.c vector/vector.c utils/memory.c

CC = gcc
CFLAGS = -Wall -Wextra -std=c99

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f $(TARGET)

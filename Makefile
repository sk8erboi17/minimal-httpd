TARGET = httpd

SRC_FILES = httpd.c 

CC = gcc
CFLAGS = -Wall -Wextra -std=c99

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SRC_FILES)
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f $(TARGET)

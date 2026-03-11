CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -D_XOPEN_SOURCE_EXTENDED
LDFLAGS = -lncursesw
TARGET = monitor
OBJS = main.o monitor.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

main.o: main.c monitor.h
	$(CC) $(CFLAGS) -c main.c

monitor.o: monitor.c monitor.h
	$(CC) $(CFLAGS) -c monitor.c

clean:
	rm -f $(OBJS) $(TARGET)
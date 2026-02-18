CC = cc
CFLAGS = -Wall -Wextra -O2
TARGET = game
SRC = src/game.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET)

.PHONY: all clean

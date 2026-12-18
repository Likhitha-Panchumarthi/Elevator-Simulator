CC     = gcc
CFLAGS = -Wall -Wextra -std=c11 -pthread -O2
SRC    = src/elevator_simulator.c
TARGET = elevator_simulator

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

tsan: $(SRC)
	$(CC) $(CFLAGS) -fsanitize=thread -g $(SRC) -o $(TARGET)_tsan

run: all
	./$(TARGET)

fast: all
	./$(TARGET) --fast

clean:
	rm -f $(TARGET) $(TARGET)_tsan

.PHONY: all tsan run fast clean

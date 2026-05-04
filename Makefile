CC = gcc
CFLAGS = -std=gnu99 -Wall -Wextra -Werror -pedantic -pthread

BUILD_DIR = .

TARGET = $(BUILD_DIR)/proj2
SRC = proj2.c
OBJ = $(BUILD_DIR)/proj2.o

.PHONY: all clean test

# build main file
all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) $^ -o $@

$(BUILD_DIR)/%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# make a 'clean' build
clean:
	rm -rf $(TARGET) $(OBJ)
	make

# delete current build
delete:
	rm -rf $(TARGET) $(OBJ)

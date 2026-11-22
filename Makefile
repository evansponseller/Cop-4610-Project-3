SRC := src
OBJ := obj
BIN := bin
EXECUTABLE := filesys

SRCS := $(wildcard $(SRC)/*.c)
OBJS := $(patsubst $(SRC)/%.c,$(OBJ)/%.o,$(SRCS))
EXEC := $(BIN)/$(EXECUTABLE)

CC := gcc
CPPFLAGS := -Iinclude
CFLAGS := -std=c99 -Wall -Wextra -pedantic -g
LDFLAGS :=

all: $(EXEC)

$(EXEC): $(OBJS) | $(BIN)
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) -o $@

$(OBJ)/%.o: $(SRC)/%.c | $(OBJ)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

run: $(EXEC)
	@if [ -z "$(IMAGE)" ]; then \
		echo "usage make run IMAGE=fat32.img"; \
		exit 1; \
	fi
	$(EXEC) $(IMAGE)

clean:
	$(RM) $(OBJS) $(EXEC)

$(OBJ) $(BIN):
	mkdir -p $@

.PHONY: all clean run

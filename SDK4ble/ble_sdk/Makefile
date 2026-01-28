CC = gcc
CFLAGS = -Wall -fPIC -I./include $(shell pkg-config --cflags glib-2.0)
LDFLAGS = -lbluetooth -lglib-2.0 $(shell pkg-config --libs glib-2.0) -lpthread

LIB_NAME = libble_sdk.a
SRC_DIR = src
OBJ_DIR = obj
EXAMPLE_DIR = examples

SRCS = $(wildcard $(SRC_DIR)/*.c)
OBJS = $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRCS))

all: $(LIB_NAME) slave_example master_example

$(LIB_NAME): $(OBJS)
	ar rcs $@ $^

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

slave_example: $(EXAMPLE_DIR)/slave_example.c $(LIB_NAME)
	$(CC) $(CFLAGS) $< -L. -lble_sdk $(LDFLAGS) -o $@

master_example: $(EXAMPLE_DIR)/master_example.c $(LIB_NAME)
	$(CC) $(CFLAGS) $< -L. -lble_sdk $(LDFLAGS) -o $@

clean:
	rm -rf $(OBJ_DIR) $(LIB_NAME) slave_example master_example

.PHONY: all clean

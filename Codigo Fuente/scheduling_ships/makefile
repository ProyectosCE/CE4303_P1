# Build pc_sim (Linux/PC simulator)
# Usage:
#   make clean
#   make pc_sim
#   make run

CC = gcc

OUT_DIR = bin
OUT = $(OUT_DIR)/pc_sim

CFLAGS = \
	-std=c11 \
	-Wall \
	-Wextra \
	-Wpedantic \
	-D_POSIX_C_SOURCE=200809L \
	-Iinclude \
	-Isrc \
	-Isim \
	-Ilib/ult \
	-Ilib/ult/src \
	-Ilib/ult/include \
	-Ilib/ult/backend \
	-pthread

LDFLAGS = \
	-pthread

SRCS = \
	$(wildcard sim/*.c) \
	$(wildcard src/os/*.c) \
	$(wildcard src/io/*.c) \
	$(wildcard lib/ult/*.c) \
	$(wildcard lib/ult/src/*.c) \
	$(wildcard lib/ult/backend/*.c)

# Safety: never include the embedded entrypoint
SRCS := $(filter-out src/main.cpp, $(SRCS))

$(OUT): $(SRCS)
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

pc_sim: $(OUT)
	@echo "pc_sim built successfully!"

run: pc_sim
	./$(OUT)

clean:
	rm -rf $(OUT_DIR)

.PHONY: pc_sim run clean

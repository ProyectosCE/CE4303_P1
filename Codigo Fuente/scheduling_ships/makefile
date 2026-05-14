# Build pc_sim (Linux/PC simulator)
# - Entry point: sim/main_sim.c
# - Platform layer: sim/platform_sim.c
# - OS modules: src/os/*.c
# Output goes to ./bin
# Usage:
#   make pc_sim

# Define the compiler
CC = gcc
# Define the source files
SRCS = $(wildcard sim/*.c) $(wildcard src/os/*.c) $(wildcard sim/*.cpp) $(wildcard src/os/*.cpp)
# Safety: never include the embedded entrypoint
SRCS := $(filter-out src/main.cpp, $(SRCS))
# Define the output directory
OUT_DIR = bin
# Define the output executable
OUT = $(OUT_DIR)/pc_sim
# Define the flags
CFLAGS = -std=c11 -Iinclude

# Define the rule to build the executable
$(OUT): $(SRCS)
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) $^ -o $@
# Define the clean target
clean:
	rm -rf $(OUT_DIR)

#define the .PHONY target
.PHONY: all clean

# define the pc_sim target to compile the pc_sim executable
pc_sim: $(OUT)
	@echo "pc_sim built successfully!"

#python script on /script/generate_embedded_config.py
embedded_config: 
	python3 scripts/generate_embedded_config.py


# Platformio compile for embedded (Arduino)
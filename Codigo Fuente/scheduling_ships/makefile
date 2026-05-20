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
	-Ilib/cjson \
	-Ilib/cjson/src \
	-Ilib/cjson/include \
	-pthread

LDFLAGS = \
	-pthread

SRCS = \
	$(wildcard sim/*.c) \
	$(wildcard src/os/*.c) \
	$(wildcard src/os/scheduler/*.c) \
	$(wildcard src/os/scheduler/nonpreemptive/*.c) \
	$(wildcard src/os/scheduler/preemptive/*.c) \
	$(wildcard src/io/*.c) \
	$(wildcard lib/ult/*.c) \
	$(wildcard lib/ult/src/*.c) \
	$(wildcard lib/ult/backend/*.c) \
	$(wildcard lib/cjson/src/*.c)

# Safety: remove embedded entrypoints and old scheduler architecture
SRCS := $(filter-out src/main.cpp, $(SRCS))
SRCS := $(filter-out src/os/ship_dispatcher.c, $(SRCS))
SRCS := $(filter-out src/os/ship_scheduler.c, $(SRCS))
SRCS := $(filter-out src/os/scheduler_ops.c, $(SRCS))
SRCS := $(filter-out src/os/ship_thread.c, $(SRCS))

$(OUT): $(SRCS)
	@mkdir -p $(OUT_DIR)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

pc_build_sim: $(OUT)
	@echo "pc_sim built successfully!"

pc_run_sim: pc_build_sim
	./$(OUT)

clean:
	rm -rf $(OUT_DIR)


# Scheduler tests

SCHED_TEST_DIR := test/scheduler
SCHED_GEN_DIR := $(SCHED_TEST_DIR)/generated
SCHED_LOG_DIR := $(SCHED_TEST_DIR)/logs
SCHED_REPORT_DIR := $(SCHED_TEST_DIR)/reports

sched-gen:
	mkdir -p $(SCHED_GEN_DIR) $(SCHED_LOG_DIR) $(SCHED_REPORT_DIR)
	python3 $(SCHED_TEST_DIR)/gen_app_configs.py \
		--out-dir $(SCHED_GEN_DIR)

test_linux: pc_sim sched-gen
	bash $(SCHED_TEST_DIR)/run_all_scheduler_test_linux.sh

test_hw:
	@echo "test_hw todavía no implementado."
	@echo "Luego se puede usar para flashear ESP32, capturar serial y verificar logs."

sched-clean:
	rm -rf $(SCHED_GEN_DIR) $(SCHED_LOG_DIR) $(SCHED_REPORT_DIR)

.PHONY: pc_sim embedded_config clean sched-gen sched-clean test_linux test_hw
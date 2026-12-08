# MotorGuard-QNX Portable Makefile (Linux gcc + QNX 8.0 qcc)
# Usage:
#   Linux host: make && make test && make demo
#   QNX 8.0:    make TARGET=qnx CC=qcc QCC_ARCH=-Vgcc_ntox86_64

TARGET ?= linux
CC ?= gcc
QCC_ARCH ?=

CFLAGS = -std=c99 -O2 -Wall -Wextra -Iinclude -Ivendor/kissfft -Ivendor/nanomodbus $(QCC_ARCH)
LDFLAGS = -lm

VENDOR_SRCS = \
	vendor/kissfft/kiss_fft.c \
	vendor/kissfft/kiss_fftr.c \
	vendor/nanomodbus/nanomodbus.c

CORE_SRCS = \
	src/motor_sim.c \
	src/mcsa_detector.c \
	src/machine_monitor.c \
	src/modbus_telemetry.c

BUILD_DIR = build
DEMO_BIN = $(BUILD_DIR)/motorguard_demo
TEST_BIN = $(BUILD_DIR)/test_motorguard
RT_BIN   = $(BUILD_DIR)/motorguard_rt

.PHONY: all demo rt test clean

all: $(DEMO_BIN) $(TEST_BIN) $(RT_BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(DEMO_BIN): $(BUILD_DIR) $(CORE_SRCS) $(VENDOR_SRCS) src/main.c
	$(CC) $(CFLAGS) $(CORE_SRCS) $(VENDOR_SRCS) src/main.c -o $@ $(LDFLAGS)

$(RT_BIN): $(BUILD_DIR) $(CORE_SRCS) $(VENDOR_SRCS) src/rt_dashboard.c src/motorguard_rt.c
	$(CC) $(CFLAGS) $(CORE_SRCS) $(VENDOR_SRCS) src/rt_dashboard.c src/motorguard_rt.c -o $@ $(LDFLAGS)

$(TEST_BIN): $(BUILD_DIR) $(CORE_SRCS) $(VENDOR_SRCS) tests/test_motorguard.c
	$(CC) $(CFLAGS) $(CORE_SRCS) $(VENDOR_SRCS) tests/test_motorguard.c -o $@ $(LDFLAGS)

test: $(TEST_BIN)
	./$(TEST_BIN)

demo: $(DEMO_BIN)
	./$(DEMO_BIN)

rt: $(RT_BIN)
	./$(RT_BIN)

clean:
	rm -rf $(BUILD_DIR)

BUILD_DIR ?= build
CMAKE ?= cmake
NINJA ?= ninja

.DEFAULT_GOAL := all

.PHONY: configure all main tests_gfx run test clean help

configure:
	$(CMAKE) -S . -B $(BUILD_DIR) -G Ninja

all: configure
	$(NINJA) -C $(BUILD_DIR) build_all

main: configure
	$(NINJA) -C $(BUILD_DIR) main

tests_gfx: configure
	$(NINJA) -C $(BUILD_DIR) tests_gfx

run: main
	./$(BUILD_DIR)/main

test: tests_gfx
	./$(BUILD_DIR)/tests_gfx

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)

help:
	@echo "Available targets:"
	@echo "  configure  - Configure the Ninja build tree"
	@echo "  all        - Build everything (build_all)"
	@echo "  main       - Build the main executable"
	@echo "  tests_gfx  - Build the graphics tests executable"
	@echo "  run        - Build and run ./$(BUILD_DIR)/main"
	@echo "  test       - Build and run ./$(BUILD_DIR)/tests_gfx"
	@echo "  clean      - Remove the $(BUILD_DIR) directory"
	@echo "  help       - Show this help"

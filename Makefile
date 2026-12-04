BUILD_DIR ?= build
CMAKE ?= cmake
NINJA ?= ninja
SRC := $(shell git ls-files '*.c' '*.cc' '*.cpp' '*.h' '*.hpp')

.DEFAULT_GOAL := all

.PHONY: format tidy tidy-check format-check check-includes lint \
	configure all main tests_gfx run test clean help

format:
	clang-format -i $(SRC)

tidy:
	run-clang-tidy -p build -quiet -fix

tidy-check:
	run-clang-tidy -p build -quiet

format-check:
	clang-format --dry-run --Werror $(SRC)

check-includes:
	@! git grep -nE '#include\s+"(\.\./|[^/"]+")' -- $(SRC) || (echo "bad include paths" && exit 1)

lint: format-check check-includes tidy-check

configure: lint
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
	@echo "  lint  - Lint the project to check everything"
	@echo "  tidy  - Auto run clang-tidy on everything."
	@echo "  format  - Auto run clang-format on everything."
	@echo "  configure  - Configure the Ninja build tree"
	@echo "  all        - Build everything (build_all)"
	@echo "  main       - Build the main executable"
	@echo "  tests_gfx  - Build the graphics tests executable"
	@echo "  run        - Build and run ./$(BUILD_DIR)/main"
	@echo "  test       - Build and run ./$(BUILD_DIR)/tests_gfx"
	@echo "  clean      - Remove the $(BUILD_DIR) directory"
	@echo "  help       - Show this help"

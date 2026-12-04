BUILD_DIR ?= build
CMAKE ?= cmake
NINJA ?= ninja
SRC := $(shell git ls-files '*.c' '*.cc' '*.cpp' '*.h' '*.hpp')
TIDY_SRC := $(addprefix $(CURDIR)/,$(shell git ls-files '*.c' '*.cc' '*.cpp'))

.DEFAULT_GOAL := all

.PHONY: format tidy tidy-check format-check check-includes lint \
	configure all main tests tests_gfx run test clean help

format:
	clang-format -i $(SRC)

tidy:
	run-clang-tidy-21 -clang-tidy-binary clang-tidy-21 -clang-apply-replacements-binary clang-apply-replacements-21 \
		-p $(BUILD_DIR) -quiet -fix $(TIDY_SRC)

tidy-check:
	run-clang-tidy -p $(BUILD_DIR) -quiet $(TIDY_SRC)

format-check:
	clang-format --dry-run --Werror $(SRC)

check-includes:
	@! git grep -nE '#include\s+"(\.\./|[^/"]+")' -- $(SRC) || (echo "bad include paths" && exit 1)

lint: format-check check-includes tidy-check

configure:
	$(CMAKE) -S . -B $(BUILD_DIR) -G Ninja -DCMAKE_CXX_FLAGS=-I$(CURDIR)/src

all: configure
	$(NINJA) -C $(BUILD_DIR) build_all

main: configure
	$(NINJA) -C $(BUILD_DIR) main

tests: configure
	$(NINJA) -C $(BUILD_DIR) tests

tests_gfx: configure
	$(NINJA) -C $(BUILD_DIR) tests_gfx

run: main
	./$(BUILD_DIR)/main

test: tests tests_gfx
	./$(BUILD_DIR)/tests
	./$(BUILD_DIR)/tests_gfx

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)

help:
	@echo "Available targets:"
	@echo "  lint       - Lint the project to check everything"
	@echo "  tidy       - Auto run clang-tidy on everything."
	@echo "  format     - Auto run clang-format on everything."
	@echo "  configure  - Configure the Ninja build tree"
	@echo "  all        - Build everything (build_all)"
	@echo "  main       - Build the main executable"
	@echo "  tests      - Build the unit tests executable"
	@echo "  tests_gfx  - Build the graphics tests executable"
	@echo "  run        - Build and run ./$(BUILD_DIR)/main"
	@echo "  test       - Build and run ./$(BUILD_DIR)/tests and ./$(BUILD_DIR)/tests_gfx"
	@echo "  clean      - Remove the $(BUILD_DIR) directory"
	@echo "  help       - Show this help"

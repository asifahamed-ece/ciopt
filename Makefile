# CiOpt Makefile
# (C) 2026 Asif Ahamed. MIT License.
#
# Usage:
#   make          - Build release
#   make debug    - Build ciopt-debug with symbols and sanitizers
#   make test     - Run the tests
#   make test-debug - Run the tests with sanitizers
#   make clean    - Remove build artifacts

CC := gcc

SRCDIR := src
# Debug and release objects are not interchangeable, so they live apart.
DEBUG ?= 0
ifeq ($(DEBUG),1)
    BUILDDIR := build-debug
    CLI_BIN := ciopt-debug
else
    BUILDDIR := build
    CLI_BIN := ciopt
endif
VENDORDIR := vendor

# Tree-sitter paths
TS_DIR := $(VENDORDIR)/tree-sitter
TS_C_DIR := $(VENDORDIR)/tree-sitter-c
TS_INCLUDE := -I$(TS_DIR)/lib/include -I$(TS_C_DIR)/src
TS_SRC := $(TS_DIR)/lib/src/lib.c
TS_C_SRC := $(TS_C_DIR)/src/parser.c

# Sources
CIOPT_SRCS := $(wildcard $(SRCDIR)/ciopt/utils/*.c) \
              $(wildcard $(SRCDIR)/ciopt/analyzer/*.c) \
              $(wildcard $(SRCDIR)/ciopt/reporting/*.c) \
              $(wildcard $(SRCDIR)/ciopt/parser/*.c) \
              $(SRCDIR)/ciopt/api.c \
              $(SRCDIR)/ciopt/config.c

CIOPT_OBJS := $(patsubst $(SRCDIR)/%.c,$(BUILDDIR)/%.o,$(CIOPT_SRCS))

# Tree-sitter objects
TS_OBJ := $(BUILDDIR)/vendor/tree-sitter-lib.o
TS_C_OBJ := $(BUILDDIR)/vendor/tree-sitter-c.o

CLI_SRC := $(SRCDIR)/main.c
CLI_OBJ := $(BUILDDIR)/main.o

# OS-specific commands and settings
ifeq ($(OS),Windows_NT)
    EXE := .exe
    RUN_TEST_VECTOR := $(BUILDDIR)\tests\test_vector$(EXE)
    RUN_TEST_ANALYZER := $(BUILDDIR)\tests\test_analyzer$(EXE)
    CLEAN_CMD = \
        if exist "$(BUILDDIR)" rmdir /s /q "$(BUILDDIR)" && \
        if exist "$(CLI_BIN)$(EXE)" del "$(CLI_BIN)$(EXE)" && \
        if exist "report.html" del "report.html"
    DIRS_CMD = \
        if not exist "$(BUILDDIR)\ciopt\utils" mkdir "$(BUILDDIR)\ciopt\utils" && \
        if not exist "$(BUILDDIR)\ciopt\analyzer" mkdir "$(BUILDDIR)\ciopt\analyzer" && \
        if not exist "$(BUILDDIR)\ciopt\reporting" mkdir "$(BUILDDIR)\ciopt\reporting" && \
        if not exist "$(BUILDDIR)\ciopt\parser" mkdir "$(BUILDDIR)\ciopt\parser" && \
        if not exist "$(BUILDDIR)\vendor" mkdir "$(BUILDDIR)\vendor" && \
        if not exist "$(BUILDDIR)\tests" mkdir "$(BUILDDIR)\tests"
else
    EXE :=
    RUN_TEST_VECTOR := ./$(BUILDDIR)/tests/test_vector
    RUN_TEST_ANALYZER := ./$(BUILDDIR)/tests/test_analyzer
    CLEAN_CMD = rm -rf build build-debug ciopt ciopt-debug ciopt_report.html
    DIRS_CMD = mkdir -p $(BUILDDIR)/ciopt/utils $(BUILDDIR)/ciopt/analyzer $(BUILDDIR)/ciopt/reporting $(BUILDDIR)/ciopt/parser $(BUILDDIR)/vendor $(BUILDDIR)/tests
endif

# Compiler flags
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -MMD -MP
CFLAGS += -I$(SRCDIR) $(TS_INCLUDE)
CFLAGS += -D_POSIX_C_SOURCE=200809L
CFLAGS += -D_DEFAULT_SOURCE
CFLAGS += -DHAVE_TREE_SITTER=1

# Release flags
RELEASE_CFLAGS := -O2 -DNDEBUG

# Debug flags
DEBUG_CFLAGS := -O1 -g3 -DCIOPT_DEBUG -fsanitize=address,undefined -fno-omit-frame-pointer

ifeq ($(DEBUG),1)
    CFLAGS += $(DEBUG_CFLAGS)
else
    CFLAGS += $(RELEASE_CFLAGS)
endif

.PHONY: all debug test test-debug clean help dirs

all: dirs $(CLI_BIN)$(EXE)
	@echo ""
	@echo "Build successful! Run 'make help' for a quick start guide."

# Debug build with address and undefined-behaviour sanitizers
debug:
	$(MAKE) DEBUG=1 all

# Run the test suite against the sanitized build
test-debug:
	$(MAKE) DEBUG=1 test

# Test build & execute
PYTHON ?= python3

test: all $(BUILDDIR)/tests/test_vector$(EXE) $(BUILDDIR)/tests/test_analyzer$(EXE)
	$(RUN_TEST_VECTOR)
	$(RUN_TEST_ANALYZER)
	$(PYTHON) tests/run_corpus.py ./$(CLI_BIN)$(EXE)
	$(PYTHON) tests/run_cli.py ./$(CLI_BIN)$(EXE)

$(BUILDDIR)/tests/test_vector$(EXE): tests/test_vector.c $(CIOPT_OBJS) $(TS_OBJ) $(TS_C_OBJ)
	$(CC) $(CFLAGS) $(filter %.c %.o,$^) -o $@

$(BUILDDIR)/tests/test_analyzer$(EXE): tests/test_analyzer.c $(CIOPT_OBJS) $(TS_OBJ) $(TS_C_OBJ)
	$(CC) $(CFLAGS) $(filter %.c %.o,$^) -o $@

# Create build directories
dirs:
	$(DIRS_CMD)

# Build rules
# Depending on the Makefile rebuilds objects left over from an older version
$(BUILDDIR)/%.o: $(SRCDIR)/%.c Makefile
	$(CC) $(CFLAGS) -c $< -o $@

# Tree-sitter library
$(TS_OBJ): $(TS_SRC)
	$(CC) $(CFLAGS) -I$(TS_DIR)/lib/src -c $< -o $@

# Tree-sitter C grammar
$(TS_C_OBJ): $(TS_C_SRC)
	$(CC) $(CFLAGS) -I$(TS_C_DIR)/src -c $< -o $@

$(CLI_OBJ): $(CLI_SRC) Makefile
	$(CC) $(CFLAGS) -c $< -o $@

$(CLI_BIN)$(EXE): $(CIOPT_OBJS) $(TS_OBJ) $(TS_C_OBJ) $(CLI_OBJ)
	$(CC) $(CFLAGS) $(filter %.c %.o,$^) -o $@

clean:
	$(CLEAN_CMD)

help:
	@echo "========================================="
	@echo "  Welcome to CiOpt - C Complexity Analyzer"
	@echo "========================================="
	@echo ""
	@echo "Usage:"
	@echo "  ./$(CLI_BIN)$(EXE) analyze <file_or_directory> [options]"
	@echo "  ./$(CLI_BIN)$(EXE) --help                      Show all CLI options"
	@echo ""
	@echo "Examples:"
	@echo "  ./$(CLI_BIN)$(EXE) analyze examples/Stress_again.c -v"
	@echo "  ./$(CLI_BIN)$(EXE) analyze src/ --verbose"
	@echo ""
	@echo "Make Targets:"
	@echo "  make clean   Remove build artifacts"
	@echo "  make debug   Build with debug symbols"
	@echo "  make test    Run unit tests"

# Header dependencies written by -MMD
-include $(wildcard $(BUILDDIR)/*.d $(BUILDDIR)/*/*.d $(BUILDDIR)/*/*/*.d)

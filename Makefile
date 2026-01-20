CC = gcc
CFLAGS = -Wall

# Debugger files.
DEBUGGER = Src/debugger
DEBUGGER_SRC = Src/core.c

# Test files.
TEST_SRC = Test/test_hello.c
TEST_STATIC = Test/test_hello_static
TEST_DYNAMIC = Test/test_hello_dynamic

.PHONY: all clean run tests build

all: $(DEBUGGER)

$(DEBUGGER): $(DEBUGGER_SRC)
	$(CC) $(CFLAGS) -o $(DEBUGGER) $(DEBUGGER_SRC)

# Compile tests.
tests: $(TEST_STATIC) $(TEST_DYNAMIC)

$(TEST_STATIC): $(TEST_SRC)
	$(CC) $(CFLAGS) -static -o $(TEST_STATIC) $(TEST_SRC)

$(TEST_DYNAMIC): $(TEST_SRC)
	$(CC) $(CFLAGS) -o $(TEST_DYNAMIC) $(TEST_SRC)

# Build the debugger and the tests.
build: $(DEBUGGER) tests

# Removes all the binaries.
clean: 
	rm -f $(DEBUGGER) $(TEST_STATIC) $(TEST_DYNAMIC)

CC = gcc
CXX = g++
CFLAGS = -Wall
CXXFLAGS = -Wall

# Debugger files.
DEBUGGER = Src/debugger
DEBUGGER_SRC = Src/core.c
DEBUGGER_SRC_CPP = Src/control.cpp
DEBUGGER_SRC_C = Src/link.c
DEBUGGER_TUI = Src/tui_interface.c

# Test files.
TEST_SRC = Test/test_hello.c
TEST_STATIC = Test/test_hello_static
TEST_DYNAMIC = Test/test_hello_dynamic
TEST_ATTACH = Test/test_attach
TEST_ATTACH_GLOBAL = Test/test_attach_global


all: $(DEBUGGER)

$(DEBUGGER): $(DEBUGGER_SRC) $(DEBUGGER_SRC_CPP) $(DEBUGGER_SRC_C) $(DEBUGGER_TUI)
	$(CXX) $(CFLAGS) -o $(DEBUGGER) $(DEBUGGER_SRC) $(DEBUGGER_SRC_C) $(DEBUGGER_SRC_CPP) $(DEBUGGER_TUI) -lncurses

# Compile tests.
tests: $(TEST_STATIC) $(TEST_DYNAMIC) $(TEST_ATTACH) $(TEST_ATTACH_GLOBAL)

$(TEST_STATIC): $(TEST_SRC)
	$(CC) $(CFLAGS) -g -gdwarf-4 -static -o $(TEST_STATIC) $(TEST_SRC)

$(TEST_DYNAMIC): $(TEST_SRC)
	$(CC) $(CFLAGS) -g -gdwarf-4 -o $(TEST_DYNAMIC) $(TEST_SRC)

$(TEST_ATTACH): Test/test_attach.c                                                                       
	$(CC) $(CFLAGS) -g -gdwarf-4 -o $(TEST_ATTACH) Test/test_attach.c

$(TEST_ATTACH_GLOBAL): Test/test_attach_global.c             
	$(CC) $(CFLAGS) -g -gdwarf-4 -o $(TEST_ATTACH_GLOBAL) Test/test_attach_global.c 

# Build the debugger and the tests.
build: $(DEBUGGER) tests


# Removes all the binaries.
clean:
	rm -f $(DEBUGGER) $(TEST_STATIC) $(TEST_DYNAMIC) $(TEST_ATTACH) $(TEST_ATTACH_GLOBAL)

CC32 ?= gcc
CC64 ?= x86_64-w64-mingw32-gcc

COMMON_FLAGS = -Wall -Wextra
RELEASE_FLAGS = $(COMMON_FLAGS) -O2 -DNDEBUG
DEBUG_FLAGS = $(COMMON_FLAGS) -g -O0

LDFLAGS = -lkernel32

SRCS = injector.c

TARGET32 = injector32.exe
TARGET64 = injector64.exe
TARGET32_DBG = injector32-debug.exe
TARGET64_DBG = injector64-debug.exe

.PHONY: all release debug clean x86 x64

all: release debug

release: $(TARGET32) $(TARGET64)

debug: $(TARGET32_DBG) $(TARGET64_DBG)

x86: $(TARGET32) $(TARGET32_DBG)

x64: $(TARGET64) $(TARGET64_DBG)

$(TARGET32): $(SRCS) injector.h
	$(CC32) -m32 $(RELEASE_FLAGS) -o $(TARGET32) $(SRCS) $(LDFLAGS)

$(TARGET64): $(SRCS) injector.h
	$(CC64) -m64 -DWIN64 $(RELEASE_FLAGS) -o $(TARGET64) $(SRCS) $(LDFLAGS)

$(TARGET32_DBG): $(SRCS) injector.h
	$(CC32) -m32 $(DEBUG_FLAGS) -o $(TARGET32_DBG) $(SRCS) $(LDFLAGS)

$(TARGET64_DBG): $(SRCS) injector.h
	$(CC64) -m64 -DWIN64 $(DEBUG_FLAGS) -o $(TARGET64_DBG) $(SRCS) $(LDFLAGS)

clean:
	-del /Q /F $(TARGET32) $(TARGET64) $(TARGET32_DBG) $(TARGET64_DBG) 2>NUL || rm -f $(TARGET32) $(TARGET64) $(TARGET32_DBG) $(TARGET64_DBG)

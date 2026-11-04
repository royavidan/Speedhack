CC32 ?= gcc
CC64 ?= x86_64-w64-mingw32-gcc

COMMON_FLAGS = -Wall -Wextra -Wno-unknown-pragmas -DBUILDING_SPEEDHACK_DLL
RELEASE_FLAGS = $(COMMON_FLAGS) -O2 -DNDEBUG
DEBUG_FLAGS = $(COMMON_FLAGS) -g -O0

LDFLAGS = -static-libgcc -luser32 -lkernel32
LDFLAGS32 = $(LDFLAGS) -Wl,--kill-at
LDFLAGS64 = $(LDFLAGS) -Wl,--image-base,0x64000000 -Wl,--disable-high-entropy-va

SRCS = common.c speedhack.c GetDoubleClickTime.c GetSystemTime.c GetTickCount.c GetTickCount64.c QueryPerformanceCounter.c

TARGET32 = speedhack32.dll
TARGET64 = speedhack64.dll
TARGET32_DBG = speedhack32-debug.dll
TARGET64_DBG = speedhack64-debug.dll

.PHONY: all release debug clean x86 x64

all: release debug

release: $(TARGET32) $(TARGET64)

debug: $(TARGET32_DBG) $(TARGET64_DBG)

x86: $(TARGET32) $(TARGET32_DBG)

x64: $(TARGET64) $(TARGET64_DBG)

$(TARGET32): $(SRCS) common.h
	$(CC32) -shared -m32 $(RELEASE_FLAGS) -o $(TARGET32) $(SRCS) $(LDFLAGS32)

$(TARGET64): $(SRCS) common.h
	$(CC64) -shared -m64 -DWIN64 $(RELEASE_FLAGS) -o $(TARGET64) $(SRCS) $(LDFLAGS64)

$(TARGET32_DBG): $(SRCS) common.h
	$(CC32) -shared -m32 $(DEBUG_FLAGS) -o $(TARGET32_DBG) $(SRCS) $(LDFLAGS32)

$(TARGET64_DBG): $(SRCS) common.h
	$(CC64) -shared -m64 -DWIN64 $(DEBUG_FLAGS) -o $(TARGET64_DBG) $(SRCS) $(LDFLAGS64)

clean:
	-del /Q /F $(TARGET32) $(TARGET64) $(TARGET32_DBG) $(TARGET64_DBG) 2>NUL || rm -f $(TARGET32) $(TARGET64) $(TARGET32_DBG) $(TARGET64_DBG)

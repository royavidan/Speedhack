CC = x86_64-w64-mingw32-gcc
WINDRES = llvm-windres

COMMON_FLAGS = -Wall -Wextra
RELEASE_FLAGS = $(COMMON_FLAGS) -O2 -DNDEBUG -mwindows
DEBUG_FLAGS = $(COMMON_FLAGS) -g -O0 -mconsole

LDFLAGS = -luser32 -lgdi32 -lshell32 -ladvapi32 -ldwmapi -lkernel32

SRCS = main.c hashmap.c overlay.c notify_icon.c agy_helper.c config.c
HEADERS = hashmap.h overlay.h notify_icon.h agy_helper.h config.h resource.h ../Injector/injector.h
RES_OBJ = resource.o

TARGET = speedhack.exe
TARGET_DBG = speedhack-debug.exe

.PHONY: all release debug clean

all: debug release

release: $(TARGET)

debug: $(TARGET_DBG)

$(RES_OBJ): resource.rc resource.h app.manifest icon.ico
	$(WINDRES) -F pe-x86-64 resource.rc -o $(RES_OBJ)

$(TARGET): $(SRCS) $(HEADERS) $(RES_OBJ)
	-if exist $(TARGET) move /Y $(TARGET) $(TARGET).old >NUL 2>NUL
	-del /Q /F $(TARGET) $(TARGET).old 2>NUL
	$(CC) $(RELEASE_FLAGS) -o $(TARGET) $(SRCS) $(RES_OBJ) $(LDFLAGS)

$(TARGET_DBG): $(SRCS) $(HEADERS) $(RES_OBJ)
	-if exist $(TARGET_DBG) move /Y $(TARGET_DBG) $(TARGET_DBG).old >NUL 2>NUL
	-del /Q /F $(TARGET_DBG) $(TARGET_DBG).old 2>NUL
	$(CC) $(DEBUG_FLAGS) -o $(TARGET_DBG) $(SRCS) $(RES_OBJ) $(LDFLAGS)

clean:
	-if exist $(TARGET) move /Y $(TARGET) $(TARGET).old >NUL 2>NUL
	-if exist $(TARGET_DBG) move /Y $(TARGET_DBG) $(TARGET_DBG).old >NUL 2>NUL
	-del /Q /F $(TARGET) $(TARGET_DBG) $(TARGET).old $(TARGET_DBG).old $(RES_OBJ) 2>NUL || rm -f $(TARGET) $(TARGET_DBG) $(TARGET).old $(TARGET_DBG).old $(RES_OBJ)

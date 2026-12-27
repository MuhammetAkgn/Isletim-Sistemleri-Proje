CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic -pthread
ifeq ($(OS),Windows_NT)
EXE = .exe
endif
TARGET = sistem$(EXE)
SOURCES = $(wildcard src/*.c src/common/*.c)

all: $(TARGET)

$(TARGET): $(SOURCES) src/common/system.h
	$(CC) $(CFLAGS) $(SOURCES) -o $@

clean:
ifeq ($(OS),Windows_NT)
	-del /Q sistem.exe
else
	rm -f sistem
endif

.PHONY: all clean

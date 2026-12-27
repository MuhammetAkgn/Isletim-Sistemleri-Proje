# İşletim Sistemleri Dönem Projesi
#
#   make            sistem programını derler
#   make ornek      yönergedeki örnek yapılandırmayı çalıştırır (20 sn)
#   make deneyler   beş deneyi 60'ar saniye çalıştırır (yaklaşık 5 dk)
#   make clean      derlenen programı siler

CC = gcc
CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -O2 -Wall -Wextra -Wpedantic -pthread
ifeq ($(OS),Windows_NT)
EXE = .exe
endif
TARGET = sistem$(EXE)
SOURCES = $(wildcard src/*.c src/common/*.c)
HEADERS = $(wildcard src/*.h src/common/*.h)

all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	$(CC) $(CFLAGS) $(SOURCES) -o $@

ornek: $(TARGET)
	./$(TARGET) config/ornek.txt logs/ornek.txt

deneyler: $(TARGET)
	./$(TARGET) config/deney1.txt logs/deney1.txt
	./$(TARGET) config/deney2.txt logs/deney2.txt
	./$(TARGET) config/deney3.txt logs/deney3.txt
	./$(TARGET) config/deney4.txt logs/deney4.txt
	./$(TARGET) config/deney5.txt logs/deney5.txt

# Unix kabuğunda rm, rm bulunmayan Windows cmd ortamında del çalışır.
clean:
	rm -f $(TARGET) || del /Q $(TARGET)

.PHONY: all ornek deneyler clean

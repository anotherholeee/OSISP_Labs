# Makefile для лабораторной работы №1
# Полностью соответствует требованиям методички ОСиСП

# Компилятор
CC = gcc

# Исходные файлы
SRCS = src/dirwalk.c

# Имя исполняемого файла
TARGET = dirwalk

# Каталоги для сборки
DEBUG_DIR = build/debug
RELEASE_DIR = build/release

# Режим сборки (по умолчанию debug)
MODE ?= debug

# Флаги для разных режимов (строго по пункту 7 методички)
ifeq ($(MODE),debug)
    CFLAGS = -g -ggdb -std=c11 -pedantic -W -Wall -Wextra
    BUILD_DIR = $(DEBUG_DIR)
else ifeq ($(MODE),release)
    CFLAGS = -std=c11 -pedantic -W -Wall -Wextra -Werror
    BUILD_DIR = $(RELEASE_DIR)
else
    $(error Ошибка: используйте MODE=debug или MODE=release)
endif

# Цель all - сборка проекта целиком (пункт 12)
all: $(BUILD_DIR)/$(TARGET)

# Правило создания исполняемого файла
$(BUILD_DIR)/$(TARGET): $(SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $<

# Правило создания каталога для сборки
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Цель clean - очистка от результатов сборки и временных файлов (пункт 12)
clean:
	rm -rf $(DEBUG_DIR) $(RELEASE_DIR)
	rm -f $(SRCS:.c=.o)
	rm -f *~ *.tmp *.swp
	rm -f src/*~ src/*.tmp src/*.swp
	find . -name "*.o" -type f -delete
	find . -name "*.tmp" -type f -delete
	find . -name "*~" -type f -delete
	find . -name "*.swp" -type f -delete
	@echo "Проект очищен"

# Цели, которые не являются файлами (пункт 12)
.PHONY: all clean
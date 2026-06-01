#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>         // доступ к API операционной системы POSIX (getopt)
#include <dirent.h>          // для работы с директориями
#include <sys/stat.h>        // получение информации о файлах
#include <limits.h> 
#include <locale.h>
#include <errno.h>           // индикация ошибок
#include <getopt.h>          // парсер аргументов командной строки в стиле POSIX 
#include <linux/limits.h>

#define _XOPEN_SOURCE 700    // максимальная длина пути в системе

void show_help(const char *program_name) {
    fprintf(stderr, "Использование: %s [-l] [-d] [-f] [-s] [каталог]\n", program_name);
    fprintf(stderr, "Параметры:\n");
    fprintf(stderr, "  -l отображать только символические ссылки\n");
    fprintf(stderr, "  -d отображать только каталоги\n");
    fprintf(stderr, "  -f отображать только обычные файлы\n");
    fprintf(stderr, "  -s сортировать результаты\n");
}

typedef struct {
    char **items;            // массив строк с путями
    int count;               // сколько добавили
    int capacity;            // сколько выделено памяти
} PathArray;

typedef struct {              // настройки фильтрации
    int only_symlinks; 
    int only_dirs; 
    int only_files; 
    int sort_results; 
} FilterSettings;

void add_path(PathArray *array, const char *path) {    // добавляет путь в массив
    if (array->count == array->capacity) {  
        int new_capacity = array->capacity ? array->capacity * 2 : 32;
        char **temp = realloc(array->items, new_capacity * sizeof(char *));
        
        if (!temp) {
            fprintf(stderr, "Ошибка: не удалось выделить память\n");
            exit(EXIT_FAILURE);
        }
        
        array->items = temp;
        array->capacity = new_capacity;
    }
    
    array->items[array->count] = strdup(path);    // создать копию строки
    
    if (!array->items[array->count]) {
        fprintf(stderr, "Ошибка: не удалось скопировать строку\n");
        exit(EXIT_FAILURE);
    }
    
    array->count++;
}

void free_path_array(PathArray *array) {
    for (int i = 0; i < array->count; i++)
        free(array->items[i]);
    free(array->items);
}

int compare_strings(const void *a, const void *b) {
    return strcoll(*(const char **)a, *(const char **)b);
}

int matches_filter(const struct stat *file_info, const FilterSettings *settings) {
    // подходит ли файл под критерии фильтрации
    
    if (settings->only_symlinks || settings->only_dirs || settings->only_files) {
        if (settings->only_symlinks && S_ISLNK(file_info->st_mode))
            return 1;
        if (settings->only_dirs && S_ISDIR(file_info->st_mode))
            return 1;
        if (settings->only_files && S_ISREG(file_info->st_mode))
            return 1;
        return 0; 
    }
    return 1; 
}

void explore_directory(const char *dir_path, const FilterSettings *settings, PathArray *array) {
    DIR *dir = opendir(dir_path);    // открытие директории
    
    if (!dir) {
        fprintf(stderr, "Ошибка: не удалось открыть каталог '%s': %s\n", 
                dir_path, strerror(errno));
        return;
    }
    
    struct dirent *entry;
    char full_path[PATH_MAX];
    struct stat file_info;
    
    while ((entry = readdir(dir))) {    // читаем каждый элемент 
        // пропускаем текущую и родительскую директории
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
            continue;
        
        // собираем полный путь
        snprintf(full_path, PATH_MAX, "%s/%s", dir_path, entry->d_name);
        
        // информация о файле (lstat не переходит по ссылкам)
        if (lstat(full_path, &file_info) == -1) {
            fprintf(stderr, "Ошибка lstat для '%s': %s\n", full_path, strerror(errno));
            continue;
        }
        
        // если подходит под фильтр, добавляем
        if (matches_filter(&file_info, settings))
            add_path(array, full_path);
        
        // если это директория, рекурсивно заходим в нее
        if (S_ISDIR(file_info.st_mode))
            explore_directory(full_path, settings, array);
    }
    3
    closedir(dir); 
}

int main(int argc, char **argv) {
    setlocale(LC_COLLATE, "");
    
    FilterSettings settings = {0};
    int option;
    
    // разбор аргументов командной строки
    while ((option = getopt(argc, argv, "ldfs")) != -1) {
        switch (option) {
            case 'l': 
                settings.only_symlinks = 1; 
                break;
            case 'd': 
                settings.only_dirs = 1; 
                break;
            case 'f': 
                settings.only_files = 1; 
                break;
            case 's': 
                settings.sort_results = 1; 
                break;
            default:
                show_help(argv[0]);
                return EXIT_FAILURE;
        }
    }
    
    // стартовая директория
    const char *start_dir = (optind < argc) ? argv[optind] : ".";
    
    PathArray array = {0};
    
    // проверяем стартовую директорию
    struct stat file_info;
    if (lstat(start_dir, &file_info) == -1) {
        fprintf(stderr, "Ошибка lstat для '%s': %s\n", start_dir, strerror(errno));
        return EXIT_FAILURE;
    }
    
    if (matches_filter(&file_info, &settings))
        add_path(&array, start_dir);
    
    if (S_ISDIR(file_info.st_mode))
        explore_directory(start_dir, &settings, &array);
    
    // сортировка
    if (settings.sort_results)
        qsort(array.items, array.count, sizeof(char *), compare_strings);
    
    // вывод результатов
    for (int i = 0; i < array.count; i++)
        puts(array.items[i]);
    
    free_path_array(&array);
    return EXIT_SUCCESS;
}
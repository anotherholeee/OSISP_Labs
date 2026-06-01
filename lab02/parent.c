#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <ctype.h>

#define MAX_ENV 100
#define MAX_LINE 256

extern char **environ;

// функция при сортировке (LC_COLLATE=C) побайтово сравниевает строки
int compare_strings(const void *a, const void *b) {

    return strcmp(*(const char **)a, *(const char **)b);

}
// функция для сортировки окружения
void sort_environment(char **env, int count) {

    qsort(env, count, sizeof(char *), compare_strings);

}
// функция для чтения файла env и создания сокращенной среды
char **create_environment(const char *filename) {

    FILE *f = fopen(filename, "r");
    if (!f) {
        perror("Не удалось открыть файл env");
        return NULL;
    }
    
    char **new_env = malloc((MAX_ENV + 1) * sizeof(char *));
    if (!new_env) {
        fclose(f);
        return NULL;
    }
    
    char line[MAX_LINE];
    int count = 0;
    
    while (fgets(line, sizeof(line), f) && count < MAX_ENV) {
        
        line[strcspn(line, "\n")] = 0;
        
        char *value = getenv(line);
        if (value) {
            // формируем строку имя=значение
            char *env_var = malloc(strlen(line) + strlen(value) + 2);
            sprintf(env_var, "%s=%s", line, value);
            new_env[count++] = env_var;
        }
    }
    
    new_env[count] = NULL;
    fclose(f);
    return new_env;

}
// функция для вывода окружения
void print_environment(char **env) {
    
    int count = 0;
    while (env[count] != NULL) {
        count++;
    }
    
    sort_environment(env, count);
    
    for (int i = 0; i < count; i++) {
        printf("%s\n", env[i]);
    }
}

int main() {
    
    printf("=== Окружение родительского процесса (отсортировано) ===\n");
    
    // подсчитываем количество переменных в environ
    int env_count = 0;
    while (environ[env_count] != NULL) {
        env_count++;
    }
    
    // создаем копию для сортировки
    char **env_copy = malloc((env_count + 1) * sizeof(char *));
    for (int i = 0; i < env_count; i++) {
        env_copy[i] = environ[i];
    }
    env_copy[env_count] = NULL;
    
    print_environment(env_copy);
    free(env_copy);
    
    printf("\n=== Создание сокращенной среды из файла env ===\n");

    char **child_env = create_environment("env");
    if (!child_env) {

        fprintf(stderr, "Ошибка создания среды для дочернего процесса\n");
        return 1;

    }
    
    // выводим созданную среду для проверки
    printf("Сокращенная среда:\n");
    for (int i = 0; child_env[i] != NULL; i++) {

        printf("  %s\n", child_env[i]);

    }
    // получаем путь к программе child
    char *child_path = getenv("CHILD_PATH");
    if (!child_path) {

        child_path = ".";

    }
    // формируем полный путь к программе child
    char child_fullpath[MAX_LINE];
    snprintf(child_fullpath, sizeof(child_fullpath), "%s/child", child_path);
    
    printf("\n=== Управление дочерними процессами ===\n");
    printf("Команды: '+' - child через environ, '*' - child через envp, 'q' - выход\n");
    
    int child_counter = 0;
    char command;
    
    while (1) {
        printf("\nВведите команду: ");
        command = getchar();

        while (getchar() != '\n');
        
        if (command == 'q') {
            while (waitpid(-1, NULL, 0) > 0);
            break;
        }
        
        if (command == '+' || command == '*') {
            // формируем имя для дочернего процесса
            char child_name[20];
            snprintf(child_name, sizeof(child_name), "child_%02d", child_counter++);
            
            // создаем аргументы для execve
            char *argv_child[] = {

                child_name,           
                command == '+' ? "+" : "*",  
                NULL                 

            };
            
            pid_t pid = fork();
            
            if (pid == -1) {

                perror("fork");
                continue;

            }
            
            if (pid == 0) {
                
                execve(child_fullpath, argv_child, child_env);
                
                perror("execve");
                exit(1);

            } else {
                
                printf("Запущен дочерний процесс %s с PID %d\n", child_name, pid);

            }
        } else {

            printf("Неизвестная команда. Используйте '+', '*' или 'q'\n");

        }
    }
    
    for (int i = 0; child_env[i] != NULL; i++) {

        free(child_env[i]);

    }

    free(child_env);
    
    printf("Программа завершена\n");
    return 0;
    
}
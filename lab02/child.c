#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>

extern char **environ;  

int main(int argc, char *argv[], char *envp[]) {

    printf("Имя: %s, PID: %d, PPID: %d\n", argv[0], getpid(), getppid());
    
    if (argc > 1 && argv[1][0] == '+') {
        printf("Доступ к среде через environ:\n");
        char **env = environ;
        while (*env != NULL) {
            printf("%s\n", *env);
            env++;
        }
    } else {
        printf("Доступ к среде через envp (3-й параметр main):\n");
        char **env = envp;
        while (*env != NULL) {
            printf("%s\n", *env);
            env++;
        }
    }
    
    return 0;
}
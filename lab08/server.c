#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <limits.h>
#include <stdarg.h>

#define BUFFER_SIZE 4096
#define MAX_CLIENTS 100
#define MAX_PATH 4096
#define MAX_DIR_ENTRIES 4096

typedef struct {
    int client_fd;
    char root_dir[MAX_PATH];
    char current_dir[MAX_PATH];
    pthread_t thread_id;
} client_info_t;

typedef struct {
    char name[NAME_MAX + 1];
} dir_entry_t;

static int path_under_root(const char *resolved, const char *root) {
    size_t n = strlen(root);
    if (strcmp(resolved, root) == 0) {
        return 1;
    }
    if (strncmp(resolved, root, n) != 0) {
        return 0;
    }
    return resolved[n] == '/';
}

static void abs_to_rel(const client_info_t *c, const char *abs, char *rel, size_t relsz) {
    size_t n = strlen(c->root_dir);
    if (strncmp(abs, c->root_dir, n) != 0) {
        snprintf(rel, relsz, "%s", abs);
        return;
    }
    if (abs[n] == '\0') {
        rel[0] = '\0';
        return;
    }
    const char *p = abs + n;
    if (*p == '/') {
        p++;
    }
    snprintf(rel, relsz, "%s", p);
}

static void format_list_target_display(const client_info_t *c, const char *abs_resolved,
                                       char *out, size_t outsz) {
    char rel[MAX_PATH];
    abs_to_rel(c, abs_resolved, rel, sizeof(rel));
    if (rel[0] == '\0') {
        snprintf(out, outsz, "/");
        return;
    }
    if (strchr(rel, '/') != NULL) {
        snprintf(out, outsz, "%s", rel);
    } else {
        snprintf(out, outsz, "/%s", rel);
    }
}

static void copy_parent_dir(const char *path, char *parent, size_t psz) {
    snprintf(parent, psz, "%s", path);
    char *slash = strrchr(parent, '/');
    if (slash && slash != parent) {
        *slash = '\0';
    } else {
        parent[0] = '\0';
    }
}

static void get_timestamp(char *timestamp, size_t size) {
    struct timespec ts;
    struct tm tm;

    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);

    snprintf(timestamp, size, "%04d.%02d.%02d-%02d:%02d:%02d.%03ld",
             tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
             tm.tm_hour, tm.tm_min, tm.tm_sec,
             ts.tv_nsec / 1000000);
}

static void log_message(const char *format, ...) {
    char timestamp[64];
    va_list args;

    get_timestamp(timestamp, sizeof(timestamp));
    printf("%s ", timestamp);

    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    printf("\n");
    fflush(stdout);
}

static const char *info_file_body(void) {
    return "Вас приветсвует учебный сервер 'myserver'\n"
           "Доступные команды:\n"
           "  ECHO  — эхо-запрос (текст возвращается без изменений)\n"
           "  QUIT  — завершение сеанса\n"
           "  INFO  — информация о сервере (этот текст)\n"
           "  CD    — смена текущего каталога в дереве корня\n"
           "  LIST  — список файлов и каталогов в текущем каталоге\n";
}

static void get_prompt_label(const client_info_t *c, char *label, size_t size) {
    if (strcmp(c->current_dir, c->root_dir) == 0) {
        label[0] = '\0';
        return;
    }
    abs_to_rel(c, c->current_dir, label, size);
}

static int cmp_entry(const void *a, const void *b) {
    const dir_entry_t *ea = a;
    const dir_entry_t *eb = b;
    return strcmp(ea->name, eb->name);
}

static int change_directory(client_info_t *client, const char *new_path) {
    char full_path[MAX_PATH * 2];
    char resolved_path[MAX_PATH];

    if (new_path == NULL || strlen(new_path) == 0) {
        strcpy(client->current_dir, client->root_dir);
        return 0;
    }

    if (new_path[0] == '/') {
        snprintf(full_path, sizeof(full_path), "%s%s", client->root_dir, new_path);
    } else {
        snprintf(full_path, sizeof(full_path), "%s/%s", client->current_dir, new_path);
    }

    full_path[sizeof(full_path) - 1] = '\0';

    if (realpath(full_path, resolved_path) == NULL) {
        return -1;
    }

    if (!path_under_root(resolved_path, client->root_dir)) {
        return -1;
    }

    DIR *dir = opendir(resolved_path);
    if (dir == NULL) {
        return -1;
    }
    closedir(dir);

    strcpy(client->current_dir, resolved_path);
    return 0;
}

static void append_line(char *buffer, size_t bufsize, const char *line) {
    size_t len = strlen(buffer);
    size_t add = strlen(line);
    if (len + add + 1 >= bufsize) {
        return;
    }
    memcpy(buffer + len, line, add + 1);
}

static void handle_list(client_info_t *client, char *response, size_t size) {
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    char full_path[MAX_PATH * 2];
    char buffer[BUFFER_SIZE] = "";
    char line[BUFFER_SIZE];
    dir_entry_t entries[MAX_DIR_ENTRIES];
    int nent = 0;

    dir = opendir(client->current_dir);
    if (dir == NULL) {
        snprintf(response, size, "ОШИБКА: не удалось открыть каталог\n");
        return;
    }

    while ((entry = readdir(dir)) != NULL && nent < MAX_DIR_ENTRIES) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        strncpy(entries[nent].name, entry->d_name, sizeof(entries[nent].name) - 1);
        entries[nent].name[sizeof(entries[nent].name) - 1] = '\0';
        nent++;
    }
    closedir(dir);

    qsort(entries, (size_t)nent, sizeof(entries[0]), cmp_entry);

    for (int i = 0; i < nent; i++) {
        snprintf(full_path, sizeof(full_path), "%s/%s", client->current_dir, entries[i].name);

        if (lstat(full_path, &st) != 0) {
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            snprintf(line, sizeof(line), "%s/\n", entries[i].name);
        } else if (S_ISLNK(st.st_mode)) {
            char tbuf[MAX_PATH];
            ssize_t len = readlink(full_path, tbuf, sizeof(tbuf) - 1);
            if (len < 0) {
                snprintf(line, sizeof(line), "%s --> ?\n", entries[i].name);
            } else {
                tbuf[len] = '\0';
                char join[MAX_PATH * 2];
                if (tbuf[0] == '/') {
                    snprintf(join, sizeof(join), "%s", tbuf);
                } else {
                    char parent[MAX_PATH];
                    copy_parent_dir(full_path, parent, sizeof(parent));
                    snprintf(join, sizeof(join), "%s/%s", parent, tbuf);
                }

                struct stat st_first;
                int lr = lstat(join, &st_first);
                const char *arrow = "-->";
                if (lr == 0 && S_ISLNK(st_first.st_mode)) {
                    arrow = "-->>";
                }

                char disp[MAX_PATH];
                char resolved[MAX_PATH];
                if (realpath(join, resolved) != NULL && path_under_root(resolved, client->root_dir)) {
                    format_list_target_display(client, resolved, disp, sizeof(disp));
                } else if (lr == 0) {
                    format_list_target_display(client, join, disp, sizeof(disp));
                } else {
                    snprintf(disp, sizeof(disp), "%s", tbuf);
                }

                snprintf(line, sizeof(line), "%.*s %s %.*s\n",
                         NAME_MAX, entries[i].name, arrow,
                         (int)(sizeof(line) - NAME_MAX - 16), disp);
            }
        } else {
            snprintf(line, sizeof(line), "%s\n", entries[i].name);
        }
        append_line(buffer, sizeof(buffer), line);
    }

    if (strlen(buffer) == 0) {
        response[0] = '\0';
    } else {
        snprintf(response, size, "%s", buffer);
    }
}

static void handle_info(char *response, size_t size) {
    snprintf(response, size, "%s", info_file_body());
}

static void handle_echo(const char *args, char *response, size_t size) {
    if (args == NULL || strlen(args) == 0) {
        snprintf(response, size, "\n");
    } else {
        snprintf(response, size, "%s\n", args);
    }
}

static int process_command(client_info_t *client, const char *command, char *response, size_t size) {
    char cmd[32];
    char args[BUFFER_SIZE];

    if (sscanf(command, "%31s", cmd) != 1) {
        response[0] = '\0';
        return 0;
    }

    const char *args_start = command + strlen(cmd);
    while (*args_start == ' ') {
        args_start++;
    }
    strncpy(args, args_start, sizeof(args) - 1);
    args[sizeof(args) - 1] = '\0';

    size_t args_len = strlen(args);
    if (args_len >= 2 && args[0] == '"' && args[args_len - 1] == '"') {
        size_t inner = args_len - 2;
        memmove(args, args + 1, inner);
        args[inner] = '\0';
    }

    if (strcasecmp(cmd, "QUIT") == 0) {
        snprintf(response, size, "BYE\n");
        return 1;
    }
    if (strcasecmp(cmd, "ECHO") == 0) {
        handle_echo(args, response, size);
    } else if (strcasecmp(cmd, "INFO") == 0) {
        handle_info(response, size);
    } else if (strcasecmp(cmd, "LIST") == 0 || strcasecmp(cmd, "LS") == 0) {
        handle_list(client, response, size);
    } else if (strcasecmp(cmd, "CD") == 0) {
        if (change_directory(client, args) != 0) {
            response[0] = '\0';
        } else {
            response[0] = '\0';
        }
    } else {
        snprintf(response, size, "ОШИБКА: неизвестная команда '%s'\n", cmd);
    }

    return 0;
}

static void send_welcome(int client_fd) {
    const char *w = info_file_body();
    send(client_fd, w, strlen(w), 0);
}

static void *handle_client(void *arg) {
    client_info_t *client = (client_info_t *)arg;
    char buffer[BUFFER_SIZE];
    char response[BUFFER_SIZE * 2];
    ssize_t bytes_read;
    int quit = 0;
    char prompt[MAX_PATH + 16];

    log_message("подключение клиента");
    send_welcome(client->client_fd);

    while (!quit) {
        char label[MAX_PATH];
        get_prompt_label(client, label, sizeof(label));
        if (label[0] == '\0') {
            snprintf(prompt, sizeof(prompt), "> ");
        } else {
            snprintf(prompt, sizeof(prompt), "%s> ", label);
        }
        send(client->client_fd, prompt, strlen(prompt), 0);

        for (;;) {
            memset(buffer, 0, sizeof(buffer));
            bytes_read = recv(client->client_fd, buffer, sizeof(buffer) - 1, 0);

            if (bytes_read <= 0) {
                if (bytes_read == 0) {
                    log_message("клиент отключился");
                } else {
                    perror("recv");
                }
                quit = 1;
                break;
            }

            buffer[strcspn(buffer, "\r\n")] = '\0';

            if (strlen(buffer) > 0) {
                break;
            }
        }

        if (quit) {
            break;
        }

        log_message("команда: %s", buffer);
        int should_quit = process_command(client, buffer, response, sizeof(response));
        send(client->client_fd, response, strlen(response), 0);

        if (should_quit) {
            quit = 1;
        }
    }

    close(client->client_fd);
    free(client);
    return NULL;
}

int main(int argc, char *argv[]) {
    int server_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len;
    int opt = 1;

    if (argc != 3) {
        fprintf(stderr, "Использование: %s каталог_корня порт\n", argv[0]);
        fprintf(stderr, "Пример: %s ./test_root 8080\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    DIR *test_dir = opendir(argv[1]);
    if (test_dir == NULL) {
        fprintf(stderr, "Ошибка: нет доступа к каталогу '%s'\n", argv[1]);
        exit(EXIT_FAILURE);
    }
    closedir(test_dir);

    char root_dir[MAX_PATH];
    if (realpath(argv[1], root_dir) == NULL) {
        fprintf(stderr, "Предупреждение: не удалось получить полный путь к каталогу\n");
        strncpy(root_dir, argv[1], MAX_PATH - 1);
        root_dir[MAX_PATH - 1] = '\0';
    }

    int port = atoi(argv[2]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Неверный номер порта\n");
        exit(EXIT_FAILURE);
    }

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, MAX_CLIENTS) < 0) {
        perror("listen");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    log_message("сервер запущен, порт %d, корень: %s", port, root_dir);
    printf("Готов.\n");
    fflush(stdout);

    while (1) {
        client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);

        if (client_fd < 0) {
            perror("accept");
            continue;
        }

        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, sizeof(client_ip));
        log_message("соединение с %s:%d", client_ip, ntohs(client_addr.sin_port));

        client_info_t *client = malloc(sizeof(client_info_t));
        if (client == NULL) {
            perror("malloc");
            close(client_fd);
            continue;
        }

        client->client_fd = client_fd;
        strncpy(client->root_dir, root_dir, MAX_PATH - 1);
        client->root_dir[MAX_PATH - 1] = '\0';
        strncpy(client->current_dir, root_dir, MAX_PATH - 1);
        client->current_dir[MAX_PATH - 1] = '\0';

        if (pthread_create(&client->thread_id, NULL, handle_client, client) != 0) {
            perror("pthread_create");
            free(client);
            close(client_fd);
            continue;
        }

        pthread_detach(client->thread_id);
    }

    close(server_fd);
    return 0;
}

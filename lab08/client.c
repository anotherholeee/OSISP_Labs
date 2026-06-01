#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#define BUFFER_SIZE 4096

void process_file_commands(int sock_fd, const char *filename) {
    FILE *file = fopen(filename, "r");
    if (file == NULL) {
        fprintf(stderr, "Не удалось открыть файл: %s\n", filename);
        return;
    }

    char buffer[BUFFER_SIZE];
    char response[BUFFER_SIZE * 2];

    while (fgets(buffer, sizeof(buffer), file) != NULL) {
        buffer[strcspn(buffer, "\r\n")] = '\0';

        if (strlen(buffer) == 0 || buffer[0] == '#') {
            continue;
        }

        printf("> %s\n", buffer);
        send(sock_fd, buffer, strlen(buffer), 0);
        send(sock_fd, "\n", 1, 0);

        ssize_t bytes_read = recv(sock_fd, response, sizeof(response) - 1, 0);
        if (bytes_read > 0) {
            response[bytes_read] = '\0';
            printf("%s", response);
        }
    }

    fclose(file);
}

int main(int argc, char *argv[]) {
    int sock_fd;
    struct sockaddr_in server_addr;
    struct hostent *server;
    char buffer[BUFFER_SIZE];
    char response[BUFFER_SIZE * 2];
    
    if (argc < 2) {
        fprintf(stderr, "Использование: %s адрес_сервера [порт]\n", argv[0]);
        fprintf(stderr, "               %s @файл_команд\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    
    int port = 8888;
    
    if (argv[1][0] == '@') {
        const char *filename = argv[1] + 1;
        
        server = gethostbyname("localhost");
        if (server == NULL) {
            fprintf(stderr, "Не удалось определить адрес localhost\n");
            exit(EXIT_FAILURE);
        }
        
        sock_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (sock_fd < 0) {
            perror("socket");
            exit(EXIT_FAILURE);
        }
        
        memset(&server_addr, 0, sizeof(server_addr));
        server_addr.sin_family = AF_INET;
        memcpy(&server_addr.sin_addr.s_addr, server->h_addr, server->h_length);
        server_addr.sin_port = htons(port);
        
        if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
            perror("connect");
            close(sock_fd);
            exit(EXIT_FAILURE);
        }
        
        ssize_t bytes_read = recv(sock_fd, response, sizeof(response) - 1, 0);
        if (bytes_read > 0) {
            response[bytes_read] = '\0';
            printf("%s", response);
        }
        
        process_file_commands(sock_fd, filename);
        close(sock_fd);
        return 0;
    }
    
    char *server_name = argv[1];
    if (argc >= 3) {
        port = atoi(argv[2]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "Неверный номер порта\n");
            exit(EXIT_FAILURE);
        }
    }

    server = gethostbyname(server_name);
    if (server == NULL) {
        fprintf(stderr, "Не удалось определить адрес сервера: %s\n", server_name);
        exit(EXIT_FAILURE);
    }
    
    sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    memcpy(&server_addr.sin_addr.s_addr, server->h_addr, server->h_length);
    server_addr.sin_port = htons(port);
    
    if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(sock_fd);
        exit(EXIT_FAILURE);
    }

    /* Сначала принять приветствие и первое приглашение, иначе stdin может опередить сокет */
    {
        ssize_t initial = recv(sock_fd, response, sizeof(response) - 1, 0);
        if (initial > 0) {
            response[initial] = '\0';
            printf("%s", response);
            fflush(stdout);
        } else if (initial == 0) {
            fprintf(stderr, "Сервер разорвал соединение\n");
            close(sock_fd);
            exit(EXIT_FAILURE);
        } else {
            perror("recv");
            close(sock_fd);
            exit(EXIT_FAILURE);
        }
    }

    while (1) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(sock_fd, &read_fds);
        FD_SET(STDIN_FILENO, &read_fds);
        
        int max_fd = (sock_fd > STDIN_FILENO) ? sock_fd : STDIN_FILENO;
        
        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) < 0) {
            perror("select");
            break;
        }
        
        if (FD_ISSET(sock_fd, &read_fds)) {
            ssize_t bytes_read = recv(sock_fd, response, sizeof(response) - 1, 0);
            if (bytes_read <= 0) {
                fprintf(stderr, "Сервер разорвал соединение\n");
                break;
            }
            response[bytes_read] = '\0';
            printf("%s", response);
            fflush(stdout);
        }
        
        if (FD_ISSET(STDIN_FILENO, &read_fds)) {
            if (fgets(buffer, sizeof(buffer), stdin) == NULL) {
                break;
            }
            
            buffer[strcspn(buffer, "\r\n")] = '\0';
            
            if (strlen(buffer) == 0) {
                continue;
            }
            
            if (buffer[0] == '@') {
                process_file_commands(sock_fd, buffer + 1);
            } else {
                send(sock_fd, buffer, strlen(buffer), 0);
                send(sock_fd, "\n", 1, 0);
            }

            if (strcasecmp(buffer, "QUIT") == 0) {
                ssize_t br = recv(sock_fd, response, sizeof(response) - 1, 0);
                if (br > 0) {
                    response[br] = '\0';
                    printf("%s", response);
                    fflush(stdout);
                }
                break;
            }
        }
    }
    
    close(sock_fd);
    return 0;
}
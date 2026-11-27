
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <errno.h>

#define DEFAULT_PORT 58000
#define BUFFER_SIZE 1024

// Estrutura que representa um anel
typedef struct Ring {
    int ring_id;
    int node_id;
    char ip[16];
    int tcp_port;
    struct Ring *next;
} Ring;

// Lista de anéis
Ring *rings = NULL;


// Procurar um anel pelo seu identificador
Ring *find_ring(int ring_id) {
    Ring *current = rings;

    while (current != NULL) {
        if (current->ring_id == ring_id) {
            return current;
        }

        current = current->next;
    }

    return NULL;
}


// Registar ou actualizar um anel
int register_ring(int ring_id, int node_id,
                  char *ip, int tcp_port) {

    Ring *r = find_ring(ring_id);

    // Se o anel já existe, actualizar os dados
    if (r != NULL) {
        r->node_id = node_id;
        strcpy(r->ip, ip);
        r->tcp_port = tcp_port;
        return 0;
    }

    // Criar novo registo
    r = malloc(sizeof(Ring));

    if (r == NULL) {
        return -1;
    }

    r->ring_id = ring_id;
    r->node_id = node_id;
    strcpy(r->ip, ip);
    r->tcp_port = tcp_port;

    // Inserir no início da lista
    r->next = rings;
    rings = r;

    return 0;
}


// Remover um anel
void unregister_ring(int ring_id) {

    Ring *current = rings;
    Ring *previous = NULL;

    while (current != NULL) {

        if (current->ring_id == ring_id) {

            if (previous == NULL) {
                rings = current->next;
            } else {
                previous->next = current->next;
            }

            free(current);
            return;
        }

        previous = current;
        current = current->next;
    }
}


// Programa principal
int main(int argc, char *argv[]) {

    int port = DEFAULT_PORT;

    // Permitir definir a porta pela linha de comandos
    if (argc > 1) {
        port = atoi(argv[1]);
    }

    if (port < 1 || port > 65535) {
        fprintf(stderr, "Porta invalida.\n");
        return 1;
    }

    // Criar socket UDP
    int sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    if (sockfd < 0) {
        perror("Erro ao criar socket");
        return 1;
    }

    // Preparar endereco do servidor
    struct sockaddr_in server_addr;

    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    // Associar socket a porta
    if (bind(sockfd,
             (struct sockaddr *)&server_addr,
             sizeof(server_addr)) < 0) {

        perror("Erro no bind");
        close(sockfd);
        return 1;
    }

    printf("Servidor UDP iniciado na porta %d\n", port);

    // Ciclo principal do servidor
    while (1) {

        char buffer[BUFFER_SIZE];
        char response[BUFFER_SIZE];

        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        memset(buffer, 0, sizeof(buffer));
        memset(response, 0, sizeof(response));

        // Receber mensagem UDP
        ssize_t n = recvfrom(
            sockfd,
            buffer,
            sizeof(buffer) - 1,
            0,
            (struct sockaddr *)&client_addr,
            &client_len
        );

        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }

            perror("Erro no recvfrom");
            continue;
        }

        buffer[n] = '\0';

        printf("Mensagem recebida: %s\n", buffer);

        int x, i, tcp_port;
        char ip[16];
        struct in_addr addr;

        // CONSULTAR ANEL
        if (sscanf(buffer, "<BQRY %d>", &x) == 1) {

            Ring *r = find_ring(x);

            if (r == NULL) {
                snprintf(response, sizeof(response), "<EMPTY>");
            } else {
                snprintf(response, sizeof(response),
                         "<BRSP %d %d %s %d>",
                         x, r->node_id, r->ip, r->tcp_port);
            }

        }

        // REGISTAR ANEL
        else if (sscanf(buffer,
                        "<REG %d %d %15s %d>",
                        &x, &i, ip, &tcp_port) == 4) {

            if (i < 0 || i > 63 ||
                tcp_port < 1 || tcp_port > 65535 ||
                inet_pton(AF_INET, ip, &addr) != 1) {

                snprintf(response, sizeof(response), "<ERROR>");

            } else if (register_ring(x, i, ip, tcp_port) < 0) {

                snprintf(response, sizeof(response), "<ERROR>");

            } else {

                snprintf(response, sizeof(response), "<OK>");
            }

        }

        // REMOVER ANEL
        else if (sscanf(buffer, "<UNR %d>", &x) == 1) {

            unregister_ring(x);

            snprintf(response, sizeof(response), "<OK>");

        }

        // MENSAGEM DESCONHECIDA
        else {

            snprintf(response, sizeof(response), "<ERROR>");
        }

        // Enviar resposta ao cliente
        if (sendto(sockfd,
                   response,
                   strlen(response),
                   0,
                   (struct sockaddr *)&client_addr,
                   client_len) < 0) {

            perror("Erro no sendto");
        }

        printf("Resposta enviada: %s\n\n", response);
    }

    close(sockfd);

    return 0;
}


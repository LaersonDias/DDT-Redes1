#include <sys/select.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/time.h>

#define BUFFER_SIZE 1024
#define DEFAULT_BOOT_PORT 58000

typedef struct {

    int node_id;
    int ring_id;

    int pred_id;
    int succ_id;

    char pred_ip[16];
    char succ_ip[16];

    int pred_port;
    int succ_port;

    int tcp_port;
	char node_ip[16];

    char boot_ip[16];
    int boot_port;

} Node;

/* Verificar se o no e responsavel pelo identificador k */
int is_responsible(Node *node, int k) {

    /* Caso normal: predecessor menor que o identificador */
    if (node->pred_id < node->node_id) {
        return (k > node->pred_id && k <= node->node_id);
    }

    /* Caso o intervalo atravesse o limite 63 -> 0 */
    if (node->pred_id > node->node_id) {
        return (k > node->pred_id || k <= node->node_id);
    }

    /* Caso exista apenas um no no anel */
    return 1;
}

/* Enviar uma mensagem TCP para outro no */
int send_tcp_message(char *ip, int port, char *message) {

    int sock;
    struct sockaddr_in addr;

    sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("Erro ao criar socket TCP");
        return -1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        printf("Endereco IP invalido.\n");
        close(sock);
        return -1;
    }

    if (connect(sock, (struct sockaddr *)&addr,
                sizeof(addr)) < 0) {
        perror("Erro ao conectar ao no");
        close(sock);
        return -1;
    }

    if (write(sock, message, strlen(message)) < 0) {
        perror("Erro ao enviar mensagem TCP");
        close(sock);
        return -1;
    }

    close(sock);
    return 0;
}

int query_boot_server(Node *node) {

    int sockfd;
    char message[BUFFER_SIZE];
    char response[BUFFER_SIZE];

    struct sockaddr_in boot_addr;
    socklen_t boot_len = sizeof(boot_addr);

    /* 1. Criar socket UDP */
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    if (sockfd < 0) {
        perror("Erro ao criar socket UDP");
        return -1;
    }

    /* 2. Preparar endereco do Boot Server */
    memset(&boot_addr, 0, sizeof(boot_addr));

    boot_addr.sin_family = AF_INET;
    boot_addr.sin_port = htons(node->boot_port);

    if (inet_pton(AF_INET, node->boot_ip,
                  &boot_addr.sin_addr) != 1) {
        printf("Endereco IP do Boot Server invalido.\n");
        close(sockfd);
        return -1;
    }

    /* Definir timeout de 3 segundos */
    struct timeval timeout;
    timeout.tv_sec = 3;
    timeout.tv_usec = 0;

    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO,
               &timeout, sizeof(timeout));

    /* 3. Preparar mensagem BQRY */
    snprintf(message, sizeof(message),
             "<BQRY %d>", node->ring_id);

    printf("\nA consultar o Boot Server...\n");

    /* 4. Enviar pedido */
    if (sendto(sockfd, message, strlen(message), 0,
               (struct sockaddr *)&boot_addr,
               boot_len) < 0) {

        perror("Erro no sendto");
        close(sockfd);
        return -1;
    }

    /* 5. Receber resposta */
    ssize_t n = recvfrom(sockfd, response,
                         sizeof(response) - 1, 0,
                         (struct sockaddr *)&boot_addr,
                         &boot_len);

    if (n < 0) {
        perror("Erro ao receber resposta UDP");
        close(sockfd);
        return -1;
    }

    response[n] = '\0';

    printf("Resposta do Boot Server: %s\n", response);

    /* 6. Interpretar resposta */
    
if (strcmp(response, "<EMPTY>") == 0) {

    printf("O anel esta vazio.\n");
    printf("Este no sera o primeiro do anel.\n");

    /* O primeiro no e o seu proprio predecessor e sucessor */
    node->pred_id = node->node_id;
    node->succ_id = node->node_id;

    strcpy(node->pred_ip, node->node_ip);
    strcpy(node->succ_ip, node->node_ip);

    node->pred_port = node->tcp_port;
    node->succ_port = node->tcp_port;

    /* Preparar mensagem de registo */
    snprintf(message, sizeof(message),
             "<REG %d %d %s %d>",
             node->ring_id,
             node->node_id,
             node->node_ip,
             node->tcp_port);

    printf("A registar o no no Boot Server...\n");

    /* Enviar pedido REG */
    if (sendto(sockfd, message, strlen(message), 0,
               (struct sockaddr *)&boot_addr,
               boot_len) < 0) {

        perror("Erro ao enviar REG");
        close(sockfd);
        return -1;
    }

    /* Receber confirmacao */
    n = recvfrom(sockfd, response,
                 sizeof(response) - 1, 0,
                 (struct sockaddr *)&boot_addr,
                 &boot_len);

    if (n < 0) {
        perror("Erro ao receber confirmacao REG");
        close(sockfd);
        return -1;
    }

    response[n] = '\0';

    if (strcmp(response, "<OK>") == 0) {

        printf("Registo efectuado com sucesso!\n");
        printf("No %d integrado no anel %d.\n",
               node->node_id, node->ring_id);

        close(sockfd);
        return 0;
    }

    printf("Erro: Boot Server nao confirmou o registo.\n");
    printf("Resposta recebida: %s\n", response);

    close(sockfd);
    return -1;
}


    int ring_id;
    int boot_id;
    int boot_tcp_port;
    char boot_node_ip[16];

    if (sscanf(response, "<BRSP %d %d %15s %d>",
               &ring_id, &boot_id,
               boot_node_ip, &boot_tcp_port) == 4) {

        if (ring_id != node->ring_id ||
            boot_id < 0 || boot_id > 63 ||
            boot_tcp_port < 1 || boot_tcp_port > 65535) {

            printf("Resposta BRSP invalida.\n");
            close(sockfd);
            return -1;
        }

        printf("No de entrada do anel: %d\n", boot_id);
        printf("IP: %s\n", boot_node_ip);
        printf("Porta TCP: %d\n", boot_tcp_port);

/* Guardar os dados do no de entrada */
node->succ_id = boot_id;
strcpy(node->succ_ip, boot_node_ip);
node->succ_port = boot_tcp_port;

        close(sockfd);
        return 1;
    }

    printf("Resposta desconhecida do Boot Server.\n");

    close(sockfd);
    return -1;
}

/* Remover o registo do anel no Boot Server */
int unregister_boot_server(Node *node) {

    int sockfd;
    struct sockaddr_in boot_addr;
    char message[BUFFER_SIZE];
    char response[BUFFER_SIZE];
    socklen_t boot_len = sizeof(boot_addr);

    /* Criar socket UDP */
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    if (sockfd < 0) {
        perror("Erro ao criar socket UDP");
        return -1;
    }

    /* Preparar endereco do Boot Server */
    memset(&boot_addr, 0, sizeof(boot_addr));

    boot_addr.sin_family = AF_INET;
    boot_addr.sin_port = htons(node->boot_port);

    if (inet_pton(AF_INET, node->boot_ip,
                  &boot_addr.sin_addr) != 1) {

        printf("Endereco IP do Boot Server invalido.\n");
        close(sockfd);
        return -1;
    }

    /* Definir timeout */
    struct timeval timeout;
    timeout.tv_sec = 3;
    timeout.tv_usec = 0;

    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO,
               &timeout, sizeof(timeout));

    /* Preparar mensagem UNR */
    snprintf(message, sizeof(message),
             "<UNR %d>", node->ring_id);

    printf("A informar o Boot Server...\n");

    /* Enviar mensagem */
    if (sendto(sockfd, message, strlen(message), 0,
               (struct sockaddr *)&boot_addr,
               boot_len) < 0) {

        perror("Erro ao enviar UNR");
        close(sockfd);
        return -1;
    }

    /* Receber resposta */
    ssize_t n = recvfrom(sockfd, response,
                         sizeof(response) - 1, 0,
                         (struct sockaddr *)&boot_addr,
                         &boot_len);

    if (n < 0) {

        perror("Erro ao receber resposta do Boot Server");
        close(sockfd);
        return -1;
    }

    response[n] = '\0';

    printf("Resposta do Boot Server: %s\n", response);

    close(sockfd);

    if (strcmp(response, "<OK>") == 0) {
        return 0;
    }

    printf("Boot Server nao confirmou a remocao.\n");
    return -1;
}

int start_tcp_server(Node *node) {

    int server_fd;
    struct sockaddr_in server_addr;

    /* 1. Criar socket TCP */
    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd < 0) {
        perror("Erro ao criar socket TCP");
        return -1;
    }

    /* 2. Preparar endereco do servidor */
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(node->tcp_port);

    if (inet_pton(AF_INET, node->node_ip,
                  &server_addr.sin_addr) != 1) {

        printf("Endereco IP do no invalido.\n");
        close(server_fd);
        return -1;
    }

    /* 3. Permitir reutilizacao da porta */
    int option = 1;

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &option, sizeof(option)) < 0) {

        perror("Erro no setsockopt");
        close(server_fd);
        return -1;
    }

    /* 4. Associar socket ao IP e porta */
    if (bind(server_fd, (struct sockaddr *)&server_addr,
             sizeof(server_addr)) < 0) {

        perror("Erro no bind");
        close(server_fd);
        return -1;
    }

    /* 5. Colocar servidor a escuta */
    if (listen(server_fd, 5) < 0) {

        perror("Erro no listen");
        close(server_fd);
        return -1;
    }

    printf("\nServidor TCP iniciado!\n");
    printf("IP: %s\n", node->node_ip);
    printf("Porta: %d\n", node->tcp_port);
    printf("A aguardar ligacoes...\n");

    /* 6. Devolver o socket para ser controlado pelo select() */
return server_fd;
}

void handle_tcp_client(Node *node, int client_fd) {

    char buffer[BUFFER_SIZE];

    ssize_t bytes_received = read(client_fd, buffer,
                                  sizeof(buffer) - 1);

    if (bytes_received < 0) {
        perror("Erro ao receber mensagem TCP");

    } else if (bytes_received == 0) {
        printf("O cliente fechou a ligacao.\n");

    } else {
        buffer[bytes_received] = '\0';

        printf("Mensagem recebida: %s\n", buffer);

        /* Interpretar mensagem ID */
/* Interpretar mensagem ID */
int joining_id;

/* Interpretar mensagem CON */
int con_id;
char con_ip[16];
int con_port;

if (sscanf(buffer, "<LEAVE %d %15s %d>",
           &con_id, con_ip, &con_port) == 3) {

    printf("Pedido de saida recebido.\n");

    char mensagem[BUFFER_SIZE];

    snprintf(mensagem, sizeof(mensagem),
             "<PRED %d %s %d>",
             node->node_id,
             node->node_ip,
             node->tcp_port);

    if (send_tcp_message(con_ip, con_port, mensagem) == 0) {

        node->succ_id = con_id;
        strcpy(node->succ_ip, con_ip);
        node->succ_port = con_port;

        printf("Sucessor actualizado para o no %d.\n", con_id);

    } else {
        printf("Erro ao actualizar o sucessor.\n");
    }

} else if (sscanf(buffer, "<ID %d>", &joining_id) == 1) {

    if (joining_id < 0 || joining_id > 63) {

        printf("Identificador do novo no invalido.\n");

    } else {

        printf("Pedido de entrada recebido do no %d.\n",
               joining_id);

        char response[BUFFER_SIZE];

        snprintf(response, sizeof(response),
                 "<SUCC %d %s %d>",
                 node->succ_id,
                 node->succ_ip,
                 node->succ_port);

        if (write(client_fd, response,
                  strlen(response)) < 0) {

            perror("Erro ao enviar resposta TCP");

        } else {

            printf("Resposta enviada: %s\n", response);
        }
    }

} else if (sscanf(buffer, "<CON %d %15s %d>",
                  &con_id, con_ip, &con_port) == 3) {

    printf("Mensagem CON recebida.\n");

    if (con_id < 0 || con_id > 63 ||
        con_port < 1 || con_port > 65535) {

        printf("Dados do novo sucessor invalidos.\n");

    } else {

        int sock;
        struct sockaddr_in addr;
        char mensagem[BUFFER_SIZE];

        sock = socket(AF_INET, SOCK_STREAM, 0);

        if (sock < 0) {
            perror("Erro ao criar socket");
        } else {

            memset(&addr, 0, sizeof(addr));
            addr.sin_family = AF_INET;
            addr.sin_port = htons(con_port);

            if (inet_pton(AF_INET, con_ip, &addr.sin_addr) != 1) {

                printf("IP invalido.\n");
                close(sock);

            } else if (connect(sock, (struct sockaddr *)&addr,
                               sizeof(addr)) < 0) {

                perror("Erro ao conectar ao novo no");
                close(sock);

            } else {

                snprintf(mensagem, sizeof(mensagem),
                         "<NEW %d %s %d>",
                         node->node_id,
                         node->node_ip,
                         node->tcp_port);

                write(sock, mensagem, strlen(mensagem));

                close(sock);

                node->succ_id = con_id;
                strcpy(node->succ_ip, con_ip);
                node->succ_port = con_port;

                printf("Sucessor actualizado para o no %d.\n",
                       con_id);
            }
        }
    }

} else if (sscanf(buffer, "<QRY %d %d>",
                  &joining_id, &con_id) == 2) {

    printf("Pedido de pesquisa recebido.\n");

    if (con_id < 0 || con_id > 63) {

        printf("Identificador pesquisado invalido.\n");

    } else if (is_responsible(node, con_id)) {

        char response[BUFFER_SIZE];

        snprintf(response, sizeof(response),
                 "<RSP %d %d %d %s %d>",
                 joining_id,
                 con_id,
                 node->node_id,
                 node->node_ip,
                 node->tcp_port);

        printf("No responsavel encontrado: %d\n",
               node->node_id);

        send_tcp_message(node->pred_ip,
                         node->pred_port,
                         response);

    } else {

        char message[BUFFER_SIZE];

        snprintf(message, sizeof(message),
                 "<QRY %d %d>",
                 joining_id,
                 con_id);

        send_tcp_message(node->succ_ip,
                         node->succ_port,
                         message);
    }

} else if (sscanf(buffer, "<RSP %d %d %d %15s %d>",
                  &joining_id, &con_id,
                  &(int){0}, (char[16]){0}, &(int){0}) == 5) {

    int found_id;
    char found_ip[16];
    int found_port;

    sscanf(buffer, "<RSP %d %d %d %15s %d>",
           &joining_id, &con_id,
           &found_id, found_ip, &found_port);

    if (joining_id == node->node_id) {

        printf("\n===== RESULTADO DA PESQUISA =====\n");
        printf("Identificador pesquisado: %d\n", con_id);
        printf("No responsavel: %d\n", found_id);
        printf("IP: %s\n", found_ip);
        printf("Porta TCP: %d\n", found_port);
        printf("================================\n");

    } else {

        char message[BUFFER_SIZE];

        snprintf(message, sizeof(message),
                 "<RSP %d %d %d %s %d>",
                 joining_id, con_id,
                 found_id, found_ip, found_port);

        send_tcp_message(node->pred_ip,
                         node->pred_port,
                         message);
    }

} else {
    /* Interpretar mensagem NEW */
    int new_id;
    char new_ip[16];
    int new_port;

    int pred_id;
    char pred_ip[16];
    int pred_port;

    if (sscanf(buffer, "<PRED %d %15s %d>",
               &pred_id, pred_ip, &pred_port) == 3) {

        if (pred_id < 0 || pred_id > 63 ||
            pred_port < 1 || pred_port > 65535) {

            printf("Dados do novo predecessor invalidos.\n");

        } else {

            node->pred_id = pred_id;
            strcpy(node->pred_ip, pred_ip);
            node->pred_port = pred_port;

            printf("Predecessor actualizado para o no %d.\n",
                   pred_id);
        }

    } else if (sscanf(buffer, "<NEW %d %15s %d>",
                      &new_id, new_ip, &new_port) == 3) {

    /* Validar dados do novo predecessor */
    if (new_id < 0 || new_id > 63 ||
        new_port < 1 || new_port > 65535) {

        printf("Dados do novo predecessor invalidos.\n");

    } else {

        /* Caso o no esteja a entrar no anel */
if (node->pred_id == -1) {

    node->pred_id = new_id;
    strcpy(node->pred_ip, new_ip);
    node->pred_port = new_port;

    printf("Predecessor definido como o no %d.\n", new_id);

/* Caso o no seja o unico no do anel */
} else if (node->pred_id == node->node_id &&
           node->succ_id == node->node_id) {

                        int sock;
            struct sockaddr_in addr;
            char mensagem[BUFFER_SIZE];

            /* Actualizar predecessor e sucessor */
            node->pred_id = new_id;
            strcpy(node->pred_ip, new_ip);
            node->pred_port = new_port;

            node->succ_id = new_id;
            strcpy(node->succ_ip, new_ip);
            node->succ_port = new_port;

            /* Informar o novo no de que este no e o seu predecessor */
            sock = socket(AF_INET, SOCK_STREAM, 0);

            if (sock < 0) {
                perror("Erro ao criar socket");
            } else {
                memset(&addr, 0, sizeof(addr));
                addr.sin_family = AF_INET;
                addr.sin_port = htons(new_port);

                if (inet_pton(AF_INET, new_ip, &addr.sin_addr) != 1) {
                    printf("IP do novo no invalido.\n");
                    close(sock);

                } else if (connect(sock, (struct sockaddr *)&addr,
                                   sizeof(addr)) < 0) {
                    perror("Erro ao contactar o novo no");
                    close(sock);

                } else {
                    snprintf(mensagem, sizeof(mensagem),
                             "<NEW %d %s %d>",
                             node->node_id,
                             node->node_ip,
                             node->tcp_port);

                    write(sock, mensagem, strlen(mensagem));
                    close(sock);

                    printf("Informacao do predecessor enviada ao novo no.\n");
                }
            }

            printf("Anel actualizado com sucesso!\n");

        } else {

            /* Guardar o antigo predecessor */

            char old_pred_ip[16];
            int old_pred_port = node->pred_port;

            strcpy(old_pred_ip, node->pred_ip);

            /* Enviar CON ao antigo predecessor */
            int sock;
            struct sockaddr_in addr;
            char mensagem[BUFFER_SIZE];

            sock = socket(AF_INET, SOCK_STREAM, 0);

            if (sock < 0) {

                perror("Erro ao criar socket");

            } else {

                memset(&addr, 0, sizeof(addr));
                addr.sin_family = AF_INET;
                addr.sin_port = htons(old_pred_port);

                inet_pton(AF_INET, old_pred_ip, &addr.sin_addr);

                if (connect(sock, (struct sockaddr *)&addr,
                            sizeof(addr)) < 0) {

                    perror("Erro ao ligar ao antigo predecessor");

                    close(sock);

                } else {

                    snprintf(mensagem, sizeof(mensagem),
                             "<CON %d %s %d>",
                             new_id, new_ip, new_port);

                    write(sock, mensagem, strlen(mensagem));

                    close(sock);

                    /* Actualizar predecessor */
                    node->pred_id = new_id;
                    strcpy(node->pred_ip, new_ip);
                    node->pred_port = new_port;

                    printf("Predecessor actualizado para o no %d.\n",
                           new_id);
                }
            }
        }
    }

} else {

    printf("Mensagem TCP desconhecida.\n");
}
}
    }

    close(client_fd);
}

int connect_to_node(Node *node) {

    int sockfd;
    struct sockaddr_in server_addr;
    char message[BUFFER_SIZE];

    /* Criar socket TCP */
    sockfd = socket(AF_INET, SOCK_STREAM, 0);

    if (sockfd < 0) {
        perror("Erro ao criar socket TCP");
        return -1;
    }

    /* Preparar endereco do sucessor indicado */
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(node->succ_port);

    if (inet_pton(AF_INET, node->succ_ip,
                  &server_addr.sin_addr) != 1) {

        printf("Endereco IP do sucessor invalido.\n");
        close(sockfd);
        return -1;
    }

    /* Ligar directamente ao sucessor */
    if (connect(sockfd, (struct sockaddr *)&server_addr,
                sizeof(server_addr)) < 0) {

        perror("Erro ao ligar ao sucessor");
        close(sockfd);
        return -1;
    }

    printf("Ligacao TCP estabelecida com o sucessor %d.\n",
           node->succ_id);

    /* Enviar mensagem NEW */
    snprintf(message, sizeof(message),
             "<NEW %d %s %d>",
             node->node_id,
             node->node_ip,
             node->tcp_port);

    if (write(sockfd, message, strlen(message)) < 0) {

        perror("Erro ao enviar mensagem NEW");
        close(sockfd);
        return -1;
    }

    printf("Mensagem enviada: %s\n", message);

    close(sockfd);

    return 0;
}

int main(int argc, char *argv[]) {

    Node node;
    /* Configuracoes por defeito */
strcpy(node.boot_ip, "192.168.56.21");
node.boot_port = DEFAULT_BOOT_PORT;
node.tcp_port = 0;

/* Processar argumentos */
int opcao;

while ((opcao = getopt(argc, argv, "t:i:p:")) != -1) {

    switch (opcao) {

        case 't':
            node.tcp_port = atoi(optarg);
            break;

        case 'i':
            strncpy(node.boot_ip, optarg,
                    sizeof(node.boot_ip) - 1);
            node.boot_ip[sizeof(node.boot_ip) - 1] = '\0';
            break;

        case 'p':
            node.boot_port = atoi(optarg);
            break;

        default:
            printf("Utilizacao: %s -t porta_tcp [-i bootIP] [-p bootport]\n",
                   argv[0]);
            return 1;
    }
}

/* Validar argumentos */
if (node.tcp_port < 1 || node.tcp_port > 65535 ||
    node.boot_port < 1 || node.boot_port > 65535) {

    printf("Erro: porta TCP ou UDP invalida.\n");
    return 1;
}

	/* Inicializar os dados do proprio no */
strcpy(node.node_ip, "127.0.0.1");

/* Inicializar estado do no */
node.ring_id = -1;
node.node_id = -1;

node.pred_id = -1;
node.succ_id = -1;

node.pred_ip[0] = '\0';
node.succ_ip[0] = '\0';

node.pred_port = 0;
node.succ_port = 0;

char comando[BUFFER_SIZE];

int server_fd = -1;

    printf("================================\n");
    printf("       SISTEMA DDT\n");
    printf("================================\n");


while (1) {
        fd_set readfds;
    int max_fd;

    FD_ZERO(&readfds);

    FD_SET(STDIN_FILENO, &readfds);
    max_fd = STDIN_FILENO;

    if (server_fd >= 0) {
        FD_SET(server_fd, &readfds);

        if (server_fd > max_fd) {
            max_fd = server_fd;
        }
    }

    printf("\nDDT> ");
    fflush(stdout);

    if (select(max_fd + 1, &readfds, NULL, NULL, NULL) < 0) {
        perror("Erro no select");
        continue;
    }

    if (server_fd >= 0 && FD_ISSET(server_fd, &readfds)) {

        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        int client_fd = accept(server_fd,
                               (struct sockaddr *)&client_addr,
                               &client_len);

        if (client_fd >= 0) {
            handle_tcp_client(&node, client_fd);
        } else {
            perror("Erro no accept");
        }
    }

    if (!FD_ISSET(STDIN_FILENO, &readfds)) {
        continue;
    }

    if (fgets(comando, sizeof(comando), stdin) == NULL) {
        break;
    }

    comando[strcspn(comando, "\n")] = '\0';

    if (strcmp(comando, "exit") == 0) {
    printf("A terminar o sistema DDT...\n");

    if (server_fd >= 0) {
        close(server_fd);
    }

    break;
}

if (strncmp(comando, "join ", 5) == 0) {

    int resultado;
int succ_id;
char succ_ip[16];
int succ_port;
char extra;

int argumentos = sscanf(comando,
    "join %d %d %d %15s %d %c",
    &node.ring_id,
    &node.node_id,
    &succ_id,
    succ_ip,
    &succ_port,
    &extra);

if (argumentos != 2 && argumentos != 5) {

    printf("Utilizacao:\n");
    printf("join <anel> <id_no>\n");
    printf("join <anel> <id_no> <id_sucessor> <IP_sucessor> <porta_sucessor>\n");

    } else if (node.ring_id < 0 ||
           node.node_id < 0 || node.node_id > 63 ||
           (argumentos == 5 &&
           (succ_id < 0 || succ_id > 63 ||
            succ_port < 1 || succ_port > 65535))) {

        printf("Erro: identificador do anel ou do no invalido.\n");

    } else {

        if (argumentos == 5) {

    node.succ_id = succ_id;
    strcpy(node.succ_ip, succ_ip);
    node.succ_port = succ_port;

    resultado = 1;

} else {

    resultado = query_boot_server(&node);
}

        if (resultado == 0) {

    server_fd = start_tcp_server(&node);

    if (server_fd < 0) {
        printf("Erro ao iniciar o servidor TCP.\n");
    } else {
        printf("Entrada no anel efectuada com sucesso!\n");
    }

                } else if (resultado == 1) {

            if (argumentos == 5) {

                server_fd = start_tcp_server(&node);

                if (server_fd < 0) {

                    printf("Erro ao iniciar o servidor TCP.\n");

                } else {

                    if (connect_to_node(&node) == 0) {

                        printf("Entrada no anel efectuada com sucesso!\n");

                    } else {

                        printf("Falha na entrada no anel.\n");
                        close(server_fd);
                        server_fd = -1;
                    }
                }

            } else {

                printf("O anel ja possui um no registado.\n");
                printf("Entrada automatica ainda nao implementada.\n");
            }

        } else {
            printf("Nao foi possivel entrar no anel.\n");
        }
    }
}

    if (strcmp(comando, "show") == 0) {
    printf("\n--- ESTADO DO NO ---\n");
    printf("Anel: %d\n", node.ring_id);
    printf("Identificador: %d\n", node.node_id);

    printf("\n--- PREDECESSOR ---\n");
    printf("ID: %d\n", node.pred_id);
    printf("IP: %s\n", node.pred_ip);
    printf("Porta TCP: %d\n", node.pred_port);

    printf("\n--- SUCESSOR ---\n");
    printf("ID: %d\n", node.succ_id);
    printf("IP: %s\n", node.succ_ip);
        printf("Porta TCP: %d\n", node.succ_port);
}

if (strncmp(comando, "search ", 7) == 0) {

    int k;
    char extra;

    if (sscanf(comando, "search %d %c", &k, &extra) != 1) {

        printf("Utilizacao: search <identificador>\n");

    } else if (k < 0 || k > 63) {

        printf("Erro: identificador deve estar entre 0 e 63.\n");

    } else if (node.node_id == -1 || server_fd < 0) {

        printf("Erro: primeiro deve entrar num anel com o comando join.\n");

    } else if (is_responsible(&node, k)) {

        printf("\n===== RESULTADO DA PESQUISA =====\n");
        printf("Identificador pesquisado: %d\n", k);
        printf("No responsavel: %d\n", node.node_id);
        printf("IP: %s\n", node.node_ip);
        printf("Porta TCP: %d\n", node.tcp_port);
        printf("================================\n");

    } else {

        char message[BUFFER_SIZE];

        snprintf(message, sizeof(message),
                 "<QRY %d %d>",
                 node.node_id, k);

        printf("A encaminhar pesquisa para o sucessor %d...\n",
               node.succ_id);

        send_tcp_message(node.succ_ip,
                         node.succ_port,
                         message);
    }
}

if (strcmp(comando, "leave") == 0) {

    if (node.node_id == -1 || server_fd < 0) {

        printf("Erro: este no nao esta inserido num anel.\n");

    } else if (node.pred_id == node.node_id &&
               node.succ_id == node.node_id) {

        printf("Este e o unico no do anel.\n");

        if (unregister_boot_server(&node) == 0) {

            close(server_fd);
            server_fd = -1;

            node.ring_id = -1;
            node.node_id = -1;
            node.pred_id = -1;
            node.succ_id = -1;

            strcpy(node.pred_ip, "");
            strcpy(node.succ_ip, "");

            node.pred_port = 0;
            node.succ_port = 0;

            printf("Saida do anel efectuada com sucesso!\n");

        } else {

            printf("Falha ao sair do anel.\n");
        }

    } else {

    char message[BUFFER_SIZE];

    snprintf(message, sizeof(message),
             "<LEAVE %d %s %d>",
             node.succ_id,
             node.succ_ip,
             node.succ_port);

    if (send_tcp_message(node.pred_ip,
                         node.pred_port,
                         message) == 0) {

        close(server_fd);
        server_fd = -1;

        node.ring_id = -1;
        node.node_id = -1;
        node.pred_id = -1;
        node.succ_id = -1;

        strcpy(node.pred_ip, "");
        strcpy(node.succ_ip, "");

        node.pred_port = 0;
        node.succ_port = 0;

        printf("Saida do anel efectuada com sucesso!\n");

    } else {

        printf("Falha ao sair do anel.\n");
    }
}
}

}

return 0;

}

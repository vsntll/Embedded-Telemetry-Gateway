#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#define close closesocket
#define sleep(s) Sleep((s) * 1000)
#else
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netdb.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#define BUFFER_SIZE 512

static const char *env_or(const char *name, const char *fallback) {
    const char *v = getenv(name);
    return (v && *v) ? v : fallback;
}

static void cleanup(int s1, int s2, int s3) {
    if (s1 != -1) close(s1);
    if (s2 != -1) close(s2);
    if (s3 != -1) close(s3);
#ifdef _WIN32
    WSACleanup();
#endif
}

/* Optional demo hook: bytes sent to INJECT_PORT go to the ground client as if they came
   from Renode, modelling an attacker transmitting on the downlink. Off unless set. */
static int open_inject_listener(const char *port) {
    struct addrinfo hints, *ai = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    if (getaddrinfo(NULL, port, &hints, &ai) != 0) return -1;
    int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    int yes = 1;
    if (fd != -1) setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof(yes));
    if (fd != -1 && (bind(fd, ai->ai_addr, (int)ai->ai_addrlen) == -1 || listen(fd, 1) == -1)) {
        close(fd);
        fd = -1;
    }
    freeaddrinfo(ai);
    if (fd == -1) perror("inject listener");
    else printf("Downlink inject port %s enabled (demo only)\n", port);
    return fd;
}

int main(void) {
    int iResult;
    const char *renode_host = env_or("RENODE_HOST", "127.0.0.1");
    const char *renode_port = env_or("RENODE_PORT", "12345");
    const char *bridge_port = env_or("BRIDGE_PORT", "12346");

#ifdef _WIN32
    WSADATA wsaData;
    iResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (iResult != 0) {
        printf("WSAStartup failed: %d\n", iResult);
        return 1;
    }
#else
    setvbuf(stdout, NULL, _IOLBF, 0); // line-buffered so container logs appear promptly
    signal(SIGPIPE, SIG_IGN); // a dropped client must not kill the bridge
#endif

    // 1. Create listening socket for host clients
    struct addrinfo *result = NULL, hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;

    iResult = getaddrinfo(NULL, bridge_port, &hints, &result);
    if (iResult != 0) {
        printf("getaddrinfo failed: %d\n", iResult);
        cleanup(-1, -1, -1);
        return 1;
    }

    int listen_fd = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (listen_fd == -1) {
        perror("socket");
        freeaddrinfo(result);
        cleanup(-1, -1, -1);
        return 1;
    }

    int yes = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof(yes));
    iResult = bind(listen_fd, result->ai_addr, (int)result->ai_addrlen);
    if (iResult == -1) {
        perror("bind");
        freeaddrinfo(result);
        cleanup(listen_fd, -1, -1);
        return 1;
    }
    freeaddrinfo(result);

    if (listen(listen_fd, SOMAXCONN) == -1) {
        perror("listen");
        cleanup(listen_fd, -1, -1);
        return 1;
    }

    printf("Host TCP Bridge listening on port %s...\n", bridge_port);

    // 2. Connect to Renode UART TCP Server
    int renode_fd = -1;
    printf("Connecting to Renode at %s:%s...\n", renode_host, renode_port);
    
    // Try to connect in a loop (Renode might not be running yet)
    struct addrinfo *renode_info = NULL;
    hints.ai_flags = 0;
    iResult = getaddrinfo(renode_host, renode_port, &hints, &renode_info);
    if (iResult != 0) {
        printf("getaddrinfo for Renode failed: %d\n", iResult);
        cleanup(listen_fd, -1, -1);
        return 1;
    }

    while (renode_fd == -1) {
        renode_fd = socket(renode_info->ai_family, renode_info->ai_socktype, renode_info->ai_protocol);
        if (renode_fd == -1) {
            perror("socket");
            break;
        }

        iResult = connect(renode_fd, renode_info->ai_addr, (int)renode_info->ai_addrlen);
        if (iResult == -1) {
            close(renode_fd);
            renode_fd = -1;
            printf("Connection to Renode failed. Retrying in 2 seconds...\n");
            sleep(2);
        }
    }
    freeaddrinfo(renode_info);

    if (renode_fd == -1) {
        printf("Could not connect to Renode. Exiting.\n");
        cleanup(listen_fd, -1, -1);
        return 1;
    }

    printf("Connected to Renode!\n");

    int client_fd = -1;
    char buffer[BUFFER_SIZE];
    const char *inject_port = getenv("INJECT_PORT");
    int inject_listen_fd = (inject_port && *inject_port) ? open_inject_listener(inject_port) : -1;
    int inject_fd = -1;

    // 3. Bidirectional select loop
    while (true) {
        fd_set read_fds;
        FD_ZERO(&read_fds);

        FD_SET(listen_fd, &read_fds);
        FD_SET(renode_fd, &read_fds);
        int maxfd = listen_fd > renode_fd ? listen_fd : renode_fd;
        if (inject_listen_fd != -1) {
            FD_SET(inject_listen_fd, &read_fds);
            if (inject_listen_fd > maxfd) maxfd = inject_listen_fd;
        }
        if (inject_fd != -1) {
            FD_SET(inject_fd, &read_fds);
            if (inject_fd > maxfd) maxfd = inject_fd;
        }
        if (client_fd != -1) {
            FD_SET(client_fd, &read_fds);
            if (client_fd > maxfd) maxfd = client_fd;
        }

        int activity = select(maxfd + 1, &read_fds, NULL, NULL, NULL);
        if (activity == -1) {
            perror("select");
            break;
        }

        // Handle incoming connection on listen port
        if (FD_ISSET(listen_fd, &read_fds)) {
            int new_client = accept(listen_fd, NULL, NULL);
            if (new_client != -1) {
                if (client_fd != -1) {
                    printf("Disconnecting old client to accept new one.\n");
                    close(client_fd);
                }
                client_fd = new_client;
                printf("New host client connected!\n");
            }
        }

        // Handle data from Renode (telemetry)
        if (FD_ISSET(renode_fd, &read_fds)) {
            int bytes_received = recv(renode_fd, buffer, BUFFER_SIZE, 0);
            if (bytes_received <= 0) {
                printf("Renode disconnected.\n");
                break; // Break and exit
            }

            printf("[Telemetry Bridge] Forwarding %d bytes to client\n", bytes_received);

            // Forward to client if active
            if (client_fd != -1) {
                int bytes_sent = send(client_fd, buffer, bytes_received, 0);
                if (bytes_sent == -1) {
                    printf("Failed to send to client. Disconnecting client.\n");
                    close(client_fd);
                    client_fd = -1;
                }
            }
        }

        // Handle data from client (commands/requests)
        if (client_fd != -1 && FD_ISSET(client_fd, &read_fds)) {
            int bytes_received = recv(client_fd, buffer, BUFFER_SIZE, 0);
            if (bytes_received <= 0) {
                printf("Client disconnected.\n");
                close(client_fd);
                client_fd = -1;
            } else {
                printf("[Command Bridge] Forwarding %d bytes to Renode\n", bytes_received);
                // Forward to Renode
                int bytes_sent = send(renode_fd, buffer, bytes_received, 0);
                if (bytes_sent == -1) {
                    printf("Failed to send to Renode.\n");
                    break;
                }
            }
        }

        if (inject_listen_fd != -1 && FD_ISSET(inject_listen_fd, &read_fds)) {
            int fd = accept(inject_listen_fd, NULL, NULL);
            if (fd != -1) {
                if (inject_fd != -1) close(inject_fd);
                inject_fd = fd;
            }
        }

        if (inject_fd != -1 && FD_ISSET(inject_fd, &read_fds)) {
            int n = recv(inject_fd, buffer, BUFFER_SIZE, 0);
            if (n <= 0) {
                close(inject_fd);
                inject_fd = -1;
            } else if (client_fd != -1) {
                printf("[Inject] Forwarding %d injected bytes to client\n", n);
                send(client_fd, buffer, n, 0);
            }
        }
    }

    if (inject_fd != -1) close(inject_fd);
    if (inject_listen_fd != -1) close(inject_listen_fd);

    cleanup(listen_fd, renode_fd, client_fd);
    return 0;
}

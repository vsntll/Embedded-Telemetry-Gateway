#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#define RENODE_PORT "12345"
#define BRIDGE_PORT "12346"
#define BUFFER_SIZE 512

void cleanup(SOCKET s1, SOCKET s2, SOCKET s3) {
    if (s1 != INVALID_SOCKET) closesocket(s1);
    if (s2 != INVALID_SOCKET) closesocket(s2);
    if (s3 != INVALID_SOCKET) closesocket(s3);
    WSACleanup();
}

int main(void) {
    WSADATA wsaData;
    int iResult;

    iResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (iResult != 0) {
        printf("WSAStartup failed: %d\n", iResult);
        return 1;
    }

    // 1. Create listening socket for host clients
    struct addrinfo *result = NULL, hints;
    ZeroMemory(&hints, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;

    iResult = getaddrinfo(NULL, BRIDGE_PORT, &hints, &result);
    if (iResult != 0) {
        printf("getaddrinfo failed: %d\n", iResult);
        WSACleanup();
        return 1;
    }

    SOCKET listen_fd = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (listen_fd == INVALID_SOCKET) {
        printf("Error at socket(): %ld\n", WSAGetLastError());
        freeaddrinfo(result);
        WSACleanup();
        return 1;
    }

    iResult = bind(listen_fd, result->ai_addr, (int)result->ai_addrlen);
    if (iResult == SOCKET_ERROR) {
        printf("bind failed: %d\n", WSAGetLastError());
        freeaddrinfo(result);
        cleanup(listen_fd, INVALID_SOCKET, INVALID_SOCKET);
        return 1;
    }
    freeaddrinfo(result);

    if (listen(listen_fd, SOMAXCONN) == SOCKET_ERROR) {
        printf("listen failed: %d\n", WSAGetLastError());
        cleanup(listen_fd, INVALID_SOCKET, INVALID_SOCKET);
        return 1;
    }

    printf("Host TCP Bridge listening on port %s...\n", BRIDGE_PORT);

    // 2. Connect to Renode UART TCP Server
    SOCKET renode_fd = INVALID_SOCKET;
    printf("Connecting to Renode on port %s...\n", RENODE_PORT);
    
    // Try to connect in a loop (Renode might not be running yet)
    struct addrinfo *renode_info = NULL;
    hints.ai_flags = 0;
    iResult = getaddrinfo("127.0.0.1", RENODE_PORT, &hints, &renode_info);
    if (iResult != 0) {
        printf("getaddrinfo for Renode failed: %d\n", iResult);
        cleanup(listen_fd, INVALID_SOCKET, INVALID_SOCKET);
        return 1;
    }

    while (renode_fd == INVALID_SOCKET) {
        renode_fd = socket(renode_info->ai_family, renode_info->ai_socktype, renode_info->ai_protocol);
        if (renode_fd == INVALID_SOCKET) {
            printf("Socket creation failed: %ld\n", WSAGetLastError());
            break;
        }

        iResult = connect(renode_fd, renode_info->ai_addr, (int)renode_info->ai_addrlen);
        if (iResult == SOCKET_ERROR) {
            closesocket(renode_fd);
            renode_fd = INVALID_SOCKET;
            printf("Connection to Renode failed. Retrying in 2 seconds...\n");
            Sleep(2000);
        }
    }
    freeaddrinfo(renode_info);

    if (renode_fd == INVALID_SOCKET) {
        printf("Could not connect to Renode. Exiting.\n");
        cleanup(listen_fd, INVALID_SOCKET, INVALID_SOCKET);
        return 1;
    }

    printf("Connected to Renode!\n");

    SOCKET client_fd = INVALID_SOCKET;
    char buffer[BUFFER_SIZE];

    // 3. Bidirectional select loop
    while (true) {
        fd_set read_fds;
        FD_ZERO(&read_fds);

        FD_SET(listen_fd, &read_fds);
        FD_SET(renode_fd, &read_fds);
        if (client_fd != INVALID_SOCKET) {
            FD_SET(client_fd, &read_fds);
        }

        int activity = select(0, &read_fds, NULL, NULL, NULL);
        if (activity == SOCKET_ERROR) {
            printf("select error: %d\n", WSAGetLastError());
            break;
        }

        // Handle incoming connection on listen port
        if (FD_ISSET(listen_fd, &read_fds)) {
            SOCKET new_client = accept(listen_fd, NULL, NULL);
            if (new_client != INVALID_SOCKET) {
                if (client_fd != INVALID_SOCKET) {
                    printf("Disconnecting old client to accept new one.\n");
                    closesocket(client_fd);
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
            if (client_fd != INVALID_SOCKET) {
                int bytes_sent = send(client_fd, buffer, bytes_received, 0);
                if (bytes_sent == SOCKET_ERROR) {
                    printf("Failed to send to client. Disconnecting client.\n");
                    closesocket(client_fd);
                    client_fd = INVALID_SOCKET;
                }
            }
        }

        // Handle data from client (commands/requests)
        if (client_fd != INVALID_SOCKET && FD_ISSET(client_fd, &read_fds)) {
            int bytes_received = recv(client_fd, buffer, BUFFER_SIZE, 0);
            if (bytes_received <= 0) {
                printf("Client disconnected.\n");
                closesocket(client_fd);
                client_fd = INVALID_SOCKET;
            } else {
                printf("[Command Bridge] Forwarding %d bytes to Renode\n", bytes_received);
                // Forward to Renode
                int bytes_sent = send(renode_fd, buffer, bytes_received, 0);
                if (bytes_sent == SOCKET_ERROR) {
                    printf("Failed to send to Renode.\n");
                    break;
                }
            }
        }
    }

    cleanup(listen_fd, renode_fd, client_fd);
    return 0;
}

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "Ws2_32.lib")

#define DEFAULT_HOST "127.0.0.1"
#define DEFAULT_PORT "12346"
#define BUF_SIZE 1024

/*
 * Send all bytes in buf, retrying on partial sends.
 * Returns total bytes sent or SOCKET_ERROR.
 */
static int send_all(SOCKET sock, const char *buf, int len) {
    int total_sent = 0;
    while (total_sent < len) {
        int sent = send(sock, buf + total_sent, len - total_sent, 0);
        if (sent == SOCKET_ERROR) return SOCKET_ERROR;
        total_sent += sent;
    }
    return total_sent;
}

/* Remove trailing \r and \n from s in-place. */
static void trim_newline(char *s) {
    size_t len;
    if (s == NULL) return;
    len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

/*
 * Usage:
 *   tcp_client.exe
 *   tcp_client.exe <host> <port>
 *   tcp_client.exe <host> <port> <message>
 *
 * Without a message argument: interactive mode — reads from stdin, sends each
 * line to the bridge, and prints any response received within a 2-second window.
 *
 * With a message argument: sends the message once, prints the response, exits.
 */
int main(int argc, char *argv[]) {
    WSADATA wsaData;
    struct addrinfo *result = NULL;
    struct addrinfo hints;
    SOCKET connect_socket = INVALID_SOCKET;
    const char *host = DEFAULT_HOST;
    const char *port = DEFAULT_PORT;
    char send_buf[BUF_SIZE];
    char recv_buf[BUF_SIZE];
    int recv_result;

    if (argc >= 2) host = argv[1];
    if (argc >= 3) port = argv[2];

    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        printf("WSAStartup failed\n");
        return 1;
    }

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    if (getaddrinfo(host, port, &hints, &result) != 0) {
        printf("getaddrinfo failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    connect_socket = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (connect_socket == INVALID_SOCKET) {
        printf("socket() failed: %ld\n", WSAGetLastError());
        freeaddrinfo(result);
        WSACleanup();
        return 1;
    }

    if (connect(connect_socket, result->ai_addr, (int)result->ai_addrlen) == SOCKET_ERROR) {
        printf("Unable to connect to %s:%s\n", host, port);
        freeaddrinfo(result);
        closesocket(connect_socket);
        WSACleanup();
        return 1;
    }
    freeaddrinfo(result);

    printf("Connected to %s:%s\n", host, port);

    if (argc >= 4) {
        /* Single-shot mode: send argv[3] and print the response. */
        strncpy(send_buf, argv[3], BUF_SIZE - 3);
        send_buf[BUF_SIZE - 3] = '\0';
        strcat(send_buf, "\r\n");

        if (send_all(connect_socket, send_buf, (int)strlen(send_buf)) == SOCKET_ERROR) {
            printf("Send failed: %d\n", WSAGetLastError());
        } else {
            fd_set read_fds;
            struct timeval tv;
            FD_ZERO(&read_fds);
            FD_SET(connect_socket, &read_fds);
            tv.tv_sec  = 2;
            tv.tv_usec = 0;

            if (select(0, &read_fds, NULL, NULL, &tv) > 0) {
                recv_result = recv(connect_socket, recv_buf, BUF_SIZE - 1, 0);
                if (recv_result > 0) {
                    recv_buf[recv_result] = '\0';
                    printf("%s", recv_buf);
                }
            } else {
                printf("(no response within timeout)\n");
            }
        }
    } else {
        /* Interactive mode: read from stdin, send each line, print responses. */
        printf("Interactive mode. Type commands and press Enter (Ctrl+C to quit):\n");

        while (fgets(send_buf, BUF_SIZE - 2, stdin) != NULL) {
            trim_newline(send_buf);
            if (strlen(send_buf) == 0) continue;

            strcat(send_buf, "\r\n");

            if (send_all(connect_socket, send_buf, (int)strlen(send_buf)) == SOCKET_ERROR) {
                printf("Send failed: %d\n", WSAGetLastError());
                break;
            }

            /* Collect response bytes for up to 2 seconds. */
            fd_set read_fds;
            struct timeval tv;
            FD_ZERO(&read_fds);
            FD_SET(connect_socket, &read_fds);
            tv.tv_sec  = 2;
            tv.tv_usec = 0;

            while (select(0, &read_fds, NULL, NULL, &tv) > 0) {
                recv_result = recv(connect_socket, recv_buf, BUF_SIZE - 1, 0);
                if (recv_result <= 0) {
                    printf("Server disconnected.\n");
                    goto done;
                }
                recv_buf[recv_result] = '\0';
                printf("%s", recv_buf);

                /* Reset fd_set and a short follow-up timeout to drain remaining data. */
                FD_ZERO(&read_fds);
                FD_SET(connect_socket, &read_fds);
                tv.tv_sec  = 0;
                tv.tv_usec = 200000;
            }
        }
    }

done:
    closesocket(connect_socket);
    WSACleanup();
    return 0;
}

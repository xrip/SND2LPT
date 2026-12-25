/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Replaces the inpoutx64.dll port driver in DOSBox-X and sends LPT access to dosbox.mjs over TCP. */
#include <winsock2.h>
#include <windows.h>
#include <stdlib.h>

#define API __declspec(dllexport)

static SOCKET        g_board = INVALID_SOCKET;
static LARGE_INTEGER g_freq;
static LARGE_INTEGER g_last;

static void connect_board(void) {
    WSADATA wsa;
    BOOL on = TRUE;
    struct sockaddr_in address = { .sin_family = AF_INET };
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((USHORT)atoi(getenv("LPT_BOARD_PORT")));
    WSAStartup(MAKEWORD(2, 2), &wsa);
    g_board = socket(AF_INET, SOCK_STREAM, 0);
    connect(g_board, (struct sockaddr *)&address, sizeof(address));
    setsockopt(g_board, IPPROTO_TCP, TCP_NODELAY, (char *)&on, sizeof(on));
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_last);
}

/* The message has the time since the last access. The emulated PC waits until the board has caught up. */
static UCHAR port_access(char op, USHORT port, UCHAR value) {
    if (g_board == INVALID_SOCKET) { connect_board(); }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
#pragma pack(push, 1)
    struct { char op; USHORT port; UCHAR value; UINT32 idle_us; } message = {
        op, port, value, (UINT32)((now.QuadPart - g_last.QuadPart) * 1000000 / g_freq.QuadPart)
    };
#pragma pack(pop)
    UCHAR reply = 0xFF;
    send(g_board, (char *)&message, sizeof(message), 0);
    recv(g_board, (char *)&reply, 1, 0);
    QueryPerformanceCounter(&g_last);
    return reply;
}

API UCHAR DlPortReadPortUchar(USHORT port) { return port_access('R', port, 0); }
API void DlPortWritePortUchar(USHORT port, UCHAR value) { port_access('W', port, value); }

/* DOSBox-X loads the driver only if these exports exist. Its LPT port uses byte access only. */
API USHORT DlPortReadPortUshort(USHORT port) { (void)port; return 0xFFFF; }
API void DlPortWritePortUshort(USHORT port, USHORT value) { (void)port; (void)value; }
API ULONG DlPortReadPortUlong(ULONG port) { (void)port; return 0xFFFFFFFF; }
API void DlPortWritePortUlong(ULONG port, ULONG value) { (void)port; (void)value; }

// PACKET RECEIVER (menu driven) - receives traffic you analyse in Wireshark
// Build: g++ packet_receiver.cpp -o packet_receiver -lws2_32
//
// Choose TCP or UDP, then use the same protocol on packet_sender.
// Whatever arrives is printed and echoed back, so you see packets in both
// directions in Wireshark.

#include <iostream>
#include <string>
#include <cstdlib>
#include <winsock2.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;

// send() may send only part of the data, so loop until everything is sent
bool sendAll(SOCKET s, const char* data, int len)
{
    int sent = 0;
    while (sent < len)
    {
        int n = send(s, data + sent, len - sent, 0);
        if (n == SOCKET_ERROR || n == 0)
            return false;
        sent += n;
    }
    return true;
}

// ---------------- TCP ----------------
// Serves ONE sender; when that sender disconnects we return to the menu.
void tcpMode()
{
    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR ||
        listen(server, 1) == SOCKET_ERROR)
    {
        cout << "Bind/listen failed! Is port " << PORT << " already in use?\n";
        closesocket(server);
        return;
    }

    cout << "TCP receiver waiting on port " << PORT << " ...\n";

    sockaddr_in client{};
    int clientLen = sizeof(client);

    SOCKET c = accept(server, (sockaddr*)&client, &clientLen);
    closesocket(server);                 // only one sender at a time

    if (c == INVALID_SOCKET)
    {
        cout << "Accept failed!\n";
        return;
    }

    cout << "Sender connected from " << inet_ntoa(client.sin_addr)
         << ":" << ntohs(client.sin_port) << "\n";

    char buf[2048];
    int n;

    while ((n = recv(c, buf, sizeof(buf), 0)) > 0)
    {
        if (n <= 100)
            cout << "Received " << n << " bytes: " << string(buf, n) << "\n";
        else
            cout << "Received " << n << " bytes (long message)\n";

        if (!sendAll(c, buf, n))         // echo the same bytes back
            break;
    }

    closesocket(c);
    cout << "Sender disconnected.\n";
}

// ---------------- UDP ----------------
// Runs until the sender sends "/quit" (or press Ctrl+C).
void udpMode()
{
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(s, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR)
    {
        cout << "Bind failed! Is port " << PORT << " already in use?\n";
        closesocket(s);
        return;
    }

    cout << "UDP receiver waiting on port " << PORT
         << " (sender types /quit to stop) ...\n";

    char buf[8192];

    while (true)
    {
        sockaddr_in from{};
        int fromLen = sizeof(from);

        int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr*)&from, &fromLen);

        if (n == SOCKET_ERROR)
        {
            int e = WSAGetLastError();
            if (e == WSAECONNRESET || e == WSAEMSGSIZE)
                continue;                // harmless, keep listening

            cout << "Receive error " << e << "\n";
            break;
        }

        if (string(buf, n) == "/quit")
        {
            cout << "Sender finished.\n";
            break;
        }

        cout << "From " << inet_ntoa(from.sin_addr) << ":" << ntohs(from.sin_port)
             << "  " << n << " bytes";

        if (n <= 100)
            cout << ": " << string(buf, n);
        cout << "\n";

        sendto(s, buf, n, 0, (sockaddr*)&from, fromLen);     // echo back
    }

    closesocket(s);
}

int main()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    while (true)
    {
        cout << "\n===== PACKET RECEIVER =====\n"
             << "1. Receive over TCP\n"
             << "2. Receive over UDP\n"
             << "3. Exit\n"
             << "Choice: ";

        string line;
        if (!getline(cin, line))
            break;

        int choice = atoi(line.c_str());

        if (choice == 1)
            tcpMode();
        else if (choice == 2)
            udpMode();
        else if (choice == 3)
            break;
        else
            cout << "Invalid choice!\n";
    }

    WSACleanup();
    return 0;
}

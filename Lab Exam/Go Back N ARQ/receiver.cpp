#include <iostream>
#include <winsock2.h>
#include <string>
#include <sstream>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

int main()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        WSACleanup();
        return 1;
    }

    sockaddr_in server{}, client{};
    server.sin_family = AF_INET;
    server.sin_port = htons(5000);
    server.sin_addr.s_addr = INADDR_ANY;

    if (bind(s, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Bind failed! Is another receiver already running?\n";
        closesocket(s);
        WSACleanup();
        return 1;
    }

    int totalFrames;
    int dropFrame;

    cout << "Enter total number of frames: ";
    cin >> totalFrames;

    cout << "Enter frame number to drop once (-1 for no loss): ";
    cin >> dropFrame;

    if (!cin || totalFrames <= 0)
    {
        cout << "Invalid input!\n";
        closesocket(s);
        WSACleanup();
        return 1;
    }

    // Stop waiting if the sender never shows up or dies (30 seconds)
    DWORD tmo = 30000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    cout << "\nReceiver waiting...\n";

    int expectedSeq = 0;
    bool dropped = false;

    while (expectedSeq < totalFrames)
    {
        char buffer[1024] = {0};
        int len = sizeof(client);

        int n = recvfrom(s, buffer, sizeof(buffer) - 1, 0,
                         (sockaddr*)&client, &len);

        if (n == SOCKET_ERROR)
        {
            if (WSAGetLastError() == WSAETIMEDOUT)
            {
                cout << "\nTimed out waiting for sender. Stopping!\n";
                closesocket(s);
                WSACleanup();
                return 1;
            }
            continue;
        }

        buffer[n] = '\0';

        stringstream ss(buffer);
        string type;
        int seq;

        if (!getline(ss, type, '|') || !(ss >> seq))
            continue;

        if (type != "DATA" || seq < 0 || seq >= totalFrames)
            continue;

        cout << "\nReceived Frame: " << seq;

        // Simulate loss of a selected frame once
        if (seq == dropFrame && !dropped)
        {
            cout << " -> Intentionally Dropped\n";
            dropped = true;
            continue;
        }

        if (seq == expectedSeq)
        {
            cout << " -> Accepted\n";
            expectedSeq++;
        }
        else
        {
            cout << " -> Discarded (Out of Order / Duplicate)\n";
        }

        // Send cumulative ACK
        string ack = "ACK|" + to_string(expectedSeq - 1);

        sendto(s, ack.c_str(), ack.length(), 0,
               (sockaddr*)&client, len);

        cout << "Sent " << ack << endl;
    }

    cout << "\nAll frames received successfully!\n";

    closesocket(s);
    WSACleanup();

    return 0;
}
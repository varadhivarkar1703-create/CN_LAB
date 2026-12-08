#include <iostream>
#include <winsock2.h>
#include <windows.h>
#include <string>
#include <sstream>
#include <vector>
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

    int totalFrames, windowSize, dropFrame;

    cout << "Enter total number of frames: ";
    cin >> totalFrames;

    cout << "Enter window size (same as sender): ";
    cin >> windowSize;

    cout << "Enter frame number to drop once (-1 for no loss): ";
    cin >> dropFrame;

    if (!cin || totalFrames <= 0 || windowSize <= 0)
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

    vector<bool> received(totalFrames, false);
    int rcvBase = 0;       // next frame to deliver in order
    bool dropped = false;

    while (rcvBase < totalFrames)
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

        // Simulate loss of a selected frame once (no ACK is sent)
        if (seq == dropFrame && !dropped)
        {
            cout << " -> Intentionally Dropped\n";
            dropped = true;
            continue;
        }

        bool sendAck = false;

        if (seq >= rcvBase && seq < rcvBase + windowSize)
        {
            // Inside the receive window: accept and buffer
            if (!received[seq])
            {
                received[seq] = true;

                if (seq == rcvBase)
                    cout << " -> Accepted\n";
                else
                    cout << " -> Buffered (out of order)\n";
            }
            else
            {
                cout << " -> Duplicate (already buffered)\n";
            }

            sendAck = true;

            while (rcvBase < totalFrames && received[rcvBase])
            {
                cout << "Delivered Frame: " << rcvBase << " to upper layer\n";
                rcvBase++;
            }
        }
        else if (seq < rcvBase && seq >= rcvBase - windowSize)
        {
            cout << " -> Already delivered, re-sending ACK\n";
            sendAck = true;
        }
        else
        {
            cout << " -> Outside window, ignored\n";
        }

        if (sendAck)
        {
            string ack = "ACK|" + to_string(seq);

            sendto(s, ack.c_str(), ack.length(), 0,
                   (sockaddr*)&client, len);

            cout << "Sent " << ack << endl;
        }
    }

    cout << "\nAll frames received successfully!\n";

    closesocket(s);
    WSACleanup();

    return 0;
}
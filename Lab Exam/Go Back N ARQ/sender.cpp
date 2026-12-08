#include <iostream>
#include <winsock2.h>
#include <string>
#include <sstream>
#include <windows.h>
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

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(5000);
    server.sin_addr.s_addr = inet_addr("127.0.0.1");

    int totalFrames, windowSize;

    cout << "Enter total number of frames: ";
    cin >> totalFrames;

    cout << "Enter window size: ";
    cin >> windowSize;

    if (!cin || totalFrames <= 0 || windowSize <= 0)
    {
        cout << "Invalid input!\n";
        closesocket(s);
        WSACleanup();
        return 1;
    }

    const int TIMEOUT = 2000;
    const int MAX_RETRIES = 5;

    int base = 0;
    int nextSeq = 0;
    int retries = 0;

    DWORD timerStart = 0;

    cout << "\nGo-Back-N Sender Started\n";

    while (base < totalFrames)
    {
        // Send frames within the window
        while (nextSeq < base + windowSize &&
               nextSeq < totalFrames)
        {
            string data = "DATA|" + to_string(nextSeq);

            sendto(s, data.c_str(), data.length(), 0,
                   (sockaddr*)&server, sizeof(server));

            cout << "Sent Frame: " << nextSeq << endl;

            if (base == nextSeq)
                timerStart = GetTickCount();

            nextSeq++;
        }

        // Wait for ACK while the oldest frame's timer is running
        while (base < nextSeq)
        {
            DWORD elapsed = GetTickCount() - timerStart;

            if (elapsed >= TIMEOUT)
                break;

            DWORD remaining = TIMEOUT - elapsed;

            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(s, &readSet);

            timeval tv;
            tv.tv_sec = remaining / 1000;
            tv.tv_usec = (remaining % 1000) * 1000;

            int ready = select(0, &readSet, NULL, NULL, &tv);

            if (ready == 0)
                break;  // Timer expired

            if (ready == SOCKET_ERROR)
            {
                cout << "Socket error!\n";
                closesocket(s);
                WSACleanup();
                return 1;
            }

            char buffer[1024] = {0};
            sockaddr_in from{};
            int fromLen = sizeof(from);

            int n = recvfrom(s, buffer, sizeof(buffer) - 1, 0,
                             (sockaddr*)&from, &fromLen);

            if (n == SOCKET_ERROR)
                continue;

            buffer[n] = '\0';

            stringstream ss(buffer);
            string type;
            int ackNo;

            if (!getline(ss, type, '|') || !(ss >> ackNo))
                continue;

            if (type != "ACK")
                continue;

            cout << "Received ACK: " << ackNo << endl;

            // Validate cumulative ACK
            if (ackNo >= base && ackNo < nextSeq)
            {
                base = ackNo + 1;
                retries = 0;

                // Restart timer for new oldest unacknowledged frame
                if (base < nextSeq)
                    timerStart = GetTickCount();

                break;
            }
        }

        // Timeout: retransmit all outstanding frames
        if (base < nextSeq &&
            GetTickCount() - timerStart >= TIMEOUT)
        {
            retries++;

            if (retries > MAX_RETRIES)
            {
                cout << "\nMaximum retries reached. Stopping!\n";
                closesocket(s);
                WSACleanup();
                return 1;
            }

            cout << "\nTimeout! Retransmitting from Frame "
                 << base << endl;

            for (int i = base; i < nextSeq; i++)
            {
                string data = "DATA|" + to_string(i);

                sendto(s, data.c_str(), data.length(), 0,
                       (sockaddr*)&server, sizeof(server));

                cout << "Resent Frame: " << i << endl;
            }

            timerStart = GetTickCount();
        }
    }

    cout << "\nAll frames sent and acknowledged successfully!\n";

    closesocket(s);
    WSACleanup();

    return 0;
}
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

    // Per-frame state (Selective Repeat has one timer per frame)
    vector<bool> acked(totalFrames, false);
    vector<DWORD> sendTime(totalFrames, 0);
    vector<int> retries(totalFrames, 0);

    int base = 0;      // oldest unacknowledged frame
    int nextSeq = 0;   // next new frame to send

    cout << "\nSelective Repeat Sender Started\n";

    while (base < totalFrames)
    {
        // 1. Send new frames that fit in the window
        while (nextSeq < base + windowSize && nextSeq < totalFrames)
        {
            string data = "DATA|" + to_string(nextSeq);

            sendto(s, data.c_str(), data.length(), 0,
                   (sockaddr*)&server, sizeof(server));

            sendTime[nextSeq] = GetTickCount();
            cout << "Sent Frame: " << nextSeq << endl;
            nextSeq++;
        }

        // 2. Wait only until the earliest pending timer expires
        DWORD wait = TIMEOUT;

        for (int i = base; i < nextSeq; i++)
        {
            if (acked[i]) continue;

            DWORD elapsed = GetTickCount() - sendTime[i];
            DWORD remaining = (elapsed >= (DWORD)TIMEOUT) ? 0 : TIMEOUT - elapsed;

            if (remaining < wait)
                wait = remaining;
        }

        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(s, &readSet);

        timeval tv;
        tv.tv_sec = wait / 1000;
        tv.tv_usec = (wait % 1000) * 1000;

        int ready = select(0, &readSet, NULL, NULL, &tv);

        if (ready == SOCKET_ERROR)
        {
            cout << "Socket error!\n";
            closesocket(s);
            WSACleanup();
            return 1;
        }

        // 3. Process an ACK if one arrived
        if (ready > 0)
        {
            char buffer[1024] = {0};
            sockaddr_in from{};
            int fromLen = sizeof(from);

            int n = recvfrom(s, buffer, sizeof(buffer) - 1, 0,
                             (sockaddr*)&from, &fromLen);

            if (n != SOCKET_ERROR)
            {
                buffer[n] = '\0';

                stringstream ss(buffer);
                string type;
                int ackNo;

                if (getline(ss, type, '|') && (ss >> ackNo) && type == "ACK")
                {
                    // Only ACKs for frames currently in flight count
                    if (ackNo >= base && ackNo < nextSeq)
                    {
                        if (!acked[ackNo])
                        {
                            acked[ackNo] = true;
                            cout << "Received ACK: " << ackNo << endl;
                        }
                        else
                        {
                            cout << "Duplicate ACK: " << ackNo << " (ignored)\n";
                        }

                        // Slide the window past consecutive acknowledged frames
                        while (base < nextSeq && acked[base])
                            base++;
                    }
                }
            }
        }

        // 4. Retransmit ONLY the frames whose own timer expired
        for (int i = base; i < nextSeq; i++)
        {
            if (acked[i]) continue;

            if (GetTickCount() - sendTime[i] >= (DWORD)TIMEOUT)
            {
                retries[i]++;

                if (retries[i] > MAX_RETRIES)
                {
                    cout << "\nMaximum retries reached for Frame " << i
                         << ". Stopping!\n";
                    closesocket(s);
                    WSACleanup();
                    return 1;
                }

                cout << "\nTimeout for Frame " << i << " -> Resending\n";

                string data = "DATA|" + to_string(i);

                sendto(s, data.c_str(), data.length(), 0,
                       (sockaddr*)&server, sizeof(server));

                sendTime[i] = GetTickCount();
            }
        }
    }

    cout << "\nAll frames sent and acknowledged successfully!\n";

    closesocket(s);
    WSACleanup();

    return 0;
}
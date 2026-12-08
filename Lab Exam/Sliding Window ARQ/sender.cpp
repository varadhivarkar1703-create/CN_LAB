#include <iostream>
#include <string>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

int main()
{
    const int TOTAL_FRAMES = 3;   // must match the receiver
    const int MAX_RETRIES = 5;
    const DWORD TIMEOUT = 2000;
    const int MAX_MSG = 1000;

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    SOCKET clientSocket = socket(AF_INET, SOCK_DGRAM, 0);

    if (clientSocket == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        WSACleanup();
        return 1;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(5000);
    server.sin_addr.s_addr = inet_addr("127.0.0.1");

    int seq = 0;

    for (int i = 0; i < TOTAL_FRAMES; i++)
    {
        // Read a valid message (1 to MAX_MSG characters)
        string message;

        while (true)
        {
            cout << "\nEnter message " << i + 1 << ": ";

            if (!getline(cin >> ws, message))
            {
                cout << "Input error!\n";
                closesocket(clientSocket);
                WSACleanup();
                return 1;
            }

            if (message.empty() || (int)message.length() > MAX_MSG)
                cout << "Message must be 1-" << MAX_MSG << " characters!\n";
            else
                break;
        }

        string frame = to_string(seq) + "|" + message;

        cout << "\nSending Frame: " << frame << endl;

        bool acknowledged = false;

        for (int attempt = 1; attempt <= MAX_RETRIES && !acknowledged; attempt++)
        {
            sendto(clientSocket, frame.c_str(), (int)frame.length(), 0,
                   (sockaddr*)&server, sizeof(server));

            cout << "Frame " << seq << " sent. Attempt: " << attempt << endl;

            // Wait up to TIMEOUT for the CORRECT ACK; ignore stale/wrong ones
            DWORD start = GetTickCount();

            while (true)
            {
                DWORD elapsed = GetTickCount() - start;

                if (elapsed >= TIMEOUT)
                {
                    cout << "ACK not received! Timeout occurred.\n";
                    cout << "Retransmitting frame...\n";
                    break;
                }

                DWORD remaining = TIMEOUT - elapsed;

                setsockopt(clientSocket, SOL_SOCKET, SO_RCVTIMEO,
                           (char*)&remaining, sizeof(remaining));

                char buffer[100] = {0};

                int bytes = recvfrom(clientSocket, buffer, sizeof(buffer) - 1,
                                     0, NULL, NULL);

                if (bytes == SOCKET_ERROR)
                {
                    int err = WSAGetLastError();

                    if (err == WSAETIMEDOUT)
                        continue;   // loop re-checks the deadline

                    if (err == WSAECONNRESET)
                    {
                        cout << "Receiver not reachable! Start the receiver first.\n";
                    }
                    else
                    {
                        cout << "Receive error: " << err << endl;
                    }

                    closesocket(clientSocket);
                    WSACleanup();
                    return 1;
                }

                string ack(buffer, bytes);

                if (ack == "ACK|" + to_string(seq))
                {
                    cout << "ACK " << seq << " received successfully!\n";
                    acknowledged = true;
                    break;
                }

                cout << "Ignored unexpected ACK: " << ack << endl;
            }
        }

        if (!acknowledged)
        {
            cout << "Maximum retries reached. Transmission failed!\n";
            closesocket(clientSocket);
            WSACleanup();
            return 1;
        }

        // Toggle sequence number
        seq = 1 - seq;
    }

    cout << "\nAll frames transmitted successfully!\n";

    closesocket(clientSocket);
    WSACleanup();

    return 0;
}
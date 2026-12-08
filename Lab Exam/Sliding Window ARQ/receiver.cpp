#include <iostream>
#include <string>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")


int main()
{
    const int TOTAL_FRAMES = 3;   // must match the sender

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    SOCKET serverSocket = socket(AF_INET, SOCK_DGRAM, 0);

    if (serverSocket == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        WSACleanup();
        return 1;
    }

    sockaddr_in server{}, client{};
    server.sin_family = AF_INET;
    server.sin_port = htons(5000);
    server.sin_addr.s_addr = INADDR_ANY;

    if (bind(serverSocket, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Bind failed! Is another receiver already running?\n";
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    // Simulate packet loss
    int choice;

    cout << "Choose simulation:\n";
    cout << "0. No packet loss\n";
    cout << "1. Drop first data frame\n";
    cout << "2. Drop first ACK\n";
    cout << "Enter choice: ";

    if (!(cin >> choice) || choice < 0 || choice > 2)
    {
        cout << "Invalid choice!\n";
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    // Stop waiting if the sender never shows up or dies (30 seconds)
    DWORD tmo = 30000;
    setsockopt(serverSocket, SOL_SOCKET, SO_RCVTIMEO,
               (char*)&tmo, sizeof(tmo));

    cout << "\nReceiver waiting for frames...\n";

    int expectedSeq = 0;
    int receivedCount = 0;

    bool droppedData = false;
    bool droppedAck = false;

    while (receivedCount < TOTAL_FRAMES)
    {
        char buffer[1024] = {0};
        int clientSize = sizeof(client);

        int bytes = recvfrom(serverSocket, buffer, sizeof(buffer) - 1, 0,
                             (sockaddr*)&client, &clientSize);

        if (bytes == SOCKET_ERROR)
        {
            if (WSAGetLastError() == WSAETIMEDOUT)
            {
                cout << "\nTimed out waiting for sender. Stopping!\n";
                closesocket(serverSocket);
                WSACleanup();
                return 1;
            }
            continue;
        }

        if (bytes == 0)
            continue;

        string frame(buffer, bytes);

        cout << "\nReceived Frame: " << frame << endl;

        // Check frame format: "<0 or 1>|<message>"
        if (frame.length() < 3 ||
            (frame[0] != '0' && frame[0] != '1') ||
            frame[1] != '|')
        {
            cout << "Invalid frame!\n";
            continue;
        }

        int seq = frame[0] - '0';
        string message = frame.substr(2);

        // Simulate loss of first data frame
        if (choice == 1 && !droppedData)
        {
            cout << "Data frame intentionally dropped!\n";
            droppedData = true;
            continue;
        }

        // Check sequence number
        if (seq == expectedSeq)
        {
            cout << "New frame received successfully!\n";
            cout << "Message: " << message << endl;

            receivedCount++;
            expectedSeq = 1 - expectedSeq;
        }
        else
        {
            cout << "Duplicate frame detected!\n";
            cout << "Data will not be delivered again.\n";
        }

        // Simulate loss of first ACK
        if (choice == 2 && !droppedAck)
        {
            cout << "ACK intentionally dropped!\n";
            droppedAck = true;
            continue;
        }

        // Send acknowledgement (also re-ACKs duplicates)
        string ack = "ACK|" + to_string(seq);

        sendto(serverSocket, ack.c_str(), (int)ack.length(), 0,
               (sockaddr*)&client, clientSize);

        cout << "ACK " << seq << " sent!\n";
    }

    cout << "\nAll frames received successfully!\n";

    closesocket(serverSocket);
    WSACleanup();

    return 0;
}
#include <iostream>
#include <string>
#include <winsock2.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

// Positions 1, 2, 4, 8, ... are parity bits; all others carry data.
bool isParityPos(int i)
{
    return (i & (i - 1)) == 0;
}

int main()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    SOCKET serverSocket = socket(AF_INET, SOCK_STREAM, 0);

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(5000);
    server.sin_addr.s_addr = INADDR_ANY;

    if (serverSocket == INVALID_SOCKET ||
        bind(serverSocket, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR ||
        listen(serverSocket, 1) == SOCKET_ERROR)
    {
        cout << "Socket setup failed! Is another receiver already running?\n";
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    cout << "Receiver waiting for connection...\n";

    SOCKET clientSocket = accept(serverSocket, NULL, NULL);
    if (clientSocket == INVALID_SOCKET)
    {
        cout << "Connection failed!\n";
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    cout << "Sender connected successfully!\n";

    // Read until the sender closes the connection
    string code;
    char buffer[64];
    int bytes;

    while ((bytes = recv(clientSocket, buffer, sizeof(buffer), 0)) > 0)
        code.append(buffer, bytes);

    closesocket(clientSocket);
    closesocket(serverSocket);
    WSACleanup();

    cout << "\nReceived Hamming Code: " << code << endl;

    // 11 bits = 7-bit ASCII, 12 bits = 8-bit ASCII
    int n = code.length();
    if (n != 11 && n != 12)
    {
        cout << "Invalid length! Expected 11 or 12 bits.\n";
        return 1;
    }

    int data[20] = {0};

    for (int i = 1; i <= n; i++)
    {
        if (code[i - 1] != '0' && code[i - 1] != '1')
        {
            cout << "Invalid binary data!\n";
            return 1;
        }
        data[i] = code[i - 1] - '0';
    }

    // Syndrome
    int syndrome = 0;
    for (int p = 1; p <= n; p <<= 1)
    {
        int parity = 0;
        for (int i = 1; i <= n; i++)
            if (i & p)
                parity ^= data[i];
        if (parity == 1)
            syndrome += p;
    }

    cout << "Syndrome: " << syndrome << endl;

    if (syndrome == 0)
    {
        cout << "No error detected!\n";
    }
    else if (syndrome <= n)
    {
        cout << "Error detected at position: " << syndrome << endl;
        data[syndrome] ^= 1;
        cout << "Error corrected successfully!\n";
    }
    else
    {
        cout << "Invalid syndrome! More than one bit is corrupted, cannot correct.\n";
        return 1;
    }

    cout << "\nCorrected Hamming Code: ";
    for (int i = 1; i <= n; i++)
        cout << data[i];
    cout << endl;

    // Extract data bits (MSB at the highest non-parity position)
    int ascii = 0;
    for (int i = n; i >= 1; i--)
        if (!isParityPos(i))
            ascii = (ascii << 1) | data[i];

    cout << "Corrected ASCII Value: " << ascii << endl;

    if (ascii >= 32 && ascii < 127)
        cout << "Original Character: " << char(ascii) << endl;
    else
        cout << "Original Character: (non-printable)\n";

    return 0;
}
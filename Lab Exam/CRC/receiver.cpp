#include <iostream>
#include <string>
#include <winsock2.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

bool isBinary(const string& s)
{
    if (s.empty()) return false;
    for (char c : s)
        if (c != '0' && c != '1') return false;
    return true;
}

// Mod-2 division. Returns the last (divisor.length() - 1) bits.
string divide(string bits, const string& divisor)
{
    int n = divisor.length();
    for (int i = 0; i + n <= (int)bits.length(); i++)
    {
        if (bits[i] == '1')
            for (int j = 0; j < n; j++)
                bits[i + j] = (bits[i + j] == divisor[j]) ? '0' : '1';
    }
    return bits.substr(bits.length() - (n - 1));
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

    if (bind(serverSocket, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR ||
        listen(serverSocket, 1) == SOCKET_ERROR)
    {
        cout << "Bind/listen failed!\n";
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

    // Read until sender closes the connection
    string message;
    char buffer[1024];
    int bytes;

    while ((bytes = recv(clientSocket, buffer, sizeof(buffer), 0)) > 0)
        message.append(buffer, bytes);

    closesocket(clientSocket);
    closesocket(serverSocket);
    WSACleanup();

    // Split generator and frame
    size_t sep = message.find('|');
    if (sep == string::npos)
    {
        cout << "Invalid received data!\n";
        return 1;
    }

    string divisor = message.substr(0, sep);
    string received = message.substr(sep + 1);

    cout << "\nReceived Generator: " << divisor;
    cout << "\nReceived Frame: " << received;

    // Validate
    if (!isBinary(divisor) || !isBinary(received) ||
        divisor.length() < 2 || divisor.front() != '1' || divisor.back() != '1' ||
        received.length() < divisor.length())
    {
        cout << "\nInvalid frame or generator!\n";
        return 1;
    }

    // CRC check
    string remainder = divide(received, divisor);
    cout << "\nCRC Remainder: " << remainder;

    if (remainder.find('1') != string::npos)
        cout << "\n\nError detected! Data is corrupted.\n";
    else
        cout << "\n\nNo error detected! Data received successfully.\n";

    return 0;
}
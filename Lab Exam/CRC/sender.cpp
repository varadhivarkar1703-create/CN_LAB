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
    string data, divisor;

    cout << "Enter data bits: ";
    cin >> data;
    cout << "Enter generator polynomial: ";
    cin >> divisor;

    if (!isBinary(data) || !isBinary(divisor))
    {
        cout << "Invalid binary input!\n";
        return 1;
    }

    // Generator must start and end with 1
    if (divisor.length() < 2 || divisor.front() != '1' || divisor.back() != '1')
    {
        cout << "Invalid generator polynomial!\n";
        return 1;
    }

    // Generate CRC
    string crc = divide(data + string(divisor.length() - 1, '0'), divisor);
    string transmitted = data + crc;

    cout << "\nDataword: " << data;
    cout << "\nGenerator: " << divisor;
    cout << "\nCRC Remainder: " << crc;
    cout << "\nTransmitted Frame: " << transmitted;

    // Introduce error
    int errorPos;
    cout << "\n\nEnter error position (0 for no error, 1-"
         << transmitted.length() << "): ";

    if (!(cin >> errorPos) || errorPos < 0 || errorPos > (int)transmitted.length())
    {
        cout << "Invalid error position!\n";
        return 1;
    }

    if (errorPos != 0)
    {
        transmitted[errorPos - 1] = (transmitted[errorPos - 1] == '0') ? '1' : '0';
        cout << "Error introduced at position: " << errorPos << "\n";
    }

    cout << "Frame being sent: " << transmitted << "\n";

    // Networking
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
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

    if (connect(s, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Connection failed! Start receiver first.\n";
        closesocket(s);
        WSACleanup();
        return 1;
    }

    // Send generator and frame
    string message = divisor + "|" + transmitted;
    int totalSent = 0;

    while (totalSent < (int)message.length())
    {
        int bytes = send(s, message.c_str() + totalSent,
                         (int)message.length() - totalSent, 0);
        if (bytes <= 0)
        {
            cout << "Sending failed!\n";
            closesocket(s);
            WSACleanup();
            return 1;
        }
        totalSent += bytes;
    }

    cout << "Data sent successfully!\n";

    closesocket(s);
    WSACleanup();
    return 0;
}
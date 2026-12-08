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
    int bits;
    cout << "Enter ASCII size (7 or 8 bits): ";
    if (!(cin >> bits) || (bits != 7 && bits != 8))
    {
        cout << "Please enter 7 or 8!\n";
        return 1;
    }
    cin.ignore(10000, '\n');

    string line;
    cout << "Enter a character: ";
    getline(cin, line);

    if (line.length() != 1)
    {
        cout << "Enter exactly one character!\n";
        return 1;
    }

    int ascii = (unsigned char)line[0];

    if (bits == 7 && ascii > 127)
    {
        cout << "Character does not fit in 7 bits!\n";
        return 1;
    }

    // Smallest r such that 2^r >= bits + r + 1
    int r = 0;
    while ((1 << r) < bits + r + 1)
        r++;

    int n = bits + r;   // 11 for 7-bit, 12 for 8-bit

    int data[20] = {0};

    // Place data bits (MSB at the highest position) in non-parity positions
    int j = bits - 1;
    for (int i = n; i >= 1; i--)
    {
        if (!isParityPos(i))
        {
            data[i] = (ascii >> j) & 1;
            j--;
        }
    }

    // Even parity bits
    for (int p = 1; p <= n; p <<= 1)
    {
        int parity = 0;
        for (int i = 1; i <= n; i++)
            if ((i & p) && i != p)
                parity ^= data[i];
        data[p] = parity;
    }

    string code = "";
    for (int i = 1; i <= n; i++)
        code += char(data[i] + '0');

    cout << "\nASCII Value: " << ascii;
    cout << "\n" << bits << "-bit ASCII: ";
    for (int i = bits - 1; i >= 0; i--)
        cout << ((ascii >> i) & 1);
    cout << "\nGenerated Hamming Code (" << n << " bits): " << code;

    // Introduce an error
    int errorPos;
    cout << "\n\nEnter error position (0 for no error, 1-" << n << "): ";

    if (!(cin >> errorPos) || errorPos < 0 || errorPos > n)
    {
        cout << "Invalid error position!\n";
        return 1;
    }

    if (errorPos != 0)
    {
        data[errorPos] ^= 1;
        cout << "Error introduced at position: " << errorPos << "\n";
    }

    string transmitted = "";
    for (int i = 1; i <= n; i++)
        transmitted += char(data[i] + '0');

    cout << "Transmitted Code: " << transmitted << "\n";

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

    cout << "\nConnecting to receiver...\n";

    if (connect(s, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Connection failed! Start receiver first.\n";
        closesocket(s);
        WSACleanup();
        return 1;
    }

    int totalSent = 0;
    while (totalSent < (int)transmitted.length())
    {
        int bytes = send(s, transmitted.c_str() + totalSent,
                         (int)transmitted.length() - totalSent, 0);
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
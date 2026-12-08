// PACKET SENDER (menu driven) - generates traffic to analyse in Wireshark
// Build: g++ packet_sender.cpp -o packet_sender -lws2_32
//
// Every message you send travels inside an Ethernet frame -> IP packet ->
// TCP segment or UDP datagram, so one capture shows all four formats.
//
// Run packet_receiver on the other machine FIRST and pick the same protocol.

#include <iostream>
#include <string>
#include <cstdlib>
#include <winsock2.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;
const int MAX_MSG = 1000;       // normal messages
const int BIG_SIZE = 4000;      // /big message (bigger than one Ethernet frame)

unsigned long ipAddr = INADDR_NONE;
string ipText;

// send() may send only part of the data, so loop until everything is sent
bool sendAll(SOCKET s, const char* data, int len)
{
    int sent = 0;
    while (sent < len)
    {
        int n = send(s, data + sent, len - sent, 0);
        if (n == SOCKET_ERROR || n == 0)
            return false;
        sent += n;
    }
    return true;
}

// Ask for the receiver's IP until a valid one is typed
void askIp()
{
    while (true)
    {
        cout << "Enter receiver IP address: ";
        if (!getline(cin, ipText))
            exit(0);

        ipAddr = inet_addr(ipText.c_str());
        if (ipAddr != INADDR_NONE)
            return;

        cout << "Invalid IP address, try again.\n";
    }
}

// ---------------- TCP ----------------
void tcpMode()
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(PORT);
    server.sin_addr.s_addr = ipAddr;

    cout << "Connecting to " << ipText << ":" << PORT << " ...\n";
    cout << "(Wireshark: you will see SYN, SYN-ACK, ACK = the 3-way handshake)\n";

    if (connect(s, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Connection failed! Start the receiver (TCP mode) first and check IP/firewall.\n";
        closesocket(s);
        return;
    }

    cout << "Connected! Type a message, /big for " << BIG_SIZE
         << " bytes, /quit to close.\n";

    string msg;

    while (true)
    {
        cout << "TCP> ";
        if (!getline(cin, msg) || msg == "/quit")
            break;

        if (msg.empty())
            continue;

        if (msg == "/big")
            msg = string(BIG_SIZE, 'A');       // TCP will split this into segments
        else if ((int)msg.length() > MAX_MSG)
        {
            cout << "Message too long (max " << MAX_MSG << " characters).\n";
            continue;
        }

        if (!sendAll(s, msg.c_str(), (int)msg.length()))
        {
            cout << "Sending failed!\n";
            break;
        }

        // The echo can come back in several pieces: read until all bytes are back
        string echo;
        char buf[2048];
        bool lost = false;

        while (echo.length() < msg.length())
        {
            int n = recv(s, buf, sizeof(buf), 0);
            if (n <= 0)
            {
                cout << "Connection closed by the receiver.\n";
                lost = true;
                break;
            }
            echo.append(buf, n);
        }

        if (lost)
            break;

        if (echo.length() <= 100)
            cout << "Echo from receiver: " << echo << "\n";
        else
            cout << "Echo from receiver: " << echo.length() << " bytes\n";
    }

    closesocket(s);        // sends FIN (connection close)
    cout << "TCP connection closed (Wireshark: FIN, ACK packets).\n";
}

// ---------------- UDP ----------------
void udpMode()
{
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return;
    }

    // UDP never guarantees a reply, so do not wait forever (3 seconds)
    DWORD tmo = 3000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(PORT);
    server.sin_addr.s_addr = ipAddr;

    cout << "Sending UDP to " << ipText << ":" << PORT
         << ". Type a message, /big for " << BIG_SIZE
         << " bytes, /quit to go back.\n";
    cout << "(UDP has no handshake: the first packet you see is your data)\n";

    string msg;

    while (true)
    {
        cout << "UDP> ";
        if (!getline(cin, msg))
            break;

        if (msg == "/quit")
        {
            // tell the receiver to leave UDP mode too
            sendto(s, "/quit", 5, 0, (sockaddr*)&server, sizeof(server));
            break;
        }

        if (msg.empty())
            continue;

        if (msg == "/big")
            msg = string(BIG_SIZE, 'A');       // IP will fragment this
        else if ((int)msg.length() > MAX_MSG)
        {
            cout << "Message too long (max " << MAX_MSG << " characters).\n";
            continue;
        }

        if (sendto(s, msg.c_str(), (int)msg.length(), 0,
                   (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
        {
            cout << "Sending failed (error " << WSAGetLastError() << ")\n";
            continue;
        }

        char buf[8192];
        sockaddr_in from{};
        int fromLen = sizeof(from);

        int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr*)&from, &fromLen);

        if (n == SOCKET_ERROR)
        {
            int e = WSAGetLastError();

            if (e == WSAETIMEDOUT)
                cout << "No reply within 3 seconds (UDP does not guarantee delivery).\n";
            else if (e == WSAECONNRESET)
                cout << "Receiver not reachable! Start the receiver (UDP mode) first.\n";
            else
                cout << "Receive error " << e << "\n";

            continue;
        }

        if (n <= 100)
            cout << "Echo from receiver: " << string(buf, n) << "\n";
        else
            cout << "Echo from receiver: " << n << " bytes\n";
    }

    closesocket(s);
}

int main()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    askIp();

    while (true)
    {
        cout << "\n===== PACKET SENDER =====\n"
             << "Receiver: " << ipText << ":" << PORT << "\n"
             << "1. Send over TCP\n"
             << "2. Send over UDP\n"
             << "3. Change receiver IP\n"
             << "4. Exit\n"
             << "Choice: ";

        string line;
        if (!getline(cin, line))
            break;

        int choice = atoi(line.c_str());

        if (choice == 1)
            tcpMode();
        else if (choice == 2)
            udpMode();
        else if (choice == 3)
            askIp();
        else if (choice == 4)
            break;
        else
            cout << "Invalid choice!\n";
    }

    WSACleanup();
    return 0;
}

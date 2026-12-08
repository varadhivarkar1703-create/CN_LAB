// Hello + File Transfer (menu driven) - RECEIVER (TCP server)
// Build: g++ peer_receiver.cpp -o peer_receiver -lws2_32
//
// Protocol (command lines end with '\n'):
//   sender   -> HELLO|<sender name>
//   receiver -> HELLO|<receiver name>
//   sender   -> FILE|<filename>|<size in bytes>   followed by <size> raw bytes
//   receiver -> OK|<bytes received>   or   ERR|<reason>
//   sender   -> QUIT

#include <iostream>
#include <fstream>
#include <string>
#include <cstdio>
#include <algorithm>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;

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

// Reads one line (up to '\n'), byte by byte so no file data is consumed.
bool recvLine(SOCKET s, string& line)
{
    line.clear();
    char c;
    while (line.length() < 512)
    {
        int n = recv(s, &c, 1, 0);
        if (n <= 0)
            return false;
        if (c == '\n')
            return true;
        if (c != '\r')
            line += c;
    }
    return false;
}

bool sendLine(SOCKET s, const string& msg)
{
    string line = msg + "\n";
    return sendAll(s, line.c_str(), (int)line.length());
}

// Handles "<filename>|<size>" followed by the file bytes.
// Returns true if the session can continue, false if it must end
// (after an error the byte stream can no longer be trusted).
bool receiveFile(SOCKET c, const string& arg)
{
    size_t bar = arg.rfind('|');
    if (bar == string::npos || bar == 0)
    {
        cout << "Malformed file header!\n";
        sendLine(c, "ERR|Malformed header");
        return false;
    }

    string name = arg.substr(0, bar);
    string sizeStr = arg.substr(bar + 1);

    // Keep only the file name: never trust a path sent by the peer
    size_t slash = name.find_last_of("/\\");
    if (slash != string::npos)
        name = name.substr(slash + 1);

    if (name.empty() || name == "." || name == ".." ||
        name.find(':') != string::npos)
    {
        cout << "Unsafe file name rejected!\n";
        sendLine(c, "ERR|Bad file name");
        return false;
    }

    if (sizeStr.empty() || sizeStr.length() > 18 ||
        sizeStr.find_first_not_of("0123456789") != string::npos)
    {
        cout << "Invalid file size in header!\n";
        sendLine(c, "ERR|Bad size");
        return false;
    }

    long long size = stoll(sizeStr);

    // "received_" prefix so testing on one PC never overwrites the original
    string outName = "received_" + name;

    ofstream out(outName, ios::binary);
    if (!out)
    {
        cout << "Cannot create " << outName << "\n";
        sendLine(c, "ERR|Cannot create file");
        return false;
    }

    cout << "Receiving \"" << name << "\" (" << size << " bytes)...\n";

    char buf[4096];
    long long received = 0;

    while (received < size)
    {
        int want = (int)min<long long>(sizeof(buf), size - received);
        int n = recv(c, buf, want, 0);

        if (n <= 0)
        {
            cout << "Connection lost after " << received << " of "
                 << size << " bytes!\n";
            out.close();
            remove(outName.c_str());
            return false;
        }

        out.write(buf, n);
        if (!out)
        {
            cout << "Disk write failed!\n";
            out.close();
            remove(outName.c_str());
            sendLine(c, "ERR|Disk write failed");
            return false;
        }

        received += n;
    }

    out.close();

    cout << "File saved as " << outName << " (" << received << " bytes)\n";

    return sendLine(c, "OK|" + to_string(received));
}

int run()
{
    string myName;
    cout << "Enter your name: ";
    getline(cin, myName);

    if (myName.empty())
    {
        cout << "Name cannot be empty!\n";
        return 1;
    }

    SOCKET serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return 1;
    }

    sockaddr_in server{}, client{};
    server.sin_family = AF_INET;
    server.sin_port = htons(PORT);
    server.sin_addr.s_addr = INADDR_ANY;

    if (bind(serverSocket, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR ||
        listen(serverSocket, 1) == SOCKET_ERROR)
    {
        cout << "Bind/listen failed! Is another receiver already running?\n";
        closesocket(serverSocket);
        return 1;
    }

    cout << "\nReceiver waiting on port " << PORT << "...\n";

    int clientSize = sizeof(client);
    SOCKET c = accept(serverSocket, (sockaddr*)&client, &clientSize);

    if (c == INVALID_SOCKET)
    {
        cout << "Connection failed!\n";
        closesocket(serverSocket);
        return 1;
    }

    cout << "Sender connected from " << inet_ntoa(client.sin_addr) << "\n";

    // Stop waiting if the sender goes silent for 5 minutes
    DWORD tmo = 300000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    while (true)
    {
        string req;

        if (!recvLine(c, req))
        {
            cout << "\nConnection closed or timed out.\n";
            break;
        }

        if (req == "QUIT")
        {
            cout << "\nSender ended the session.\n";
            break;
        }

        if (req.compare(0, 6, "HELLO|") == 0)
        {
            string theirName = req.substr(6);

            if (theirName.empty())
            {
                sendLine(c, "ERR|Empty name");
                continue;
            }

            cout << "\nSender says: Hello from " << theirName << "\n";

            if (!sendLine(c, "HELLO|" + myName))
            {
                cout << "Sending failed!\n";
                break;
            }

            cout << "Replied: Hello from " << myName << "\n";
        }
        else if (req.compare(0, 5, "FILE|") == 0)
        {
            cout << "\nFile transfer request: " << req << "\n";

            if (!receiveFile(c, req.substr(5)))
                break;
        }
        else
        {
            cout << "\nUnknown command: " << req << "\n";
            sendLine(c, "ERR|Unknown command");
        }
    }

    closesocket(c);
    closesocket(serverSocket);
    return 0;
}

int main()
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        cout << "WSAStartup failed!\n";
        return 1;
    }

    int rc = run();

    WSACleanup();
    return rc;
}

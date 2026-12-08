// Hello + File Transfer (menu driven) - SENDER (TCP client)
// Build: g++ peer_sender.cpp -o peer_sender -lws2_32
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

// Reads one line (up to '\n').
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

// Menu option 1. Returns false if the connection failed.
bool sayHello(SOCKET s, const string& name)
{
    if (!sendLine(s, "HELLO|" + name))
    {
        cout << "Sending failed!\n";
        return false;
    }

    cout << "Sent: Hello from " << name << "\n";

    string reply;
    if (!recvLine(s, reply))
    {
        cout << "No reply from receiver!\n";
        return false;
    }

    if (reply.compare(0, 6, "HELLO|") == 0)
        cout << "Receiver says: Hello from " << reply.substr(6) << "\n";
    else
        cout << "Receiver replied: " << reply << "\n";

    return true;
}

// Menu option 2. Returns false if the connection failed or the session must end.
bool sendFile(SOCKET s)
{
    string path;

    cout << "Enter path of the file to send: ";
    if (!getline(cin, path))
        return false;

    // Remove quotes (added when a file is dragged into the terminal)
    if (path.length() >= 2 && path.front() == '"' && path.back() == '"')
        path = path.substr(1, path.length() - 2);

    ifstream in(path, ios::binary);
    if (!in)
    {
        cout << "Cannot open file: " << path << "\n";
        return true;   // nothing was sent, session is still fine
    }

    in.seekg(0, ios::end);
    long long size = (long long)in.tellg();
    in.seekg(0, ios::beg);

    if (size < 0)
    {
        cout << "Cannot determine file size!\n";
        return true;
    }

    // Send only the file name, not the full path
    size_t slash = path.find_last_of("/\\");
    string filename = (slash == string::npos) ? path : path.substr(slash + 1);

    if (filename.empty())
    {
        cout << "Invalid file name!\n";
        return true;
    }

    // 1. Header
    if (!sendLine(s, "FILE|" + filename + "|" + to_string(size)))
    {
        cout << "Sending header failed!\n";
        return false;
    }

    cout << "Sending \"" << filename << "\" (" << size << " bytes)...\n";

    // 2. Exactly 'size' bytes
    char buf[4096];
    long long sent = 0;

    while (sent < size)
    {
        in.read(buf, (streamsize)min<long long>(sizeof(buf), size - sent));
        int got = (int)in.gcount();

        if (got <= 0)
        {
            cout << "File read error!\n";
            return false;   // receiver is mid-file, so the session cannot continue
        }

        if (!sendAll(s, buf, got))
        {
            cout << "Sending failed! The receiver may have rejected the file.\n";
            return false;
        }

        sent += got;
    }

    cout << "All " << sent << " bytes sent. Waiting for confirmation...\n";

    // 3. Confirmation
    string reply;
    if (!recvLine(s, reply))
    {
        cout << "No confirmation received!\n";
        return false;
    }

    if (reply == "OK|" + to_string(size))
    {
        cout << "Transfer successful! Receiver confirmed " << size << " bytes.\n";
        return true;
    }

    cout << "Transfer failed. Receiver replied: " << reply << "\n";
    return false;
}

int run()
{
    string name, ip;

    cout << "Enter your name: ";
    getline(cin, name);

    if (name.empty())
    {
        cout << "Name cannot be empty!\n";
        return 1;
    }

    cout << "Enter receiver IP address (127.0.0.1 for the same PC): ";
    getline(cin, ip);

    unsigned long addr = inet_addr(ip.c_str());
    if (addr == INADDR_NONE)
    {
        cout << "Invalid IP address!\n";
        return 1;
    }

    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return 1;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(PORT);
    server.sin_addr.s_addr = addr;

    cout << "Connecting to " << ip << ":" << PORT << "...\n";

    if (connect(s, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Connection failed! Start the receiver first and check the IP/firewall.\n";
        closesocket(s);
        return 1;
    }

    cout << "Connected!\n";

    // Don't wait forever for a reply (30 seconds)
    DWORD tmo = 30000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    bool alive = true;

    while (alive)
    {
        cout << "\n===== Peer Menu =====\n";
        cout << "1. Say Hello\n";
        cout << "2. Send File\n";
        cout << "0. Exit\n";
        cout << "Enter choice: ";

        string choice;
        if (!getline(cin, choice) || choice == "0")
            break;

        if (choice == "1")
            alive = sayHello(s, name);
        else if (choice == "2")
            alive = sendFile(s);
        else
            cout << "Invalid choice!\n";
    }

    if (alive)
    {
        sendLine(s, "QUIT");
        cout << "\nSession ended.\n";
    }
    else
    {
        cout << "\nSession ended due to an error.\n";
    }

    closesocket(s);
    return alive ? 0 : 1;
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

// Multithreaded chat - SENDER (TCP client, connects to the receiver)
// Build: g++ chat_sender.cpp -o chat_sender -lws2_32
//
// Once connected, BOTH sides can type and read at the same time:
//   main thread     - reads what you type and sends it
//   receive thread  - prints what the other side sends as soon as it arrives
// Uses Win32 threads (CreateThread), which work with every MinGW build.
//
// Protocol (one text line per message, ending with '\n'):
//   sender   -> HELLO|<name>        receiver -> HELLO|<name>  or  ERR|<reason>
//   either   -> MSG|<text>
//   either   -> QUIT

#include <iostream>
#include <string>
#include <cctype>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;
const int MAX_NAME = 20;
const int MAX_TEXT = 400;

CRITICAL_SECTION g_print;          // keeps console lines from interleaving
SOCKET g_s = INVALID_SOCKET;       // the connected peer
string g_peerName;
volatile LONG g_connected = 1;
volatile LONG g_quitting = 0;

void say(const string& m)
{
    EnterCriticalSection(&g_print);
    cout << m << endl;
    LeaveCriticalSection(&g_print);
}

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

bool sendLine(SOCKET s, const string& msg)
{
    string line = msg + "\n";
    return sendAll(s, line.c_str(), (int)line.length());
}

// Buffered line reader: TCP is a byte stream, so one recv() can hold
// half a message or several messages.
struct LineReader
{
    SOCKET s;
    string buf;

    bool readLine(string& out)
    {
        while (true)
        {
            size_t nl = buf.find('\n');
            if (nl != string::npos)
            {
                out = buf.substr(0, nl);
                buf.erase(0, nl + 1);
                if (!out.empty() && out.back() == '\r')
                    out.pop_back();
                return true;
            }

            if (buf.length() > 2048)
                return false;               // a line this long is not ours

            char tmp[1024];
            int n = recv(s, tmp, sizeof(tmp), 0);
            if (n <= 0)
                return false;
            buf.append(tmp, n);
        }
    }
};

LineReader g_reader;   // shared by the handshake and the receive thread

string trim(const string& s)
{
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos)
        return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool validName(const string& n)
{
    if (n.empty() || (int)n.length() > MAX_NAME)
        return false;
    for (char c : n)
        if (!isalnum((unsigned char)c) && c != '_' && c != '-')
            return false;
    return true;
}

// Receive thread: prints everything the other side sends
DWORD WINAPI recvThread(LPVOID)
{
    string line;
    bool leftPolitely = false;

    while (g_reader.readLine(line))
    {
        if (line.compare(0, 4, "MSG|") == 0)
            say("[" + g_peerName + "] " + line.substr(4));
        else if (line == "QUIT")
        {
            leftPolitely = true;
            break;
        }
    }

    InterlockedExchange(&g_connected, 0);

    if (!g_quitting)
    {
        if (leftPolitely)
            say("*** " + g_peerName + " left the chat. Press Enter to exit.");
        else
            say("*** Connection lost. Press Enter to exit.");
    }
    return 0;
}

// Runs the chat once the handshake is done
void chatSession()
{
    HANDLE receiver = CreateThread(NULL, 0, recvThread, NULL, 0, NULL);
    if (receiver == NULL)
    {
        cout << "Could not start the receive thread!\n";
        closesocket(g_s);
        return;
    }

    string text;
    while (getline(cin, text))
    {
        if (!g_connected)
            break;

        text = trim(text);

        if (text.empty())
            continue;

        if (text == "/quit")
            break;

        if ((int)text.length() > MAX_TEXT)
        {
            text.resize(MAX_TEXT);
            say("*** Message shortened to " + to_string(MAX_TEXT) + " characters");
        }

        if (!sendLine(g_s, "MSG|" + text))
        {
            say("*** Sending failed. The connection is lost.");
            break;
        }
    }

    // Leave politely
    InterlockedExchange(&g_quitting, 1);

    if (g_connected)
    {
        sendLine(g_s, "QUIT");
        shutdown(g_s, SD_SEND);                 // lets the receive thread end by itself
        WaitForSingleObject(receiver, 2000);
    }

    closesocket(g_s);
    CloseHandle(receiver);
    cout << "You left the chat.\n";
}

int run()
{
    string myName, ip;

    cout << "Enter your name: ";
    getline(cin, myName);
    myName = trim(myName);

    if (!validName(myName))
    {
        cout << "Name must be 1-20 letters, digits, _ or -\n";
        return 1;
    }

    cout << "Enter receiver IP address (127.0.0.1 for the same PC): ";
    getline(cin, ip);
    ip = trim(ip);

    unsigned long addr = inet_addr(ip.c_str());
    if (addr == INADDR_NONE)
    {
        cout << "Invalid IP address!\n";
        return 1;
    }

    g_s = socket(AF_INET, SOCK_STREAM, 0);
    if (g_s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return 1;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(PORT);
    server.sin_addr.s_addr = addr;

    cout << "Connecting to " << ip << ":" << PORT << "...\n";

    if (connect(g_s, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Connection failed! Start the receiver first and check the IP/firewall.\n";
        closesocket(g_s);
        return 1;
    }

    // A stuck peer must never freeze our sending
    DWORD snd = 5000;
    setsockopt(g_s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&snd, sizeof(snd));

    // ---- handshake: the receiver has 30 seconds to answer ----
    DWORD tmo = 30000;
    setsockopt(g_s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    g_reader.s = g_s;

    string reply;
    if (!sendLine(g_s, "HELLO|" + myName) || !g_reader.readLine(reply))
    {
        cout << "The receiver did not answer!\n";
        closesocket(g_s);
        return 1;
    }

    if (reply.compare(0, 6, "HELLO|") != 0)
    {
        if (reply.compare(0, 4, "ERR|") == 0)
            cout << "Receiver refused: " << reply.substr(4) << "\n";
        else
            cout << "Unexpected reply from the receiver!\n";
        closesocket(g_s);
        return 1;
    }

    g_peerName = trim(reply.substr(6));

    if (!validName(g_peerName))
    {
        cout << "The receiver sent an invalid name. Closing.\n";
        closesocket(g_s);
        return 1;
    }

    tmo = 0;    // wait forever from now on
    setsockopt(g_s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    cout << "\nConnected to " << g_peerName << " (" << ip << ").\n";
    cout << "Type a message and press Enter. Type /quit to leave.\n\n";

    chatSession();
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

    InitializeCriticalSection(&g_print);

    int rc = run();

    DeleteCriticalSection(&g_print);
    WSACleanup();
    return rc;
}

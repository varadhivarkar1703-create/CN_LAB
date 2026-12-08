// Multithreaded chat over UDP - SENDER (says HELLO to the receiver first)
// Build: g++ udp_chat_sender.cpp -o udp_chat_sender -lws2_32
//
// UDP has no connections, so "connected" here only means: the receiver answered
// our HELLO and from now on we talk to that address only.
//   main thread     - reads what you type and sends it
//   receive thread  - prints what the other side sends as soon as it arrives
//
// Protocol (ONE message per datagram, so no line framing is needed):
//   sender   -> HELLO|<name>          receiver -> HELLO|<name>  or  ERR|<reason>
//   either   -> MSG|<seq>|<text>      seq = 1, 2, 3 ... per sender
//   either   -> QUIT
// UDP may lose, duplicate or reorder datagrams, so every message carries a
// sequence number. The receiver drops duplicates and reports missing ones.

#include <iostream>
#include <string>
#include <set>
#include <cctype>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;
const int MAX_NAME = 20;
const int MAX_TEXT = 400;            // keeps every datagram far below the 1500-byte MTU
const bool IS_RECEIVER = false;      // the only line that differs from the receiver file

CRITICAL_SECTION g_print;            // keeps console lines from interleaving
SOCKET g_s = INVALID_SOCKET;
sockaddr_in g_peer{};                // the one address we talk to
string g_peerName;
volatile LONG g_quitting = 0;        // we are leaving
volatile LONG g_ended = 0;           // the receive thread has stopped
volatile LONG g_peerLeft = 0;        // the other side said QUIT
string g_myName;

void say(const string& m)
{
    EnterCriticalSection(&g_print);
    cout << m << endl;
    LeaveCriticalSection(&g_print);
}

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

bool samePeer(const sockaddr_in& a)
{
    return a.sin_addr.s_addr == g_peer.sin_addr.s_addr && a.sin_port == g_peer.sin_port;
}

bool sendTo(const sockaddr_in& to, const string& msg)
{
    return sendto(g_s, msg.c_str(), (int)msg.length(), 0,
                  (const sockaddr*)&to, sizeof(to)) != SOCKET_ERROR;
}

// Receive thread: prints everything the other side sends
DWORD WINAPI recvThread(LPVOID)
{
    char buf[2048];
    int errors = 0;
    bool unreachableShown = false;
    unsigned lastSeq = 0;            // highest sequence number seen so far
    set<unsigned> seen;              // to recognise duplicates

    while (!g_quitting)
    {
        sockaddr_in from{};
        int fromLen = sizeof(from);

        int n = recvfrom(g_s, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &fromLen);

        if (n == SOCKET_ERROR)
        {
            int e = WSAGetLastError();

            if (e == WSAETIMEDOUT)
                continue;            // just our 0.5 s wake-up to check g_quitting

            // Windows reports an earlier ICMP "port unreachable" here
            if (e == WSAECONNRESET)
            {
                if (!unreachableShown)
                {
                    say("*** The other side is not reachable (is it still running?)");
                    unreachableShown = true;
                }
                continue;
            }

            if (++errors > 100)
            {
                say("*** Network error. Press Enter to exit.");
                break;
            }
            Sleep(50);
            continue;
        }

        errors = 0;

        if (!samePeer(from))
            continue;                // strangers are ignored

        unreachableShown = false;

        string line = trim(string(buf, n));

        if (line.compare(0, 4, "MSG|") == 0)
        {
            string rest = line.substr(4);
            size_t bar = rest.find('|');
            if (bar == string::npos)
                continue;

            string seqStr = rest.substr(0, bar);
            string text = trim(rest.substr(bar + 1));

            if (seqStr.empty() || seqStr.length() > 9 ||
                seqStr.find_first_not_of("0123456789") != string::npos || text.empty())
                continue;

            unsigned seq = (unsigned)stoul(seqStr);

            if ((int)text.length() > MAX_TEXT)
                text.resize(MAX_TEXT);

            if (seen.count(seq))
                continue;            // duplicate datagram: show it only once

            seen.insert(seq);

            if (seq > lastSeq + 1)
                say("*** " + to_string(seq - lastSeq - 1) +
                    " message(s) missing (lost or delayed)");

            if (seq < lastSeq)
                say("[" + g_peerName + "] " + text + "   (arrived late)");
            else
                say("[" + g_peerName + "] " + text);

            if (seq > lastSeq)
                lastSeq = seq;
        }
        else if (line == "QUIT")
        {
            InterlockedExchange(&g_peerLeft, 1);
            say("*** " + g_peerName + " left the chat. Press Enter to exit.");
            break;
        }
        else if (IS_RECEIVER && line.compare(0, 6, "HELLO|") == 0)
        {
            sendTo(g_peer, "HELLO|" + g_myName);   // our answer was lost: answer again
        }
    }

    InterlockedExchange(&g_ended, 1);
    return 0;
}

// Runs the chat once the handshake is done
void chatSession()
{
    // wake up every 0.5 s so the receive thread can notice g_quitting
    DWORD tmo = 500;
    setsockopt(g_s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    HANDLE receiver = CreateThread(NULL, 0, recvThread, NULL, 0, NULL);
    if (receiver == NULL)
    {
        cout << "Could not start the receive thread!\n";
        closesocket(g_s);
        return;
    }

    unsigned seq = 0;
    string text;

    while (getline(cin, text))
    {
        if (g_peerLeft || g_ended)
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

        seq++;
        if (!sendTo(g_peer, "MSG|" + to_string(seq) + "|" + text))
            say("*** Sending failed (error " + to_string(WSAGetLastError()) + ")");
    }

    // Leave: UDP may lose a datagram, so QUIT goes out three times
    InterlockedExchange(&g_quitting, 1);

    if (!g_peerLeft)
    {
        for (int i = 0; i < 3; i++)
        {
            sendTo(g_peer, "QUIT");
            Sleep(30);
        }
    }

    WaitForSingleObject(receiver, 3000);
    closesocket(g_s);
    CloseHandle(receiver);
    cout << "You left the chat.\n";
}

int run()
{
    string ip;

    cout << "Enter your name: ";
    getline(cin, g_myName);
    g_myName = trim(g_myName);

    if (!validName(g_myName))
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

    g_s = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return 1;
    }

    g_peer.sin_family = AF_INET;
    g_peer.sin_port = htons(PORT);
    g_peer.sin_addr.s_addr = addr;

    cout << "Saying hello to " << ip << ":" << PORT << "...\n";

    // ---- handshake: HELLO may be lost, so try 3 times, 2 seconds each ----
    const DWORD WAIT_MS = 2000;
    bool answered = false;

    for (int attempt = 1; attempt <= 3 && !answered; attempt++)
    {
        if (!sendTo(g_peer, "HELLO|" + g_myName))
        {
            cout << "Sending failed (error " << WSAGetLastError() << ")\n";
            closesocket(g_s);
            return 1;
        }

        DWORD start = GetTickCount();

        while (!answered)
        {
            DWORD elapsed = GetTickCount() - start;
            if (elapsed >= WAIT_MS)
                break;

            DWORD remaining = WAIT_MS - elapsed;
            setsockopt(g_s, SOL_SOCKET, SO_RCVTIMEO,
                       (const char*)&remaining, sizeof(remaining));

            char buf[2048];
            sockaddr_in from{};
            int fromLen = sizeof(from);

            int n = recvfrom(g_s, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &fromLen);

            if (n == SOCKET_ERROR)
            {
                int e = WSAGetLastError();

                if (e == WSAETIMEDOUT)
                    continue;        // the loop re-checks the deadline

                if (e == WSAECONNRESET)
                    cout << "Receiver not reachable! Start the receiver first.\n";
                else
                    cout << "Receive error " << e << "\n";

                closesocket(g_s);
                return 1;
            }

            if (!samePeer(from))
                continue;

            string reply = trim(string(buf, n));

            if (reply.compare(0, 6, "HELLO|") == 0)
            {
                g_peerName = trim(reply.substr(6));
                if (!validName(g_peerName))
                {
                    cout << "The receiver sent an invalid name. Closing.\n";
                    closesocket(g_s);
                    return 1;
                }
                answered = true;
            }
            else if (reply.compare(0, 4, "ERR|") == 0)
            {
                cout << "Receiver refused: " << reply.substr(4) << "\n";
                closesocket(g_s);
                return 1;
            }
        }
    }

    if (!answered)
    {
        cout << "No answer after 3 attempts. Is the receiver running, and is the IP/firewall right?\n";
        closesocket(g_s);
        return 1;
    }

    cout << "\nConnected to " << g_peerName << " (" << ip << ":" << PORT << ").\n";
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

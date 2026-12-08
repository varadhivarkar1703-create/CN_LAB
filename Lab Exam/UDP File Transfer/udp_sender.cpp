// UDP file transfer (Script, Text, Audio, Video) - SENDER
// Build: g++ udp_sender.cpp -o udp_sender -lws2_32
//
// UDP is unreliable, so reliability is built on top (stop-and-wait):
//   sender   -> START|<TYPE>|<filename>|<size>      receiver -> ACK|START  or  ERR|<reason>
//   sender   -> DATA|<seq>|<up to 1400 bytes>       receiver -> ACK|<seq>
// Each packet is retransmitted if its ACK does not arrive in time.

#include <iostream>
#include <iomanip>
#include <fstream>
#include <string>
#include <vector>
#include <cctype>
#include <chrono>
#include <algorithm>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;
const int PAYLOAD = 1400;        // keeps each datagram under the 1500-byte Ethernet MTU
const DWORD TIMEOUT = 1000;      // ms to wait for an ACK
const int MAX_RETRIES = 10;

int g_retransmits = 0;

vector<string> allowedExts(const string& type)
{
    if (type == "SCRIPT") return {"py", "sh", "bat", "cmd", "ps1", "js", "pl"};
    if (type == "TEXT")   return {"txt", "md", "csv", "log"};
    if (type == "AUDIO")  return {"mp3", "wav", "aac", "flac", "ogg", "m4a", "wma"};
    if (type == "VIDEO")  return {"mp4", "mkv", "avi", "mov", "wmv", "flv", "webm", "3gp"};
    return {};
}

bool isAllowed(const string& name, const string& type)
{
    size_t dot = name.find_last_of('.');
    if (dot == string::npos)
        return false;

    string ext = name.substr(dot + 1);
    for (char& ch : ext)
        ch = (char)tolower((unsigned char)ch);

    vector<string> list = allowedExts(type);
    return find(list.begin(), list.end(), ext) != list.end();
}

// Sends 'packet' and waits for the reply 'expectedAck', retransmitting on timeout.
// Stale or duplicate ACKs are ignored and do not use up a retry.
// Returns 1 = acknowledged, 0 = no answer after MAX_RETRIES, -1 = hard error (see errMsg)
int sendReliable(SOCKET s, const sockaddr_in& server, const string& packet,
                 const string& expectedAck, string& errMsg)
{
    for (int attempt = 1; attempt <= MAX_RETRIES; attempt++)
    {
        if (attempt > 1)
            g_retransmits++;

        sendto(s, packet.c_str(), (int)packet.length(), 0,
               (const sockaddr*)&server, sizeof(server));

        DWORD start = GetTickCount();

        while (true)
        {
            DWORD elapsed = GetTickCount() - start;

            if (elapsed >= TIMEOUT)
                break;   // timed out: retransmit

            DWORD remaining = TIMEOUT - elapsed;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO,
                       (const char*)&remaining, sizeof(remaining));

            char buf[256];
            sockaddr_in from{};
            int fromLen = sizeof(from);

            int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr*)&from, &fromLen);

            if (n == SOCKET_ERROR)
            {
                int err = WSAGetLastError();

                if (err == WSAETIMEDOUT)
                    continue;   // loop re-checks the deadline

                if (err == WSAECONNRESET)
                    errMsg = "Receiver not reachable! Start the receiver first.";
                else
                    errMsg = "Receive error " + to_string(err);

                return -1;
            }

            // Only accept replies from the receiver we are talking to
            if (from.sin_addr.s_addr != server.sin_addr.s_addr ||
                from.sin_port != server.sin_port)
                continue;

            string reply(buf, n);

            if (reply == expectedAck)
                return 1;

            if (reply.compare(0, 4, "ERR|") == 0)
            {
                errMsg = reply.substr(4);
                return -1;
            }
            // anything else is a stale ACK: ignore it
        }
    }

    return 0;
}

void reportFailure(int result, const string& err)
{
    if (result == 0)
        cout << "\nNo response from receiver after " << MAX_RETRIES
             << " attempts. Transfer failed!\n";
    else
        cout << "\nTransfer failed: " << err << "\n";
}

void transferFile(SOCKET s, const sockaddr_in& server,
                  const string& type, const string& label)
{
    vector<string> exts = allowedExts(type);
    string hint;
    for (size_t i = 0; i < exts.size(); i++)
        hint += (i ? ", " : "") + exts[i];

    cout << "Enter path of the " << label << " file (" << hint << "): ";

    string path;
    if (!getline(cin, path))
        return;

    // Remove quotes (added when a file is dragged into the terminal)
    if (path.length() >= 2 && path.front() == '"' && path.back() == '"')
        path = path.substr(1, path.length() - 2);

    // Send only the file name, not the full path
    size_t slash = path.find_last_of("/\\");
    string filename = (slash == string::npos) ? path : path.substr(slash + 1);

    if (filename.empty() || filename.find('|') != string::npos ||
        !isAllowed(filename, type))
    {
        cout << "Not a supported " << label << " file!\n";
        return;
    }

    ifstream in(path, ios::binary);
    if (!in)
    {
        cout << "Cannot open file: " << path << "\n";
        return;
    }

    in.seekg(0, ios::end);
    long long size = (long long)in.tellg();
    in.seekg(0, ios::beg);

    if (size < 0)
    {
        cout << "Cannot determine file size!\n";
        return;
    }

    long long totalPackets = (size + PAYLOAD - 1) / PAYLOAD;
    g_retransmits = 0;
    string err;

    cout << "\nSending \"" << filename << "\" (" << size << " bytes, "
         << size / 1024.0 / 1024.0 << " MB, " << totalPackets << " data packets)\n";

    auto t0 = chrono::steady_clock::now();

    // 1. START: announce the file, wait for the receiver to accept it
    string startPkt = "START|" + type + "|" + filename + "|" + to_string(size);

    int r = sendReliable(s, server, startPkt, "ACK|START", err);
    if (r != 1)
    {
        reportFailure(r, err);
        return;
    }

    cout << "Receiver accepted. Progress: " << flush;

    // 2. DATA: one packet at a time, each acknowledged
    char buf[PAYLOAD];
    long long sent = 0;
    int seq = 0;
    int nextMark = 10;

    while (sent < size)
    {
        in.read(buf, (streamsize)min<long long>(PAYLOAD, size - sent));
        int got = (int)in.gcount();

        if (got <= 0)
        {
            cout << "\nFile read error!\n";
            return;
        }

        string packet = "DATA|" + to_string(seq) + "|";
        packet.append(buf, got);

        r = sendReliable(s, server, packet, "ACK|" + to_string(seq), err);
        if (r != 1)
        {
            reportFailure(r, err);
            return;
        }

        sent += got;
        seq++;

        int pct = (int)(100.0 * sent / size);
        while (pct >= nextMark)
        {
            cout << nextMark << "% " << flush;
            nextMark += 10;
        }
    }

    double secs = chrono::duration<double>(chrono::steady_clock::now() - t0).count();

    cout << "\nTransfer complete! All " << size << " bytes acknowledged.\n";
    cout << "Packets: " << totalPackets << ", Retransmissions: " << g_retransmits << "\n";

    if (secs > 0)
        cout << "Time: " << secs << " s, Speed: "
             << size / 1024.0 / 1024.0 / secs << " MB/s\n";
}

int run()
{
    cout << fixed << setprecision(2);

    string ip;

    cout << "Enter receiver IP address (127.0.0.1 for the same PC): ";
    getline(cin, ip);

    unsigned long addr = inet_addr(ip.c_str());
    if (addr == INADDR_NONE)
    {
        cout << "Invalid IP address!\n";
        return 1;
    }

    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET)
    {
        cout << "Socket creation failed!\n";
        return 1;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(PORT);
    server.sin_addr.s_addr = addr;

    while (true)
    {
        cout << "\n===== UDP File Transfer Menu =====\n";
        cout << "1. Send Script file\n";
        cout << "2. Send Text file\n";
        cout << "3. Send Audio file\n";
        cout << "4. Send Video file\n";
        cout << "0. Exit\n";
        cout << "Enter choice: ";

        string choice;
        if (!getline(cin, choice) || choice == "0")
            break;

        if (choice == "1")
            transferFile(s, server, "SCRIPT", "script");
        else if (choice == "2")
            transferFile(s, server, "TEXT", "text");
        else if (choice == "3")
            transferFile(s, server, "AUDIO", "audio");
        else if (choice == "4")
            transferFile(s, server, "VIDEO", "video");
        else
            cout << "Invalid choice!\n";
    }

    closesocket(s);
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

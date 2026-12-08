// UDP file transfer (Script, Text, Audio, Video) - RECEIVER
// Build: g++ udp_receiver.cpp -o udp_receiver -lws2_32
//
// UDP is unreliable, so reliability is built on top (stop-and-wait):
//   sender   -> START|<TYPE>|<filename>|<size>      receiver -> ACK|START  or  ERR|<reason>
//   sender   -> DATA|<seq>|<up to 1400 bytes>       receiver -> ACK|<seq>
// The sender waits for each ACK and retransmits on timeout, so lost packets
// (and lost ACKs) are recovered. The receiver keeps running for many files.

#include <iostream>
#include <iomanip>
#include <fstream>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <chrono>
#include <algorithm>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;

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

bool sameAddr(const sockaddr_in& a, const sockaddr_in& b)
{
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

void sendText(SOCKET s, const sockaddr_in& to, const string& msg)
{
    sendto(s, msg.c_str(), (int)msg.length(), 0, (const sockaddr*)&to, sizeof(to));
}

struct Transfer
{
    bool active = false;
    ofstream out;
    string startLine, outName;
    sockaddr_in peer{};
    long long size = 0, received = 0;
    int expectedSeq = 0;
    int nextMark = 10;
    chrono::steady_clock::time_point t0;

    // Last finished transfer: lets us re-ACK if the final ACK was lost
    bool haveLast = false;
    int lastSeq = -1;
    sockaddr_in lastPeer{};
};

void abortTransfer(Transfer& t)
{
    if (!t.active)
        return;

    t.out.close();
    remove(t.outName.c_str());   // never leave a partial file behind
    t.active = false;
}

void finishTransfer(Transfer& t)
{
    t.out.close();

    double secs = chrono::duration<double>(chrono::steady_clock::now() - t.t0).count();

    cout << "\nSaved as " << t.outName << " (" << t.received << " bytes)\n";

    if (secs > 0)
        cout << "Time: " << secs << " s, Speed: "
             << t.received / 1024.0 / 1024.0 / secs << " MB/s\n";

    t.haveLast = true;
    t.lastSeq = t.expectedSeq - 1;
    t.lastPeer = t.peer;
    t.active = false;
}

void handleStart(SOCKET s, Transfer& t, const string& pkt, const sockaddr_in& from)
{
    // Same START again (our ACK was lost): just ACK again
    if (t.active && pkt == t.startLine && sameAddr(from, t.peer))
    {
        sendText(s, from, "ACK|START");
        return;
    }

    if (t.active)
    {
        cout << "\nNew transfer requested, dropping the unfinished one.\n";
        abortTransfer(t);
    }

    // START|TYPE|name|size  (name = between first and last '|')
    string rest = pkt.substr(6);
    size_t p1 = rest.find('|');
    size_t p2 = rest.rfind('|');

    if (p1 == string::npos || p2 == p1)
    {
        sendText(s, from, "ERR|Malformed START");
        return;
    }

    string type = rest.substr(0, p1);
    string name = rest.substr(p1 + 1, p2 - p1 - 1);
    string sizeStr = rest.substr(p2 + 1);

    // Keep only the file name: never trust a path sent by the peer
    size_t slash = name.find_last_of("/\\");
    if (slash != string::npos)
        name = name.substr(slash + 1);

    if (name.empty() || name == "." || name == ".." ||
        name.find(':') != string::npos)
    {
        cout << "\nUnsafe file name rejected!\n";
        sendText(s, from, "ERR|Bad file name");
        return;
    }

    if (!isAllowed(name, type))
    {
        cout << "\nRejected " << type << " file with this extension: " << name << "\n";
        sendText(s, from, "ERR|File type does not match");
        return;
    }

    if (sizeStr.empty() || sizeStr.length() > 18 ||
        sizeStr.find_first_not_of("0123456789") != string::npos)
    {
        cout << "\nInvalid file size!\n";
        sendText(s, from, "ERR|Bad size");
        return;
    }

    long long size = stoll(sizeStr);

    // "received_" prefix so testing on one PC never overwrites the original
    string outName = "received_" + name;

    t.out.open(outName, ios::binary);
    if (!t.out)
    {
        cout << "\nCannot create " << outName << "\n";
        sendText(s, from, "ERR|Cannot create file");
        return;
    }

    t.active = true;
    t.startLine = pkt;
    t.outName = outName;
    t.peer = from;
    t.size = size;
    t.received = 0;
    t.expectedSeq = 0;
    t.nextMark = 10;
    t.t0 = chrono::steady_clock::now();

    cout << "\nIncoming " << type << " file \"" << name << "\" ("
         << size << " bytes, " << size / 1024.0 / 1024.0 << " MB) from "
         << inet_ntoa(from.sin_addr) << "\n";
    cout << "Progress: " << flush;

    sendText(s, from, "ACK|START");

    if (size == 0)
        finishTransfer(t);   // empty file: nothing to receive
}

void handleData(SOCKET s, Transfer& t, const char* data, int n,
                const sockaddr_in& from, int lossEvery, int& dataCount)
{
    // Parse "DATA|<seq>|<payload>" (payload may contain any byte, even '|')
    int p = -1;
    for (int i = 5; i < n && i <= 14; i++)
    {
        if (data[i] == '|')
        {
            p = i;
            break;
        }
    }
    if (p < 0)
        return;

    string seqStr(data + 5, p - 5);
    if (seqStr.empty() || seqStr.find_first_not_of("0123456789") != string::npos)
        return;

    int seq = stoi(seqStr);
    const char* payload = data + p + 1;
    int len = n - p - 1;

    // Simulated packet loss: drop every Nth DATA packet that arrives
    if (lossEvery > 0 && ++dataCount % lossEvery == 0)
    {
        cout << "\n[Simulated loss] DATA " << seq << " dropped\n";
        return;
    }

    // No transfer running: only re-ACK the final packet of the last one
    if (!t.active)
    {
        if (t.haveLast && seq == t.lastSeq && sameAddr(from, t.lastPeer))
            sendText(s, from, "ACK|" + to_string(seq));
        return;
    }

    if (!sameAddr(from, t.peer))
        return;   // not our sender

    if (seq == t.expectedSeq)
    {
        if (len <= 0 || t.received + len > t.size)
        {
            cout << "\nBad data length, transfer aborted!\n";
            sendText(s, from, "ERR|Bad data length");
            abortTransfer(t);
            return;
        }

        t.out.write(payload, len);
        if (!t.out)
        {
            cout << "\nDisk write failed, transfer aborted!\n";
            sendText(s, from, "ERR|Disk write failed");
            abortTransfer(t);
            return;
        }

        t.received += len;
        t.expectedSeq++;

        sendText(s, from, "ACK|" + to_string(seq));

        int pct = (int)(100.0 * t.received / t.size);
        while (pct >= t.nextMark)
        {
            cout << t.nextMark << "% " << flush;
            t.nextMark += 10;
        }

        if (t.received == t.size)
            finishTransfer(t);
    }
    else if (seq < t.expectedSeq)
    {
        // Duplicate: our ACK was lost, so ACK again (do not write it twice)
        cout << "\n[Duplicate] DATA " << seq << " -> ACK again\n";
        sendText(s, from, "ACK|" + to_string(seq));
    }
    // seq > expectedSeq cannot happen with stop-and-wait: ignore
}

int run()
{
    cout << fixed << setprecision(2);

    int lossEvery;
    cout << "Simulate packet loss: drop every Nth DATA packet (0 = no loss, or N >= 2): ";
    if (!(cin >> lossEvery) || lossEvery < 0 || lossEvery == 1)
    {
        cout << "Invalid value!\n";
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
    server.sin_addr.s_addr = INADDR_ANY;

    if (bind(s, (sockaddr*)&server, sizeof(server)) == SOCKET_ERROR)
    {
        cout << "Bind failed! Is another receiver already running?\n";
        closesocket(s);
        return 1;
    }

    // If an active transfer goes silent for 30 s it is abandoned
    DWORD tmo = 30000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    cout << "\nUDP receiver ready on port " << PORT
         << " (press Ctrl+C to quit)...\n";

    Transfer t;
    int dataCount = 0;

    while (true)
    {
        char buf[2048];
        sockaddr_in from{};
        int fromLen = sizeof(from);

        int n = recvfrom(s, buf, sizeof(buf), 0, (sockaddr*)&from, &fromLen);

        if (n == SOCKET_ERROR)
        {
            if (WSAGetLastError() == WSAETIMEDOUT && t.active)
            {
                cout << "\nNo packets for 30 s. Transfer abandoned, partial file deleted.\n";
                abortTransfer(t);
            }
            continue;
        }

        if (n >= 6 && memcmp(buf, "START|", 6) == 0)
            handleStart(s, t, string(buf, n), from);
        else if (n >= 5 && memcmp(buf, "DATA|", 5) == 0)
            handleData(s, t, buf, n, from, lossEvery, dataCount);
        // anything else is ignored
    }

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

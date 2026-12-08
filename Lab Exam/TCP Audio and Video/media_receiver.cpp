// Audio + Video file transfer (menu driven) - RECEIVER (TCP server)
// Build: g++ media_receiver.cpp -o media_receiver -lws2_32
//
// Protocol (command lines end with '\n'):
//   sender   -> AUDIO|<filename>|<size>   or   VIDEO|<filename>|<size>
//               followed by <size> raw bytes
//   receiver -> OK|<bytes received>   or   ERR|<reason>
//   sender   -> QUIT

#include <iostream>
#include <iomanip>
#include <fstream>
#include <string>
#include <cstdio>
#include <cctype>
#include <chrono>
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

// Reads one line (up to '\n'), byte by byte so no media data is consumed.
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

// Checks the file extension against the allowed list for audio or video
bool isMediaFile(const string& name, bool audio)
{
    size_t dot = name.find_last_of('.');
    if (dot == string::npos)
        return false;

    string ext = name.substr(dot + 1);
    for (char& ch : ext)
        ch = (char)tolower((unsigned char)ch);

    const char* audioExt[] = {"mp3", "wav", "aac", "flac", "ogg", "m4a", "wma"};
    const char* videoExt[] = {"mp4", "mkv", "avi", "mov", "wmv", "flv", "webm", "3gp"};

    if (audio)
    {
        for (const char* e : audioExt)
            if (ext == e) return true;
    }
    else
    {
        for (const char* e : videoExt)
            if (ext == e) return true;
    }

    return false;
}

// Handles "<filename>|<size>" followed by the file bytes.
// Returns true if the session can continue, false if it must end
// (after an error the byte stream can no longer be trusted).
bool receiveMedia(SOCKET c, bool audio, const string& arg)
{
    const char* label = audio ? "audio" : "video";

    size_t bar = arg.rfind('|');
    if (bar == string::npos || bar == 0)
    {
        cout << "Malformed header!\n";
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

    if (!isMediaFile(name, audio))
    {
        cout << "Not a valid " << label << " file type: " << name << "\n";
        sendLine(c, string("ERR|Not a ") + label + " file");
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

    cout << "Receiving " << label << " file \"" << name << "\" ("
         << size << " bytes, " << size / 1024.0 / 1024.0 << " MB)\n";
    cout << "Progress: ";

    static char buf[65536];
    long long received = 0;
    int nextMark = 10;

    auto t0 = chrono::steady_clock::now();

    while (received < size)
    {
        int want = (int)min<long long>(sizeof(buf), size - received);
        int n = recv(c, buf, want, 0);

        if (n <= 0)
        {
            cout << "\nConnection lost after " << received << " of "
                 << size << " bytes!\n";
            out.close();
            remove(outName.c_str());
            return false;
        }

        out.write(buf, n);
        if (!out)
        {
            cout << "\nDisk write failed!\n";
            out.close();
            remove(outName.c_str());
            sendLine(c, "ERR|Disk write failed");
            return false;
        }

        received += n;

        int pct = (int)(100.0 * received / size);
        while (pct >= nextMark)
        {
            cout << nextMark << "% " << flush;
            nextMark += 10;
        }
    }

    out.close();

    double secs = chrono::duration<double>(chrono::steady_clock::now() - t0).count();

    cout << "\nSaved as " << outName << " (" << received << " bytes)\n";

    if (secs > 0)
        cout << "Time: " << secs << " s, Speed: "
             << received / 1024.0 / 1024.0 / secs << " MB/s\n";

    return sendLine(c, "OK|" + to_string(received));
}

int run()
{
    cout << fixed << setprecision(2);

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

    cout << "Media receiver waiting on port " << PORT << "...\n";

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

        if (req.compare(0, 6, "AUDIO|") == 0)
        {
            cout << "\nAudio transfer request\n";
            if (!receiveMedia(c, true, req.substr(6)))
                break;
        }
        else if (req.compare(0, 6, "VIDEO|") == 0)
        {
            cout << "\nVideo transfer request\n";
            if (!receiveMedia(c, false, req.substr(6)))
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

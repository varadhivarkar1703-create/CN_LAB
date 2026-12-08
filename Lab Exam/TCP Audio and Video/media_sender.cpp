// Audio + Video file transfer (menu driven) - SENDER (TCP client)
// Build: g++ media_sender.cpp -o media_sender -lws2_32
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

// Sends one audio or video file.
// Returns false if the connection failed or the session must end.
bool sendMedia(SOCKET s, bool audio)
{
    const char* kind = audio ? "AUDIO" : "VIDEO";
    string path;

    cout << "Enter path of the " << (audio ? "audio" : "video") << " file ("
         << (audio ? "mp3, wav, aac, flac, ogg, m4a, wma"
                   : "mp4, mkv, avi, mov, wmv, flv, webm, 3gp")
         << "): ";

    if (!getline(cin, path))
        return false;

    // Remove quotes (added when a file is dragged into the terminal)
    if (path.length() >= 2 && path.front() == '"' && path.back() == '"')
        path = path.substr(1, path.length() - 2);

    // Send only the file name, not the full path
    size_t slash = path.find_last_of("/\\");
    string filename = (slash == string::npos) ? path : path.substr(slash + 1);

    // Nothing has been sent yet, so on these errors the session stays alive
    if (filename.empty() || !isMediaFile(filename, audio))
    {
        cout << "Not a supported " << (audio ? "audio" : "video") << " file!\n";
        return true;
    }

    ifstream in(path, ios::binary);
    if (!in)
    {
        cout << "Cannot open file: " << path << "\n";
        return true;
    }

    in.seekg(0, ios::end);
    long long size = (long long)in.tellg();
    in.seekg(0, ios::beg);

    if (size < 0)
    {
        cout << "Cannot determine file size!\n";
        return true;
    }

    // 1. Header
    if (!sendLine(s, string(kind) + "|" + filename + "|" + to_string(size)))
    {
        cout << "Sending header failed!\n";
        return false;
    }

    cout << "Sending \"" << filename << "\" ("
         << size << " bytes, " << size / 1024.0 / 1024.0 << " MB)\n";
    cout << "Progress: ";

    // 2. Exactly 'size' bytes
    static char buf[65536];
    long long sent = 0;
    int nextMark = 10;

    auto t0 = chrono::steady_clock::now();

    while (sent < size)
    {
        in.read(buf, (streamsize)min<long long>(sizeof(buf), size - sent));
        int got = (int)in.gcount();

        if (got <= 0)
        {
            cout << "\nFile read error!\n";
            return false;   // receiver is mid-file, so the session cannot continue
        }

        if (!sendAll(s, buf, got))
        {
            cout << "\nSending failed! The receiver may have rejected the file.\n";
            return false;
        }

        sent += got;

        int pct = (int)(100.0 * sent / size);
        while (pct >= nextMark)
        {
            cout << nextMark << "% " << flush;
            nextMark += 10;
        }
    }

    cout << "\nAll " << sent << " bytes sent. Waiting for confirmation...\n";

    // 3. Confirmation
    string reply;
    if (!recvLine(s, reply))
    {
        cout << "No confirmation received!\n";
        return false;
    }

    double secs = chrono::duration<double>(chrono::steady_clock::now() - t0).count();

    if (reply == "OK|" + to_string(size))
    {
        cout << "Transfer successful! Receiver confirmed " << size << " bytes.\n";

        if (secs > 0)
            cout << "Time: " << secs << " s, Speed: "
                 << size / 1024.0 / 1024.0 / secs << " MB/s\n";

        return true;
    }

    cout << "Transfer failed. Receiver replied: " << reply << "\n";
    return false;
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

    // After a big file the receiver may still be draining its buffers (2 minutes)
    DWORD tmo = 120000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    bool alive = true;

    while (alive)
    {
        cout << "\n===== Media Transfer Menu =====\n";
        cout << "1. Send Audio File\n";
        cout << "2. Send Video File\n";
        cout << "0. Exit\n";
        cout << "Enter choice: ";

        string choice;
        if (!getline(cin, choice) || choice == "0")
            break;

        if (choice == "1")
            alive = sendMedia(s, true);
        else if (choice == "2")
            alive = sendMedia(s, false);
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

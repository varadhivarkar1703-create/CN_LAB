// Calculator (Arithmetic + Trigonometry) - RECEIVER (TCP server)
// Build: g++ calc_receiver.cpp -o calc_receiver -lws2_32
//
// Protocol (one text line per message, ending with '\n'):
//   sender   -> ARITH|<a>|<op>|<b>        op is one of + - * / %
//   sender   -> TRIG|<sin|cos|tan>|<angle in degrees>
//   sender   -> QUIT
//   receiver -> OK|<result>   or   ERR|<reason>

#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <winsock2.h>
#include <windows.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

const int PORT = 5000;
const double PI = 3.14159265358979323846;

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

vector<string> split(const string& s, char delim)
{
    vector<string> parts;
    string item;
    stringstream ss(s);
    while (getline(ss, item, delim))
        parts.push_back(item);
    return parts;
}

// Whole string must be a finite number
bool parseNumber(const string& s, double& out)
{
    if (s.empty())
        return false;
    char* end;
    out = strtod(s.c_str(), &end);
    return *end == '\0' && isfinite(out);
}

string formatNumber(double x)
{
    ostringstream os;
    os.precision(10);
    os << x;
    return os.str();
}

// Computes the reply for one request line
string process(const string& req)
{
    vector<string> p = split(req, '|');

    // ---- Arithmetic ----
    if (p.size() == 4 && p[0] == "ARITH")
    {
        double a, b;
        if (!parseNumber(p[1], a) || !parseNumber(p[3], b) || p[2].length() != 1)
            return "ERR|Invalid numbers";

        double r;

        switch (p[2][0])
        {
        case '+': r = a + b; break;
        case '-': r = a - b; break;
        case '*': r = a * b; break;
        case '/':
            if (b == 0) return "ERR|Division by zero";
            r = a / b;
            break;
        case '%':
            if (b == 0) return "ERR|Modulo by zero";
            r = fmod(a, b);
            break;
        default:
            return "ERR|Unknown operator";
        }

        if (!isfinite(r))
            return "ERR|Result out of range";

        return "OK|" + formatNumber(r);
    }

    // ---- Trigonometry (angle in degrees) ----
    if (p.size() == 3 && p[0] == "TRIG")
    {
        double deg;
        if (!parseNumber(p[2], deg))
            return "ERR|Invalid angle";

        if (fabs(deg) > 1e9)
            return "ERR|Angle too large";

        double rad = deg * PI / 180.0;
        double r;

        if (p[1] == "sin")
            r = sin(rad);
        else if (p[1] == "cos")
            r = cos(rad);
        else if (p[1] == "tan")
        {
            // tan is undefined at 90, 270, ... degrees
            if (fabs(cos(rad)) < 1e-12)
                return "ERR|tan is undefined at this angle";
            r = tan(rad);
        }
        else
            return "ERR|Unknown function";

        // Clean floating-point noise (sin(180 deg) = 1.2e-16 -> 0)
        if (fabs(r) < 1e-12)
            r = 0;

        return "OK|" + formatNumber(r);
    }

    return "ERR|Invalid request";
}

int run()
{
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

    cout << "Calculator receiver waiting on port " << PORT << "...\n";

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

        cout << "\nRequest : " << req << endl;

        string resp = process(req);

        cout << "Response: " << resp << endl;

        resp += "\n";
        if (!sendAll(c, resp.c_str(), (int)resp.length()))
        {
            cout << "Sending failed!\n";
            break;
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

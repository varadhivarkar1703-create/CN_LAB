// Calculator (Arithmetic + Trigonometry) - SENDER (TCP client)
// Build: g++ calc_sender.cpp -o calc_sender -lws2_32
//
// Protocol (one text line per message, ending with '\n'):
//   sender   -> ARITH|<a>|<op>|<b>        op is one of + - * / %
//   sender   -> TRIG|<sin|cos|tan>|<angle in degrees>
//   sender   -> QUIT
//   receiver -> OK|<result>   or   ERR|<reason>

#include <iostream>
#include <string>
#include <sstream>
#include <cmath>
#include <cstdlib>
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

// Reads a finite number from a whole input line; re-prompts on bad input.
// Returns false only if input ends (EOF).
bool readNumber(const string& prompt, double& out)
{
    string line;

    while (true)
    {
        cout << prompt;

        if (!getline(cin, line))
            return false;

        char* end;
        out = strtod(line.c_str(), &end);

        while (*end == ' ')
            end++;

        if (end != line.c_str() && *end == '\0' && isfinite(out))
            return true;

        cout << "Invalid number, try again.\n";
    }
}

string numToString(double x)
{
    ostringstream os;
    os.precision(15);
    os << x;
    return os.str();
}

// Sends one request line and prints the receiver's answer.
// Returns false if the connection failed.
bool sendRequest(SOCKET s, const string& request)
{
    string line = request + "\n";

    if (!sendAll(s, line.c_str(), (int)line.length()))
    {
        cout << "Sending failed!\n";
        return false;
    }

    cout << "Sent    : " << request << endl;

    string reply;
    if (!recvLine(s, reply))
    {
        cout << "No reply from receiver!\n";
        return false;
    }

    cout << "Received: " << reply << endl;

    if (reply.compare(0, 3, "OK|") == 0)
        cout << ">>> Result = " << reply.substr(3) << endl;
    else if (reply.compare(0, 4, "ERR|") == 0)
        cout << ">>> Error from receiver: " << reply.substr(4) << endl;
    else
        cout << ">>> Unexpected reply!\n";

    return true;
}

int run()
{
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

    // Don't wait forever for a reply (30 seconds)
    DWORD tmo = 30000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));

    while (true)
    {
        cout << "\n===== Calculator =====\n";
        cout << "1. Arithmetic\n";
        cout << "2. Trigonometry (angle in degrees)\n";
        cout << "0. Exit\n";
        cout << "Enter choice: ";

        string choice;
        if (!getline(cin, choice))
            break;

        if (choice == "0")
            break;

        if (choice == "1")
        {
            double a, b;
            string op;

            if (!readNumber("Enter first number: ", a))
                break;

            while (true)
            {
                cout << "Enter operator (+ - * / %): ";
                if (!getline(cin, op))
                    return 1;
                if (op.length() == 1 && string("+-*/%").find(op[0]) != string::npos)
                    break;
                cout << "Invalid operator, try again.\n";
            }

            if (!readNumber("Enter second number: ", b))
                break;

            string request = "ARITH|" + numToString(a) + "|" + op + "|" + numToString(b);

            if (!sendRequest(s, request))
            {
                closesocket(s);
                return 1;
            }
        }
        else if (choice == "2")
        {
            cout << "1. sin\n2. cos\n3. tan\nEnter function: ";

            string f;
            if (!getline(cin, f))
                break;

            string func;
            if (f == "1") func = "sin";
            else if (f == "2") func = "cos";
            else if (f == "3") func = "tan";
            else
            {
                cout << "Invalid function!\n";
                continue;
            }

            double angle;
            if (!readNumber("Enter angle in degrees: ", angle))
                break;

            string request = "TRIG|" + func + "|" + numToString(angle);

            if (!sendRequest(s, request))
            {
                closesocket(s);
                return 1;
            }
        }
        else
        {
            cout << "Invalid choice!\n";
        }
    }

    // Tell the receiver we're done
    sendAll(s, "QUIT\n", 5);
    cout << "\nSession ended.\n";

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

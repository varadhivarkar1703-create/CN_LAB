// DNS lookup: IP address -> hostname (reverse) and hostname/URL -> IP address (forward)
// Build: g++ dns_lookup.cpp -o dns_lookup -lws2_32

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif

#include <iostream>
#include <string>
#include <cctype>
#include <winsock2.h>
#include <ws2tcpip.h>
using namespace std;

#pragma comment(lib, "ws2_32.lib")

string trim(const string& s)
{
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos)
        return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Turns "https://www.google.com:443/search?q=1" into "www.google.com"
string cleanInput(string s)
{
    s = trim(s);

    size_t scheme = s.find("://");
    if (scheme != string::npos)
        s = s.substr(scheme + 3);

    size_t end = s.find_first_of("/?#");
    if (end != string::npos)
        s = s.substr(0, end);

    // [IPv6]:port
    if (!s.empty() && s[0] == '[')
    {
        size_t close = s.find(']');
        if (close != string::npos)
            return s.substr(1, close - 1);
    }

    // host:port (exactly one colon; IPv6 literals have several)
    size_t colon = s.find(':');
    if (colon != string::npos && s.find(':', colon + 1) == string::npos)
        s = s.substr(0, colon);

    return s;
}

// Quick shape check: dotted IPv4 (three dots, digits) or IPv6 (colons, hex digits)
bool looksLikeIP(const string& s)
{
    if (s.empty())
        return false;

    if (s.find(':') != string::npos)
    {
        for (char c : s)
            if (!isxdigit((unsigned char)c) && c != ':' && c != '.' && c != '%')
                return false;
        return true;
    }

    int dots = 0;
    for (char c : s)
    {
        if (c == '.')
            dots++;
        else if (!isdigit((unsigned char)c))
            return false;
    }
    return dots == 3;
}

string describeError(int code)
{
    switch (code)
    {
    case WSAHOST_NOT_FOUND: return "host not found";
    case WSATRY_AGAIN:      return "temporary DNS failure (check your internet connection / DNS server)";
    case WSANO_DATA:        return "the name exists but has no address record";
    case WSAEINVAL:         return "invalid input";
    default:                return "lookup failed (error " + to_string(code) + ")";
    }
}

// IP address -> hostname (reverse lookup, uses the PTR record)
void ipToHost(const string& ip)
{
    if (!looksLikeIP(ip))
    {
        cout << "That does not look like an IP address (example: 8.8.8.8).\n";
        return;
    }

    // AI_NUMERICHOST: parse the text as an IP only, never ask DNS about it
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_flags = AI_NUMERICHOST;

    addrinfo* res = NULL;
    if (getaddrinfo(ip.c_str(), NULL, &hints, &res) != 0)
    {
        cout << "Invalid IP address!\n";
        return;
    }

    char host[NI_MAXHOST];

    // NI_NAMEREQD: fail instead of returning the IP back when no name exists
    int rc = getnameinfo(res->ai_addr, (int)res->ai_addrlen,
                         host, sizeof(host), NULL, 0, NI_NAMEREQD);

    if (rc == 0)
    {
        cout << "IP address : " << ip << "\n";
        cout << "Hostname   : " << host << "\n";
    }
    else
    {
        cout << "No hostname found for " << ip << " (" << describeError(rc) << ").\n";
        cout << "Many IPs have no reverse (PTR) record, especially private\n"
                "addresses such as 192.168.x.x or 10.x.x.x.\n";
    }

    freeaddrinfo(res);
}

// Hostname / URL -> IP address(es) (forward lookup, A and AAAA records)
void hostToIp(const string& host)
{
    if (looksLikeIP(host))
    {
        cout << "That looks like an IP address. Use option 1 for IP -> hostname.\n";
        return;
    }

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;        // IPv4 and IPv6
    hints.ai_socktype = SOCK_STREAM;    // one entry per address, no duplicates
    hints.ai_flags = AI_CANONNAME;

    addrinfo* res = NULL;
    int rc = getaddrinfo(host.c_str(), NULL, &hints, &res);

    if (rc != 0)
    {
        cout << "Could not resolve \"" << host << "\": " << describeError(rc) << ".\n";
        return;
    }

    cout << "Hostname       : " << host << "\n";

    if (res->ai_canonname && host != res->ai_canonname)
        cout << "Canonical name : " << res->ai_canonname << "\n";

    cout << "IP address(es) :\n";

    int count = 0;

    for (addrinfo* p = res; p != NULL; p = p->ai_next)
    {
        char ip[NI_MAXHOST];

        if (getnameinfo(p->ai_addr, (int)p->ai_addrlen,
                        ip, sizeof(ip), NULL, 0, NI_NUMERICHOST) == 0)
        {
            count++;
            cout << "  " << count << ". " << ip
                 << (p->ai_family == AF_INET6 ? "   (IPv6)" : "   (IPv4)") << "\n";
        }
    }

    if (count == 0)
        cout << "  (none)\n";

    freeaddrinfo(res);
}

int run()
{
    while (true)
    {
        cout << "\n===== DNS Lookup =====\n";
        cout << "1. IP address -> Hostname (reverse lookup)\n";
        cout << "2. Hostname / URL -> IP address (forward lookup)\n";
        cout << "0. Exit\n";
        cout << "Enter choice: ";

        string choice;
        if (!getline(cin, choice))
            break;

        choice = trim(choice);

        if (choice == "0")
            break;

        if (choice != "1" && choice != "2")
        {
            cout << "Invalid choice!\n";
            continue;
        }

        cout << (choice == "1" ? "Enter IP address: " : "Enter hostname or URL: ");

        string input;
        if (!getline(cin, input))
            break;

        input = cleanInput(input);

        if (input.empty())
        {
            cout << "Input cannot be empty!\n";
            continue;
        }

        cout << "\n";

        if (choice == "1")
            ipToHost(input);
        else
            hostToIp(input);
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
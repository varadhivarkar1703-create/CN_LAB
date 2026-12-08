#include <iostream>
#include <string>
#include <vector>
using namespace std;

void printGraph(string name, vector<int> signal, int bits) {
    cout << "\n\n" << name << "\n";
    cout << "----------------------------------------\n";
    cout << "Bits : ";
    for (int i = 0; i < bits; i++)
        cout << i + 1 << "   ";
    cout << "\n";


    cout << "+V   ";
    for (int x : signal)
        cout << (x == 1 ? "----" : "    ");
    cout << "\n";

    cout << "0    ";
    for (int x : signal)
        cout << (x == 0 ? "----" : "    ");
    cout << "\n";

    // Low level
    cout << "-V   ";
    for (int x : signal)
        cout << (x == -1 ? "----" : "    ");
    cout << "\n";
}

void unipolarNRZ(string b) {
    vector<int> s;
    for (char c : b)
        s.push_back(c == '1' ? 1 : 0);
    printGraph("Unipolar NRZ", s, b.size());
}

void polarNRZ(string b) {
    vector<int> s;
    for (char c : b)
        s.push_back(c == '1' ? 1 : -1);
    printGraph("Polar NRZ", s, b.size());
}

void nrzI(string b) {
    vector<int> s;
    int level = -1;
    for (char c : b) {
        if (c == '1')
            level = -level;
        s.push_back(level);
    }
    printGraph("NRZ-I", s, b.size());
}

void bipolarAMI(string b) {
    vector<int> s;
    int level = -1;
    for (char c : b) {
        if (c == '1') {
            level = -level;
            s.push_back(level);
        } else {
            s.push_back(0);
        }
    }
    printGraph("Bipolar AMI", s, b.size());
}

void manchester(string b) {
    vector<int> s;
    for (char c : b) {
        if (c == '1') {
            s.push_back(-1);
            s.push_back(1);
        } else {
            s.push_back(1);
            s.push_back(-1);
        }
    }
    printGraph("Manchester", s, b.size() * 2);
}

void differentialManchester(string b) {
    vector<int> s;
    int level = 1;

    for (char c : b) {
        if (c == '0')
            level = -level;

        s.push_back(level);
        level = -level;
        s.push_back(level);
    }

    printGraph("Differential Manchester", s, b.size() * 2);
}

int main() {
    string bits;

    cout << "Enter binary data: ";
    cin >> bits;

    for (char c : bits) {
        if (c != '0' && c != '1') {
            cout << "Invalid binary input!";
            return 0;
        }
    }

    unipolarNRZ(bits);
    polarNRZ(bits);
    nrzI(bits);
    bipolarAMI(bits);
    manchester(bits);
    differentialManchester(bits);

    return 0;
}
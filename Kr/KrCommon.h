#pragma once
#include <windows.h>
#include <string>
#include <vector>

const char* SERVER_PIPE = "\\\\.\\pipe\\bc_server";
const int DIGITS = 4;

inline bool isDigit(char c) { return c >= '0' && c <= '9'; }

inline std::string toStr(int v) {
    if (v == 0) return "0";
    bool neg = v < 0;
    unsigned u = neg ? (unsigned)(-v) : (unsigned)v;
    std::string r;
    while (u) {
        r.insert(0, 1, (char)('0' + u % 10));
        u /= 10;
    }
    if (neg) r.insert(0, 1, '-');
    return r;
}

inline bool parseInt(const std::string& s, int& out) {
    if (s.empty() || s.size() > 9) return false;
    int r = 0;
    for (size_t i = 0; i < s.size(); i++) {
        if (!isDigit(s[i])) return false;
        r = r * 10 + (s[i] - '0');
    }
    out = r;
    return true;
}

inline std::string clientPipe(int pid) {
    return std::string("\\\\.\\pipe\\bc_client_") + toStr(pid);
}

inline void print(const std::string& s) {
    DWORD w = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.c_str(), (DWORD)s.size(), &w, NULL);
}

inline bool startsWith(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.substr(0, p.size()) == p;
}

inline bool extractLine(std::string& buf, std::string& line) {
    size_t p = buf.find('\n');
    if (p == std::string::npos) return false;
    line = buf.substr(0, p);
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1, 1);
    buf.erase(0, p + 1);
    return true;
}

inline std::vector<std::string> splitWords(const std::string& s) {
    std::vector<std::string> r;
    std::string cur;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == ' ' || s[i] == '\t') {
            if (!cur.empty()) { r.push_back(cur); cur = ""; }
        } else cur += s[i];
    }
    if (!cur.empty()) r.push_back(cur);
    return r;
}

inline bool readLine(std::string& out) {
    static std::string inbuf;
    char tmp[512];
    DWORD n = 0;
    while (!extractLine(inbuf, out)) {
        if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), tmp, sizeof tmp, &n, NULL) || n == 0) return false;
        inbuf.append(tmp, n);
    }
    return true;
}
#include "KrCommon.h"

int myPid;
HANDLE srvPipe, cliPipe;
std::string cbuf;
volatile bool running = true;

void sendCmd(const std::string& cmd) {
    std::string m = toStr(myPid) + " " + cmd + "\n";
    DWORD written = 0;
    if (!WriteFile(srvPipe, m.c_str(), (DWORD)m.size(), &written, NULL)) {
        print("Server unavailable\r\n");
        ExitProcess(1);
    }
}

bool fillBuffer() {
    char tmp[4096];
    DWORD n = 0;
    if (!ReadFile(cliPipe, tmp, sizeof tmp, &n, NULL) || n == 0) return false;
    cbuf.append(tmp, n);
    return true;
}

std::string readReply() {
    std::string line;
    while (!extractLine(cbuf, line)) {
        if (!fillBuffer()) {
            print("Connection lost\r\n");
            ExitProcess(1);
        }
    }
    return line;
}

BOOL WINAPI onCtrl(DWORD) {
    std::string m = toStr(myPid) + " QUIT\n";
    DWORD written = 0;
    WriteFile(srvPipe, m.c_str(), (DWORD)m.size(), &written, NULL);
    ExitProcess(0);
    return TRUE;
}

DWORD WINAPI readerThread(LPVOID) {
    std::string line;
    while (running) {
        while (extractLine(cbuf, line)) {
            print(line + "\r\n");
            if (startsWith(line, "WIN") || startsWith(line, "END")) {
                running = false;
                print("Press Enter to exit.\r\n");
                return 0;
            }
        }
        if (!fillBuffer()) { running = false; return 0; }
    }
    return 0;
}

int main() {
    myPid = (int)GetCurrentProcessId();

    while (true) {
        srvPipe = CreateFileA(SERVER_PIPE, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (srvPipe != INVALID_HANDLE_VALUE) break;
        if (GetLastError() == ERROR_PIPE_BUSY) { WaitNamedPipeA(SERVER_PIPE, 5000); continue; }
        print("Server is not running\r\n");
        return 1;
    }

    cliPipe = CreateNamedPipeA(clientPipe(myPid).c_str(), PIPE_ACCESS_INBOUND,
                               PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
                               1, 4096, 4096, 0, NULL);
    if (cliPipe == INVALID_HANDLE_VALUE) { print("CreateNamedPipe failed\r\n"); return 1; }
    SetConsoleCtrlHandler(onCtrl, TRUE);

    sendCmd("HELLO");
    ConnectNamedPipe(cliPipe, NULL);
    print(readReply() + "\r\n");

    bool inGame = false;
    std::string c;
    while (!inGame) {
        print("\r\n1) Create a game\r\n2) Join a game by name\r\n3) Find a game\r\n4) List games\r\n0) Exit\r\n> ");
        if (!readLine(c)) c = "0";
        if (c == "0") { sendCmd("QUIT"); return 0; }
        else if (c == "1") {
            std::string name, ns;
            int n = 0;
            print("Game name (no spaces): ");
            readLine(name);
            print("Number of players: ");
            readLine(ns);
            if (!parseInt(ns, n)) n = 0;
            sendCmd("CREATE " + name + " " + toStr(n));
        } else if (c == "2") {
            std::string name;
            print("Game name: ");
            readLine(name);
            sendCmd("JOIN " + name);
        } else if (c == "3") sendCmd("FIND");
        else if (c == "4") sendCmd("LIST");
        else continue;

        std::string r = readReply();
        print(r + "\r\n");
        if (startsWith(r, "OK You joined")) inGame = true;
    }

    print("Enter " + toStr(DIGITS) + " distinct digits (e.g. 1234). 'q' to quit.\r\n");
    CreateThread(NULL, 0, readerThread, NULL, 0, NULL);

    std::string in;
    while (running) {
        if (!readLine(in) || in == "q") break;
        if (!running) break;
        if (!in.empty()) sendCmd("GUESS " + in);
    }
    sendCmd("QUIT");
    return 0;
}
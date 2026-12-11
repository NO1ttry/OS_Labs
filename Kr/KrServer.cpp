#include "KrCommon.h"

struct Game {
    std::string name;
    int need;
    std::vector<int> players;
    std::string secret;
    bool started;
};

struct Conn {
    int pid;
    HANDLE h;
    std::string game;
};

std::vector<Game> games;
std::vector<Conn> conns;
unsigned long long rngState = 88172645463325252ULL;
CRITICAL_SECTION cs;

struct Lock {
    Lock() { EnterCriticalSection(&cs); }
    ~Lock() { LeaveCriticalSection(&cs); }
};

unsigned nextRand() {
    rngState ^= rngState << 13;
    rngState ^= rngState >> 7;
    rngState ^= rngState << 17;
    return (unsigned)(rngState >> 11);
}

int findConn(int pid) {
    for (size_t i = 0; i < conns.size(); i++) if (conns[i].pid == pid) return (int)i;
    return -1;
}

int findGame(const std::string& name) {
    for (size_t i = 0; i < games.size(); i++) if (games[i].name == name) return (int)i;
    return -1;
}

void sendTo(int pid, const std::string& msg) {
    int ci = findConn(pid);
    if (ci < 0) return;
    std::string m = msg + "\n";
    DWORD written = 0;
    WriteFile(conns[ci].h, m.c_str(), (DWORD)m.size(), &written, NULL);
}

void broadcast(const Game& g, const std::string& msg) {
    for (size_t i = 0; i < g.players.size(); i++) sendTo(g.players[i], msg);
}

std::string makeSecret() {
    std::string d = "0123456789";
    for (int i = 9; i > 0; i--) {
        int j = (int)(nextRand() % (unsigned)(i + 1));
        char t = d[i];
        d[i] = d[j];
        d[j] = t;
    }
    return d.substr(0, DIGITS);
}

bool validGuess(const std::string& s) {
    if ((int)s.size() != DIGITS) return false;
    for (size_t i = 0; i < s.size(); i++) {
        if (!isDigit(s[i])) return false;
        for (size_t j = 0; j < i; j++) if (s[j] == s[i]) return false;
    }
    return true;
}

void startIfFull(int gi) {
    Game& g = games[gi];
    if ((int)g.players.size() < g.need) {
        broadcast(g, "INFO Players: " + toStr((int)g.players.size()) + "/" + toStr(g.need));
        return;
    }
    g.started = true;
    g.secret = makeSecret();
    broadcast(g, "START The game has begun! Guess the number made of " + toStr(DIGITS) +
                 " distinct digits. Enter your guesses.");
    print("[" + g.name + "] started, number " + g.secret + "\r\n");
}

void joinGame(int pid, int gi) {
    int ci = findConn(pid);
    games[gi].players.push_back(pid);
    conns[ci].game = games[gi].name;
    sendTo(pid, "OK You joined game '" + games[gi].name + "'");
    startIfFull(gi);
}

void removePlayer(int pid) {
    int ci = findConn(pid);
    if (ci < 0) return;
    if (!conns[ci].game.empty()) {
        int gi = findGame(conns[ci].game);
        if (gi >= 0) {
            Game& g = games[gi];
            for (size_t i = 0; i < g.players.size(); i++) {
                if (g.players[i] == pid) { g.players.erase(g.players.begin() + i); break; }
            }
            if (g.started || g.players.empty()) {
                broadcast(g, "END A player left, game '" + g.name + "' is over.");
                for (size_t i = 0; i < g.players.size(); i++) {
                    int pc = findConn(g.players[i]);
                    if (pc >= 0) conns[pc].game = "";
                }
                games.erase(games.begin() + gi);
            } else {
                broadcast(g, "INFO A player left. Players: " + toStr((int)g.players.size()) +
                             "/" + toStr(g.need));
            }
        }
        conns[ci].game = "";
    }
}

void handle(const std::string& line) {
    std::vector<std::string> w = splitWords(line);
    int pid;
    if (w.size() < 2 || !parseInt(w[0], pid)) return;
    const std::string& cmd = w[1];

    if (cmd == "HELLO") {
        HANDLE h = CreateFileA(clientPipe(pid).c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            Conn c;
            c.pid = pid;
            c.h = h;
            conns.push_back(c);
            sendTo(pid, "OK Connected to server");
        }
        return;
    }

    int ci = findConn(pid);
    if (ci < 0) return;

    if (cmd == "QUIT") {
        removePlayer(pid);
        ci = findConn(pid);
        CloseHandle(conns[ci].h);
        conns.erase(conns.begin() + ci);
        return;
    }

    bool inGame = !conns[ci].game.empty();

    if (cmd == "CREATE") {
        int n = 0;
        if (w.size() < 4 || !parseInt(w[3], n) || n < 1 || n > 10) {
            sendTo(pid, "ERR Usage: name and number of players (1-10)");
            return;
        }
        if (inGame) { sendTo(pid, "ERR You are already in a game"); return; }
        if (findGame(w[2]) >= 0) { sendTo(pid, "ERR A game with this name already exists"); return; }
        Game g;
        g.name = w[2];
        g.need = n;
        g.started = false;
        games.push_back(g);
        joinGame(pid, (int)games.size() - 1);
    } else if (cmd == "JOIN") {
        if (inGame) { sendTo(pid, "ERR You are already in a game"); return; }
        int gi = w.size() >= 3 ? findGame(w[2]) : -1;
        if (gi < 0) { sendTo(pid, "ERR Game not found"); return; }
        if (games[gi].started || (int)games[gi].players.size() >= games[gi].need) {
            sendTo(pid, "ERR The game has already started or is full");
            return;
        }
        joinGame(pid, gi);
    } else if (cmd == "FIND") {
        if (inGame) { sendTo(pid, "ERR You are already in a game"); return; }
        for (size_t i = 0; i < games.size(); i++) {
            if (!games[i].started && (int)games[i].players.size() < games[i].need) {
                joinGame(pid, (int)i);
                return;
            }
        }
        sendTo(pid, "ERR No available games");
    } else if (cmd == "LIST") {
        std::string r = "OK Games:";
        for (size_t i = 0; i < games.size(); i++) {
            r += " [" + games[i].name + " " + toStr((int)games[i].players.size()) + "/" +
                 toStr(games[i].need) + (games[i].started ? " in progress]" : " waiting]");
        }
        sendTo(pid, r);
    } else if (cmd == "GUESS") {
        if (!inGame) { sendTo(pid, "ERR You are not in a game"); return; }
        int gi = findGame(conns[ci].game);
        if (gi < 0) return;
        Game& g = games[gi];
        if (!g.started) { sendTo(pid, "ERR Waiting for other players"); return; }
        std::string s = w.size() >= 3 ? w[2] : "";
        if (!validGuess(s)) { sendTo(pid, "ERR Enter " + toStr(DIGITS) + " distinct digits"); return; }
        int bulls = 0, cows = 0;
        for (int i = 0; i < DIGITS; i++) {
            if (s[i] == g.secret[i]) bulls++;
            else if (g.secret.find(s[i]) != std::string::npos) cows++;
        }
        if (bulls == DIGITS) {
            broadcast(g, "WIN Player " + toStr(pid) + " guessed the number " + g.secret + "! Game over.");
            for (size_t i = 0; i < g.players.size(); i++) {
                int pc = findConn(g.players[i]);
                if (pc >= 0) conns[pc].game = "";
            }
            games.erase(games.begin() + gi);
        } else {
            broadcast(g, "RES Player " + toStr(pid) + ": " + s + " -> bulls " + toStr(bulls) +
                         ", cows " + toStr(cows));
        }
    }
}

DWORD WINAPI clientThread(LPVOID param) {
    HANDLE pipe = (HANDLE)param;
    std::string buf, line;
    char tmp[4096];
    DWORD n = 0;
    int pid = -1;
    while (ReadFile(pipe, tmp, sizeof tmp, &n, NULL) && n > 0) {
        buf.append(tmp, n);
        while (extractLine(buf, line)) {
            if (pid < 0) {
                std::vector<std::string> w = splitWords(line);
                int v;
                if (!w.empty() && parseInt(w[0], v)) pid = v;
            }
            Lock lk;
            handle(line);
        }
    }
    if (pid >= 0) {
        Lock lk;
        handle(toStr(pid) + " QUIT");
    }
    DisconnectNamedPipe(pipe);
    CloseHandle(pipe);
    return 0;
}

int main() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    rngState ^= (unsigned long long)q.QuadPart;
    rngState ^= ((unsigned long long)GetTickCount() << 32);
    rngState ^= (unsigned long long)GetCurrentProcessId() * 2654435761ULL;
    if (rngState == 0) rngState = 88172645463325252ULL;

    InitializeCriticalSection(&cs);
    print("Server started, waiting for clients...\r\n");

    while (true) {
        HANDLE p = CreateNamedPipeA(SERVER_PIPE, PIPE_ACCESS_INBOUND,
                                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
                                    PIPE_UNLIMITED_INSTANCES, 4096, 4096, 0, NULL);
        if (p == INVALID_HANDLE_VALUE) {
            print("CreateNamedPipe failed: " + toStr((int)GetLastError()) + "\r\n");
            return 1;
        }
        if (ConnectNamedPipe(p, NULL) || GetLastError() == ERROR_PIPE_CONNECTED)
            CreateThread(NULL, 0, clientThread, p, 0, NULL);
        else
            CloseHandle(p);
    }
}
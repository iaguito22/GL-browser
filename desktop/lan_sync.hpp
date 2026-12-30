#pragma once
#include "host.hpp"

// Tiny optional stdlib WinSock2 HTTP LAN sync server.
// Dynamically loads ws2_32.dll ONLY while enabled -> 0 threads, 0 sockets, 0 RAM when off!
namespace lan {

using SocketT = UINT_PTR;
static constexpr SocketT INVALID_SOCK = ~SocketT(0);
static constexpr int AF_INET_V = 2;
static constexpr int SOCK_STREAM_V = 1;
static constexpr int SOL_SOCKET_V = 0xFFFF;
static constexpr int SO_REUSEADDR_V = 0x0004;
static constexpr int SO_RCVTIMEO_V = 0x1006;

struct WsaDataMin {
    WORD wVersion;
    WORD wHighVersion;
    unsigned short iMaxSockets;
    unsigned short iMaxUdpDg;
    char *lpVendorInfo;
    char szDescription[257];
    char szSystemStatus[129];
};
struct InAddrMin {
    ULONG addr4;
};
struct SockAddrInMin {
    short sin_family;
    unsigned short sin_port;
    InAddrMin sin_addr;
    char sin_zero[8];
};
struct AddrInfoMin {
    int ai_flags;
    int ai_family;
    int ai_socktype;
    int ai_protocol;
    size_t ai_addrlen;
    char *ai_canonname;
    SockAddrInMin *ai_addr;
    AddrInfoMin *ai_next;
};

struct Api {
    HMODULE mod = nullptr;
    int(WINAPI *WSAStartup)(WORD, WsaDataMin *) = nullptr;
    int(WINAPI *WSACleanup)() = nullptr;
    SocketT(WINAPI *socket)(int, int, int) = nullptr;
    int(WINAPI *setsockopt)(SocketT, int, int, const char *, int) = nullptr;
    int(WINAPI *bind)(SocketT, const void *, int) = nullptr;
    int(WINAPI *listen)(SocketT, int) = nullptr;
    SocketT(WINAPI *accept)(SocketT, void *, int *) = nullptr;
    int(WINAPI *recv)(SocketT, char *, int, int) = nullptr;
    int(WINAPI *send)(SocketT, const char *, int, int) = nullptr;
    int(WINAPI *closesocket)(SocketT) = nullptr;
    int(WINAPI *getsockname)(SocketT, void *, int *) = nullptr;
    int(WINAPI *gethostname)(char *, int) = nullptr;
    int(WINAPI *getaddrinfo)(const char *, const char *, const AddrInfoMin *, AddrInfoMin **) = nullptr;
    void(WINAPI *freeaddrinfo)(AddrInfoMin *) = nullptr;
    unsigned short(WINAPI *htons)(unsigned short) = nullptr;
    unsigned short(WINAPI *ntohs)(unsigned short) = nullptr;
    bool loaded() const { return mod && WSAStartup && socket && bind && listen && accept && recv && send; }
};

static Api api;
static bool running = false;
static SocketT listenSock = INVALID_SOCK;
static HANDLE serverThread = nullptr;
static int port = 0;
static wstring authToken;
static wstring localUrl;
static wstring exportPath;
static wstring importPath;
static CRITICAL_SECTION lock;
static bool lockInit = false;

static void ensureLock() {
    if (!lockInit) {
        InitializeCriticalSection(&lock);
        lockInit = true;
    }
}

static bool loadApi() {
    if (api.loaded())
        return true;
    api.mod = LoadLibraryW(L"ws2_32.dll");
    if (!api.mod)
        return false;
    auto gp = [](const char *n) { return reinterpret_cast<void *>(GetProcAddress(api.mod, n)); };
    api.WSAStartup = reinterpret_cast<decltype(api.WSAStartup)>(gp("WSAStartup"));
    api.WSACleanup = reinterpret_cast<decltype(api.WSACleanup)>(gp("WSACleanup"));
    api.socket = reinterpret_cast<decltype(api.socket)>(gp("socket"));
    api.setsockopt = reinterpret_cast<decltype(api.setsockopt)>(gp("setsockopt"));
    api.bind = reinterpret_cast<decltype(api.bind)>(gp("bind"));
    api.listen = reinterpret_cast<decltype(api.listen)>(gp("listen"));
    api.accept = reinterpret_cast<decltype(api.accept)>(gp("accept"));
    api.recv = reinterpret_cast<decltype(api.recv)>(gp("recv"));
    api.send = reinterpret_cast<decltype(api.send)>(gp("send"));
    api.closesocket = reinterpret_cast<decltype(api.closesocket)>(gp("closesocket"));
    api.getsockname = reinterpret_cast<decltype(api.getsockname)>(gp("getsockname"));
    api.gethostname = reinterpret_cast<decltype(api.gethostname)>(gp("gethostname"));
    api.getaddrinfo = reinterpret_cast<decltype(api.getaddrinfo)>(gp("getaddrinfo"));
    api.freeaddrinfo = reinterpret_cast<decltype(api.freeaddrinfo)>(gp("freeaddrinfo"));
    api.htons = reinterpret_cast<decltype(api.htons)>(gp("htons"));
    api.ntohs = reinterpret_cast<decltype(api.ntohs)>(gp("ntohs"));
    return api.loaded();
}

static wstring detectLanIp() {
    char name[256] = {};
    if (api.gethostname && api.gethostname(name, sizeof(name)) == 0 && api.getaddrinfo) {
        AddrInfoMin hints{};
        hints.ai_family = AF_INET_V;
        hints.ai_socktype = SOCK_STREAM_V;
        AddrInfoMin *res = nullptr;
        if (api.getaddrinfo(name, nullptr, &hints, &res) == 0 && res) {
            for (auto *p = res; p; p = p->ai_next) {
                if (!p->ai_addr)
                    continue;
                auto *b = reinterpret_cast<const unsigned char *>(&p->ai_addr->sin_addr.addr4);
                if (b[0] == 127 || b[0] == 169)
                    continue;
                wchar_t ip[64] = {};
                swprintf_s(ip, L"%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
                api.freeaddrinfo(res);
                return ip;
            }
            api.freeaddrinfo(res);
        }
    }
    return L"127.0.0.1";
}

static std::string readFileBytes(const wstring &p) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return {};
    DWORD sz = GetFileSize(f, nullptr);
    std::string out;
    if (sz > 0 && sz < 4 * 1024 * 1024) {
        out.resize(sz);
        DWORD rd = 0;
        ReadFile(f, out.data(), sz, &rd, nullptr);
        out.resize(rd);
    }
    CloseHandle(f);
    return out;
}

static bool writeFileBytes(const wstring &p, const std::string &data) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(f, data.data(), DWORD(data.size()), &wr, nullptr);
    CloseHandle(f);
    return ok && wr == data.size();
}

static void sendHttp(SocketT c, const char *status, const char *ctype, const std::string &body) {
    std::string hdr = std::string("HTTP/1.1 ") + status +
                      "\r\nContent-Type: " + ctype +
                      "\r\nContent-Length: " + std::to_string(body.size()) +
                      "\r\nConnection: close\r\nAccess-Control-Allow-Origin: *\r\n\r\n";
    api.send(c, hdr.data(), int(hdr.size()), 0);
    if (!body.empty())
        api.send(c, body.data(), int(body.size()), 0);
}

static DWORD WINAPI serverProc(LPVOID) {
    std::string tokenUtf8 = utf8(authToken);
    while (running) {
        SocketT c = api.accept(listenSock, nullptr, nullptr);
        if (c == INVALID_SOCK)
            break;
        DWORD timeoutMs = 2000;
        api.setsockopt(c, SOL_SOCKET_V, SO_RCVTIMEO_V, reinterpret_cast<const char *>(&timeoutMs),
                       sizeof(timeoutMs));
        std::string req;
        req.reserve(4096);
        char buf[4096];
        size_t headerEnd = std::string::npos;
        size_t contentLen = 0;
        while (req.size() < 2 * 1024 * 1024) {
            int n = api.recv(c, buf, sizeof(buf), 0);
            if (n <= 0)
                break;
            req.append(buf, size_t(n));
            if (headerEnd == std::string::npos) {
                headerEnd = req.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    size_t cl = req.find("Content-Length:");
                    if (cl == std::string::npos)
                        cl = req.find("content-length:");
                    if (cl != std::string::npos && cl < headerEnd) {
                        cl += 15;
                        U v = 0;
                        if (parseU64(req, cl, v))
                            contentLen = size_t(std::min<U>(v, 2 * 1024 * 1024));
                    }
                }
            }
            if (headerEnd != std::string::npos && req.size() >= headerEnd + 4 + contentLen)
                break;
        }
        bool isGet = req.rfind("GET ", 0) == 0;
        bool isPost = req.rfind("POST ", 0) == 0;
        size_t lineEnd = req.find("\r\n");
        std::string firstLine = lineEnd == std::string::npos ? req : req.substr(0, lineEnd);
        bool okPath = firstLine.find("/sync?token=" + tokenUtf8) != std::string::npos ||
                      (firstLine.find("/sync ") != std::string::npos &&
                       req.find("X-Lumen-Token: " + tokenUtf8) != std::string::npos);
        if (!okPath) {
            sendHttp(c, "401 Unauthorized", "application/json", "{\"error\":\"unauthorized\"}");
        } else if (isGet) {
            std::string body = readFileBytes(exportPath);
            if (body.empty())
                body = "{\"version\":1,\"spaces\":[],\"favorites\":[],\"recent\":[]}";
            sendHttp(c, "200 OK", "application/json", body);
        } else if (isPost && headerEnd != std::string::npos) {
            std::string body = req.substr(headerEnd + 4);
            if (body.size() > 2 && body[0] == '{' && writeFileBytes(importPath, body)) {
                PostMessageW(win, WM_LUMEN_LAN_IMPORT, 0, 0);
                sendHttp(c, "200 OK", "application/json", "{\"ok\":true}");
            } else {
                sendHttp(c, "400 Bad Request", "application/json", "{\"error\":\"bad_payload\"}");
            }
        } else {
            sendHttp(c, "404 Not Found", "application/json", "{\"error\":\"not_found\"}");
        }
        api.closesocket(c);
    }
    return 0;
}

static bool isRunning() { return running; }
static const wstring &url() { return localUrl; }
static const wstring &getImportPath() { return importPath; }

static void stop() {
    ensureLock();
    EnterCriticalSection(&lock);
    if (!running) {
        LeaveCriticalSection(&lock);
        return;
    }
    running = false;
    SocketT s = listenSock;
    listenSock = INVALID_SOCK;
    HANDLE th = serverThread;
    serverThread = nullptr;
    LeaveCriticalSection(&lock);
    if (s != INVALID_SOCK && api.closesocket)
        api.closesocket(s);
    if (th) {
        WaitForSingleObject(th, 1500);
        CloseHandle(th);
    }
    if (api.WSACleanup)
        api.WSACleanup();
    localUrl.clear();
    port = 0;
}

static bool start(const wstring &homeDir) {
    ensureLock();
    EnterCriticalSection(&lock);
    if (running) {
        LeaveCriticalSection(&lock);
        return true;
    }
    if (!loadApi()) {
        LeaveCriticalSection(&lock);
        return false;
    }
    WsaDataMin wd{};
    if (api.WSAStartup(MAKEWORD(2, 2), &wd) != 0) {
        LeaveCriticalSection(&lock);
        return false;
    }
    SocketT s = api.socket(AF_INET_V, SOCK_STREAM_V, 0);
    if (s == INVALID_SOCK) {
        api.WSACleanup();
        LeaveCriticalSection(&lock);
        return false;
    }
    int one = 1;
    api.setsockopt(s, SOL_SOCKET_V, SO_REUSEADDR_V, reinterpret_cast<const char *>(&one), sizeof(one));
    SockAddrInMin addr{};
    addr.sin_family = AF_INET_V;
    addr.sin_addr.addr4 = 0; // INADDR_ANY
    addr.sin_port = api.htons(47821);
    if (api.bind(s, &addr, sizeof(addr)) != 0) {
        addr.sin_port = 0;
        if (api.bind(s, &addr, sizeof(addr)) != 0) {
            api.closesocket(s);
            api.WSACleanup();
            LeaveCriticalSection(&lock);
            return false;
        }
    }
    if (api.listen(s, 4) != 0) {
        api.closesocket(s);
        api.WSACleanup();
        LeaveCriticalSection(&lock);
        return false;
    }
    int len = sizeof(addr);
    api.getsockname(s, &addr, &len);
    port = int(api.ntohs(addr.sin_port));

    // Simple session token (8 hex chars).
    DWORD tick = GetTickCount() ^ (GetCurrentProcessId() << 8) ^ DWORD(reinterpret_cast<uintptr_t>(win));
    wchar_t tok[16] = {};
    swprintf_s(tok, L"%08x", tick);
    authToken = tok;
    exportPath = homeDir + L"\\lan-sync-export.json";
    importPath = homeDir + L"\\lan-sync-import.json";
    localUrl = L"http://" + detectLanIp() + L":" + std::to_wstring(port) + L"/sync?token=" + authToken;

    listenSock = s;
    running = true;
    serverThread = CreateThread(nullptr, 0, serverProc, nullptr, 0, nullptr);
    if (!serverThread) {
        running = false;
        api.closesocket(s);
        listenSock = INVALID_SOCK;
        api.WSACleanup();
        LeaveCriticalSection(&lock);
        return false;
    }
    LeaveCriticalSection(&lock);
    // Request a fresh export snapshot from Blood into exportPath.
    enqueue(Event(41, 0, exportPath));
    return true;
}

static void refreshExportIfRunning() {
    if (running && !exportPath.empty())
        enqueue(Event(41, 0, exportPath));
}

} // namespace lan

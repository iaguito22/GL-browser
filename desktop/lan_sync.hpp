#pragma once
#include "host.hpp"
#include <atomic>
#include <bcrypt.h>
#include <type_traits>

// Tiny optional WinSock2 HTTP LAN sync server.
// Dynamically loads ws2_32.dll ONLY while enabled -> 0 threads, 0 sockets, 0 RAM when off.
namespace lan {

using SocketT = UINT_PTR;
static constexpr SocketT INVALID_SOCK = ~SocketT(0);
static constexpr int AF_INET_V = 2, SOCK_STREAM_V = 1, SOL_SOCKET_V = 0xFFFF;
static constexpr int SO_RCVTIMEO_V = 0x1006;

struct WsaDataMin {
    WORD wVersion, wHighVersion;
    unsigned short iMaxSockets, iMaxUdpDg;
    char *lpVendorInfo;
    char szDescription[257], szSystemStatus[129];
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
    int ai_flags, ai_family, ai_socktype, ai_protocol;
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
    bool loaded() const {
        return mod && WSAStartup && WSACleanup && socket && setsockopt && bind && listen && accept && recv && send &&
               closesocket && getsockname && htons && ntohs;
    }
};

struct SrwGuard {
    SRWLOCK &m;
    explicit SrwGuard(SRWLOCK &l) : m(l) { AcquireSRWLockExclusive(&m); }
    ~SrwGuard() { ReleaseSRWLockExclusive(&m); }
};

static Api api;
static std::atomic<bool> running{false};
static std::atomic<SocketT> listenSock{INVALID_SOCK};
static HANDLE serverThread = nullptr;
// Only the STA touches WindowState. The LAN worker posts to a live top-level HWND.
static std::atomic<HWND> receiver{nullptr};
static SRWLOCK lock = SRWLOCK_INIT;
static int port = 0;
static wstring authToken, localUrl, exportPath, importPath;

static bool loadApi() {
    if (api.loaded())
        return true;
    if (!api.mod)
        api.mod = LoadLibraryW(L"ws2_32.dll");
    if (!api.mod)
        return false;
    auto load = [](auto &fn, const char *name) {
        fn = reinterpret_cast<std::decay_t<decltype(fn)>>(GetProcAddress(api.mod, name));
    };
    load(api.WSAStartup, "WSAStartup");
    load(api.WSACleanup, "WSACleanup");
    load(api.socket, "socket");
    load(api.setsockopt, "setsockopt");
    load(api.bind, "bind");
    load(api.listen, "listen");
    load(api.accept, "accept");
    load(api.recv, "recv");
    load(api.send, "send");
    load(api.closesocket, "closesocket");
    load(api.getsockname, "getsockname");
    load(api.gethostname, "gethostname");
    load(api.getaddrinfo, "getaddrinfo");
    load(api.freeaddrinfo, "freeaddrinfo");
    load(api.htons, "htons");
    load(api.ntohs, "ntohs");
    return api.loaded();
}

static wstring detectLanIp() {
    char name[256] = {};
    if (api.gethostname && api.getaddrinfo && api.freeaddrinfo && api.gethostname(name, sizeof(name)) == 0) {
        AddrInfoMin hints{};
        hints.ai_family = AF_INET_V;
        hints.ai_socktype = SOCK_STREAM_V;
        AddrInfoMin *res = nullptr;
        if (api.getaddrinfo(name, nullptr, &hints, &res) == 0 && res) {
            wstring found;
            for (auto *p = res; p; p = p->ai_next) {
                if (!p->ai_addr)
                    continue;
                auto *b = reinterpret_cast<const unsigned char *>(&p->ai_addr->sin_addr.addr4);
                if (b[0] == 127 || b[0] == 169)
                    continue;
                wchar_t ip[64] = {};
                swprintf_s(ip, L"%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
                found = ip;
                break;
            }
            api.freeaddrinfo(res);
            if (!found.empty())
                return found;
        }
    }
    return L"127.0.0.1";
}

static std::string readFileBytes(const wstring &p) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return {};
    DWORD sz = GetFileSize(f, nullptr), rd = 0;
    std::string out;
    if (sz > 0 && sz < 4 * 1024 * 1024) {
        out.resize(sz);
        ReadFile(f, out.data(), sz, &rd, nullptr);
        out.resize(rd);
    }
    CloseHandle(f);
    return out;
}

static bool writeFileBytes(const wstring &p, const char *data, size_t len) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(f, data, DWORD(len), &wr, nullptr);
    CloseHandle(f);
    return ok && wr == len;
}

static void sendAll(SocketT c, const char *data, size_t len) {
    while (len > 0) {
        int n = api.send(c, data, int(std::min<size_t>(len, 65536)), 0);
        if (n <= 0)
            break;
        data += n;
        len -= size_t(n);
    }
}

static void sendJson(SocketT c, const char *status, const char *body, size_t len) {
    char hdr[256];
    int n = sprintf_s(hdr,
                      "HTTP/1.1 %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n"
                      "Connection: close\r\n\r\n",
                      status, len);
    if (n > 0)
        sendAll(c, hdr, size_t(n));
    if (len > 0)
        sendAll(c, body, len);
}

static size_t parseContentLength(const std::string &req, size_t headerEnd) {
    size_t pos = req.find("\r\n");
    while (pos != std::string::npos && pos + 2 < headerEnd) {
        size_t line = pos + 2;
        if (line + 15 <= headerEnd && _strnicmp(req.c_str() + line, "content-length:", 15) == 0) {
            size_t cur = line + 15;
            U v = 0;
            return parseU64(req, cur, v) ? size_t(std::min<U>(v, 2 * 1024 * 1024)) : 0;
        }
        pos = req.find("\r\n", line);
    }
    return 0;
}

static DWORD WINAPI serverProc(LPVOID) {
    const std::string token = utf8(authToken);
    const std::string queryAuth = " /sync?token=" + token + " ";
    const std::string headerAuth = "\r\nX-GL-Token: " + token + "\r\n";
    while (running.load()) {
        SocketT ls = listenSock.load();
        if (ls == INVALID_SOCK)
            break;
        SocketT c = api.accept(ls, nullptr, nullptr);
        if (c == INVALID_SOCK)
            break;
        DWORD timeoutMs = 1500;
        api.setsockopt(c, SOL_SOCKET_V, SO_RCVTIMEO_V, reinterpret_cast<const char *>(&timeoutMs), sizeof(timeoutMs));
        std::string req;
        req.reserve(4096);
        char buf[4096];
        size_t headerEnd = std::string::npos, contentLen = 0;
        while (req.size() < 2 * 1024 * 1024) {
            int n = api.recv(c, buf, sizeof(buf), 0);
            if (n <= 0)
                break;
            req.append(buf, size_t(n));
            if (headerEnd == std::string::npos) {
                headerEnd = req.find("\r\n\r\n");
                if (headerEnd != std::string::npos)
                    contentLen = parseContentLength(req, headerEnd);
            }
            if (headerEnd != std::string::npos && req.size() >= headerEnd + 4 + contentLen)
                break;
        }
        size_t lineEnd = req.find("\r\n");
        size_t endPos = lineEnd == std::string::npos ? req.size() : lineEnd;
        size_t qPos = req.find(queryAuth);
        size_t sPos = req.find(" /sync ");
        bool okPath = (qPos != std::string::npos && qPos < endPos) ||
                      (sPos != std::string::npos && sPos < endPos && req.find(headerAuth) != std::string::npos);
        if (!okPath) {
            static constexpr char kUnauth[] = "{\"error\":\"unauthorized\"}";
            sendJson(c, "401 Unauthorized", kUnauth, sizeof(kUnauth) - 1);
        } else if (req.rfind("GET ", 0) == 0) {
            std::string body = readFileBytes(exportPath);
            if (body.empty())
                body = "{\"version\":1,\"spaces\":[],\"favorites\":[],\"recent\":[]}";
            sendJson(c, "200 OK", body.data(), body.size());
        } else if (req.rfind("POST ", 0) == 0 && headerEnd != std::string::npos) {
            const char *body = req.data() + headerEnd + 4;
            size_t bodyLen = req.size() - (headerEnd + 4);
            if (bodyLen > 2 && body[0] == '{' && writeFileBytes(importPath, body, bodyLen)) {
                PostMessageW(receiver.load(), WM_GL_LAN_IMPORT, 0, 0);
                static constexpr char kOk[] = "{\"ok\":true}";
                sendJson(c, "200 OK", kOk, sizeof(kOk) - 1);
            } else {
                static constexpr char kBad[] = "{\"error\":\"bad_payload\"}";
                sendJson(c, "400 Bad Request", kBad, sizeof(kBad) - 1);
            }
        } else {
            static constexpr char kNotFound[] = "{\"error\":\"not_found\"}";
            sendJson(c, "404 Not Found", kNotFound, sizeof(kNotFound) - 1);
        }
        api.closesocket(c);
    }
    return 0;
}

static bool isRunning() { return running.load(); }
static const wstring &url() { return localUrl; }
static const wstring &getImportPath() { return importPath; }

static void stop() {
    SocketT s = INVALID_SOCK;
    HANDLE th = nullptr;
    {
        SrwGuard g(lock);
        if (!running.exchange(false))
            return;
        s = listenSock.exchange(INVALID_SOCK);
        th = serverThread;
        serverThread = nullptr;
    }
    if (s != INVALID_SOCK && api.closesocket)
        api.closesocket(s);
    DWORD waitRes = th ? WaitForSingleObject(th, 3000) : WAIT_OBJECT_0;
    if (th)
        CloseHandle(th);
    if (waitRes == WAIT_OBJECT_0 && api.WSACleanup)
        api.WSACleanup();
    localUrl.clear();
    port = 0;
}

static bool start(const wstring &homeDir) {
    SrwGuard g(lock);
    if (running.load())
        return true;
    if (!loadApi())
        return false;
    WsaDataMin wd{};
    if (api.WSAStartup(MAKEWORD(2, 2), &wd) != 0)
        return false;
    SocketT s = api.socket(AF_INET_V, SOCK_STREAM_V, 0);
    auto fail = [&](SocketT sock) {
        if (sock != INVALID_SOCK)
            api.closesocket(sock);
        api.WSACleanup();
        return false;
    };
    if (s == INVALID_SOCK)
        return fail(INVALID_SOCK);
    SockAddrInMin addr{};
    addr.sin_family = AF_INET_V;
    addr.sin_port = api.htons(47821);
    if (api.bind(s, &addr, sizeof(addr)) != 0) {
        addr.sin_port = 0;
        if (api.bind(s, &addr, sizeof(addr)) != 0)
            return fail(s);
    }
    if (api.listen(s, 4) != 0)
        return fail(s);
    int len = sizeof(addr);
    api.getsockname(s, &addr, &len);
    port = int(api.ntohs(addr.sin_port));

    U secret[2]; // anyone holding the token can read and replace the session, so it must be unguessable
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(secret), sizeof(secret), BCRYPT_USE_SYSTEM_PREFERRED_RNG))
        return fail(s);
    wchar_t tok[33] = {};
    swprintf_s(tok, L"%016llx%016llx", secret[0], secret[1]);
    authToken = tok;
    exportPath = homeDir + L"\\lan-sync-export.json";
    importPath = homeDir + L"\\lan-sync-import.json";
    localUrl = L"http://" + detectLanIp() + L":" + std::to_wstring(port) + L"/sync?token=" + authToken;

    listenSock.store(s);
    running.store(true);
    serverThread = CreateThread(nullptr, 0, serverProc, nullptr, 0, nullptr);
    if (!serverThread) {
        running.store(false);
        listenSock.store(INVALID_SOCK);
        return fail(s);
    }
    enqueue(Event(41, 0, exportPath));
    return true;
}

static void refreshExportIfRunning() {
    if (running.load() && !exportPath.empty())
        enqueue(Event(41, 0, exportPath));
}

} // namespace lan

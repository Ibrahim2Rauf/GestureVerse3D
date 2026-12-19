#include "GestureReceiver.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include <cstdlib>
#include <cstring>
#include <string>

namespace {
bool ExtractJsonFloat(const char* buf, const char* key, float& outVal) {
    const char* pos = std::strstr(buf, key);
    if (!pos) return false;
    pos += std::strlen(key);
    while (*pos == ' ' || *pos == ':' || *pos == '\"') ++pos;
    outVal = static_cast<float>(std::strtod(pos, nullptr));
    return true;
}

bool ExtractJsonInt(const char* buf, const char* key, int& outVal) {
    const char* pos = std::strstr(buf, key);
    if (!pos) return false;
    pos += std::strlen(key);
    while (*pos == ' ' || *pos == ':') ++pos;
    outVal = std::atoi(pos);
    return true;
}

bool ExtractJsonString(const char* buf, const char* key, std::string& outVal) {
    const char* pos = std::strstr(buf, key);
    if (!pos) return false;
    pos += std::strlen(key);
    while (*pos && *pos != '\"') ++pos;
    if (*pos != '\"') return false;
    ++pos;
    const char* end = std::strchr(pos, '\"');
    if (!end) return false;
    outVal.assign(pos, static_cast<size_t>(end - pos));
    return true;
}
} // namespace

GestureReceiver::~GestureReceiver() {
    Shutdown();
}

bool GestureReceiver::Init(unsigned short port) {
#ifdef _WIN32
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return false;
    }

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        WSACleanup();
        return false;
    }

    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);

    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        closesocket(s);
        WSACleanup();
        return false;
    }

    sockHandle = static_cast<uintptr_t>(s);
    initialized = true;
    return true;
#else
    (void)port;
    return false;
#endif
}

void GestureReceiver::ParsePacket(const char* data, int len, double currentTime) {
    char buf[512];
    int copyLen = len < static_cast<int>(sizeof(buf) - 1) ? len : static_cast<int>(sizeof(buf) - 1);
    std::memcpy(buf, data, static_cast<size_t>(copyLen));
    buf[copyLen] = '\0';

    float moveFwd = 0.0f;
    float camYaw = 0.0f;
    int leftOk = 0, rightOk = 0, jump = 0;

    ExtractJsonInt(buf, "\"left_ok\"", leftOk);
    ExtractJsonInt(buf, "\"right_ok\"", rightOk);
    ExtractJsonFloat(buf, "\"move_fwd\"", moveFwd);
    ExtractJsonInt(buf, "\"jump\"", jump);
    ExtractJsonFloat(buf, "\"cam_yaw\"", camYaw);

    current.connected = true;
    current.leftOk = (leftOk != 0);
    current.rightOk = (rightOk != 0);
    current.moveForward = moveFwd;
    if (jump != 0) current.jumpTriggered = true;
    current.camYaw = camYaw;
    current.lastPacketTime = currentTime;
}

void GestureReceiver::Poll(double currentTime) {
    current.jumpTriggered = false;

#ifdef _WIN32
    if (!initialized) return;
    SOCKET s = static_cast<SOCKET>(sockHandle);
    char buf[512];
    for (int i = 0; i < 16; ++i) {
        sockaddr_in from{};
        int fromLen = sizeof(from);
        int n = recvfrom(s, buf, sizeof(buf) - 1, 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n <= 0) break;
        ParsePacket(buf, n, currentTime);
    }
#endif

    if (current.lastPacketTime >= 0.0 && (currentTime - current.lastPacketTime) > 1.0) {
        current.connected = false;
        current.leftOk = false;
        current.rightOk = false;
        current.moveForward = 0.0f;
        current.camYaw = 0.0f;
    }
}

void GestureReceiver::Shutdown() {
#ifdef _WIN32
    if (initialized) {
        closesocket(static_cast<SOCKET>(sockHandle));
        WSACleanup();
        sockHandle = ~uintptr_t(0);
        initialized = false;
    }
#endif
}

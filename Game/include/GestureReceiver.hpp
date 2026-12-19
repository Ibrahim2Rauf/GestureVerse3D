#pragma once

#include <cstdint>

struct GestureCommand {
    bool connected = false;
    bool leftOk = false;
    bool rightOk = false;
    float moveForward = 0.0f; // 0.0 or 1.0 (left hand open palm)
    bool jumpTriggered = false;
    float camYaw = 0.0f;      // -1.0 (left) .. +1.0 (right) (right hand thumb/index)
    double lastPacketTime = -1.0;
};

class GestureReceiver {
public:
    GestureReceiver() = default;
    ~GestureReceiver();

    bool Init(unsigned short port = 5055);
    void Poll(double currentTime);
    void Shutdown();

    const GestureCommand& GetCommand() const { return current; }

private:
    uintptr_t sockHandle = ~uintptr_t(0);
    bool initialized = false;
    GestureCommand current;

    void ParsePacket(const char* data, int len, double currentTime);
};

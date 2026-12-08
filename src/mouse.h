#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>

#include "common.h"
#include "config.h"

#include <string>

namespace aiaim {

class Mouse {
public:
    ~Mouse();
    bool init(const MouseConfig& cfg);
    void setConfig(const MouseConfig& cfg);
    void moveRelative(int dx, int dy);
    void leftDown();
    void leftUp();
    void rightDown();
    void rightUp();
    void middleDown();
    void middleUp();
    void keyDown(int vk);
    void keyUp(int vk);
    const std::string& driverName() const { return driver_; }
    bool kmConnected() const { return kmSocket_ != INVALID_SOCKET; }

private:
    bool initKmBox();
    void kmSend(const std::string& cmd);
    void sendMouse(DWORD flags, LONG dx = 0, LONG dy = 0);
    void sendKey(WORD vk, bool down);

    MouseConfig cfg_;
    std::string driver_ = "sendinput";
    SOCKET kmSocket_ = INVALID_SOCKET;
    sockaddr_in kmAddr_{};
    bool warnedKm_ = false;
};

}  // namespace aiaim

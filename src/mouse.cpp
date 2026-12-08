#include "mouse.h"

#include <sstream>

namespace aiaim {

Mouse::~Mouse() {
    if (kmSocket_ != INVALID_SOCKET) {
        closesocket(kmSocket_);
        kmSocket_ = INVALID_SOCKET;
    }
    WSACleanup();
}

bool Mouse::init(const MouseConfig& cfg) {
    cfg_ = cfg;
    static bool wsa = false;
    if (!wsa) {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            logLine("mouse: WSAStartup failed");
        }
        wsa = true;
    }

    if (cfg_.driver == "kmbox") {
        if (initKmBox()) {
            driver_ = "kmbox";
            logLine("mouse: KMBox UDP %s:%d", cfg_.km_ip.c_str(), cfg_.km_port);
            return true;
        }
        logLine("mouse: KMBox init failed, using SendInput");
    }
    driver_ = "sendinput";
    return true;
}

bool Mouse::initKmBox() {
    if (kmSocket_ != INVALID_SOCKET) {
        closesocket(kmSocket_);
        kmSocket_ = INVALID_SOCKET;
    }
    kmSocket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (kmSocket_ == INVALID_SOCKET) return false;

    kmAddr_ = {};
    kmAddr_.sin_family = AF_INET;
    kmAddr_.sin_port = htons(static_cast<u_short>(cfg_.km_port));
    if (InetPtonA(AF_INET, cfg_.km_ip.c_str(), &kmAddr_.sin_addr) != 1) {
        closesocket(kmSocket_);
        kmSocket_ = INVALID_SOCKET;
        return false;
    }
    return true;
}

void Mouse::setConfig(const MouseConfig& cfg) {
    if (cfg.driver != cfg_.driver || cfg.km_ip != cfg_.km_ip || cfg.km_port != cfg_.km_port) {
        init(cfg);
    } else {
        cfg_ = cfg;
    }
}

void Mouse::kmSend(const std::string& cmd) {
    if (kmSocket_ == INVALID_SOCKET) return;
    sendto(kmSocket_, cmd.c_str(), static_cast<int>(cmd.size()), 0,
           reinterpret_cast<const sockaddr*>(&kmAddr_), sizeof(kmAddr_));
    if (!warnedKm_) {
        warnedKm_ = true;
        logLine("mouse: KMBox text protocol is experimental; adapt kmSend() for your box");
    }
}

void Mouse::sendMouse(DWORD flags, LONG dx, LONG dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = flags;
    SendInput(1, &in, sizeof(INPUT));
}

void Mouse::sendKey(WORD vk, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(INPUT));
}

void Mouse::moveRelative(int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    if (driver_ == "kmbox" && kmSocket_ != INVALID_SOCKET) {
        std::ostringstream ss;
        ss << "move " << dx << " " << dy << "\n";
        kmSend(ss.str());
    } else {
        sendMouse(MOUSEEVENTF_MOVE, dx, dy);
    }
}

void Mouse::leftDown() {
    if (driver_ == "kmbox") kmSend("left 1\n");
    else sendMouse(MOUSEEVENTF_LEFTDOWN);
}

void Mouse::leftUp() {
    if (driver_ == "kmbox") kmSend("left 0\n");
    else sendMouse(MOUSEEVENTF_LEFTUP);
}

void Mouse::rightDown() {
    if (driver_ == "kmbox") kmSend("right 1\n");
    else sendMouse(MOUSEEVENTF_RIGHTDOWN);
}

void Mouse::rightUp() {
    if (driver_ == "kmbox") kmSend("right 0\n");
    else sendMouse(MOUSEEVENTF_RIGHTUP);
}

void Mouse::middleDown() {
    if (driver_ == "kmbox") kmSend("middle 1\n");
    else sendMouse(MOUSEEVENTF_MIDDLEDOWN);
}

void Mouse::middleUp() {
    if (driver_ == "kmbox") kmSend("middle 0\n");
    else sendMouse(MOUSEEVENTF_MIDDLEUP);
}

void Mouse::keyDown(int vk) {
    if (driver_ == "kmbox") {
        kmSend("keydown " + std::to_string(vk) + "\n");
    } else {
        sendKey(static_cast<WORD>(vk), true);
    }
}

void Mouse::keyUp(int vk) {
    if (driver_ == "kmbox") {
        kmSend("keyup " + std::to_string(vk) + "\n");
    } else {
        sendKey(static_cast<WORD>(vk), false);
    }
}

}  // namespace aiaim

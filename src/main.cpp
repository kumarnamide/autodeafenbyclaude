#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#ifdef GEODE_IS_WINDOWS
#include <Windows.h>
#endif

using namespace geode::prelude;

// Turns the "key" setting ("D", "7", "F9", ...) into a Windows virtual-key code.
static unsigned short parseKey(std::string s) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c); }), s.end());
    if (s.empty()) return 0;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::toupper(c); });

    if (s.size() == 1 && std::isalnum(static_cast<unsigned char>(s[0]))) {
        return static_cast<unsigned short>(s[0]); // VK codes for A-Z / 0-9 equal their ASCII
    }
#ifdef GEODE_IS_WINDOWS
    if (s[0] == 'F' && s.size() > 1) {
        try {
            int n = std::stoi(s.substr(1));
            if (n >= 1 && n <= 24) return static_cast<unsigned short>(VK_F1 + n - 1);
        } catch (...) {}
    }
#endif
    return 0;
}

// Presses the user's configured Discord deafen keybind.
static void pressDeafenKeybind() {
#ifdef GEODE_IS_WINDOWS
    auto mod = Mod::get();
    unsigned short key = parseKey(mod->getSettingValue<std::string>("key"));
    if (!key) {
        log::warn("Auto Deafen: invalid key setting");
        return;
    }

    std::vector<unsigned short> mods;
    if (mod->getSettingValue<bool>("use-ctrl"))  mods.push_back(VK_CONTROL);
    if (mod->getSettingValue<bool>("use-shift")) mods.push_back(VK_SHIFT);
    if (mod->getSettingValue<bool>("use-alt"))   mods.push_back(VK_MENU);

    // Run off the game thread so the small delays don't cause a frame hitch.
    std::thread([key, mods]() {
        auto send = [](unsigned short vk, bool up) {
            INPUT in{};
            in.type = INPUT_KEYBOARD;
            in.ki.wVk = vk;
            in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
            in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
            SendInput(1, &in, sizeof(INPUT));
        };
        using namespace std::chrono_literals;

        for (auto m : mods) { send(m, false); std::this_thread::sleep_for(20ms); }
        send(key, false);
        std::this_thread::sleep_for(50ms);
        send(key, true);
        std::this_thread::sleep_for(20ms);
        for (auto it = mods.rbegin(); it != mods.rend(); ++it) send(*it, true);
    }).detach();
#else
    log::warn("Auto Deafen only supports Windows");
#endif
}

class $modify(AutoDeafenPlayLayer, PlayLayer) {
    struct Fields {
        bool deafened = false;
    };

    void restoreAudio() {
        if (m_fields->deafened) {
            m_fields->deafened = false;
            pressDeafenKeybind(); // toggles deafen back off
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        if (m_fields->deafened) return;
        if (m_isPracticeMode && Mod::get()->getSettingValue<bool>("ignore-practice")) return;

        auto target = static_cast<float>(Mod::get()->getSettingValue<int64_t>("percent"));
        if (this->getCurrentPercent() >= target) {
            m_fields->deafened = true;
            pressDeafenKeybind();
        }
    }

    void resetLevel() {
        this->restoreAudio();      // died / restarted
        PlayLayer::resetLevel();
    }

    void onQuit() {
        this->restoreAudio();      // left the level
        PlayLayer::onQuit();
    }

    void levelComplete() {
        if (Mod::get()->getSettingValue<bool>("undeafen-on-complete")) {
            this->restoreAudio();
        }
        PlayLayer::levelComplete();
    }
};

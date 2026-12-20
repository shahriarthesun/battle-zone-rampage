#pragma once
// Rebindable input. Bindings are integers so they serialise trivially:
//   0..999      keyboard scancode (sf::Keyboard::Scancode)
//   1000..1004  mouse button (sf::Mouse::Button)
//   -1          unbound
// Gamepad support uses an Xbox-style layout through sf::Joystick.

#include "core/MathUtil.hpp"
#include "sim/Common.hpp"

#include <SFML/Window/Event.hpp>

#include <array>
#include <string>

namespace sf {
class RenderWindow;
class View;
}  // namespace sf

namespace bzr {
struct Settings;
}

namespace bzr::client {

enum class Action : std::uint8_t {
    MoveLeft, MoveRight, Jump, Down, Fire, Ability, Dash, Grenade, Reload, NextWeapon, PrevWeapon,
    Weapon1, Weapon2, Weapon3, Weapon4, Weapon5, Scoreboard,
    Count
};
inline constexpr int kActionCount = static_cast<int>(Action::Count);
inline constexpr int kMouseBase = 1000;

const char* actionName(Action a);    // display name
const char* actionKey(Action a);     // settings key
std::string bindingName(int code);

class Input {
public:
    struct Binding {
        int primary = -1;
        int secondary = -1;
    };

    Input();
    void resetDefaults();
    void load(const Settings& s);
    void save(Settings& s) const;
    [[nodiscard]] const Binding& binding(Action a) const { return m_bindings[static_cast<int>(a)]; }

    // Rebinding: the next key or mouse press is captured (Escape cancels).
    void beginCapture(Action a, bool secondary);
    [[nodiscard]] bool capturing() const { return m_capture >= 0; }
    void cancelCapture() { m_capture = -1; }

    // Feed every window event while in game; returns true when consumed by a capture.
    bool handleEvent(const sf::Event& e);
    void setFocused(bool f) { m_focused = f; }
    void clearLatched();

    [[nodiscard]] bool down(Action a) const;
    [[nodiscard]] bool usingGamepad() const { return m_gamepadActive; }

    // Builds the command for one simulation tick. `fighterPos` is the local fighter's
    // world position (aim origin); the mouse is mapped through `view`.
    sim::InputCmd sample(const sf::RenderWindow& window, const sf::View& view, Vec2 fighterPos, float aimAssistAngle = 0.f);
    [[nodiscard]] float lastAim() const { return m_aim; }
    [[nodiscard]] Vec2 mouseWorld() const { return m_mouseWorld; }

private:
    [[nodiscard]] bool codeDown(int code) const;
    void pollGamepad();

    std::array<Binding, kActionCount> m_bindings;
    int m_capture = -1;
    bool m_captureSecondary = false;
    bool m_focused = true;
    int m_wheel = 0;            // pending weapon cycles from the mouse wheel
    bool m_pulseNext = false, m_pulsePrev = false;
    std::uint8_t m_pendingSlot = 0;
    float m_aim = 0.f;
    Vec2 m_mouseWorld;

    // gamepad
    int m_pad = -1;
    bool m_gamepadActive = false;
    float m_padMoveX = 0.f, m_padMoveY = 0.f;
    Vec2 m_padAim;
    bool m_padFire = false;
    std::uint32_t m_padButtons = 0, m_padPrev = 0;
    sf::Vector2i m_lastMousePixel;
};

}  // namespace bzr::client

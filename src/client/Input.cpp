#include "client/Input.hpp"

#include "core/Settings.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Joystick.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>

#include <cmath>

namespace bzr::client {

using Sc = sf::Keyboard::Scancode;
using namespace bzr::sim;

namespace {
int key(Sc s) { return static_cast<int>(s); }
int mouse(sf::Mouse::Button b) { return kMouseBase + static_cast<int>(b); }

// Xbox layout as exposed by SFML on Windows/Linux.
constexpr unsigned kPadA = 0, kPadB = 1, kPadX = 2, kPadY = 3, kPadLB = 4, kPadRB = 5, kPadBack = 6;
}  // namespace

const char* actionName(Action a) {
    switch (a) {
        case Action::MoveLeft: return "Move left";
        case Action::MoveRight: return "Move right";
        case Action::Jump: return "Jump / jetpack";
        case Action::Down: return "Drop down / fast fall";
        case Action::Fire: return "Fire";
        case Action::Ability: return "Special ability";
        case Action::Dash: return "Dash";
        case Action::Grenade: return "Throw grenade";
        case Action::Reload: return "Reload";
        case Action::NextWeapon: return "Next weapon";
        case Action::PrevWeapon: return "Previous weapon";
        case Action::Weapon1: return "Pulse Rifle";
        case Action::Weapon2: return "Scatter Cannon";
        case Action::Weapon3: return "Rail Lance";
        case Action::Weapon4: return "Thumper Rockets";
        case Action::Weapon5: return "Bouncer";
        case Action::Scoreboard: return "Scoreboard";
        default: return "?";
    }
}

const char* actionKey(Action a) {
    static const char* keys[] = {"move_left", "move_right", "jump", "down", "fire", "ability", "dash", "grenade",
                                 "reload", "next_weapon", "prev_weapon", "weapon1", "weapon2", "weapon3",
                                 "weapon4", "weapon5", "scoreboard"};
    static_assert(std::size(keys) == kActionCount);
    return keys[static_cast<int>(a)];
}

std::string bindingName(int code) {
    if (code < 0) return "-";
    if (code >= kMouseBase) {
        switch (code - kMouseBase) {
            case 0: return "Mouse Left";
            case 1: return "Mouse Right";
            case 2: return "Mouse Middle";
            case 3: return "Mouse 4";
            case 4: return "Mouse 5";
            default: return "Mouse ?";
        }
    }
    const std::string s = sf::Keyboard::getDescription(static_cast<Sc>(code)).toAnsiString();
    return s.empty() ? "Key " + std::to_string(code) : s;
}

Input::Input() { resetDefaults(); }

void Input::resetDefaults() {
    auto set = [&](Action a, int p, int s = -1) { m_bindings[static_cast<int>(a)] = {p, s}; };
    set(Action::MoveLeft, key(Sc::A), key(Sc::Left));
    set(Action::MoveRight, key(Sc::D), key(Sc::Right));
    set(Action::Jump, key(Sc::W), key(Sc::Space));
    set(Action::Down, key(Sc::S), key(Sc::Down));
    set(Action::Fire, mouse(sf::Mouse::Button::Left));
    set(Action::Ability, mouse(sf::Mouse::Button::Right), key(Sc::E));
    set(Action::Dash, key(Sc::LShift));
    set(Action::Grenade, key(Sc::G), mouse(sf::Mouse::Button::Middle));
    set(Action::Reload, key(Sc::R));
    set(Action::NextWeapon, key(Sc::X));
    set(Action::PrevWeapon, key(Sc::Q));
    set(Action::Weapon1, key(Sc::Num1));
    set(Action::Weapon2, key(Sc::Num2));
    set(Action::Weapon3, key(Sc::Num3));
    set(Action::Weapon4, key(Sc::Num4));
    set(Action::Weapon5, key(Sc::Num5));
    set(Action::Scoreboard, key(Sc::Tab));
}

void Input::load(const Settings& s) {
    resetDefaults();
    for (int i = 0; i < kActionCount; ++i) {
        const std::string k = actionKey(static_cast<Action>(i));
        auto valid = [](int c) {
            return c == -1 || (c >= 0 && c < static_cast<int>(sf::Keyboard::ScancodeCount)) || (c >= kMouseBase && c < kMouseBase + 5);
        };
        if (auto it = s.bindings.find(k); it != s.bindings.end() && valid(it->second)) m_bindings[i].primary = it->second;
        if (auto it = s.bindings.find(k + "2"); it != s.bindings.end() && valid(it->second)) m_bindings[i].secondary = it->second;
    }
}

void Input::save(Settings& s) const {
    for (int i = 0; i < kActionCount; ++i) {
        const std::string k = actionKey(static_cast<Action>(i));
        s.bindings[k] = m_bindings[i].primary;
        s.bindings[k + "2"] = m_bindings[i].secondary;
    }
}

void Input::beginCapture(Action a, bool secondary) {
    m_capture = static_cast<int>(a);
    m_captureSecondary = secondary;
}

bool Input::handleEvent(const sf::Event& e) {
    if (m_capture >= 0) {
        int code = -2;
        if (const auto* k = e.getIf<sf::Event::KeyPressed>()) {
            if (k->scancode == Sc::Escape) {
                m_capture = -1;
                return true;
            }
            if (k->scancode == Sc::Backspace) code = -1;  // clear
            else if (k->scancode != Sc::Unknown) code = key(k->scancode);
        } else if (const auto* m = e.getIf<sf::Event::MouseButtonPressed>()) {
            code = mouse(m->button);
        }
        if (code != -2) {
            // A binding belongs to one action only: steal it from any other.
            if (code >= 0)
                for (auto& b : m_bindings) {
                    if (b.primary == code) b.primary = -1;
                    if (b.secondary == code) b.secondary = -1;
                }
            auto& b = m_bindings[static_cast<std::size_t>(m_capture)];
            (m_captureSecondary ? b.secondary : b.primary) = code;
            m_capture = -1;
            return true;
        }
        return false;
    }

    if (const auto* w = e.getIf<sf::Event::MouseWheelScrolled>()) {
        if (w->wheel == sf::Mouse::Wheel::Vertical) m_wheel += w->delta > 0 ? -1 : 1;
    } else if (const auto* k = e.getIf<sf::Event::KeyPressed>()) {
        const int code = key(k->scancode);
        for (int i = 0; i < kWeaponCount; ++i) {
            const auto& b = m_bindings[static_cast<int>(Action::Weapon1) + i];
            if (b.primary == code || b.secondary == code) m_pendingSlot = static_cast<std::uint8_t>(i + 1);
        }
        m_gamepadActive = false;
    } else if (e.is<sf::Event::MouseMoved>()) {
        m_gamepadActive = false;
    } else if (e.is<sf::Event::FocusLost>()) {
        m_focused = false;
    } else if (e.is<sf::Event::FocusGained>()) {
        m_focused = true;
    }
    return false;
}

void Input::clearLatched() {
    m_wheel = 0;
    m_pendingSlot = 0;
    m_pulseNext = m_pulsePrev = false;
}

bool Input::codeDown(int code) const {
    if (code < 0) return false;
    if (code >= kMouseBase) return sf::Mouse::isButtonPressed(static_cast<sf::Mouse::Button>(code - kMouseBase));
    return sf::Keyboard::isKeyPressed(static_cast<Sc>(code));
}

bool Input::down(Action a) const {
    if (!m_focused) return false;
    const auto& b = m_bindings[static_cast<int>(a)];
    return codeDown(b.primary) || codeDown(b.secondary);
}

void Input::pollGamepad() {
    sf::Joystick::update();
    if (m_pad < 0 || !sf::Joystick::isConnected(static_cast<unsigned>(m_pad))) {
        m_pad = -1;
        for (unsigned i = 0; i < sf::Joystick::Count; ++i)
            if (sf::Joystick::isConnected(i) && sf::Joystick::getButtonCount(i) >= 8) {
                m_pad = static_cast<int>(i);
                break;
            }
    }
    m_padPrev = m_padButtons;
    m_padButtons = 0;
    m_padMoveX = m_padMoveY = 0.f;
    m_padFire = false;
    if (m_pad < 0) return;
    const auto id = static_cast<unsigned>(m_pad);
    for (unsigned b = 0; b < std::min(16u, sf::Joystick::getButtonCount(id)); ++b)
        if (sf::Joystick::isButtonPressed(id, b)) m_padButtons |= 1u << b;
    auto axis = [&](sf::Joystick::Axis a) {
        return sf::Joystick::hasAxis(id, a) ? sf::Joystick::getAxisPosition(id, a) / 100.f : 0.f;
    };
    auto dead = [](float v, float dz) { return std::fabs(v) < dz ? 0.f : (v - std::copysign(dz, v)) / (1.f - dz); };
    m_padMoveX = dead(axis(sf::Joystick::Axis::X), 0.22f);
    m_padMoveY = dead(axis(sf::Joystick::Axis::Y), 0.22f);
    const Vec2 rs{axis(sf::Joystick::Axis::U), axis(sf::Joystick::Axis::R)};
    if (length(rs) > 0.3f) m_padAim = rs;
    // Triggers: combined Z axis (right trigger negative) or a separate axis.
    m_padFire = axis(sf::Joystick::Axis::Z) < -0.35f || axis(sf::Joystick::Axis::V) > 0.35f;
    if (m_padButtons != 0 || m_padMoveX != 0.f || m_padFire || length(rs) > 0.3f) m_gamepadActive = true;
}

InputCmd Input::sample(const sf::RenderWindow& window, const sf::View& view, Vec2 fighterPos, float aimAssistAngle) {
    InputCmd cmd;
    pollGamepad();
    const sf::Vector2i pixel = sf::Mouse::getPosition(window);
    if (pixel != m_lastMousePixel) {
        m_lastMousePixel = pixel;
        if (m_focused) m_gamepadActive = false;
    }
    m_mouseWorld = window.mapPixelToCoords(pixel, view);

    if (!m_focused) {
        cmd.aim = m_aim;
        return cmd;
    }

    auto bit = [&](bool on, std::uint16_t b) {
        if (on) cmd.buttons |= b;
    };
    const auto pad = [&](unsigned b) { return (m_padButtons & (1u << b)) != 0; };
    const auto padPressed = [&](unsigned b) { return pad(b) && !(m_padPrev & (1u << b)); };

    float move = 0.f;
    if (down(Action::MoveLeft)) move -= 1.f;
    if (down(Action::MoveRight)) move += 1.f;
    if (m_padMoveX != 0.f) move = m_padMoveX;
    cmd.moveX = static_cast<std::int8_t>(std::clamp(move, -1.f, 1.f) * 100.f);

    bit(down(Action::Jump) || pad(kPadA), Button::Jump);
    bit(down(Action::Down) || m_padMoveY > 0.6f, Button::Down);
    bit(down(Action::Fire) || m_padFire, Button::Fire);
    bit(down(Action::Ability) || pad(kPadY), Button::Ability);
    bit(down(Action::Dash) || pad(kPadB), Button::Dash);
    bit(down(Action::Grenade) || pad(kPadLB), Button::Grenade);
    bit(down(Action::Reload) || pad(kPadX), Button::Reload);
    (void)kPadBack;

    // Weapon cycling: wheel ticks and gamepad RB become one-tick pulses (the
    // simulation acts on the press edge, so every pulse needs a release in between).
    if (padPressed(kPadRB)) ++m_wheel;
    if (down(Action::NextWeapon)) cmd.buttons |= Button::NextWeapon;
    if (down(Action::PrevWeapon)) cmd.buttons |= Button::PrevWeapon;
    if (m_pulseNext || m_pulsePrev) {
        m_pulseNext = m_pulsePrev = false;  // release tick
    } else if (m_wheel > 0) {
        cmd.buttons |= Button::NextWeapon;
        m_pulseNext = true;
        --m_wheel;
    } else if (m_wheel < 0) {
        cmd.buttons |= Button::PrevWeapon;
        m_pulsePrev = true;
        ++m_wheel;
    }
    m_wheel = std::clamp(m_wheel, -3, 3);
    if (m_pendingSlot) {
        cmd.weaponSlot = m_pendingSlot;
        m_pendingSlot = 0;
    }

    if (m_gamepadActive) {
        if (length(m_padAim) > 0.3f) m_aim = angleOf(m_padAim);
        else if (std::fabs(move) > 0.2f) m_aim = move > 0 ? 0.f : kPi;
        if (aimAssistAngle != 0.f) m_aim += aimAssistAngle;
    } else {
        const Vec2 d = m_mouseWorld - fighterPos;
        if (length(d) > 2.f) m_aim = angleOf(d);
    }
    cmd.aim = m_aim;
    return cmd;
}

}  // namespace bzr::client

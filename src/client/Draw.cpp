#include "client/Draw.hpp"

#include <vector>

namespace bzr::client::draw {

using namespace bzr::sim;

sf::Color teamColor(Team t) {
    switch (t) {
        case Team::Red: return kRed;
        case Team::Blue: return kBlue;
        default: return kNeutral;
    }
}

sf::Color weaponColor(WeaponId w) {
    switch (w) {
        case WeaponId::Rifle: return {120, 220, 255};
        case WeaponId::Scatter: return {255, 160, 70};
        case WeaponId::Rail: return {190, 140, 255};
        case WeaponId::Rocket: return {255, 95, 70};
        case WeaponId::Bouncer: return {140, 255, 110};
        default: return sf::Color::White;
    }
}

sf::Color pickupColor(PickupType p) {
    switch (p) {
        case PickupType::Health: return {120, 255, 140};
        case PickupType::Armor: return {90, 170, 255};
        case PickupType::WeaponScatter: return weaponColor(WeaponId::Scatter);
        case PickupType::WeaponRail: return weaponColor(WeaponId::Rail);
        case PickupType::WeaponRocket: return weaponColor(WeaponId::Rocket);
        case PickupType::WeaponBouncer: return weaponColor(WeaponId::Bouncer);
        case PickupType::Overdrive: return {255, 70, 90};
        case PickupType::Haste: return {255, 230, 70};
        case PickupType::Regen: return {90, 255, 170};
        default: return sf::Color::White;
    }
}

sf::Color characterColor(int character) {
    static const sf::Color c[] = {{70, 130, 220}, {200, 80, 140}, {170, 180, 200}, {80, 210, 200},
                                  {200, 40, 40},  {150, 70, 220}, {120, 210, 60}};
    return c[std::clamp(character, 0, 6)];
}

sf::Color withAlpha(sf::Color c, float a) {
    c.a = static_cast<std::uint8_t>(std::clamp(a, 0.f, 1.f) * static_cast<float>(c.a));
    return c;
}

sf::Color mix(sf::Color a, sf::Color b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    auto m = [t](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(x + (y - x) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

void quad(sf::VertexArray& va, Vec2 a, Vec2 b, Vec2 c, Vec2 d, sf::Color col) { quad4(va, a, b, c, d, col, col, col, col); }

void quad4(sf::VertexArray& va, Vec2 a, Vec2 b, Vec2 c, Vec2 d, sf::Color ca, sf::Color cb, sf::Color cc, sf::Color cd) {
    va.append({a, ca});
    va.append({b, cb});
    va.append({c, cc});
    va.append({a, ca});
    va.append({c, cc});
    va.append({d, cd});
}

void rect(sf::VertexArray& va, Vec2 p, Vec2 s, sf::Color col) {
    quad(va, p, {p.x + s.x, p.y}, p + s, {p.x, p.y + s.y}, col);
}

void obox(sf::VertexArray& va, Vec2 c, Vec2 dir, float len, float width, sf::Color col) {
    const Vec2 ax = dir * (len * 0.5f);
    const Vec2 ay = Vec2{-dir.y, dir.x} * (width * 0.5f);
    quad(va, c - ax - ay, c + ax - ay, c + ax + ay, c - ax + ay, col);
}

void line(sf::VertexArray& va, Vec2 a, Vec2 b, float width, sf::Color ca, sf::Color cb) {
    const Vec2 d = normalizeOr(b - a);
    const Vec2 n{-d.y * width * 0.5f, d.x * width * 0.5f};
    quad4(va, a - n, b - n, b + n, a + n, ca, cb, cb, ca);
}

void disc(sf::VertexArray& va, Vec2 c, float r, sf::Color inner, sf::Color outer, int segments) {
    for (int i = 0; i < segments; ++i) {
        const float a0 = kTau * static_cast<float>(i) / static_cast<float>(segments);
        const float a1 = kTau * static_cast<float>(i + 1) / static_cast<float>(segments);
        va.append({c, inner});
        va.append({c + fromAngle(a0) * r, outer});
        va.append({c + fromAngle(a1) * r, outer});
    }
}

void ring(sf::VertexArray& va, Vec2 c, float r, float t, sf::Color col, int segments) {
    arc(va, c, r, t, 0.f, kTau, col, segments);
}

void arc(sf::VertexArray& va, Vec2 c, float r, float t, float a0, float sweep, sf::Color col, int segments) {
    const float ri = std::max(0.f, r - t * 0.5f), ro = r + t * 0.5f;
    for (int i = 0; i < segments; ++i) {
        const float s0 = a0 + sweep * static_cast<float>(i) / static_cast<float>(segments);
        const float s1 = a0 + sweep * static_cast<float>(i + 1) / static_cast<float>(segments);
        const Vec2 d0 = fromAngle(s0), d1 = fromAngle(s1);
        quad(va, c + d0 * ri, c + d0 * ro, c + d1 * ro, c + d1 * ri, col);
    }
}

namespace {
struct Part {
    float x, y, w, h;  // in weapon space: x forward from grip, y down
    sf::Color col;
};

// Weapon silhouettes in a local frame (x along the barrel, y perpendicular).
const std::vector<Part>& parts(WeaponId w) {
    static const std::vector<Part> rifle = {
        {-6, -3, 12, 7, {52, 60, 76}},  {4, -4, 16, 6, {78, 92, 116}}, {18, -2.5f, 12, 3, {40, 46, 58}},
        {6, -3, 10, 1.6f, {120, 220, 255}}, {-2, 3, 5, 6, {40, 46, 58}},
    };
    static const std::vector<Part> scatter = {
        {-6, -3, 10, 8, {80, 56, 40}},  {2, -5, 14, 10, {120, 84, 50}}, {14, -5, 10, 4, {60, 60, 66}},
        {14, 0, 10, 4, {60, 60, 66}},   {4, -5, 8, 2, {255, 160, 70}},  {-1, 4, 5, 5, {60, 44, 30}},
    };
    static const std::vector<Part> rail = {
        {-7, -3, 12, 7, {60, 56, 84}}, {4, -3.5f, 30, 5, {200, 200, 220}}, {8, -5, 4, 9, {150, 110, 255}},
        {16, -5, 4, 9, {150, 110, 255}}, {24, -5, 4, 9, {150, 110, 255}}, {34, -2, 6, 2, {230, 220, 255}},
        {-2, 3, 5, 6, {40, 36, 56}},
    };
    static const std::vector<Part> rocket = {
        {-10, -6, 36, 11, {86, 98, 60}}, {24, -7, 5, 13, {60, 66, 44}}, {-12, -5, 4, 9, {40, 44, 30}},
        {0, -8, 10, 3, {255, 95, 70}},   {2, 4, 5, 6, {50, 54, 36}},
    };
    static const std::vector<Part> bouncer = {
        {-6, -3, 10, 7, {50, 70, 50}}, {2, -6, 11, 12, {80, 120, 70}}, {12, -3, 12, 6, {60, 80, 60}},
        {4, -6, 6, 2, {140, 255, 110}}, {0, 4, 5, 5, {40, 56, 40}},
    };
    switch (w) {
        case WeaponId::Scatter: return scatter;
        case WeaponId::Rail: return rail;
        case WeaponId::Rocket: return rocket;
        case WeaponId::Bouncer: return bouncer;
        default: return rifle;
    }
}

float barrelEnd(WeaponId w) {
    switch (w) {
        case WeaponId::Scatter: return 24.f;
        case WeaponId::Rail: return 40.f;
        case WeaponId::Rocket: return 29.f;
        case WeaponId::Bouncer: return 24.f;
        default: return 30.f;
    }
}
}  // namespace

void weapon(sf::VertexArray& va, WeaponId w, Vec2 origin, float aim, bool flip, float scale, float recoil, float alpha) {
    const Vec2 fx = fromAngle(aim);
    const Vec2 fy = Vec2{-fx.y, fx.x} * (flip ? -1.f : 1.f);
    const float back = recoil * 6.f;
    for (const auto& p : parts(w)) {
        const float x0 = (p.x - back) * scale, x1 = (p.x + p.w - back) * scale;
        const float y0 = p.y * scale, y1 = (p.y + p.h) * scale;
        const sf::Color c = withAlpha(p.col, alpha);
        // Top edge slightly lighter for a hint of volume.
        const sf::Color top = withAlpha(mix(p.col, sf::Color::White, 0.18f), alpha);
        quad4(va, origin + fx * x0 + fy * y0, origin + fx * x1 + fy * y0, origin + fx * x1 + fy * y1,
              origin + fx * x0 + fy * y1, top, top, c, c);
    }
}

Vec2 muzzle(WeaponId w, Vec2 origin, float aim, float scale) { return origin + fromAngle(aim) * (barrelEnd(w) * scale); }

}  // namespace bzr::client::draw

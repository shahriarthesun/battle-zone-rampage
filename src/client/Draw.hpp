#pragma once
// Small immediate-mode drawing helpers that append into caller-owned vertex
// arrays (so a whole layer is one draw call), plus the shared colour palette.

#include "core/MathUtil.hpp"
#include "sim/Common.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>

namespace bzr::client::draw {

// Palette
inline const sf::Color kRed{255, 84, 84};
inline const sf::Color kBlue{80, 160, 255};
inline const sf::Color kNeutral{235, 235, 245};
inline const sf::Color kAccent{255, 196, 64};
inline const sf::Color kCyan{90, 230, 255};
inline const sf::Color kGood{110, 235, 120};
inline const sf::Color kBad{255, 90, 90};
inline const sf::Color kPanel{14, 20, 32, 200};
inline const sf::Color kPanelEdge{255, 255, 255, 40};

sf::Color teamColor(sim::Team t);
sf::Color weaponColor(sim::WeaponId w);
sf::Color pickupColor(sim::PickupType p);
sf::Color characterColor(int character);
sf::Color withAlpha(sf::Color c, float alpha01);
sf::Color mix(sf::Color a, sf::Color b, float t);

void quad(sf::VertexArray& va, Vec2 a, Vec2 b, Vec2 c, Vec2 d, sf::Color col);
void quad4(sf::VertexArray& va, Vec2 a, Vec2 b, Vec2 c, Vec2 d, sf::Color ca, sf::Color cb, sf::Color cc, sf::Color cd);
void rect(sf::VertexArray& va, Vec2 pos, Vec2 size, sf::Color col);
// Oriented box centred at `center`, length along `dir`.
void obox(sf::VertexArray& va, Vec2 center, Vec2 dir, float length, float width, sf::Color col);
void line(sf::VertexArray& va, Vec2 a, Vec2 b, float width, sf::Color ca, sf::Color cb);
// Filled disc with a radial gradient.
void disc(sf::VertexArray& va, Vec2 c, float r, sf::Color inner, sf::Color outer, int segments = 20);
void ring(sf::VertexArray& va, Vec2 c, float r, float thickness, sf::Color col, int segments = 32);
// Partial ring from angle a0 spanning `sweep` radians.
void arc(sf::VertexArray& va, Vec2 c, float r, float thickness, float a0, float sweep, sf::Color col, int segments = 24);

// Procedural weapon model. `origin` = grip point, `aim` radians, `flip` mirrors
// vertically (aiming left), `recoil` pulls it back (0..1).
void weapon(sf::VertexArray& va, sim::WeaponId w, Vec2 origin, float aim, bool flip, float scale = 1.f,
            float recoil = 0.f, float alpha = 1.f);
// Muzzle point of the same model.
Vec2 muzzle(sim::WeaponId w, Vec2 origin, float aim, float scale = 1.f);

}  // namespace bzr::client::draw

#include "client/MapRenderer.hpp"

#include "client/Assets.hpp"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/View.hpp>

#include <memory>

namespace bzr::client {

using namespace bzr::sim;

namespace {
constexpr int kChunk = 16;

sf::FloatRect viewRect(const sf::View& v, float margin = 0.f) {
    // The view may be slightly rotated by screen shake: use the bounding circle.
    const Vec2 s = v.getSize();
    const float r = std::sqrt(s.x * s.x + s.y * s.y) * 0.5f;
    const float hx = std::min(r, s.x * 0.5f + 60.f) + margin, hy = std::min(r, s.y * 0.5f + 60.f) + margin;
    return {{v.getCenter().x - hx, v.getCenter().y - hy}, {hx * 2.f, hy * 2.f}};
}

void quad(sf::VertexArray& va, Vec2 a, Vec2 b, Vec2 c, Vec2 d, sf::Color col) {
    va.append({a, col});
    va.append({b, col});
    va.append({c, col});
    va.append({a, col});
    va.append({c, col});
    va.append({d, col});
}
}  // namespace

void MapRenderer::build(const TileMap& map, const std::string& tilesetPath, const std::string& backgroundPath) {
    m_map = &map;
    m_worldSize = map.worldSize();
    m_tileset = &assets().texture(tilesetPath);
    m_background = &assets().texture(backgroundPath);
    const_cast<sf::Texture*>(m_background)->setRepeated(true);
    const_cast<sf::Texture*>(m_background)->setSmooth(false);
    {
        // Match the sky gradient to the top row of the backdrop so there is no seam.
        const sf::Image img = m_background->copyToImage();
        unsigned r = 0, g = 0, b = 0, n = 0;
        for (unsigned x = 0; x < img.getSize().x; x += 4) {
            const sf::Color c = img.getPixel({x, 0});
            if (c.a < 128) continue;
            r += c.r;
            g += c.g;
            b += c.b;
            ++n;
        }
        if (n > 0) {
            m_skyArt = sf::Color(static_cast<std::uint8_t>(r / n), static_cast<std::uint8_t>(g / n), static_cast<std::uint8_t>(b / n));
            m_skyTop = sf::Color(static_cast<std::uint8_t>(m_skyArt.r * 0.55f), static_cast<std::uint8_t>(m_skyArt.g * 0.6f),
                                 static_cast<std::uint8_t>(m_skyArt.b * 0.8f));
        }
    }

    const int ts = map.tileSize();
    const int cw = (map.width() + kChunk - 1) / kChunk;
    const int ch = (map.height() + kChunk - 1) / kChunk;
    m_chunks.clear();
    m_chunks.resize(static_cast<std::size_t>(cw * ch));
    for (int cy = 0; cy < ch; ++cy)
        for (int cx = 0; cx < cw; ++cx) {
            auto& c = m_chunks[static_cast<std::size_t>(cy * cw + cx)];
            c.bounds = {{static_cast<float>(cx * kChunk * ts), static_cast<float>(cy * kChunk * ts)},
                        {static_cast<float>(kChunk * ts), static_cast<float>(kChunk * ts)}};
        }

    for (const auto& layer : map.layers()) {
        if (!layer.visible) continue;
        const auto alpha = static_cast<std::uint8_t>(std::clamp(layer.opacity, 0.f, 1.f) * 255.f);
        for (int y = 0; y < map.height(); ++y)
            for (int x = 0; x < map.width(); ++x) {
                const std::uint32_t raw = layer.gids[static_cast<std::size_t>(y * map.width() + x)];
                const std::uint32_t gid = raw & kGidMask;
                if (gid == 0) continue;
                const Tileset* tset = map.tilesetFor(gid);
                if (!tset || tset->columns <= 0) continue;
                const int local = static_cast<int>(gid - tset->firstGid);
                const float u0 = static_cast<float>((local % tset->columns) * tset->tileWidth);
                const float v0 = static_cast<float>((local / tset->columns) * tset->tileHeight);
                const float u1 = u0 + static_cast<float>(tset->tileWidth), v1 = v0 + static_cast<float>(tset->tileHeight);
                // Texture coordinates for the four corners (TL, TR, BR, BL), then apply Tiled flips.
                Vec2 uv[4] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
                if (raw & kGidFlipD) std::swap(uv[1], uv[3]);
                if (raw & kGidFlipH) {
                    std::swap(uv[0], uv[1]);
                    std::swap(uv[3], uv[2]);
                }
                if (raw & kGidFlipV) {
                    std::swap(uv[0], uv[3]);
                    std::swap(uv[1], uv[2]);
                }
                const float px = static_cast<float>(x * ts), py = static_cast<float>(y * ts);
                // Tiles taller than the grid are anchored bottom-left, as in Tiled.
                const float h = static_cast<float>(tset->tileHeight), w = static_cast<float>(tset->tileWidth);
                const Vec2 p[4] = {{px, py + ts - h}, {px + w, py + ts - h}, {px + w, py + ts}, {px, py + ts}};
                auto& chunk = m_chunks[static_cast<std::size_t>((y / kChunk) * cw + (x / kChunk))];
                const sf::Color col(255, 255, 255, alpha);
                const int order[6] = {0, 1, 2, 0, 2, 3};
                for (int i : order) chunk.va.append({p[i], col, uv[i]});
            }
    }

    // Minimap: solid tiles light, empty transparent.
    sf::Image img({static_cast<unsigned>(map.width()), static_cast<unsigned>(map.height())}, sf::Color::Transparent);
    for (int y = 0; y < map.height(); ++y)
        for (int x = 0; x < map.width(); ++x)
            if (map.isSolid(x, y)) {
                const bool edge = !map.isSolid(x, y - 1);
                img.setPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)},
                             edge ? sf::Color(200, 215, 230, 235) : sf::Color(110, 125, 145, 210));
            }
    m_minimap = std::make_unique<sf::Texture>(img);
}

void MapRenderer::drawBackground(sf::RenderTarget& target, const sf::View& worldView) const {
    const Vec2 vs = worldView.getSize();
    const Vec2 cam = worldView.getCenter();
    sf::View screen(sf::FloatRect({0.f, 0.f}, vs));
    target.setView(screen);

    // Sky gradient: deep at the top, reaching the backdrop's own sky colour where the art begins.
    const float nyCam = m_worldSize.y > 0.f ? cam.y / m_worldSize.y : 0.5f;
    const float artTop = std::max(1.f, vs.y - vs.y * 0.95f + (0.5f - nyCam) * 90.f + vs.y * 0.08f);
    sf::VertexArray sky(sf::PrimitiveType::Triangles);
    quad(sky, {0.f, 0.f}, {vs.x, 0.f}, {vs.x, artTop + 2.f}, {0.f, artTop + 2.f}, m_skyArt);
    sky[0].color = sky[1].color = sky[3].color = m_skyTop;
    target.draw(sky);

    if (m_background) {
        const Vec2 ts(m_background->getSize());
        const float ny = m_worldSize.y > 0.f ? cam.y / m_worldSize.y : 0.5f;  // 0 top .. 1 bottom
        // Two layers of the same art: far (bright, slow) and near (darker, faster).
        struct Layer { float height, parallax, yOffset; sf::Color tint; };
        const Layer layers[] = {
            {vs.y * 0.95f, 0.08f, (0.5f - ny) * 90.f + vs.y * 0.08f, sf::Color(255, 255, 255)},
            {vs.y * 0.55f, 0.22f, (0.5f - ny) * 160.f + vs.y * 0.22f, sf::Color(120, 150, 170, 210)},
        };
        for (const auto& l : layers) {
            const float scale = l.height / ts.y;
            const float top = vs.y - l.height + l.yOffset;
            const float u0 = std::fmod(cam.x * l.parallax / scale, ts.x);
            const float u1 = u0 + vs.x / scale;
            sf::VertexArray va(sf::PrimitiveType::Triangles, 6);
            const Vec2 p[4] = {{0.f, top}, {vs.x, top}, {vs.x, top + l.height}, {0.f, top + l.height}};
            const Vec2 uv[4] = {{u0, 0.f}, {u1, 0.f}, {u1, ts.y}, {u0, ts.y}};
            const int order[6] = {0, 1, 2, 0, 2, 3};
            for (int i = 0; i < 6; ++i) va[i] = {p[order[i]], l.tint, uv[order[i]]};
            target.draw(va, sf::RenderStates(m_background));
            // Fill below the art with its bottom colour so tall views never show sky underneath.
            if (top + l.height < vs.y) {
                sf::RectangleShape fill({vs.x, vs.y - (top + l.height) + 2.f});
                fill.setPosition({0.f, top + l.height - 1.f});
                fill.setFillColor(sf::Color(static_cast<std::uint8_t>(30 * l.tint.r / 255), static_cast<std::uint8_t>(95 * l.tint.g / 255),
                                            static_cast<std::uint8_t>(70 * l.tint.b / 255), l.tint.a));
                target.draw(fill);
            }
        }
    }
    // Atmospheric haze that darkens toward the bottom (helps foreground contrast).
    sf::VertexArray haze(sf::PrimitiveType::Triangles);
    quad(haze, {0.f, vs.y * 0.4f}, {vs.x, vs.y * 0.4f}, {vs.x, vs.y}, {0.f, vs.y}, sf::Color(10, 20, 35, 0));
    haze[2].color = haze[4].color = haze[5].color = sf::Color(10, 20, 35, 120);
    target.draw(haze);
    target.setView(worldView);
}

void MapRenderer::drawTiles(sf::RenderTarget& target, const sf::View& view) const {
    const sf::FloatRect r = viewRect(view);
    const sf::RenderStates states(m_tileset);
    for (const auto& c : m_chunks)
        if (c.va.getVertexCount() && c.bounds.findIntersection(r)) target.draw(c.va, states);
}

void MapRenderer::drawFeatures(sf::RenderTarget& target, const sf::View& view, float time) const {
    if (!m_map) return;
    const sf::FloatRect r = viewRect(view, 100.f);
    sf::VertexArray va(sf::PrimitiveType::Triangles);
    sf::VertexArray glow(sf::PrimitiveType::Triangles);

    for (const auto& pad : m_map->jumpPads()) {
        if (!pad.area.findIntersection(r)) continue;
        const Vec2 p = pad.area.position, s = pad.area.size;
        const float bottom = p.y + s.y;
        // Base plate
        quad(va, {p.x - 2.f, bottom - 8.f}, {p.x + s.x + 2.f, bottom - 8.f}, {p.x + s.x + 2.f, bottom}, {p.x - 2.f, bottom},
             sf::Color(40, 46, 58));
        quad(va, {p.x, bottom - 10.f}, {p.x + s.x, bottom - 10.f}, {p.x + s.x, bottom - 7.f}, {p.x, bottom - 7.f},
             sf::Color(90, 230, 255));
        // Rising chevrons
        for (int i = 0; i < 3; ++i) {
            const float t = std::fmod(time * 1.4f + static_cast<float>(i) / 3.f, 1.f);
            const float y = bottom - 12.f - t * 70.f;
            const auto a = static_cast<std::uint8_t>((1.f - t) * 170.f);
            const sf::Color c(80, 220, 255, a);
            const float cx = p.x + s.x * 0.5f, hw = s.x * 0.35f;
            quad(glow, {cx - hw, y + 8.f}, {cx, y}, {cx, y + 5.f}, {cx - hw, y + 13.f}, c);
            quad(glow, {cx, y}, {cx + hw, y + 8.f}, {cx + hw, y + 13.f}, {cx, y + 5.f}, c);
        }
        // Column of light
        quad(glow, {p.x, bottom - 90.f}, {p.x + s.x, bottom - 90.f}, {p.x + s.x, bottom - 9.f}, {p.x, bottom - 9.f},
             sf::Color(60, 200, 255, 0));
        auto n = glow.getVertexCount();
        glow[n - 4].color = glow[n - 2].color = glow[n - 1].color = sf::Color(60, 200, 255, 55);
    }

    for (const auto& hz : m_map->hazards()) {
        if (!hz.area.findIntersection(r)) continue;
        const Vec2 p = hz.area.position, s = hz.area.size;
        // Liquid body
        quad(va, p, {p.x + s.x, p.y}, {p.x + s.x, p.y + s.y}, {p.x, p.y + s.y}, sf::Color(60, 170, 40, 200));
        // Wavy bright surface, built from thin segments.
        const int segs = std::max(4, static_cast<int>(s.x / 16.f));
        for (int i = 0; i < segs; ++i) {
            const float x0 = p.x + s.x * static_cast<float>(i) / static_cast<float>(segs);
            const float x1 = p.x + s.x * static_cast<float>(i + 1) / static_cast<float>(segs);
            const float w0 = std::sin(x0 * 0.045f + time * 3.f) * 3.f, w1 = std::sin(x1 * 0.045f + time * 3.f) * 3.f;
            quad(glow, {x0, p.y + w0 - 3.f}, {x1, p.y + w1 - 3.f}, {x1, p.y + w1 + 4.f}, {x0, p.y + w0 + 4.f},
                 sf::Color(170, 255, 90, 150));
            quad(glow, {x0, p.y + w0 - 40.f}, {x1, p.y + w1 - 40.f}, {x1, p.y + w1}, {x0, p.y + w0}, sf::Color(120, 255, 60, 0));
            auto n = glow.getVertexCount();
            glow[n - 4].color = glow[n - 2].color = glow[n - 1].color = sf::Color(120, 255, 60, 45);
            glow[n - 6].color = sf::Color(120, 255, 60, 0);
        }
    }

    target.draw(va);
    sf::RenderStates add;
    add.blendMode = sf::BlendAdd;
    target.draw(glow, add);
}

}  // namespace bzr::client

#pragma once
// BZR interface style: a programmatic TGUI theme (dark glass panels, amber
// accent) plus small widget factories so every screen looks consistent and
// every button gets hover/click sounds.

#include <TGUI/Backend/SFML-Graphics.hpp>
#include <TGUI/TGUI.hpp>

#include <functional>
#include <string>
#include <vector>

namespace bzr::ui {

namespace color {
inline const tgui::Color Text{235, 238, 245};
inline const tgui::Color Muted{160, 170, 190};
inline const tgui::Color Accent{255, 196, 64};
inline const tgui::Color Cyan{90, 230, 255};
inline const tgui::Color Good{110, 235, 120};
inline const tgui::Color Bad{255, 100, 90};
inline const tgui::Color Panel{12, 18, 30, 228};
inline const tgui::Color PanelLight{24, 33, 52, 235};
}  // namespace color

enum class ButtonKind { Normal, Primary, Danger, Ghost };

// Installs the BZR theme as TGUI's default (call once after creating the Gui).
void installTheme();

tgui::Button::Ptr button(const tgui::String& text, ButtonKind kind = ButtonKind::Normal, unsigned textSize = 18);
tgui::Label::Ptr label(const tgui::String& text, unsigned size = 16, tgui::Color color = color::Text);
tgui::Label::Ptr title(const tgui::String& text, unsigned size = 34);
tgui::Panel::Ptr panel(tgui::Color bg = color::Panel, float radius = 8.f);
tgui::ComboBox::Ptr combo(const std::vector<tgui::String>& items, std::size_t selected);
tgui::Slider::Ptr slider(float min, float max, float value, float step = 1.f);
tgui::CheckBox::Ptr check(const tgui::String& text, bool checked);
tgui::EditBox::Ptr edit(const tgui::String& text, unsigned maxChars);
// Thin accent line used under section titles.
tgui::Panel::Ptr accentBar(tgui::Color c = color::Accent);

// Lays widgets out top-to-bottom inside a container (simple form helper).
class Column {
public:
    Column(tgui::Container::Ptr parent, float x, float y, float width) : m_parent(std::move(parent)), m_x(x), m_y(y), m_w(width) {}
    template <class W>
    std::shared_ptr<W> add(std::shared_ptr<W> w, float height, float gapAfter = 10.f) {
        w->setPosition({m_x, m_y});
        w->setSize({m_w, height});
        m_parent->add(w);
        m_y += height + gapAfter;
        return w;
    }
    // A caption on the left and a control on the right.
    template <class W>
    std::shared_ptr<W> row(const tgui::String& caption, std::shared_ptr<W> w, float height = 34.f, float captionWidth = 0.42f) {
        auto l = label(caption, 16, color::Muted);
        l->setPosition({m_x, m_y + (height - 22.f) * 0.5f});
        l->setSize({m_w * captionWidth - 8.f, 24.f});
        m_parent->add(l);
        w->setPosition({m_x + m_w * captionWidth, m_y});
        w->setSize({m_w * (1.f - captionWidth), height});
        m_parent->add(w);
        m_y += height + 10.f;
        return w;
    }
    void skip(float dy) { m_y += dy; }
    [[nodiscard]] float y() const { return m_y; }
    [[nodiscard]] float x() const { return m_x; }
    [[nodiscard]] float width() const { return m_w; }

private:
    tgui::Container::Ptr m_parent;
    float m_x, m_y, m_w;
};

}  // namespace bzr::ui

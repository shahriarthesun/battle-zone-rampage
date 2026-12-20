#include "ui/Style.hpp"

#include "client/Audio.hpp"

namespace bzr::ui {

using client::audio;
using client::Sfx;

namespace {
template <class R>
R rendererFor(tgui::Theme& theme, const char* id) {
    R r;
    r.setData(theme.getRenderer(id));
    return r;
}
}  // namespace

void installTheme() {
    auto theme = tgui::Theme::create();  // starts from TGUI's built-in renderers

    tgui::ScrollbarRenderer sb = rendererFor<tgui::ScrollbarRenderer>(*theme, "Scrollbar");
    sb.setTrackColor({255, 255, 255, 12});
    sb.setTrackColorHover({255, 255, 255, 20});
    sb.setThumbColor({255, 255, 255, 60});
    sb.setThumbColorHover(color::Accent);
    sb.setArrowBackgroundColor({255, 255, 255, 10});
    sb.setArrowBackgroundColorHover({255, 255, 255, 30});
    sb.setArrowColor(color::Muted);
    sb.setArrowColorHover(color::Text);

    tgui::ButtonRenderer b = rendererFor<tgui::ButtonRenderer>(*theme, "Button");
    b.setBackgroundColor({28, 38, 58, 235});
    b.setBackgroundColorHover({44, 60, 92, 245});
    b.setBackgroundColorDown({18, 26, 40, 255});
    b.setBackgroundColorDisabled({28, 32, 40, 160});
    b.setBackgroundColorFocused({34, 46, 70, 240});
    b.setBorderColor({255, 255, 255, 30});
    b.setBorderColorHover(color::Accent);
    b.setBorderColorDown(color::Accent);
    b.setBorderColorFocused({255, 196, 64, 140});
    b.setBorderColorDisabled({255, 255, 255, 12});
    b.setTextColor(color::Text);
    b.setTextColorHover({255, 255, 255});
    b.setTextColorDown(color::Accent);
    b.setTextColorDisabled({120, 125, 140});
    b.setBorders({2});
    b.setRoundedBorderRadius(6);

    tgui::LabelRenderer l = rendererFor<tgui::LabelRenderer>(*theme, "Label");
    l.setTextColor(color::Text);
    l.setBackgroundColor(tgui::Color::Transparent);
    l.setBorders({0});
    l.setScrollbar(sb.getData());

    tgui::PanelRenderer p = rendererFor<tgui::PanelRenderer>(*theme, "Panel");
    p.setBackgroundColor(color::Panel);
    p.setBorderColor({255, 255, 255, 28});
    p.setBorders({1});

    tgui::EditBoxRenderer e = rendererFor<tgui::EditBoxRenderer>(*theme, "EditBox");
    e.setBackgroundColor({10, 14, 24, 240});
    e.setBackgroundColorHover({16, 22, 36, 245});
    e.setBackgroundColorFocused({16, 22, 36, 255});
    e.setBorderColor({255, 255, 255, 40});
    e.setBorderColorHover({255, 255, 255, 80});
    e.setBorderColorFocused(color::Accent);
    e.setTextColor(color::Text);
    e.setTextColorFocused({255, 255, 255});
    e.setDefaultTextColor({120, 130, 150});
    e.setCaretColor(color::Accent);
    e.setSelectedTextBackgroundColor({255, 196, 64, 120});
    e.setSelectedTextColor({255, 255, 255});
    e.setBorders({2});
    e.setPadding({8, 2, 8, 2});

    tgui::ListBoxRenderer lb = rendererFor<tgui::ListBoxRenderer>(*theme, "ListBox");
    lb.setBackgroundColor({14, 20, 32, 250});
    lb.setBackgroundColorHover({30, 42, 64, 250});
    lb.setSelectedBackgroundColor({255, 196, 64, 200});
    lb.setSelectedBackgroundColorHover({255, 210, 100, 220});
    lb.setTextColor(color::Text);
    lb.setTextColorHover({255, 255, 255});
    lb.setSelectedTextColor({20, 20, 28});
    lb.setSelectedTextColorHover({20, 20, 28});
    lb.setBorderColor(color::Accent);
    lb.setBorders({1});
    lb.setScrollbar(sb.getData());

    tgui::ComboBoxRenderer c = rendererFor<tgui::ComboBoxRenderer>(*theme, "ComboBox");
    c.setBackgroundColor({10, 14, 24, 240});
    c.setBackgroundColorDisabled({20, 22, 28, 160});
    c.setTextColor(color::Text);
    c.setTextColorDisabled({120, 125, 140});
    c.setDefaultTextColor(color::Muted);
    c.setArrowBackgroundColor({28, 38, 58, 240});
    c.setArrowBackgroundColorHover({44, 60, 92, 250});
    c.setArrowColor(color::Muted);
    c.setArrowColorHover(color::Accent);
    c.setBorderColor({255, 255, 255, 40});
    c.setBorders({2});
    c.setPadding({6, 2, 6, 2});
    c.setListBox(lb.getData());

    tgui::SliderRenderer s = rendererFor<tgui::SliderRenderer>(*theme, "Slider");
    s.setTrackColor({255, 255, 255, 35});
    s.setTrackColorHover({255, 255, 255, 55});
    s.setThumbColor(color::Accent);
    s.setThumbColorHover({255, 220, 120});
    s.setBorderColor({0, 0, 0, 0});
    s.setBorderColorHover({0, 0, 0, 0});
    s.setBorders({0});

    tgui::CheckBoxRenderer cb = rendererFor<tgui::CheckBoxRenderer>(*theme, "CheckBox");
    cb.setBackgroundColor({10, 14, 24, 240});
    cb.setBackgroundColorHover({20, 28, 44, 245});
    cb.setBackgroundColorChecked({10, 14, 24, 240});
    cb.setBackgroundColorCheckedHover({20, 28, 44, 245});
    cb.setBorderColor({255, 255, 255, 60});
    cb.setBorderColorHover(color::Accent);
    cb.setBorderColorChecked(color::Accent);
    cb.setBorderColorCheckedHover({255, 220, 120});
    cb.setCheckColor(color::Accent);
    cb.setCheckColorHover({255, 220, 120});
    cb.setTextColor(color::Text);
    cb.setTextColorHover({255, 255, 255});
    cb.setTextColorChecked(color::Text);
    cb.setTextColorCheckedHover({255, 255, 255});
    cb.setBorders({2});

    tgui::ListViewRenderer lv = rendererFor<tgui::ListViewRenderer>(*theme, "ListView");
    lv.setBackgroundColor({10, 14, 24, 200});
    lv.setBackgroundColorHover({30, 42, 64, 220});
    lv.setSelectedBackgroundColor({255, 196, 64, 60});
    lv.setSelectedBackgroundColorHover({255, 196, 64, 80});
    lv.setTextColor(color::Text);
    lv.setTextColorHover({255, 255, 255});
    lv.setSelectedTextColor({255, 255, 255});
    lv.setHeaderBackgroundColor({28, 38, 58, 250});
    lv.setHeaderTextColor(color::Accent);
    lv.setBorderColor({255, 255, 255, 30});
    lv.setSeparatorColor({255, 255, 255, 25});
    lv.setGridLinesColor({255, 255, 255, 12});
    lv.setBorders({1});
    lv.setScrollbar(sb.getData());

    tgui::TabsRenderer t = rendererFor<tgui::TabsRenderer>(*theme, "Tabs");
    t.setBackgroundColor({20, 28, 44, 230});
    t.setBackgroundColorHover({36, 50, 78, 240});
    t.setSelectedBackgroundColor({255, 196, 64, 230});
    t.setSelectedBackgroundColorHover({255, 210, 100, 240});
    t.setTextColor(color::Text);
    t.setTextColorHover({255, 255, 255});
    t.setSelectedTextColor({20, 20, 28});
    t.setSelectedTextColorHover({20, 20, 28});
    t.setBorderColor({255, 255, 255, 30});
    t.setBorders({1});

    tgui::ProgressBarRenderer pb = rendererFor<tgui::ProgressBarRenderer>(*theme, "ProgressBar");
    pb.setBackgroundColor({255, 255, 255, 25});
    pb.setFillColor(color::Accent);
    pb.setTextColor(color::Text);
    pb.setTextColorFilled({20, 20, 28});
    pb.setBorderColor({0, 0, 0, 0});
    pb.setBorders({0});

    tgui::ScrollablePanelRenderer sp = rendererFor<tgui::ScrollablePanelRenderer>(*theme, "ScrollablePanel");
    sp.setBackgroundColor({0, 0, 0, 0});
    sp.setBorders({0});
    sp.setScrollbar(sb.getData());

    tgui::Theme::setDefault(theme);
}

tgui::Button::Ptr button(const tgui::String& text, ButtonKind kind, unsigned textSize) {
    auto b = tgui::Button::create(text);
    b->setTextSize(textSize);
    auto r = b->getRenderer();
    switch (kind) {
        case ButtonKind::Primary:
            r->setBackgroundColor({255, 190, 50, 240});
            r->setBackgroundColorHover({255, 214, 110, 250});
            r->setBackgroundColorDown({220, 160, 40, 255});
            r->setBackgroundColorFocused({255, 200, 80, 245});
            r->setTextColor({24, 20, 16});
            r->setTextColorHover({10, 8, 6});
            r->setTextColorDown({10, 8, 6});
            r->setTextColorFocused({24, 20, 16});
            r->setBorderColor({255, 230, 160, 120});
            r->setBorderColorHover({255, 255, 255, 200});
            r->setBorderColorFocused({255, 255, 255, 160});
            r->setTextStyle(tgui::TextStyle::Bold);
            break;
        case ButtonKind::Danger:
            r->setBackgroundColor({90, 28, 34, 235});
            r->setBackgroundColorHover({140, 40, 46, 245});
            r->setBorderColorHover(color::Bad);
            r->setBorderColorDown(color::Bad);
            break;
        case ButtonKind::Ghost:
            r->setBackgroundColor({0, 0, 0, 0});
            r->setBackgroundColorHover({255, 255, 255, 18});
            r->setBackgroundColorFocused({255, 255, 255, 10});
            r->setBorderColor({0, 0, 0, 0});
            r->setTextColor(color::Muted);
            break;
        default: break;
    }
    b->onMouseEnter([] { audio().play(Sfx::UiHover, 0.5f, 0.03f); });
    b->onPress([] { audio().play(Sfx::UiClick, 0.8f, 0.02f); });
    return b;
}

tgui::Label::Ptr label(const tgui::String& text, unsigned size, tgui::Color c) {
    auto l = tgui::Label::create(text);
    l->setTextSize(size);
    l->getRenderer()->setTextColor(c);
    l->getScrollbar()->setPolicy(tgui::Scrollbar::Policy::Never);
    return l;
}

tgui::Label::Ptr title(const tgui::String& text, unsigned size) {
    auto l = label(text, size, color::Text);
    l->getRenderer()->setTextStyle(tgui::TextStyle::Bold);
    l->getRenderer()->setTextOutlineThickness(2.f);
    l->getRenderer()->setTextOutlineColor({0, 0, 0, 160});
    return l;
}

tgui::Panel::Ptr panel(tgui::Color bg, float radius) {
    auto p = tgui::Panel::create();
    p->getRenderer()->setBackgroundColor(bg);
    p->getRenderer()->setRoundedBorderRadius(radius);
    return p;
}

tgui::Panel::Ptr accentBar(tgui::Color c) {
    auto p = tgui::Panel::create();
    p->getRenderer()->setBackgroundColor(c);
    p->getRenderer()->setBorders({0});
    return p;
}

tgui::ComboBox::Ptr combo(const std::vector<tgui::String>& items, std::size_t selected) {
    auto c = tgui::ComboBox::create();
    for (const auto& i : items) c->addItem(i);
    c->setSelectedItemByIndex(std::min(selected, items.empty() ? 0 : items.size() - 1));
    c->setItemsToDisplay(std::min<std::size_t>(items.size(), 8));
    c->setTextSize(16);
    c->onItemSelect([] { audio().play(Sfx::UiClick, 0.6f, 0.02f); });
    return c;
}

tgui::Slider::Ptr slider(float min, float max, float value, float step) {
    auto s = tgui::Slider::create(min, max);
    s->setStep(step);
    s->setValue(value);
    return s;
}

tgui::CheckBox::Ptr check(const tgui::String& text, bool checked) {
    auto c = tgui::CheckBox::create(text);
    c->setChecked(checked);
    c->setTextSize(16);
    c->onChange([] { audio().play(Sfx::UiClick, 0.6f, 0.02f); });
    return c;
}

tgui::EditBox::Ptr edit(const tgui::String& text, unsigned maxChars) {
    auto e = tgui::EditBox::create();
    e->setText(text);
    e->setMaximumCharacters(maxChars);
    e->setTextSize(16);
    return e;
}

}  // namespace bzr::ui

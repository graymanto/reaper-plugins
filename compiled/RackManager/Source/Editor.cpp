#include "Editor.h"
using namespace juce;
using rack::Tick;
using theme::utf8;

namespace {
constexpr Tick beat = rack::ticksPerQuarter;
struct GridChoice { const char* name; Tick ticks; };
constexpr GridChoice grids[] { { "1 bar", 0 }, { "1/2", beat * 2 }, { "1/4", beat }, { "1/8", beat / 2 }, { "1/8 triplet", beat / 3 },
                               { "1/16", beat / 4 }, { "1/16 triplet", beat / 6 }, { "1/32", beat / 8 } };
constexpr int bars[] { 1, 2, 4, 8, 16, 32 };
Tick barOf(const rack::Sequence& s) { return jmax(Tick(1), rack::barsToTicks(1, s.numerator, s.denominator)); }
Tick beatOf(const rack::Sequence& s) { return jmax(Tick(1), beat * 4 / s.denominator); }
}

// ---- LaneView ----

LaneView::LaneView(RackProcessor& p) : processor(p) {
    setWantsKeyboardFocus(true);
    fit();
}

Tick LaneView::total() const noexcept {
    const auto& s = processor.sequence();
    if (processor.timelineOpen()) return song.bars.size() > 1 ? song.bars.back().start : barOf(s) * 16;
    Tick longest = s.length;
    for (const auto& lane : s.lanes) longest = jmax(longest, s.lengthOf(lane));
    return jmax(Tick(1), longest);
}
Tick LaneView::laneLength(int lane) const {
    const auto& s = processor.sequence();
    return s.lengthOf(s.lanes[size_t(lane)]);
}
float LaneView::xOf(double tick) const {
    const auto r = gridArea().toFloat();
    return r.getX() + float((tick - viewStart) / viewSpan) * r.getWidth();
}
double LaneView::tickAt(float x) const {
    const auto r = gridArea().toFloat();
    return viewStart + double((x - r.getX()) / jmax(1.f, r.getWidth())) * viewSpan;
}
Rectangle<int> LaneView::laneBounds(int lane) const { return { 0, rulerHeight + lane * laneHeight - scrollY, getWidth(), laneHeight }; }
Rectangle<int> LaneView::partBounds(int lane, Part part) const {
    const auto r = laneBounds(lane);
    const int y = r.getCentreY() - 12;
    switch (part) {
        case Part::grip: return { 4, r.getY(), 22, laneHeight };
        case Part::name: return { 26, r.getY(), 134, laneHeight };
        case Part::mute: return { headerWidth - 90, y, 25, 24 };
        case Part::solo: return { headerWidth - 61, y, 25, 24 };
        case Part::menu: return { headerWidth - 32, y, 24, 24 };
        default: return {};
    }
}
Rectangle<int> LaneView::emptyButton() const { return gridArea().withX(0).withWidth(getWidth()).withSizeKeepingCentre(150, 36).translated(0, 14); }
int LaneView::laneAt(int y) const {
    if (y < rulerHeight || y >= getHeight()) return -1;
    const int lane = (y - rulerHeight + scrollY) / laneHeight;
    return isPositiveAndBelow(lane, int(processor.sequence().lanes.size())) ? lane : -1;
}
LaneView::Part LaneView::partAt(Point<int> p, int lane) const {
    if (processor.sequence().lanes.empty()) return emptyButton().contains(p) ? Part::add : Part::none;
    if (lane < 0) return Part::none;
    if (p.x >= headerWidth) return Part::grid;
    for (auto part : { Part::mute, Part::solo, Part::menu, Part::grip, Part::name })
        if (partBounds(lane, part).contains(p)) return part;
    return Part::none;
}
int LaneView::edgeAt(Point<int> p, int lane, int& block) const {
    const auto& all = processor.sequence().lanes[size_t(lane)].blocks.all();
    for (int i = 0; i < int(all.size()); ++i) {
        const float a = xOf(double(all[size_t(i)].start)), b = xOf(double(jmin(all[size_t(i)].end, laneLength(lane))));
        const float reach = jlimit(2.f, 7.f, (b - a) * .25f); // leaves room to grab the middle of short blocks
        if (all[size_t(i)].start >= laneLength(lane)) break;
        if (float(p.x) >= b - reach && float(p.x) <= b + 2) { block = i; return 1; }
        if (float(p.x) >= a - 2 && float(p.x) <= a + reach) { block = i; return -1; }
    }
    return 0;
}

void LaneView::clampView() {
    const double whole = double(total());
    viewSpan = jlimit(jmin(whole, double(beat) / 2), whole, viewSpan);
    viewStart = jlimit(0.0, whole - viewSpan, viewStart);
    const int content = int(processor.sequence().lanes.size()) * laneHeight;
    scrollY = jlimit(0, jmax(0, content - (getHeight() - rulerHeight)), scrollY);
}
void LaneView::resized() { finishRename(true); clampView(); }
void LaneView::fit() { showingSong = processor.timelineOpen(); if (showingSong) readSong(); viewStart = 0; viewSpan = double(total()); repaint(); }
void LaneView::zoom(double factor, double anchor) {
    const double fixed = viewStart + viewSpan * anchor;
    viewSpan /= factor;
    clampView();
    viewStart = fixed - viewSpan * anchor;
    clampView();
    repaint();
}
void LaneView::showFraction(double start) { viewStart = start * double(total()); clampView(); repaint(); }

void LaneView::readSong() {
    songAge = 0;
    Tick last = barOf(processor.sequence()) * 16;
    for (const auto& lane : processor.sequence().lanes) if (!lane.blocks.empty()) last = jmax(last, lane.blocks.all().back().end);
    song = processor.host.song(last);
}
int LaneView::barAt(Tick t) const {
    const auto it = std::upper_bound(song.bars.begin(), song.bars.end(), t, [](Tick v, const auto& b) { return v < b.start; });
    return jmax(0, int(it - song.bars.begin()) - 1);
}
// The snapping step at a position. On the timeline it never gets finer than the lines on screen,
// and it follows REAPER's bars, which can change length.
std::pair<Tick, Tick> LaneView::cellAt(Tick t) const {
    const auto& s = processor.sequence();
    Tick step = jmax(Tick(1), s.grid);
    if (processor.timelineOpen() && song.bars.size() > 1) {
        while (xOf(double(step)) - xOf(0) < 11) step *= 2;
        if (step == barOf(s) || step > jmax(beat, s.grid)) {
            const auto n = size_t(jmin(barAt(t), int(song.bars.size()) - 2));
            return { song.bars[n].start, song.bars[n + 1].start };
        }
    }
    const Tick start = rack::snapDown(t, step);
    return { start, start + step };
}
Tick LaneView::snapped(Tick t) const {
    const auto [a, b] = cellAt(t);
    return t - a < b - t ? a : b;
}

void LaneView::tick(const ReaperHost::Transport& now) {
    if (showingSong != processor.timelineOpen()) fit(); // undo can open or close the timeline too
    if (processor.timelineOpen()) {
        if (++songAge > 30 && gesture == Gesture::none) readSong();
        // Turn the page when the playhead leaves on the right.
        const double before = transport.quarters * double(beat), at = now.quarters * double(beat), end = viewStart + viewSpan;
        if (now.playing && gesture == Gesture::none && before < end && before >= viewStart && at >= end) viewStart = at;
    }
    transport = now;
    const auto& all = processor.sequence().lanes;
    live.resize(all.size());
    for (size_t i = 0; i < all.size(); ++i) live[i] = processor.host.isOn(all[i]);
    clampView();
    repaint();
}

void LaneView::drawRuler(Graphics& g) {
    const auto& s = processor.sequence();
    const auto area = getLocalBounds().removeFromTop(rulerHeight);
    g.setColour(theme::panel); g.fillRect(area);
    g.setColour(theme::text); g.setFont(theme::font(15, true)); g.drawText(processor.timelineOpen() ? "Timeline" : "FX lanes", 16, 10, 140, 20, Justification::left);
    g.setColour(theme::dim); g.setFont(theme::font(12));
    g.drawText(String(s.lanes.size()) + " of " + String(rack::maxLanes), 16, 31, 120, 16, Justification::left);

    Graphics::ScopedSaveState save(g);
    g.reduceClipRegion(area.withTrimmedLeft(headerWidth));
    if (processor.timelineOpen()) { drawSongRuler(g); return; }
    const float a = xOf(0), b = xOf(double(s.length));
    const Rectangle<float> brace(a + 1, 5, b - a - 2, 18);
    g.setColour(theme::accentDark); g.fillRoundedRectangle(brace, 3);
    g.setColour(theme::accent.withAlpha(.5f)); g.drawRoundedRectangle(brace, 3, 1);
    const auto count = double(s.length) / double(barOf(s));
    g.setColour(theme::accent); g.setFont(theme::font(12));
    g.drawFittedText(String(count, std::floor(count) == count ? 0 : 2) + (count == 1 ? " bar" : " bars") + ", repeating",
        brace.getIntersection(gridArea().toFloat().withY(5).withHeight(18)).toNearestInt(), Justification::centred, 1);
    const Tick bar = barOf(s), unit = beatOf(s);
    const float barWidth = xOf(double(bar)) - xOf(0), beatWidth = xOf(double(unit)) - xOf(0);
    const int everyBar = barWidth > 26 ? 1 : barWidth > 13 ? 2 : barWidth > 6 ? 4 : 8;
    for (Tick t = rack::snapDown(Tick(viewStart), unit); double(t) <= viewStart + viewSpan; t += unit) {
        const bool major = t % bar == 0;
        const int x = roundToInt(xOf(double(t)));
        if (major) {
            if ((t / bar) % everyBar) continue;
            g.setColour(theme::border.brighter(.2f)); g.drawVerticalLine(x, 27, float(rulerHeight));
            g.setColour(theme::text); g.setFont(theme::font(13)); g.drawText(String(t / bar + 1), x + 5, 27, 34, 16, Justification::left);
        } else if (beatWidth > 16) {
            g.setColour(theme::border); g.drawVerticalLine(x, 45, float(rulerHeight));
            g.setColour(theme::dim); g.setFont(theme::font(10.5f)); g.drawText(String((t % bar) / unit + 1), x + 4, 42, 22, 14, Justification::left);
        }
    }
}

void LaneView::drawSongRuler(Graphics& g) {
    const auto area = gridArea().toFloat();
    for (const auto& region : song.regions) {
        const auto box = Rectangle<float>::leftTopRightBottom(xOf(double(region.start)) + 1, 5, xOf(double(region.end)) - 1, 23);
        const auto seen = box.getIntersection(area.withY(5).withHeight(18));
        if (seen.isEmpty()) continue;
        g.setColour(theme::control.interpolatedWith(region.colour, .45f)); g.fillRoundedRectangle(box, 3);
        g.setColour(region.colour.withAlpha(.8f)); g.drawRoundedRectangle(box.reduced(.5f), 3, 1);
        g.setColour(theme::text); g.setFont(theme::font(12));
        if (seen.getWidth() > 24) g.drawText(region.name, seen.reduced(6, 0), Justification::centredLeft, true);
    }
    if (song.regions.empty()) {
        g.setColour(theme::dim); g.setFont(theme::font(12));
        g.drawText("REAPER's regions appear here", area.withY(5).withHeight(18).withTrimmedLeft(8), Justification::centredLeft);
    }
    float next = -1; // where the following number has room
    for (int n = barAt(Tick(viewStart)); n + 1 < int(song.bars.size()) && double(song.bars[size_t(n)].start) < viewStart + viewSpan; ++n) {
        const auto& bar = song.bars[size_t(n)];
        const float x = xOf(double(bar.start)), width = xOf(double(song.bars[size_t(n) + 1].start)) - x;
        const int every = width > 34 ? 1 : width > 17 ? 2 : width > 8.5f ? 4 : width > 4.2f ? 8 : width > 2.1f ? 16 : 64;
        if (n % every) continue;
        g.setColour(theme::border.brighter(.2f)); g.drawVerticalLine(roundToInt(x), 27, float(rulerHeight));
        if (x >= next) { g.setColour(theme::text); g.setFont(theme::font(13)); g.drawText(String(n + 1), roundToInt(x) + 5, 27, 40, 16, Justification::left); next = x + 30; }
        const float beatWidth = width / float(bar.beats);
        if (beatWidth > 16) for (int k = 1; k < bar.beats; ++k) {
            const int at = roundToInt(xOf(double(bar.start + k * bar.beat)));
            g.setColour(theme::border); g.drawVerticalLine(at, 45, float(rulerHeight));
            g.setColour(theme::dim); g.setFont(theme::font(10.5f)); g.drawText(String(k + 1), at + 4, 42, 22, 14, Justification::left);
        }
    }
}

void LaneView::drawHeader(Graphics& g, int index) {
    const auto& lane = processor.sequence().lanes[size_t(index)];
    const auto r = laneBounds(index).withWidth(headerWidth);
    const Colour colour(lane.colour);
    g.setColour(theme::panel); g.fillRect(r);
    g.setColour(theme::dim.withAlpha(.6f));
    for (int row = 0; row < 3; ++row) for (int column = 0; column < 2; ++column)
        g.fillEllipse(float(10 + column * 5), float(r.getCentreY() - 7 + row * 5), 2.5f, 2.5f);
    g.setColour(colour); g.fillRoundedRectangle(26, float(r.getY() + 14), 5, float(laneHeight - 28), 2.5f);

    const auto link = processor.linkOf(index);
    const bool connected = processor.host.connected();
    String detail = utf8(lane.fxName);
    Colour detailColour = theme::dim;
    if (connected && link != ReaperHost::Link::ok) {
        detailColour = link == ReaperHost::Link::missing ? theme::error : theme::warning;
        detail = link == ReaperHost::Link::missing ? "! Effect missing" : link == ReaperHost::Link::late ? "! Move below Rack Manager"
               : link == ReaperHost::Link::conflict ? "! Already automated" : link == ReaperHost::Link::lost ? "! Link removed" : "Released";
    } else if (!processor.timelineOpen() && processor.sequence().playSong && processor.sequence().drawnInSong(lane.output)) {
        detail = "On the timeline";
        detailColour = theme::accent;
    }
    g.setColour(theme::text); g.setFont(theme::font(14.5f, true)); g.drawText(utf8(lane.alias), 40, r.getY() + 12, 118, 20, Justification::left);
    g.setColour(detailColour); g.setFont(theme::font(11.5f)); g.drawText(detail, 40, r.getY() + 32, 128, 16, Justification::left);

    const bool on = size_t(index) < live.size() && live[size_t(index)];
    const auto dot = Rectangle<float>(8, 8).withCentre({ float(headerWidth - 104), float(r.getY() + 23) });
    if (on) { g.setColour(theme::accent); g.fillEllipse(dot); }
    else { g.setColour(theme::dim); g.drawEllipse(dot.reduced(.75f), 1.5f); } // hollow, so it doesn't rely on colour
    const auto over = [&](Part p) { return partBounds(index, p).contains(hover); };
    theme::drawPill(g, partBounds(index, Part::mute), "M", lane.mute, theme::mute, theme::muteDark, over(Part::mute));
    theme::drawPill(g, partBounds(index, Part::solo), "S", lane.solo, theme::solo, theme::soloDark, over(Part::solo));
    const auto m = partBounds(index, Part::menu);
    if (over(Part::menu)) { g.setColour(theme::control); g.fillRoundedRectangle(m.toFloat(), 4); }
    g.setColour(theme::muted);
    for (int i = -1; i < 2; ++i) g.fillEllipse(Rectangle<float>(3, 3).withCentre({ float(m.getCentreX()), float(m.getCentreY() + i * 6) }));
}

void LaneView::drawBlocks(Graphics& g, int index) {
    const auto& s = processor.sequence();
    const auto& lane = s.lanes[size_t(index)];
    const auto r = laneBounds(index).withTrimmedLeft(headerWidth);
    const Tick length = laneLength(index), bar = barOf(s), unit = beatOf(s);
    const Colour colour(lane.colour);
    g.setColour(theme::canvas); g.fillRect(r);

    const bool timeline = processor.timelineOpen();
    if (timeline) {
        const bool bars = cellAt(Tick(viewStart)).second - cellAt(Tick(viewStart)).first >= bar; // too far out for finer lines
        if (!bars) for (Tick t = cellAt(Tick(viewStart)).first; double(t) <= viewStart + viewSpan; t = cellAt(t).second) {
            g.setColour(theme::border.withAlpha(t % unit == 0 ? .8f : .4f)); g.drawVerticalLine(roundToInt(xOf(double(t))), float(r.getY()), float(r.getBottom()));
        }
        for (int n = barAt(Tick(viewStart)); n + 1 < int(song.bars.size()) && double(song.bars[size_t(n)].start) < viewStart + viewSpan; ++n) {
            const float x = xOf(double(song.bars[size_t(n)].start)), width = xOf(double(song.bars[size_t(n) + 1].start)) - x;
            const int every = width > 11 ? 1 : width > 3 ? 4 : width > 1.5f ? 8 : 32;
            if (n % every) continue;
            g.setColour(theme::border.brighter(.15f).withAlpha(width < 30 ? .6f : 1.f)); g.drawVerticalLine(roundToInt(x), float(r.getY()), float(r.getBottom()));
        }
        if (lane.blocks.empty()) {
            g.setColour(theme::canvas); g.fillRect(r.withWidth(262).reduced(1, 20)); // keeps grid lines out of the words
            g.setColour(theme::muted); g.setFont(theme::font(12));
            g.drawText("Plays its pattern. Draw here to take over.", r.withTrimmedLeft(12), Justification::centredLeft);
        }
    }
    if (!timeline) for (Tick t = rack::snapDown(Tick(viewStart), bar); double(t) < viewStart + viewSpan; t += bar)
        if ((t / bar) & 1) { g.setColour(theme::hairline.withAlpha(.6f)); g.fillRect(Rectangle<float>::leftTopRightBottom(xOf(double(t)), float(r.getY()), xOf(double(t + bar)), float(r.getBottom()))); }
    Tick step = jmax(Tick(1), s.grid);
    while (xOf(double(step)) - xOf(0) < 7) step *= 2; // thin out lines that would merge
    if (!timeline) for (Tick t = rack::snapDown(Tick(viewStart), step); double(t) <= viewStart + viewSpan; t += step) {
        g.setColour(t % bar == 0 ? theme::border.brighter(.15f) : t % unit == 0 ? theme::border.withAlpha(.8f) : theme::border.withAlpha(.4f));
        g.drawVerticalLine(roundToInt(xOf(double(t))), float(r.getY()), float(r.getBottom()));
    }

    const bool overruled = !timeline && s.playSong && s.drawnInSong(lane.output); // the timeline plays instead
    const bool silenced = overruled || (timeline && !s.playSong) || lane.mute || (!lane.solo && std::any_of(s.lanes.begin(), s.lanes.end(), [](const auto& l) { return l.solo && !l.mute; }));
    const bool running = transport.playing && processor.enabled->get() && !overruled && rack::toTick(transport.quarters) >= s.origin;
    const double phase = running ? double(rack::floorMod(rack::toTick(transport.quarters) - s.origin, length)) : -1;
    for (const auto& block : lane.blocks.all()) {
        if (block.start >= length) break;
        const float a = xOf(double(block.start)), b = xOf(double(jmin(block.end, length)));
        if (b < float(r.getX()) || a > float(r.getRight())) continue;
        const auto box = Rectangle<float>(a + 1.5f, float(r.getY() + 8), jmax(2.f, b - a - 2.5f), float(laneHeight - 16));
        const bool current = phase >= double(block.start) && phase < double(block.end);
        const float strength = silenced ? .35f : 1.f;
        g.setColour(theme::control.interpolatedWith(colour, (current ? .55f : .34f) * strength)); g.fillRoundedRectangle(box, 3.5f);
        g.setColour(colour.withAlpha(strength)); g.drawRoundedRectangle(box.reduced(.5f), 3.5f, 1);
        g.fillRoundedRectangle(box.withHeight(3), 1.5f);
        if (box.getWidth() > 22) { g.setColour(colour.withAlpha(.7f * strength)); g.fillRoundedRectangle(box.getRight() - 7, box.getCentreY() - 7, 2.5f, 14, 1.2f); }
    }
    if (length < total()) { // past this lane's own loop
        const auto rest = Rectangle<float>::leftTopRightBottom(jmax(float(r.getX()), xOf(double(length))), float(r.getY()), float(r.getRight()), float(r.getBottom()));
        if (!rest.isEmpty()) {
            Graphics::ScopedSaveState save(g);
            g.reduceClipRegion(rest.toNearestInt());
            g.setColour(theme::workspace.withAlpha(.85f)); g.fillRect(rest);
            g.setColour(theme::border.withAlpha(.35f));
            for (float x = rest.getX() - float(laneHeight); x < rest.getRight(); x += 10) g.drawLine(x, rest.getBottom(), x + float(laneHeight), rest.getY(), 1);
            g.setColour(theme::dim); g.setFont(theme::font(11.5f));
            if (rest.getWidth() > 90) g.drawText("Loops here", rest.withTrimmedLeft(10).toNearestInt(), Justification::centredLeft);
        }
    }
    if (phase >= 0) { // each lane has its own, because lanes can loop at different lengths
        const float x = xOf(phase);
        g.setColour(theme::accent.brighter(.4f)); g.fillRect(x - .75f, float(r.getY()), 1.5f, float(r.getHeight()));
    }
}

void LaneView::paint(Graphics& g) {
    g.fillAll(theme::canvas);
    const auto& s = processor.sequence();
    {
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(getLocalBounds().withTrimmedTop(rulerHeight));
        for (int i = 0; i < int(s.lanes.size()); ++i) {
            const auto r = laneBounds(i);
            if (r.getBottom() < rulerHeight || r.getY() > getHeight()) continue;
            { Graphics::ScopedSaveState clip(g); g.reduceClipRegion(r.withTrimmedLeft(headerWidth)); drawBlocks(g, i); }
            drawHeader(g, i);
            g.setColour(theme::border.withAlpha(.6f)); g.drawHorizontalLine(r.getBottom() - 1, 0, float(getWidth()));
        }
    }
    drawRuler(g);
    if (transport.playing && processor.enabled->get()) {
        const Tick now = rack::toTick(transport.quarters);
        const float x = now >= s.origin ? xOf(double(rack::floorMod(now - s.origin, jmax(Tick(1), s.length)))) : -1;
        if (x >= headerWidth) { Path p; p.addTriangle(x - 5, float(rulerHeight - 9), x + 5, float(rulerHeight - 9), x, float(rulerHeight)); g.setColour(theme::accent.brighter(.4f)); g.fillPath(p); }
    }
    g.setColour(theme::border);
    g.drawHorizontalLine(rulerHeight - 1, 0, float(getWidth()));
    g.drawVerticalLine(headerWidth - 1, 0, s.lanes.empty() ? float(rulerHeight) : float(getHeight()));
    if (s.lanes.empty()) {
        g.setColour(theme::muted); g.setFont(theme::font(15));
        const bool usable = processor.host.connected();
        g.drawText(usable ? "Choose the effects you want to switch on and off." : "Add Rack Manager to a track's FX chain in REAPER to use it.",
            gridArea().withX(0).withWidth(getWidth()).withSizeKeepingCentre(getWidth(), 24).translated(0, -26), Justification::centred);
        if (usable) theme::drawPill(g, emptyButton(), "+ Add FX", true, theme::accent, theme::accentDark, emptyButton().contains(hover));
    }
    g.setColour(theme::border); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f), 5, 1);
}

// Works cell by cell so a fast drag never skips one, and stays inside the lane's loop.
void LaneView::paintCells(Tick from, Tick to) {
    auto next = processor.sequence();
    auto& lane = next.lanes[size_t(activeLane)];
    const Tick length = laneLength(activeLane);
    const Tick a = jlimit(Tick(0), length, cellAt(jmin(from, to)).first);
    const Tick b = jlimit(Tick(0), length, cellAt(jmax(from, to)).second);
    if (gesture == Gesture::paint) lane.blocks.paint(a, b); else lane.blocks.erase(a, b);
    processor.preview(next);
}

void LaneView::mouseDown(const MouseEvent& e) {
    grabKeyboardFocus();
    finishRename(true);
    if (gesture != Gesture::none) return;
    const auto p = e.getPosition();
    if (processor.sequence().lanes.empty()) {
        if (emptyButton().contains(p) && processor.host.connected() && onAdd) onAdd();
        return;
    }
    activeLane = laneAt(p.y);
    const auto part = partAt(p, activeLane);
    if (activeLane < 0) return;
    if (part != Part::grid) {
        if (e.mods.isPopupMenu() || part == Part::menu) showMenu(activeLane);
        else if (part == Part::mute) change(activeLane, "Mute lane", [](auto& l, auto&) { l.mute = !l.mute; });
        else if (part == Part::solo) change(activeLane, "Solo lane", [](auto& l, auto&) { l.solo = !l.solo; });
        else if (part == Part::grip) { gesture = Gesture::reorder; before = processor.sequence(); }
        return;
    }
    const Tick t = Tick(std::floor(tickAt(float(p.x))));
    before = processor.sequence();
    pressed = lastCell = t;
    moved = false;
    const auto& blocks = before.lanes[size_t(activeLane)].blocks;
    if (e.mods.isPopupMenu()) { if (t < laneLength(activeLane)) { gesture = Gesture::erase; paintCells(t, t); } return; }
    const int edge = edgeAt(p, activeLane, activeBlock);
    if (edge == 0) activeBlock = blocks.indexAt(t);
    if (t >= laneLength(activeLane) && edge == 0) return;
    if (activeBlock >= 0) original = blocks.all()[size_t(activeBlock)];
    if (edge != 0) gesture = edge < 0 ? Gesture::resizeStart : Gesture::resizeEnd;
    else if (activeBlock >= 0) gesture = Gesture::move;
    else { gesture = Gesture::paint; paintCells(t, t); }
}

void LaneView::mouseDrag(const MouseEvent& e) {
    const auto p = e.getPosition();
    if (gesture == Gesture::reorder) {
        const int count = int(processor.sequence().lanes.size());
        const int to = jlimit(0, count - 1, (p.y - rulerHeight + scrollY) / laneHeight);
        if (to != activeLane) { auto next = processor.sequence(); next.moveLane(activeLane, to); activeLane = to; processor.preview(next); processor.refreshHost(); repaint(); }
        return;
    }
    if (gesture == Gesture::none) return;
    const double exact = tickAt(float(p.x));
    const Tick t = Tick(std::floor(exact));
    if (gesture == Gesture::paint || gesture == Gesture::erase) { paintCells(lastCell, t); lastCell = t; repaint(); return; }
    if (!moved && e.getDistanceFromDragStart() < 4) return;
    moved = true;
    auto next = before; // always from the start, so passing over other blocks doesn't swallow them
    const bool free = e.mods.isAltDown();
    const auto near = cellAt(jmax(Tick(0), t));
    const Tick size = free ? 1 : near.second - near.first, length = laneLength(activeLane);
    const auto snap = [&](Tick x) { return free ? x : snapped(x); };
    Tick a = original.start, b = jmin(original.end, length);
    if (gesture == Gesture::move) {
        const Tick width = b - a;
        const Tick shift = t - pressed;
        a = jlimit(Tick(0), length - width, snap(original.start + shift));
        b = a + width;
    } else if (gesture == Gesture::resizeStart) a = jlimit(Tick(0), jmax(Tick(0), b - jmin(size, b)), snap(t));
    else b = jlimit(jmin(length, a + size), length, snap(t));
    if (a < b) next.lanes[size_t(activeLane)].blocks.replace(activeBlock, a, b);
    processor.preview(next);
    repaint();
}

void LaneView::mouseUp(const MouseEvent&) {
    if (gesture == Gesture::none) return;
    if (gesture == Gesture::move && !moved) { gesture = Gesture::erase; paintCells(pressed, pressed); } // a click on a block clears one cell
    const char* name = gesture == Gesture::reorder ? "Reorder lanes" : gesture == Gesture::paint ? "Draw blocks" : gesture == Gesture::erase ? "Erase blocks" : "Move block";
    gesture = Gesture::none;
    activeLane = activeBlock = -1;
    processor.applyFrom(before, processor.sequence(), name);
    repaint();
}

void LaneView::cancelGesture() {
    if (gesture == Gesture::none) return;
    gesture = Gesture::none;
    activeLane = activeBlock = -1;
    processor.preview(before);
    processor.refreshHost();
    repaint();
}

void LaneView::mouseMove(const MouseEvent& e) {
    hover = e.getPosition();
    const int lane = laneAt(hover.y);
    const auto part = partAt(hover, lane);
    auto cursor = MouseCursor::NormalCursor;
    if (part == Part::grid) {
        int block = -1;
        const Tick t = Tick(tickAt(float(hover.x)));
        if (edgeAt(hover, lane, block)) cursor = MouseCursor::LeftRightResizeCursor;
        else if (t < laneLength(lane)) cursor = processor.sequence().lanes[size_t(lane)].blocks.contains(t) ? MouseCursor::DraggingHandCursor : MouseCursor::CrosshairCursor;
    } else if (part == Part::grip) cursor = MouseCursor::UpDownResizeCursor;
    setMouseCursor(cursor);
}

void LaneView::mouseDoubleClick(const MouseEvent& e) {
    const int lane = laneAt(e.y);
    if (partAt(e.getPosition(), lane) == Part::name) processor.host.open(processor.sequence().lanes[size_t(lane)].fxGuid);
}

void LaneView::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& wheel) {
    finishRename(true);
    if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { zoom(std::exp(double(wheel.deltaY) * 2), jlimit(0.0, 1.0, (tickAt(float(e.x)) - viewStart) / viewSpan)); return; }
    const float across = e.mods.isShiftDown() && wheel.deltaX == 0 ? wheel.deltaY : wheel.deltaX;
    viewStart -= double(across) * viewSpan * .5;
    if (!e.mods.isShiftDown()) scrollY -= roundToInt(wheel.deltaY * 200);
    clampView();
    repaint();
}
void LaneView::mouseMagnify(const MouseEvent& e, float scale) { zoom(double(scale), jlimit(0.0, 1.0, (tickAt(float(e.x)) - viewStart) / viewSpan)); }

bool LaneView::keyPressed(const KeyPress& key) {
    if (key == KeyPress::escapeKey && gesture != Gesture::none) { cancelGesture(); return true; }
    return false; // the editor handles undo; everything else goes back to REAPER
}

String LaneView::getTooltip() {
    const auto p = getMouseXYRelative();
    const int lane = laneAt(p.y);
    switch (partAt(p, lane)) {
        case Part::mute: return "Mute: keep this effect off";
        case Part::solo: return "Solo: keep the other lanes' effects off";
        case Part::grip: return "Drag to reorder lanes. The FX chain doesn't change.";
        case Part::name:
            switch (processor.linkOf(lane)) {
                case ReaperHost::Link::late: return "This effect comes before Rack Manager in the chain, so it switches one audio block late. Move Rack Manager above it.";
                case ReaperHost::Link::missing: return "The effect isn't in this chain any more. Use the lane menu to choose another.";
                case ReaperHost::Link::conflict: return "The effect's bypass or wet control already has automation or modulation, so Rack Manager is leaving it alone.";
                case ReaperHost::Link::lost: return "The link to this effect was removed in REAPER. Use the lane menu to connect it again.";
                default: return "Double-click to open the effect";
            }
        default: return {};
    }
}

void LaneView::change(int index, const String& name, const std::function<void(rack::Lane&, rack::Sequence&)>& edit) {
    auto next = processor.sequence();
    if (!isPositiveAndBelow(index, int(next.lanes.size()))) return;
    edit(next.lanes[size_t(index)], next);
    processor.apply(std::move(next), name);
    clampView();
    repaint();
}

void LaneView::showMenu(int index) {
    static rack::Blocks clipboard;
    static bool copied = false;
    const auto sequence = processor.sequence();
    const auto lane = sequence.lanes[size_t(index)];
    const int id = lane.output; // stays the same if lanes move while the menu is open
    const auto edit = [this, id](const String& name, std::function<void(rack::Lane&, rack::Sequence&)> f) {
        return [safe = SafePointer<LaneView>(this), id, name, f] {
            if (!safe) return;
            const auto& all = safe->processor.sequence().lanes;
            for (int i = 0; i < int(all.size()); ++i) if (all[size_t(i)].output == id) { safe->change(i, name, f); return; }
        };
    };
    PopupMenu menu;
    const bool present = processor.host.find(lane.fxGuid) != nullptr;
    menu.addItem("Open effect", present, false, [safe = SafePointer<LaneView>(this), guid = lane.fxGuid] { if (safe) safe->processor.host.open(guid); });
    menu.addItem("Rename", [safe = SafePointer<LaneView>(this), index] { if (safe) safe->rename(index); });
    PopupMenu colours;
    const char* names[] { "Teal", "Orange", "Blue", "Purple", "Pink", "Green", "Slate", "Sand" };
    for (size_t i = 0; i < std::size(theme::lanes); ++i) {
        PopupMenu::Item item(names[i]);
        item.colour = theme::lanes[i];
        item.isTicked = lane.colour == theme::lanes[i].getARGB();
        item.action = edit("Lane colour", [c = theme::lanes[i].getARGB()](auto& l, auto&) { l.colour = c; });
        colours.addItem(item);
    }
    menu.addSubMenu("Colour", colours);
    menu.addSeparator();
    PopupMenu switching;
    switching.addItem("Bypass", true, lane.switching == rack::Switching::bypass, edit("Switch by bypass", [](auto& l, auto&) { l.switching = rack::Switching::bypass; }));
    for (int ms : { 5, 10, 20, 50, 100, 250, 500 })
        switching.addItem("Wet fade, " + String(ms) + " ms", true, lane.switching == rack::Switching::wetFade && lane.fadeMs == ms,
            edit("Switch by wet fade", [ms](auto& l, auto&) { l.switching = rack::Switching::wetFade; l.fadeMs = ms; }));
    menu.addSubMenu("Switch by", switching);
    if (lane.switching == rack::Switching::wetFade) {
        PopupMenu wet;
        for (int percent : { 100, 90, 80, 70, 60, 50, 40, 30, 20, 10 })
            wet.addItem(String(percent) + "%", true, std::abs(lane.restingWet - percent * .01) < .005, [safe = SafePointer<LaneView>(this), id, percent] {
                if (!safe) return;
                for (const auto& l : safe->processor.sequence().lanes) if (l.output == id) safe->processor.host.setWetLevel(l, percent * .01);
                safe->processor.refreshHost();
            });
        menu.addSubMenu("Wet level", wet, processor.linkOf(index) == ReaperHost::Link::ok || processor.linkOf(index) == ReaperHost::Link::late);
    }
    PopupMenu lengths;
    lengths.addItem("Same as loop", true, lane.length == 0, edit("Lane length", [](auto& l, auto&) { l.length = 0; }));
    const Tick unit = beatOf(sequence), bar = barOf(sequence);
    const auto lengthItem = [&](const String& name, Tick ticks) { lengths.addItem(name, true, lane.length == ticks, edit("Lane length", [ticks](auto& l, auto&) { l.length = ticks; })); };
    for (int n = 1; n < sequence.numerator * 2; ++n) if (n != sequence.numerator) lengthItem(String(n) + (n == 1 ? " beat" : " beats"), unit * n);
    lengths.addSeparator();
    for (int n : { 1, 2, 3, 4, 5, 6, 7, 8, 16 }) lengthItem(String(n) + (n == 1 ? " bar" : " bars"), bar * n);
    const bool timeline = processor.timelineOpen();
    if (!timeline) menu.addSubMenu("Loop length", lengths);
    menu.addSeparator();
    if (!timeline) menu.addItem("Fill", edit("Fill lane", [](auto& l, auto& s) { l.blocks.paint(0, s.lengthOf(l)); }));
    menu.addItem(timeline ? "Clear, and play the pattern" : "Clear", edit("Clear lane", [](auto& l, auto&) { l.blocks.clear(); }));
    if (!timeline) menu.addItem("Invert", edit("Invert lane", [](auto& l, auto& s) { l.blocks.invert(s.lengthOf(l)); }));
    menu.addItem("Copy blocks", [blocks = lane.blocks] { clipboard = blocks; copied = true; });
    menu.addItem("Paste blocks", copied, false, edit("Paste blocks", [](auto& l, auto&) { l.blocks = clipboard; }));
    menu.addSeparator();
    PopupMenu targets;
    for (const auto& fx : processor.host.chain()) {
        const bool used = std::any_of(sequence.lanes.begin(), sequence.lanes.end(), [&](const auto& l) { return l.fxGuid == fx.guid.toStdString(); });
        if (fx.sameKind || fx.instrument || used) continue;
        targets.addItem(String(fx.index + 1) + "  " + fx.name, edit("Use another effect", [guid = fx.guid.toStdString(), name = fx.name.toStdString()](auto& l, auto&) {
            if (l.alias == l.fxName) l.alias = name;
            l.fxGuid = guid; l.fxName = name; l.attached = true;
        }));
    }
    menu.addSubMenu("Use another effect", targets, targets.getNumItems() > 0);
    if (processor.linkOf(index) == ReaperHost::Link::ok || processor.linkOf(index) == ReaperHost::Link::late)
        menu.addItem("Release effect", edit("Release effect", [](auto& l, auto&) { l.attached = false; }));
    else
        menu.addItem("Connect again", present, false, [safe = SafePointer<LaneView>(this), id] { if (safe) safe->processor.reconnect(id, RackProcessor::none); });
    menu.addItem("Remove lane", edit("Remove lane", [id](auto&, auto& s) {
        s.lanes.erase(std::remove_if(s.lanes.begin(), s.lanes.end(), [id](const auto& l) { return l.output == id; }), s.lanes.end());
    }));
    menu.setLookAndFeel(&getLookAndFeel());
    menu.showMenuAsync(PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(partBounds(index, Part::menu))));
}

void LaneView::rename(int index) {
    if (!isPositiveAndBelow(index, int(processor.sequence().lanes.size()))) return;
    const int id = processor.sequence().lanes[size_t(index)].output;
    renaming = std::make_unique<TextEditor>();
    renaming->setComponentID(String(id));
    renaming->setFont(theme::font(14));
    renaming->setText(utf8(processor.sequence().lanes[size_t(index)].alias));
    renaming->setBounds(36, laneBounds(index).getY() + 9, 124, 26);
    addAndMakeVisible(*renaming);
    renaming->onReturnKey = [this] { finishRename(true); };
    renaming->onEscapeKey = [this] { finishRename(false); };
    renaming->onFocusLost = [this] { finishRename(true); };
    renaming->grabKeyboardFocus();
    renaming->selectAll();
}
void LaneView::finishRename(bool keep) {
    if (!renaming) return;
    const auto editor = std::move(renaming); // cleared first, because removing it reports lost focus
    const auto name = editor->getText().trim().substring(0, 200).toStdString();
    const int id = editor->getComponentID().getIntValue();
    if (!keep || name.empty()) return;
    const auto& all = processor.sequence().lanes;
    for (int i = 0; i < int(all.size()); ++i) if (all[size_t(i)].output == id) { change(i, "Rename lane", [&](auto& l, auto&) { l.alias = name; }); return; }
}

// ---- RackEditor ----

void RackEditor::Navigator::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre(float(getWidth()), 8);
    g.setColour(theme::canvas); g.fillRoundedRectangle(r, 4);
    g.setColour(theme::border); g.drawRoundedRectangle(r.reduced(.5f), 4, 1);
    g.setColour(view.canScroll() ? theme::accent.withAlpha(.6f) : theme::raised);
    g.fillRoundedRectangle(r.getX() + r.getWidth() * float(view.viewPosition()), r.getY(), jmax(8.f, r.getWidth() * float(view.viewFraction())), r.getHeight(), 4);
}
void RackEditor::Navigator::mouseDrag(const MouseEvent& e) { view.showFraction(double(e.x) / getWidth() - view.viewFraction() / 2); repaint(); }

RackEditor::RackEditor(RackProcessor& p) : AudioProcessorEditor(&p), plugin(p), lanes(p), strip(p), chains(p), patterns(p), panel(p) {
    setLookAndFeel(&look);
    setWantsKeyboardFocus(true);
    for (auto* c : std::initializer_list<Component*> { &enabled, &menu, &length, &grid, &add, &lanes, &undo, &redo, &navigator, &zoomOut, &zoomIn, &fit, &strip, &chains, &patterns, &showMacros, &showChains, &build }) addAndMakeVisible(c);
    addChildComponent(panel);
    addChildComponent(picker);
    addChildComponent(save);
    for (int n : bars) length.addItem(String(n) + (n == 1 ? " bar" : " bars"), n);
    for (int i = 0; i < int(std::size(grids)); ++i) grid.addItem(grids[i].name, i + 1);
    length.onChange = [this] {
        const int n = length.getSelectedId();
        if (n <= 0 || plugin.timelineOpen()) return;
        auto next = plugin.sequence();
        if (transport.valid) { next.numerator = transport.numerator; next.denominator = transport.denominator; }
        next.length = rack::barsToTicks(n, next.numerator, next.denominator);
        // A lane that was on all the way through stays that way when the loop grows.
        for (size_t i = 0; i < next.lanes.size(); ++i) {
            const auto old = plugin.sequence().length;
            const auto& blocks = next.lanes[i].blocks.all();
            if (next.lanes[i].length == 0 && next.length > old && blocks.size() == 1 && blocks[0].start == 0 && blocks[0].end == old) next.lanes[i].blocks.paint(0, next.length);
        }
        plugin.apply(std::move(next), "Loop length");
        lanes.fit();
    };
    grid.onChange = [this] {
        const int i = grid.getSelectedId() - 1;
        if (i < 0) return;
        auto next = plugin.sequence();
        next.grid = grids[i].ticks > 0 ? grids[i].ticks : barOf(next);
        plugin.apply(std::move(next), "Grid");
        lanes.repaint();
    };
    enabled.onClick = [this] { *plugin.enabled = !plugin.enabled->get(); updateControls(); };
    enabled.setTooltip("Off puts every sequenced effect back as it was, and keeps your blocks. Macros keep working.");
    showMacros.onClick = [this] { plugin.showMacros = !plugin.showMacros; if (!plugin.showMacros) select(-1); resized(); };
    showMacros.setTooltip("Show or hide the macro knobs");
    showChains.onClick = [this] { plugin.showChains = !plugin.showChains; resized(); };
    showChains.setTooltip("Show or hide parallel chains, to switch and blend between");
    chains.onPick = [this] { pickForChain(); };
    build.onClick = [this] { if (plugin.host.nested()) saveRack(); else buildRack(); };
    strip.onSelect = [this](int macro) { select(macro == panel.macro() ? -1 : macro); };
    panel.onClose = [this] { select(-1); };
    panel.onMap = [this](int macro) { mapParameters(macro); };
    patterns.onOpen = [this] { lanes.fit(); };
    menu.onClick = [this] { showMenu(); };
    add.onClick = lanes.onAdd = [this] { openPicker(); };
    add.setToggleState(true, dontSendNotification);
    undo.onClick = [this] { plugin.undo(); };
    redo.onClick = [this] { plugin.redo(); };
    zoomOut.onClick = [this] { lanes.zoom(1 / 1.5); };
    zoomIn.onClick = [this] { lanes.zoom(1.5); };
    fit.onClick = [this] { lanes.fit(); };
    if (plugin.timelineOpen()) patterns.toggleTimeline(); // hidden until asked for
    save.onClose = picker.onClose = [this] { (panel.isVisible() ? static_cast<Component&>(panel) : lanes).grabKeyboardFocus(); updateControls(); };
    setResizable(true, true);
    setResizeLimits(800, 540, 2400, 1400);
    setSize(1100, 730);
    plugin.host.searchAgain();
    plugin.refreshHost();
    timerCallback();
    startTimerHz(30);
}
RackEditor::~RackEditor() { stopTimer(); setLookAndFeel(nullptr); }

void RackEditor::select(int macro) {
    panel.show(macro);
    strip.setSelected(macro);
    resized();
    repaint(); // the help line changes too
    (macro >= 0 ? static_cast<Component&>(panel) : lanes).grabKeyboardFocus();
}

void RackEditor::openPicker() {
    plugin.refreshHost();
    const auto& all = plugin.sequence().lanes;
    Picker::Request request { "Add FX lanes", "Effects in this chain, in order.", "Search this FX chain", "Add", "FX", {}, rack::maxLanes - int(all.size()), {} };
    std::vector<ReaperHost::Fx> chain = plugin.host.chain();
    for (const auto& fx : chain) {
        Picker::Row row { String(fx.index + 1).paddedLeft('0', 2), fx.name, fx.kind + (fx.enabled ? "" : " - bypassed"), {}, false };
        if (fx.self) row.reason = "This plugin";
        else if (fx.sameKind) row.reason = "Another Rack Manager";
        else if (fx.instrument) row.reason = "Instrument";
        else if (std::any_of(all.begin(), all.end(), [&](const auto& l) { return l.fxGuid == fx.guid.toStdString(); })) row.reason = "Already added";
        request.rows.push_back(std::move(row));
    }
    request.done = [this, chain](const std::vector<int>& picked) {
        auto next = plugin.sequence();
        for (int i : picked) {
            const auto& fx = chain[size_t(i)];
            const int lane = next.addLane(fx.guid.toStdString(), fx.name.toStdString(), fx.enabled);
            if (lane < 0) continue;
            next.lanes[size_t(lane)].attached = true;
            next.lanes[size_t(lane)].colour = theme::lanes[size_t(next.lanes[size_t(lane)].output) % std::size(theme::lanes)].getARGB();
        }
        plugin.apply(std::move(next), "Add lanes");
    };
    select(-1);
    picker.open(std::move(request));
}

void RackEditor::pickForChain() {
    plugin.refreshHost();
    const auto chain = plugin.host.chain();
    const auto& s = plugin.sequence();
    Picker::Request request { "New chain", "These move into one container, in order.", "Search this FX chain", "Use", "FX", {}, int(chain.size()), {} };
    for (const auto& fx : chain) {
        Picker::Row row { String(fx.index + 1).paddedLeft('0', 2), fx.name, fx.kind + (fx.enabled ? "" : " - bypassed"), {}, false };
        const auto guid = fx.guid.toStdString();
        const auto controls = [&](const auto& item) { return item.fxGuid == guid; };
        if (fx.self) row.reason = "This plugin";
        else if (fx.sameKind) row.reason = "Another Rack Manager";
        else if (fx.instrument) row.reason = "Instrument";
        else if (std::any_of(s.chains.begin(), s.chains.end(), controls)) row.reason = "Already a chain";
        // Links only reach effects beside this plugin, not ones inside another container.
        else if (std::any_of(s.lanes.begin(), s.lanes.end(), controls)) row.reason = "Has a lane";
        else if (std::any_of(s.macros.begin(), s.macros.end(), [&](const auto& m) { return std::any_of(m.targets.begin(), m.targets.end(), controls); })) row.reason = "Used by a macro";
        request.rows.push_back(std::move(row));
    }
    request.done = [this, chain](const std::vector<int>& picked) {
        std::vector<std::string> guids;
        for (int i : picked) guids.push_back(chain[size_t(i)].guid.toStdString());
        plugin.addChain(std::move(guids));
    };
    select(-1);
    picker.open(std::move(request));
}

void RackEditor::buildRack() {
    plugin.refreshHost();
    const auto chain = plugin.host.chain();
    std::set<std::string> used;
    for (const auto& lane : plugin.sequence().lanes) used.insert(lane.fxGuid);
    for (const auto& macro : plugin.sequence().macros) for (const auto& target : macro.targets) used.insert(target.fxGuid);
    for (const auto& c : plugin.sequence().chains) used.insert(c.fxGuid);
    const auto uses = [&](const ReaperHost::Fx& fx) { return used.count(fx.guid.toStdString()) > 0; };
    const bool any = std::any_of(chain.begin(), chain.end(), uses);
    const auto self = std::find_if(chain.begin(), chain.end(), [](const auto& fx) { return fx.self; });
    Picker::Request request { "Build rack", "Moves these into one container, with Rack Manager first.", "Search this FX chain", "Move", {}, {}, int(chain.size()), {} };
    for (const auto& fx : chain) {
        Picker::Row row { String(fx.index + 1).paddedLeft('0', 2), fx.name, fx.kind + (fx.enabled ? "" : " - bypassed"), {}, false };
        if (fx.self) row.reason = "This plugin";
        else if (fx.sameKind) row.reason = "Another Rack Manager";
        else if (uses(fx)) { row.reason = "In use"; row.chosen = true; } // it can only control effects beside it
        else row.chosen = !any && !fx.instrument && fx.index > self->index;
        request.rows.push_back(std::move(row));
    }
    request.done = [this, chain](const std::vector<int>& picked) {
        std::vector<std::string> guids;
        for (int i : picked) guids.push_back(chain[size_t(i)].guid.toStdString());
        plugin.buildRack(std::move(guids));
    };
    select(-1);
    picker.open(std::move(request));
}

void RackEditor::saveRack() {
    plugin.refreshHost();
    select(-1);
    save.open(plugin.host.rackName(), plugin.host.racksFolder(), [this](const String& name) {
        plugin.refreshHost(); // so the saved state lists the effects as they are now
        const auto problem = plugin.host.saveRack(name);
        say(problem.isEmpty() ? "Saved \"" + name + "\" to FX chains / Racks" : problem, problem.isNotEmpty());
    });
}
void RackEditor::say(const String& text, bool problem) {
    notice = text; noticeIsProblem = problem;
    noticeEnds = Time::getMillisecondCounter() + (problem ? 12000u : 5000u);
    repaint();
}

void RackEditor::mapParameters(int macro) {
    plugin.refreshHost();
    struct Choice { std::string guid; int parameter; };
    std::vector<Choice> choices;
    std::map<std::pair<std::string, int>, int> mapped;
    int used = 0;
    for (int m = 0; m < rack::maxMacros; ++m) for (const auto& t : plugin.sequence().macros[size_t(m)].targets) { mapped[{ t.fxGuid, t.param }] = m; ++used; }
    Picker::Request request { "Map to " + MacroPanel::titleOf(plugin, macro), "Every parameter in this chain. Search by effect, parameter or both.",
        "Search, such as: eq gain", "Map", {}, {}, rack::maxTargets - used, {} };
    for (const auto& fx : plugin.host.chain()) {
        if (fx.sameKind) continue;
        request.groups.push_back({ "Effects", String(fx.index + 1).paddedLeft('0', 2), fx.name, {} });
        for (const auto& parameter : plugin.host.parameters(fx)) {
            const auto found = mapped.find({ fx.guid.toStdString(), parameter.index });
            request.rows.push_back({ String(fx.index + 1).paddedLeft('0', 2), parameter.name, fx.name,
                found != mapped.end() ? "Macro " + String(found->second + 1) : parameter.taken ? "Already automated" : String(), false, int(request.groups.size()) - 1 });
            choices.push_back({ fx.guid.toStdString(), parameter.index });
        }
    }
    request.done = [this, macro, choices](const std::vector<int>& picked) {
        auto next = plugin.sequence();
        for (int i : picked) MacroPanel::map(plugin, next, macro, choices[size_t(i)].guid, choices[size_t(i)].parameter);
        plugin.apply(std::move(next), "Map parameters");
    };
    picker.open(std::move(request));
}

void RackEditor::showMenu() {
    PopupMenu m;
    const bool any = !plugin.sequence().lanes.empty();
    const auto& knobs = plugin.sequence().macros;
    const bool linked = any || !plugin.sequence().chains.empty() || std::any_of(knobs.begin(), knobs.end(), [](const auto& macro) { return !macro.targets.empty(); });
    const auto all = [this](const String& name, std::function<void(rack::Lane&, const rack::Sequence&)> f, bool macros = false) {
        return [safe = SafePointer<RackEditor>(this), name, f, macros] {
            if (!safe) return;
            auto next = safe->plugin.sequence();
            for (auto& lane : next.lanes) f(lane, next);
            if (macros) for (auto& macro : next.macros) for (auto& target : macro.targets) target.attached = false;
            if (macros) for (auto& c : next.chains) c.attached = false;
            safe->plugin.apply(std::move(next), name);
        };
    };
    const auto midi = plugin.host.midiPatterns();
    m.addSectionHeader("Patterns");
    m.addItem(midi == ReaperHost::Midi::taken ? "Choose by MIDI program change (Pattern is already automated)" : "Choose by MIDI program change",
        midi != ReaperHost::Midi::taken, midi == ReaperHost::Midi::on,
        [safe = SafePointer<RackEditor>(this), on = midi == ReaperHost::Midi::off] { if (safe) safe->plugin.setMidiChooses(on); });
    const auto& sequence = plugin.sequence();
    m.addSectionHeader("Song timeline");
    m.addItem(plugin.timelineOpen() ? "Close timeline" : "Open timeline", any, false, [safe = SafePointer<RackEditor>(this)] { if (safe) { safe->select(-1); safe->patterns.toggleTimeline(); } });
    if (sequence.songHasBlocks()) {
        m.addItem("Play timeline", true, sequence.playSong, [safe = SafePointer<RackEditor>(this)] {
            if (!safe) return;
            auto next = safe->plugin.sequence(); next.playSong = !next.playSong; safe->plugin.apply(std::move(next), "Play timeline"); });
        m.addItem("Clear timeline", [safe = SafePointer<RackEditor>(this)] {
            if (!safe) return;
            auto next = safe->plugin.sequence(); next.clearSong(); safe->plugin.apply(std::move(next), "Clear timeline"); });
    }
    if (sequence.chains.size() > 1) {
        m.addSectionHeader("Chains");
        m.addItem("Keep loudness even between unrelated sounds", true, sequence.constantPower, [safe = SafePointer<RackEditor>(this)] {
            if (!safe) return;
            auto next = safe->plugin.sequence(); next.constantPower = !next.constantPower; safe->plugin.apply(std::move(next), "Chain blend curve"); });
    }
    m.addSectionHeader("Saved racks");
    PopupMenu saved;
    const auto folder = plugin.host.racksFolder();
    auto files = folder == File() ? Array<File>() : folder.findChildFiles(File::findFiles, true, "*.RfxChain");
    files.sort();
    for (const auto& file : files)
        saved.addItem(file.getRelativePathFrom(folder).upToLastOccurrenceOf(".", false, false), [safe = SafePointer<RackEditor>(this), file] { if (safe) safe->plugin.addRack(file); });
    m.addSubMenu(files.isEmpty() ? "Add a saved rack (none yet)" : "Add a saved rack", saved, plugin.host.connected() && !files.isEmpty());
    if (!files.isEmpty()) m.addItem("Show saved racks", [folder] { folder.revealToUser(); });
    m.addSectionHeader("Before removing Rack Manager while playing");
    m.addItem("Release all effects", linked, false, all("Release all effects", [](auto& l, const auto&) { l.attached = false; }, true));
    m.addItem("Connect all effects", linked, false, [safe = SafePointer<RackEditor>(this)] { if (safe) safe->plugin.reconnect(RackProcessor::all, RackProcessor::all, RackProcessor::all); });
    m.addSeparator();
    m.addItem("Clear all lanes", any, false, all("Clear all lanes", [](auto& l, const auto&) { l.blocks.clear(); }));
    m.setLookAndFeel(&look);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(menu));
}

bool RackEditor::keyPressed(const KeyPress& key) {
    if (picker.isVisible() || save.isVisible()) return false;
    if (key == KeyPress::escapeKey && panel.isVisible()) { select(-1); return true; }
    if (key == KeyPress('z', ModifierKeys::commandModifier, 0)) { plugin.undo(); return true; }
    if (key == KeyPress('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) { plugin.redo(); return true; }
    return false;
}

void RackEditor::updateControls() {
    const auto& s = plugin.sequence();
    const double count = double(s.length) / double(barOf(s));
    length.setSelectedId(std::find(std::begin(bars), std::end(bars), int(count)) != std::end(bars) && std::floor(count) == count ? int(count) : 0, dontSendNotification);
    if (length.getSelectedId() == 0) length.setText(plugin.timelineOpen() ? String("Whole song") : String(count, 2) + " bars", dontSendNotification);
    length.setEnabled(!plugin.timelineOpen());
    int choice = 0;
    for (int i = 0; i < int(std::size(grids)); ++i) if ((grids[i].ticks > 0 ? grids[i].ticks : barOf(s)) == s.grid) { choice = i + 1; break; }
    grid.setSelectedId(choice, dontSendNotification);
    enabled.setToggleState(plugin.enabled->get(), dontSendNotification);
    enabled.setButtonText(plugin.enabled->get() ? "Sequencer on" : "Sequencer off");
    showMacros.setToggleState(plugin.showMacros, dontSendNotification);
    showChains.setToggleState(plugin.showChains, dontSendNotification);
    undo.setEnabled(plugin.canUndo());
    redo.setEnabled(plugin.canRedo());
    add.setEnabled(plugin.host.connected() && int(s.lanes.size()) < rack::maxLanes);
    const bool racked = plugin.host.nested();
    build.setVisible(plugin.host.connected());
    build.setEnabled(racked || plugin.host.chain().size() > 1);
    build.setButtonText(racked ? "Save rack" : "Build rack");
    build.setTooltip(racked ? "Save this rack, with its effects, blocks, macros and chains, to use in any project"
                            : "Move Rack Manager and the effects you choose into one REAPER container");
    navigator.repaint();
}

void RackEditor::timerCallback() {
    transport = plugin.host.transport();
    if (notice.isNotEmpty() && int32(Time::getMillisecondCounter() - noticeEnds) > 0) { notice.clear(); repaint(); }
    const auto newTrack = plugin.host.trackName(), newPosition = transport.position;
    const auto newStatus = plugin.host.connected() ? String(plugin.host.nested() ? "REAPER connected - in a container" : "REAPER connected") : String("Not in a REAPER track FX chain");
    if (newTrack != track || newPosition != position || newStatus != status) { track = newTrack; position = newPosition; status = newStatus; repaint(); }
    // Changing pattern under a drag would move the user's edit to the wrong one.
    if (plugin.follow && !plugin.timelineOpen() && !lanes.busy() && plugin.playingPattern() != plugin.sequence().pattern && plugin.playingPattern() == plugin.chosenPattern()
        && plugin.sequence().hasPattern(plugin.playingPattern())) { plugin.openPattern(plugin.playingPattern()); lanes.fit(); }
    if (lanes.isVisible()) { lanes.tick(transport); patterns.tick(); }
    if (strip.isVisible() != plugin.showMacros || chains.isVisible() != plugin.showChains) resized(); // changed by loading a project
    strip.repaint();
    if (chains.isVisible()) chains.tick();
    panel.tick();
    if (shown != plugin.revision() || enabled.getToggleState() != plugin.enabled->get()) shown = plugin.revision();
    updateControls();
}

void RackEditor::paint(Graphics& g) {
    g.fillAll(theme::workspace);
    const float right = float(getWidth());
    g.setColour(theme::panel); g.fillRect(0.f, 58.f, right, 52.f); g.fillRect(0, getHeight() - 32, getWidth(), 32);
    g.setColour(theme::border);
    for (int y : { 58, 109, getHeight() - 32 }) g.drawHorizontalLine(y, 0, right);
    const Rectangle<float> icon(18, 12, 34, 34);
    g.setColour(theme::accentDark); g.fillRoundedRectangle(icon, 6);
    g.setColour(theme::accent.withAlpha(.5f)); g.drawRoundedRectangle(icon.reduced(.5f), 6, 1);
    const int lit[] { 0, 2, 4, 7, 8 };
    for (int i = 0; i < 9; ++i) {
        g.setColour(theme::accent.withAlpha(std::find(std::begin(lit), std::end(lit), i) != std::end(lit) ? 1.f : .22f));
        g.fillRoundedRectangle(icon.getX() + 6 + float(i % 3) * 8, icon.getY() + 6 + float(i / 3) * 8, 6, 6, 1.5f);
    }
    g.setColour(theme::text); g.setFont(theme::font(18, true)); g.drawText("RACK / MANAGER", 64, 9, 260, 22, Justification::left);
    g.setColour(theme::muted); g.setFont(theme::font(12.5f)); g.drawText(track, 64, 31, 320, 17, Justification::left);
    g.setFont(theme::font(13)); g.drawText("Loop", 18, 68, 40, 32, Justification::left); g.drawText("Grid", 182, 68, 40, 32, Justification::left);
    g.setColour(theme::accent); g.setFont(theme::font(18, true)); g.drawText(position, getWidth() - 158, 68, 140, 32, Justification::right);
    const bool ok = plugin.host.connected();
    const int y = getHeight() - 32;
    const bool fine = notice.isEmpty() ? ok : !noticeIsProblem;
    g.setColour(fine ? theme::accent : theme::warning); g.fillEllipse(18, float(y + 13), 7, 7);
    g.setColour(theme::muted); g.setFont(theme::font(12)); g.drawText(notice.isEmpty() ? status : notice, 32, y, getWidth() - 270, 32, Justification::left);
    if (transport.valid) g.drawText(String(transport.bpm, 1).replace(".0", "") + " BPM   " + String(transport.numerator) + "/" + String(transport.denominator), getWidth() - 218, y, 200, 32, Justification::right);
    g.setColour(theme::dim);
    if (getWidth() > 900) g.drawText(panel.isVisible() ? "Drag the ends of a range, and drag a curve up or down" : "Drag to draw, right-drag to erase, drag an edge to resize", 178, y - 42, 380, 32, Justification::left);
}

void RackEditor::resized() {
    menu.setBounds(getWidth() - 50, 14, 32, 30);
    enabled.setBounds(getWidth() - 178, 14, 120, 30);
    length.setBounds(58, 69, 104, 30);
    grid.setBounds(218, 69, 118, 30);
    add.setBounds(354, 69, 88, 30);
    showMacros.setBounds(450, 69, 74, 30);
    showChains.setBounds(530, 69, 74, 30);
    build.setBounds(612, 69, 86, 30);
    const int utility = getHeight() - 32 - 42;
    const bool mapping = panel.macro() >= 0;
    int top = 124;
    strip.setVisible(plugin.showMacros);
    if (plugin.showMacros) { strip.setBounds(18, top, getWidth() - 36, MacroStrip::height); top += MacroStrip::height + 10; }
    chains.setVisible(plugin.showChains);
    if (plugin.showChains) { chains.setBounds(18, top, getWidth() - 36, ChainStrip::height); top += ChainStrip::height + 10; }
    patterns.setVisible(!mapping);
    if (!mapping) { patterns.setBounds(18, top, getWidth() - 36, PatternBar::height); top += PatternBar::height + 8; }
    const Rectangle<int> work(18, top, getWidth() - 36, utility - top - 6);
    lanes.setBounds(work);
    panel.setBounds(work);
    lanes.setVisible(!mapping);
    panel.setVisible(mapping);
    for (auto* c : std::initializer_list<Component*> { &navigator, &zoomOut, &zoomIn, &fit }) c->setVisible(!mapping);
    undo.setBounds(18, utility + 2, 70, 28);
    redo.setBounds(94, utility + 2, 70, 28);
    fit.setBounds(getWidth() - 72, utility + 2, 54, 28);
    zoomIn.setBounds(getWidth() - 110, utility + 2, 32, 28);
    zoomOut.setBounds(getWidth() - 148, utility + 2, 32, 28);
    navigator.setBounds(getWidth() - 340, utility + 2, 180, 28);
    picker.setBounds(getLocalBounds());
    save.setBounds(getLocalBounds());
}

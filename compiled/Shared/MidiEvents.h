#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

// REAPER's own list of a take's MIDI, as MIDI_GetAllEvts gives it: for each event its distance from the last one, its flags, its size and its bytes.
struct ItemNote { double start = 0, end = 0; int channel = 0, pitch = 0, velocity = 0; }; // in the take's ticks

namespace midi {
struct Listed { long long at = 0; char flags = 0; std::string bytes; };
inline constexpr char chosen = 1, muted = 2;

inline std::vector<Listed> readList(const std::string& list) {
    std::vector<Listed> out; long long at = 0;
    for (size_t i = 0; i + 9 <= list.size();) {
        std::int32_t gap, size; std::memcpy(&gap, list.data() + i, 4); std::memcpy(&size, list.data() + i + 5, 4);
        if (size < 0 || size_t(size) > list.size() - i - 9) break;
        at += gap; out.push_back({ at, list[i + 4], list.substr(i + 9, size_t(size)) }); i += 9 + size_t(size);
    }
    return out;
}
inline std::string writeList(const std::vector<Listed>& events) {
    std::string out; long long last = 0;
    for (const auto& e : events) {
        const auto gap = std::int32_t(e.at - last), size = std::int32_t(e.bytes.size()); last = e.at;
        out.append(reinterpret_cast<const char*>(&gap), 4); out += e.flags; out.append(reinterpret_cast<const char*>(&size), 4); out += e.bytes;
    }
    return out;
}
// The same list with other notes. Muted notes, controllers and everything else stay where they are.
inline std::string replaceNotes(const std::string& list, const std::vector<ItemNote>& notes) {
    const auto was = readList(list);
    Listed close { 0, 0, std::string("\xb0\x7b\x00", 3) }; // the last event is where the take ends
    struct Placed { Listed event; int order; }; // at the same time: ends, then the rest, then starts
    std::vector<Placed> out;
    std::map<std::pair<int, int>, std::vector<long long>> gone; // where notes were, to take their notation along
    const auto kindOf = [](const Listed& e) { return e.bytes.size() == 3 ? static_cast<unsigned char>(e.bytes[0]) & 0xf0 : 0; };
    const auto isNotation = [](const Listed& e) { return e.bytes.size() > 7 && static_cast<unsigned char>(e.bytes[0]) == 0xff && e.bytes[1] == 0x0f && e.bytes.compare(2, 5, "NOTE ") == 0; };
    if (!was.empty()) close = was.back();
    for (size_t i = 0; i + 1 < was.size(); ++i) if (const auto& e = was[i]; kindOf(e) == 0x90 && e.bytes[2] && !(e.flags & muted)) gone[{ e.bytes[0] & 15, e.bytes[1] }].push_back(e.at);
    for (size_t i = 0; i + 1 < was.size(); ++i) {
        const auto& e = was[i]; const int kind = kindOf(e);
        if ((kind == 0x80 || kind == 0x90) && !(e.flags & muted)) continue;
        if (isNotation(e)) { int ch = -1, pitch = -1; if (std::sscanf(e.bytes.c_str() + 7, "%d %d", &ch, &pitch) == 2) if (const auto at = gone.find({ ch, pitch }); at != gone.end() && std::binary_search(at->second.begin(), at->second.end(), e.at)) continue; }
        out.push_back({ e, kind == 0x80 || (kind == 0x90 && !e.bytes[2]) ? 0 : kind == 0x90 ? 2 : 1 });
    }
    for (const auto& n : notes) {
        if (!std::isfinite(n.start) || !std::isfinite(n.end)) continue;
        const auto byte = [](int v) { return char(std::clamp(v, 0, 127)); };
        const long long from = std::max(0LL, std::llround(n.start)), to = std::max(from + 1, std::llround(n.end)); const int ch = n.channel & 15;
        out.push_back({ { from, 0, { char(0x90 | ch), byte(n.pitch), byte(std::max(1, n.velocity)) } }, 2 });
        out.push_back({ { to, 0, { char(0x80 | ch), byte(n.pitch), 0 } }, 0 });
    }
    std::stable_sort(out.begin(), out.end(), [](const Placed& a, const Placed& b) { return a.event.at != b.event.at ? a.event.at < b.event.at : a.order < b.order; });
    std::vector<Listed> all; all.reserve(out.size() + 1);
    for (auto& p : out) all.push_back(std::move(p.event));
    if (!all.empty()) close.at = std::max(close.at, all.back().at);
    all.push_back(std::move(close));
    return writeList(all);
}
}

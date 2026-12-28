#pragma once
#include <string>
#include <string_view>
#include <vector>

// Cuts one container out of a REAPER track's saved text, as the contents of an FX chain file.
// Nothing here depends on JUCE or REAPER.
namespace rack {
// Empty if the track holds no container with this id. Leaves out automation, which belongs to the
// song, and keeps parameter links. Windows that were open are saved closed.
inline std::string rackFromTrack(std::string_view track, std::string_view guid) {
    struct Line { std::string_view text; std::size_t depth; };
    std::vector<Line> lines;
    std::vector<std::size_t> effectAt { 0 }; // where the latest effect starts, at each depth
    std::size_t depth = 0, first = 0, own = 0;
    bool found = false;
    const auto starts = [](std::string_view s, std::string_view with) { return s.substr(0, with.size()) == with; };
    while (!track.empty()) {
        const auto end = track.find('\n');
        auto text = track.substr(0, end);
        track.remove_prefix(end == std::string_view::npos ? track.size() : end + 1);
        while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.remove_suffix(1);
        while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
        const bool opens = starts(text, "<"), closes = text == ">";
        // Each effect is a BYPASS line, its block, then lines about it up to the next BYPASS or the chain's end.
        if (found && depth == own && (closes || starts(text, "BYPASS "))) break;
        if (closes) { if (depth == 0) return {}; --depth; }
        lines.push_back({ text, depth });
        if (opens) { ++depth; if (effectAt.size() <= depth) effectAt.push_back(0); effectAt[depth] = lines.size(); }
        if (starts(text, "BYPASS ")) effectAt[depth] = lines.size() - 1;
        if (starts(text, "FXID ") && text.substr(5) == guid) { found = true; own = depth; first = effectAt[depth]; }
    }
    if (!found || depth != own || first + 1 >= lines.size() || !starts(lines[first].text, "BYPASS ") || !starts(lines[first + 1].text, "<CONTAINER")) return {};
    std::string result;
    for (std::size_t i = first; i < lines.size(); ++i) {
        const auto& line = lines[i];
        if (starts(line.text, "<PARMENV")) { while (++i < lines.size() && !(lines[i].text == ">" && lines[i].depth == line.depth)) {} continue; }
        if (line.depth == own && starts(line.text, "PARALLEL ")) continue; // how it sat among its old neighbours
        if (starts(line.text, "FLOAT ")) result += "FLOATPOS" + std::string(line.text.substr(5));
        else result += line.text;
        result += '\n';
    }
    return result;
}
}

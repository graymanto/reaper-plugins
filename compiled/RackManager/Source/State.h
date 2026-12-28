#pragma once
#include "../Core/Sequence.h"
#include <juce_data_structures/juce_data_structures.h>

// Saving and loading. Loading treats the data as untrusted: projects get damaged and hand-edited.
namespace rack {
constexpr int stateVersion = 1;
constexpr Tick longestLoop = barsToTicks(256, 16, 4);

inline juce::String blocksToText(const Blocks& blocks) {
    juce::StringArray list;
    for (const auto& b : blocks.all()) list.add(juce::String(juce::int64(b.start)) + ":" + juce::String(juce::int64(b.end)));
    return list.joinIntoString(" ");
}
inline Blocks blocksFromText(const juce::String& source, int pattern) {
    std::vector<Block> blocks;
    for (const auto& text : juce::StringArray::fromTokens(source, " ", ""))
        if (text.containsChar(':') && blocks.size() < 8192)
            blocks.push_back({ text.upToFirstOccurrenceOf(":", false, false).getLargeIntValue(),
                               text.fromFirstOccurrenceOf(":", false, false).getLargeIntValue() });
    return Blocks::fromUntrusted(blocks, pattern == songPattern ? songTicks : longestLoop);
}

inline juce::ValueTree toTree(const Sequence& s) {
    juce::ValueTree root("RackManager");
    root.setProperty("version", stateVersion, nullptr);
    root.setProperty("origin", juce::int64(s.origin), nullptr);
    root.setProperty("length", juce::int64(s.length), nullptr);
    root.setProperty("grid", juce::int64(s.grid), nullptr);
    root.setProperty("numerator", s.numerator, nullptr);
    root.setProperty("denominator", s.denominator, nullptr);
    root.setProperty("open", s.pattern, nullptr);
    root.setProperty("openName", juce::String(juce::CharPointer_UTF8(s.patternName.c_str())), nullptr);
    root.setProperty("switchAtBar", s.switchAtBar, nullptr);
    root.setProperty("playTimeline", s.playSong, nullptr);
    root.setProperty("chainSource", int(s.chainSource), nullptr);
    root.setProperty("chainMacro", s.chainMacro, nullptr);
    root.setProperty("chainFadeMs", s.chainFadeMs, nullptr);
    root.setProperty("constantPower", s.constantPower, nullptr);
    root.setProperty("chainAt", s.chainAt, nullptr);
    for (const auto& c : s.chains) {
        juce::ValueTree node("Chain");
        const std::pair<const char*, juce::var> properties[] {
            { "slot", c.number }, { "fx", juce::String(juce::CharPointer_UTF8(c.fxGuid.c_str())) },
            { "name", juce::String(juce::CharPointer_UTF8(c.name.c_str())) }, { "colour", juce::int64(c.colour) },
            { "level", c.level }, { "attached", c.attached } };
        for (const auto& [name, value] : properties) node.setProperty(name, value, nullptr);
        root.addChild(node, -1, nullptr);
    }
    for (const auto& lane : s.lanes) {
        juce::ValueTree node("Lane");
        const std::pair<const char*, juce::var> properties[] {
            { "output", lane.output }, { "fx", juce::String(juce::CharPointer_UTF8(lane.fxGuid.c_str())) },
            { "fxName", juce::String(juce::CharPointer_UTF8(lane.fxName.c_str())) },
            { "alias", juce::String(juce::CharPointer_UTF8(lane.alias.c_str())) },
            { "colour", juce::int64(lane.colour) }, { "mute", lane.mute }, { "solo", lane.solo },
            { "restingOff", lane.restingOff }, { "restingWet", lane.restingWet }, { "attached", lane.attached },
            { "switching", int(lane.switching) }, { "fadeMs", lane.fadeMs }, { "length", juce::int64(lane.length) },
            { "blocks", blocksToText(lane.blocks) } };
        for (const auto& [name, value] : properties) node.setProperty(name, value, nullptr);
        root.addChild(node, -1, nullptr);
    }
    for (const auto& other : s.others) {
        juce::ValueTree node("Pattern");
        const std::pair<const char*, juce::var> properties[] {
            { "number", other.number }, { "name", juce::String(juce::CharPointer_UTF8(other.name.c_str())) },
            { "length", juce::int64(other.length) }, { "numerator", other.numerator }, { "denominator", other.denominator }, { "chainAt", other.chainAt } };
        for (const auto& [name, value] : properties) node.setProperty(name, value, nullptr);
        for (const auto& part : other.parts) {
            juce::ValueTree child("Part");
            child.setProperty("output", part.output, nullptr);
            child.setProperty("length", juce::int64(part.length), nullptr);
            child.setProperty("blocks", blocksToText(part.blocks), nullptr);
            node.addChild(child, -1, nullptr);
        }
        root.addChild(node, -1, nullptr);
    }
    for (int m = 0; m < maxMacros; ++m) {
        const auto& macro = s.macros[std::size_t(m)];
        if (macro == Macro()) continue;
        juce::ValueTree node("Macro");
        node.setProperty("index", m, nullptr);
        node.setProperty("name", juce::String(juce::CharPointer_UTF8(macro.name.c_str())), nullptr);
        for (const auto& t : macro.targets) {
            juce::ValueTree child("Target");
            const std::pair<const char*, juce::var> properties[] {
                { "output", t.output }, { "fx", juce::String(juce::CharPointer_UTF8(t.fxGuid.c_str())) },
                { "fxName", juce::String(juce::CharPointer_UTF8(t.fxName.c_str())) },
                { "paramName", juce::String(juce::CharPointer_UTF8(t.paramName.c_str())) }, { "param", t.param },
                { "from", t.from }, { "to", t.to }, { "curve", t.curve }, { "attached", t.attached } };
            for (const auto& [name, value] : properties) child.setProperty(name, value, nullptr);
            node.addChild(child, -1, nullptr);
        }
        root.addChild(node, -1, nullptr);
    }
    root.addChild(juce::ValueTree("End"), -1, nullptr); // missing if the data was cut short
    return root;
}

inline bool fromTree(const juce::ValueTree& root, Sequence& result) {
    if (!root.hasType("RackManager") || int(root["version"]) != stateVersion
        || !root.getChild(root.getNumChildren() - 1).hasType("End")) return false;
    const auto number = [](const juce::var& v, double low, double high, double fallback) {
        const double d = v.isVoid() ? fallback : double(v);
        return std::isfinite(d) ? juce::jlimit(low, high, d) : fallback;
    };
    Sequence s;
    s.origin = Tick(number(root["origin"], -1e12, 1e12, 0));
    s.length = Tick(number(root["length"], 1, double(longestLoop), double(s.length)));
    s.grid = Tick(number(root["grid"], 1, double(longestLoop), double(s.grid)));
    s.numerator = int(number(root["numerator"], 1, 64, 4));
    s.denominator = int(number(root["denominator"], 1, 64, 4));
    s.pattern = int(number(root["open"], 0, songPattern, 0));
    if (s.pattern == songPattern) s.length = songTicks;
    s.playSong = root.getProperty("playTimeline", true);
    s.patternName = root["openName"].toString().substring(0, 200).toStdString();
    s.switchAtBar = root.getProperty("switchAtBar", true);
    s.chainSource = ChainSource(int(number(root["chainSource"], 0, 2, 0)));
    s.chainMacro = int(number(root["chainMacro"], 0, maxMacros - 1, 0));
    s.chainFadeMs = number(root["chainFadeMs"], 0, 10000, 20);
    s.constantPower = root["constantPower"];
    s.chainAt = number(root["chainAt"], 1, maxChains, 1);
    for (const auto& node : root) {
        Chain c;
        c.number = int(node.getProperty("slot", -1));
        if (!node.hasType("Chain") || c.number < 0 || c.number >= maxChains
            || std::any_of(s.chains.begin(), s.chains.end(), [&](const Chain& other) { return other.number == c.number; })) continue;
        c.fxGuid = node["fx"].toString().toStdString();
        c.name = node["name"].toString().substring(0, 200).toStdString();
        c.colour = std::uint32_t(juce::int64(node["colour"])) | 0xff000000u;
        c.level = number(node["level"], 0, 1, 1);
        c.attached = node["attached"];
        s.chains.push_back(std::move(c));
    }
    std::sort(s.chains.begin(), s.chains.end(), [](const Chain& a, const Chain& b) { return a.number < b.number; });
    std::array<bool, maxLanes> taken {};
    for (const auto& node : root) {
        Lane lane;
        lane.output = int(node.getProperty("output", -1));
        if (!node.hasType("Lane") || lane.output < 0 || lane.output >= maxLanes || taken[size_t(lane.output)]) continue;
        taken[size_t(lane.output)] = true;
        lane.fxGuid = node["fx"].toString().toStdString();
        lane.fxName = node["fxName"].toString().substring(0, 200).toStdString();
        lane.alias = node["alias"].toString().substring(0, 200).toStdString();
        lane.colour = std::uint32_t(juce::int64(node["colour"])) | 0xff000000u;
        lane.mute = node["mute"];
        lane.solo = node["solo"];
        lane.restingOff = node["restingOff"];
        lane.restingWet = number(node["restingWet"], 0, 1, 1);
        lane.attached = node["attached"];
        lane.switching = int(node["switching"]) == 1 ? Switching::wetFade : Switching::bypass;
        lane.fadeMs = number(node["fadeMs"], 0, 10000, 20);
        lane.length = Tick(number(node["length"], 0, double(longestLoop), 0));
        lane.blocks = blocksFromText(node["blocks"].toString(), s.pattern);
        s.lanes.push_back(std::move(lane));
    }
    for (const auto& node : root) {
        Pattern p;
        p.number = int(node.getProperty("number", -1));
        if (!node.hasType("Pattern") || p.number < 0 || p.number > songPattern || s.hasPattern(p.number)) continue;
        p.name = node["name"].toString().substring(0, 200).toStdString();
        p.length = p.number == songPattern ? songTicks : Tick(number(node["length"], 1, double(longestLoop), double(barsToTicks(4, 4, 4))));
        p.numerator = int(number(node["numerator"], 1, 64, 4));
        p.denominator = int(number(node["denominator"], 1, 64, 4));
        p.chainAt = number(node["chainAt"], 1, maxChains, 1);
        std::array<bool, maxLanes> has {};
        for (const auto& child : node) {
            const int output = int(child.getProperty("output", -1));
            if (!child.hasType("Part") || output < 0 || output >= maxLanes || has[std::size_t(output)]) continue;
            has[std::size_t(output)] = true;
            p.parts.push_back({ output, Tick(number(child["length"], 0, double(longestLoop), 0)), blocksFromText(child["blocks"].toString(), p.number) });
        }
        s.others.push_back(std::move(p));
    }
    std::sort(s.others.begin(), s.others.end(), [](const Pattern& a, const Pattern& b) { return a.number < b.number; });
    if (s.pattern == songPattern && s.others.empty()) { // damaged: there is always a pattern
        s.others.push_back({ 0, {}, barsToTicks(4, 4, 4), 4, 4, {} });
    }
    std::array<bool, maxTargets> used {};
    for (const auto& node : root) {
        const int index = int(node.getProperty("index", -1));
        if (!node.hasType("Macro") || index < 0 || index >= maxMacros) continue;
        auto& macro = s.macros[std::size_t(index)];
        macro.name = node["name"].toString().substring(0, 200).toStdString();
        for (const auto& child : node) {
            Target t;
            t.output = int(child.getProperty("output", -1));
            if (!child.hasType("Target") || t.output < 0 || t.output >= maxTargets || used[std::size_t(t.output)]) continue;
            used[std::size_t(t.output)] = true;
            t.fxGuid = child["fx"].toString().toStdString();
            t.fxName = child["fxName"].toString().substring(0, 200).toStdString();
            t.paramName = child["paramName"].toString().substring(0, 200).toStdString();
            t.param = int(child.getProperty("param", -1));
            t.from = number(child["from"], 0, 1, 0);
            t.to = number(child["to"], 0, 1, 1);
            t.curve = number(child["curve"], -1, 1, 0);
            t.attached = child["attached"];
            macro.targets.push_back(std::move(t));
        }
    }
    result = std::move(s);
    return true;
}
}

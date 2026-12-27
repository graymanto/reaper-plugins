#pragma once
#include "../Core/Sequence.h"
#include <juce_data_structures/juce_data_structures.h>

// Saving and loading. Loading treats the data as untrusted: projects get damaged and hand-edited.
namespace rack {
constexpr int stateVersion = 1;
constexpr Tick longestLoop = barsToTicks(256, 16, 4);

inline juce::ValueTree toTree(const Sequence& s) {
    juce::ValueTree root("RackManager");
    root.setProperty("version", stateVersion, nullptr);
    root.setProperty("origin", juce::int64(s.origin), nullptr);
    root.setProperty("length", juce::int64(s.length), nullptr);
    root.setProperty("grid", juce::int64(s.grid), nullptr);
    root.setProperty("numerator", s.numerator, nullptr);
    root.setProperty("denominator", s.denominator, nullptr);
    for (const auto& lane : s.lanes) {
        juce::ValueTree node("Lane");
        juce::StringArray blocks;
        for (const auto& b : lane.blocks.all()) blocks.add(juce::String(juce::int64(b.start)) + ":" + juce::String(juce::int64(b.end)));
        const std::pair<const char*, juce::var> properties[] {
            { "output", lane.output }, { "fx", juce::String(juce::CharPointer_UTF8(lane.fxGuid.c_str())) },
            { "fxName", juce::String(juce::CharPointer_UTF8(lane.fxName.c_str())) },
            { "alias", juce::String(juce::CharPointer_UTF8(lane.alias.c_str())) },
            { "colour", juce::int64(lane.colour) }, { "mute", lane.mute }, { "solo", lane.solo },
            { "restingOff", lane.restingOff }, { "restingWet", lane.restingWet }, { "attached", lane.attached },
            { "switching", int(lane.switching) }, { "fadeMs", lane.fadeMs }, { "length", juce::int64(lane.length) },
            { "blocks", blocks.joinIntoString(" ") } };
        for (const auto& [name, value] : properties) node.setProperty(name, value, nullptr);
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
        std::vector<Block> blocks;
        for (const auto& text : juce::StringArray::fromTokens(node["blocks"].toString(), " ", ""))
            if (text.containsChar(':') && blocks.size() < 8192)
                blocks.push_back({ text.upToFirstOccurrenceOf(":", false, false).getLargeIntValue(),
                                   text.fromFirstOccurrenceOf(":", false, false).getLargeIntValue() });
        lane.blocks = Blocks::fromUntrusted(blocks, longestLoop);
        s.lanes.push_back(std::move(lane));
    }
    result = std::move(s);
    return true;
}
}

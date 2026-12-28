#pragma once
#include <cstdint>
#include <string>

// Parallel chains: REAPER containers side by side, mixed by their wet levels.
// Nothing here depends on JUCE or REAPER.
namespace rack {
constexpr int maxChains = 8; // fixed, because automation stores the Chain parameter as a fraction of it

struct Chain {
    int number = 0;            // which plugin output drives its level; never changes, because automation refers to it
    std::string fxGuid, name;  // the container
    std::uint32_t colour = 0xff6ac8b2;
    double level = 1;          // on top of the blend
    bool attached = false;     // we own a REAPER link to its wet level
    bool operator==(const Chain&) const = default;
};

// Chain 1's output is upside down, so that with Rack Manager offline you hear it alone, not silence.
constexpr bool chainFlipped(int number) noexcept { return number == 0; }

// What moves the blend. A position of 1 is all of chain 1, and 1.5 is halfway from it to chain 2.
enum class ChainSource : int { selector, macro, pattern };
}

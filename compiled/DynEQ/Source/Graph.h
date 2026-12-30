#pragma once
#include "Processor.h"
#include "../Core/Room.h"
#include "../../Shared/Controls.h"
#include <juce_dsp/juce_dsp.h>

// How loud each frequency is, from the last moments of a Tap.
class Spectrum {
public:
    static constexpr int points = 360;
    static double freqOf(double point) { return eq::lowest * std::pow(eq::highest / eq::lowest, point / (points - 1)); }
    void read(const Tap&, double rate);
    const std::array<float, points>& levels() const { return shown; }  // dB, where a full sine is 0
    bool heard() const { return alive; }
    void frame(eq::Room::Frame&, double rate, double q) const;         // for making room
private:
    static constexpr int order = 13, window = 1 << order;
    juce::dsp::FFT fft { order };
    std::vector<float> work = std::vector<float>(size_t(window) * 2), power = std::vector<float>(size_t(window) / 2);
    std::array<float, points> shown = [] { std::array<float, points> a; a.fill(-120); return a; }();
    std::array<float, points> rough {};
    int last = -1, still = 100;
    bool alive = false;
};

// The curve and its bands, over what is sounding.
class Graph final : public juce::Component {
public:
    explicit Graph(DynEqProcessor&);
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { over = {}; repaint(); }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void showMenu(int band);
    std::function<void()> onSelect;
    void say(const juce::String&, bool bad = false); // a passing message
    juce::String strip; double stripDone = -1;       // a lasting one, with how far along it is
    float recent(int band) const { return peaks[size_t(band)]; } // the loudest it heard lately, dB
    float fitting(int band) const;                    // a threshold that suits it
    Spectrum before, after, other;
    // For tests: where a band's handles are
    juce::Point<float> spotOf(int band) const; juce::Point<float> rangeSpotOf(int band) const;
private:
    enum class Part { none, main, range };
    struct Hit { int band = -1; Part part = Part::none; bool operator==(const Hit&) const = default; };
    Hit hitAt(juce::Point<float>) const;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced(1).withTrimmedBottom(20); }
    float xOf(double hz) const; double freqAt(float x) const;
    float yOf(double db) const; double gainAt(float y) const;
    juce::Rectangle<int> spreadButton() const { return { getWidth() - 74, 10, 64, 22 }; }
    void drawSpectrum(juce::Graphics&, const Spectrum&, juce::Colour, float fill, float line) const;
    juce::Path curve(const std::function<double(double)>&) const;
    DynEqProcessor& processor;
    Hit over, held;
    eq::Band start;
    juce::Point<float> slow;       // how far a held handle has moved, less when Shift is down
    juce::Point<float> lastAt;
    std::array<float, eq::maxBands> peaks {};
    juce::String message; bool messageBad = false; juce::uint32 messageUntil = 0;
    std::vector<juce::AudioParameterFloat*> gestures;
};

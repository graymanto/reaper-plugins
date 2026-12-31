#pragma once
#include "ProjectKey.h"
#include "Song.h"

// The project's key, and the chords and scales on its two tracks. Where there is no scale on the track, the project's key counts.
class ProjectSong final {
public:
    ProjectSong();
    ~ProjectSong();
    // Message thread
    void connect(Steinberg::FUnknown*);
    void poll();                                    // looks at the project. A few times a second is enough
    std::optional<notes::Scale> base() const { return unpack(baseKey.load()); }  // the project's key
    bool onTrack() const { return here.load(); }    // the key comes from the Scales track
    const song::Song& song() const { return model; }
    void setKey(const notes::Scale&);               // the scale at the cursor if the track has one there, or else the project's key
    void save(juce::XmlElement&) const;
    void load(const juce::XmlElement&);
    ProjectKey project;

    // Any thread: what counts at the play cursor, or at the edit cursor while stopped
    std::optional<notes::Scale> key() const { return unpack(shownKey.load()); }
    std::optional<song::Chord> chord() const { const int c = shownChord.load(); return c ? std::optional(song::Chord { c & 15, c >> 4 & 63, (c >> 10 & 15) - 1 }) : std::nullopt; }
    // Audio thread. live() first, once a block.
    const song::Song& live();
    std::optional<notes::Scale> keyAt(bool playing, double beat) const { if (!playing) return key(); if (const auto* p = song::partAt(audio.scales, beat)) return p->what; return base(); }
    std::optional<song::Chord> chordAt(bool playing, double beat) const { if (!playing) return chord(); if (const auto* p = song::partAt(audio.chords, beat)) return p->what; return {}; }
private:
    struct Api;
    std::unique_ptr<Api> api;
    static unsigned pack(const std::optional<notes::Scale>& s) { return s ? unsigned(s->root) << 12 | s->mask : 0; }
    static std::optional<notes::Scale> unpack(unsigned v) { return v ? std::optional(notes::Scale { int(v >> 12), v & 0xfff }) : std::nullopt; }
    void show(double beat);
    void publish();
    song::Song model, shared, audio;                // message thread, behind the lock, audio thread
    juce::SpinLock lock;                            // held only for a copy
    std::atomic<int> version { 0 }, shownChord { 0 };
    int liveVersion = 0, sinceLook = 0, lastCount = -1;
    void* lastProject = nullptr;
    std::atomic<unsigned> baseKey { 0 }, shownKey { 0 };
    std::atomic<bool> here { false };
};

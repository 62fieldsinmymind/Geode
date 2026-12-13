#pragma once
// Chord / scale tables for Geode. Pure C++ (no JUCE) so the DSP can be unit-tested.

#include <array>
#include <vector>

namespace geode
{
struct ChordDef
{
    const char* name;
    std::vector<int> intervals; // semitones above the root
};

inline const std::vector<ChordDef>& chordTable()
{
    static const std::vector<ChordDef> table {
        { "Major",            { 0, 4, 7 } },
        { "Minor",            { 0, 3, 7 } },
        { "Sus2",             { 0, 2, 7 } },
        { "Sus4",             { 0, 5, 7 } },
        { "Major 7",          { 0, 4, 7, 11 } },
        { "Minor 7",          { 0, 3, 7, 10 } },
        { "Dominant 7",       { 0, 4, 7, 10 } },
        { "Add 9",            { 0, 4, 7, 14 } },
        { "Major 9",          { 0, 4, 7, 11, 14 } },
        { "Minor 9",          { 0, 3, 7, 10, 14 } },
        { "Minor 11",         { 0, 3, 7, 10, 14, 17 } },
        { "Power",            { 0, 7, 12 } },
        { "Diminished",       { 0, 3, 6 } },
        { "Augmented",        { 0, 4, 8 } },
        { "Major Pentatonic", { 0, 2, 4, 7, 9 } },
        { "Minor Pentatonic", { 0, 3, 5, 7, 10 } },
        { "Major Scale",      { 0, 2, 4, 5, 7, 9, 11 } },
        { "Natural Minor",    { 0, 2, 3, 5, 7, 8, 10 } },
        { "Dorian",           { 0, 2, 3, 5, 7, 9, 10 } },
        { "Lydian",           { 0, 2, 4, 6, 7, 9, 11 } },
        { "Whole Tone",       { 0, 2, 4, 6, 8, 10 } },
    };
    return table;
}

inline const std::array<const char*, 12>& noteNames()
{
    static const std::array<const char*, 12> names { "C", "C#", "D", "D#", "E", "F",
                                                     "F#", "G", "G#", "A", "A#", "B" };
    return names;
}

/** Builds the list of MIDI notes the resonators should be tuned to.
    rootPc: 0..11, octave: 1..6 (C3 = MIDI 48 when octave == 3), layers: 1..3 */
inline void buildChordNotes (int rootPc, int chordIndex, int octave, int layers, std::vector<int>& notes)
{
    const auto& table = chordTable();
    if (chordIndex < 0 || chordIndex >= (int) table.size())
        chordIndex = 0;

    notes.clear(); // keeps capacity: no allocation on the audio thread once reserved
    const int base = 12 * (octave + 1) + rootPc;
    for (int layer = 0; layer < layers; ++layer)
        for (int iv : table[(size_t) chordIndex].intervals)
            notes.push_back (base + iv + 12 * layer);
}

inline std::vector<int> buildChordNotes (int rootPc, int chordIndex, int octave, int layers)
{
    std::vector<int> notes;
    buildChordNotes (rootPc, chordIndex, octave, layers, notes);
    return notes;
}

/** Layers held MIDI notes the same way the chord mode does. */
inline void buildMidiNotes (const std::vector<int>& held, int layers, std::vector<int>& notes)
{
    notes.clear();
    for (int layer = 0; layer < layers; ++layer)
        for (int n : held)
            notes.push_back (n + 12 * layer);
}
} // namespace geode

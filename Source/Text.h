#pragma once

#include <juce_core/juce_core.h>

/** Text with accents (the UI is in Spanish). juce::String reads a plain const char* as ASCII, so every
    literal with a non-ASCII character goes through UTF-8 explicitly: "tamaño"_u, or utf8 (ptr). */
inline juce::String operator""_u (const char* text, size_t length) { return juce::String::fromUTF8 (text, (int) length); }
inline juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }

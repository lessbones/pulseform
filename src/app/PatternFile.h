#pragma once

#include <juce_core/juce_core.h>
#include "core/Pattern.h"

namespace pulseform {

struct PatternDocument {
    juce::String name { "Untitled pattern" };
    Pattern pattern;
};

juce::String text(std::string_view);
juce::String patternJson(const PatternDocument&);
juce::Result parsePattern(const juce::String&, PatternDocument&);

} // namespace pulseform

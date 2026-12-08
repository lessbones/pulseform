#pragma once

#include "core/Pattern.h"
#include <juce_core/juce_core.h>

namespace pulseform {

juce::Result exportAudio(Pattern pattern, const juce::File& destination, bool includeTail);

} // namespace pulseform

#pragma once

#include "JuceHeader.h"

/** Loads embedded PNGs from the InstrumentImages binary-data target (no BinaryData.h include in callers). */
juce::Image loadInstrumentImageByResourceName(const char* resourceNameUtf8);

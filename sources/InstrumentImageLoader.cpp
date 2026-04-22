#include "InstrumentImageLoader.h"

namespace InstrumentImages
{
    const char* getNamedResource(const char* resourceNameUTF8, int& dataSizeInBytes);
}

juce::Image loadInstrumentImageByResourceName(const char* resourceNameUtf8)
{
    int numBytes = 0;
    const char* data = InstrumentImages::getNamedResource(resourceNameUtf8, numBytes);
    if (data == nullptr || numBytes <= 0)
        return {};

    // JUCE tutorial pattern: ImageCache::getFromMemory(BinaryData::x_png, x_pngSize)
    juce::Image img = juce::ImageCache::getFromMemory(data, numBytes);
    if (!img.isValid())
        return {};

    const int w = img.getWidth();
    const int h = img.getHeight();
    if (w <= 0 || h <= 0)
        return img;

    constexpr int minSide = 280;
    if (juce::jmin(w, h) < minSide)
    {
        const float s = (float) minSide / (float) juce::jmin(w, h);
        img = img.rescaled(juce::roundToInt((float) w * s), juce::roundToInt((float) h * s),
                           juce::Graphics::ResamplingQuality::highResamplingQuality);
    }
    return img;
}

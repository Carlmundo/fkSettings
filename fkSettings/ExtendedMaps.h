#pragma once

// Keep identical in fkSettings and wkExtendedOptions (shared/ExtendedMaps.h).
namespace ExtendedMaps
{
    constexpr int StandardWidth = 1920, StandardHeight = 696;
    constexpr int MaximumWidth = StandardWidth * 4, MaximumHeight = StandardHeight * 4;
    constexpr unsigned MaximumFileSize = 32 * 1024 * 1024;

    inline bool Supported(unsigned width, unsigned height)
    {
        // The fourth IMG is a bit-packed mask at one eighth of each dimension.
        return width >= 640 && width <= MaximumWidth && width % 8 == 0 &&
            height >= 480 && height <= MaximumHeight && height % 8 == 0;
    }
}

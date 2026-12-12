#pragma once

// Kept identical in fkSettings and wkExtendedOptions (shared/LargeMapDimensions.h).
namespace LargeMapDimensions
{
    constexpr int StandardWidth = 1920, StandardHeight = 696;
    constexpr int MaximumWidth = StandardWidth * 8, MaximumHeight = StandardHeight * 8;
    constexpr unsigned MaximumFileSize = 128 * 1024 * 1024;

    inline bool Supported(unsigned width, unsigned height)
    {
        // The fourth IMG is an eighth-scale, bit-packed terrain mask.
        return width >= 640 && width <= MaximumWidth && width % 8 == 0 &&
            height >= 480 && height <= MaximumHeight && height % 8 == 0;
    }
}

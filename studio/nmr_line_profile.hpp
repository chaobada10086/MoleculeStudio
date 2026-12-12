#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace studio_nmr_profile {

// Display broadening uses a fixed 1 Hz FWHM. It is separate from predictions of
// chemical shift, integration, and coupling.
inline double halfWidthPpm(double nucleusMHz) {
    return 0.5 / nucleusMHz;
}

inline double lorentzian(double deltaPpm, double halfWidth) {
    const double offset = deltaPpm / halfWidth;
    return 1.0 / (1.0 + offset * offset);
}

template<class Lines>
std::vector<double> sampleFractions(double low, double high, int intervals,
                                    const Lines& lines, double halfWidth) {
    // Include the center and shoulders even when the peak spans less than one
    // sample interval. Otherwise linear interpolation broadens it to a pixel.
    constexpr double offsets[] = {-4.0, -2.0, -1.0, -0.5, 0.0, 0.5, 1.0, 2.0, 4.0};
    std::vector<double> positions;
    positions.reserve(std::size_t(intervals) + 1 + lines.size() * (sizeof(offsets) / sizeof(offsets[0])));
    for (int i = 0; i <= intervals; ++i) positions.push_back(double(i) / intervals);
    const double span = high - low;
    for (const auto& line : lines) {
        for (double offset : offsets) {
            const double ppm = line.ppm + offset * halfWidth;
            if (ppm > low && ppm < high) positions.push_back((high - ppm) / span);
        }
    }
    std::sort(positions.begin(), positions.end());
    positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
    return positions;
}

} // namespace studio_nmr_profile

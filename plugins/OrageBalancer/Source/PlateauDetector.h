#pragma once

#include "AnalysisSnapshot.h"
#include "TargetSettings.h"
#include <array>

namespace plf
{

// Rilevatore di sezione statica ("plateau") puramente informativo:
// misura da quanto tempo il Short-Term LUFS e le 5 bande principali restano entro un intervallo ristretto.
class PlateauDetector
{
public:
    PlateauDetector() = default;

    void reset();

    void update(double dtSeconds,
                double shortTermLufs,
                const std::array<double, 5>& bandsPct,
                bool bandsValid,
                const TargetSettings& settings);

    void writeToSnapshot(AnalysisSnapshot& out, const TargetSettings& settings) const;

private:
    bool   tracking = false;
    double elapsed  = 0.0;

    double minLufs = 0.0, maxLufs = 0.0;
    std::array<double, 5> minBand{};
    std::array<double, 5> maxBand{};
};

} // namespace plf

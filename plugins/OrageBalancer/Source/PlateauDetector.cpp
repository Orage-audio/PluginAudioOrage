#include "PlateauDetector.h"
#include <algorithm>
#include <cmath>

namespace plf
{

void PlateauDetector::reset()
{
    tracking = false;
    elapsed  = 0.0;
    minLufs  = 0.0;
    maxLufs  = 0.0;
    minBand.fill(0.0);
    maxBand.fill(0.0);
}

void PlateauDetector::update(double dtSeconds,
                             double shortTermLufs,
                             const std::array<double, 5>& bandsPct,
                             bool bandsValid,
                             const TargetSettings& settings)
{
    if (dtSeconds <= 0.0)
        return;

    // Non accumulare tempo di plateau durante silenzio o passaggi sotto soglia programma
    if (!bandsValid || !std::isfinite(shortTermLufs) || shortTermLufs <= settings.bandGateLufs)
    {
        reset();
        return;
    }

    if (!tracking)
    {
        tracking = true;
        elapsed  = 0.0;
        minLufs  = maxLufs = shortTermLufs;
        minBand  = bandsPct;
        maxBand  = bandsPct;
        return;
    }

    const double newMinLufs = std::min(minLufs, shortTermLufs);
    const double newMaxLufs = std::max(maxLufs, shortTermLufs);
    bool withinBounds = ((newMaxLufs - newMinLufs) <= settings.plateauLufsTolDb);

    std::array<double, 5> newMinBand = minBand;
    std::array<double, 5> newMaxBand = maxBand;

    if (withinBounds)
    {
        for (size_t i = 0; i < 5; ++i)
        {
            newMinBand[i] = std::min(minBand[i], bandsPct[i]);
            newMaxBand[i] = std::max(maxBand[i], bandsPct[i]);
            if ((newMaxBand[i] - newMinBand[i]) > settings.plateauBandTolPct)
            {
                withinBounds = false;
                break;
            }
        }
    }

    if (withinBounds)
    {
        minLufs = newMinLufs;
        maxLufs = newMaxLufs;
        minBand = newMinBand;
        maxBand = newMaxBand;
        elapsed += dtSeconds;
    }
    else
    {
        // La sezione si è mossa in dinamica o spettro: riparti dal nuovo punto di riferimento
        elapsed  = 0.0;
        minLufs  = maxLufs = shortTermLufs;
        minBand  = bandsPct;
        maxBand  = bandsPct;
    }
}

void PlateauDetector::writeToSnapshot(AnalysisSnapshot& out, const TargetSettings& settings) const
{
    out.plateauSeconds = elapsed;
    if (!tracking || elapsed < settings.plateauYellowSeconds)
        out.plateauLight = TrafficLight::Inactive;
    else if (elapsed >= settings.plateauRedSeconds)
        out.plateauLight = TrafficLight::Red;
    else
        out.plateauLight = TrafficLight::Yellow;
}

} // namespace plf

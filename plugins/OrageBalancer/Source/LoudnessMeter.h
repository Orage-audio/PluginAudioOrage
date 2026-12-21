#pragma once

#include "AnalysisSnapshot.h"
#include <array>

namespace plf
{

// Misuratore di loudness conforme a ITU-R BS.1770-4 / EBU R128 ed EBU Tech 3342 (LRA).
// Tutte le strutture sono a dimensione fissa (zero allocazioni dinamiche dopo prepare).
class LoudnessMeter
{
public:
    LoudnessMeter() = default;

    // Inizializza i filtri K-weighting per la frequenza di campionamento corrente
    void prepare(double newSampleRate, bool monoInput);

    // Azzera tutte le misure integrate, lo storico e gli stati dei filtri
    void reset();

    // Elabora un blocco stereo (in caso di ingresso mono viene utilizzato solo il canale L)
    void processSamples(const float* left, const float* right, int numSamples);

    // Popola i campi loudness, LRA, min/max e storico a 60 s nello snapshot
    void writeToSnapshot(AnalysisSnapshot& out) const;

    double getShortTermLufs() const { return currentShortTermLufs; }

private:
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() { z1 = 0.0; z2 = 0.0; }

        double process(double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    struct HistogramBin
    {
        uint64_t count = 0;
        double   sumZ  = 0.0;
    };

    static constexpr int kShortTermBlocks = 30;  // 30 x 100 ms = 3.0 s
    static constexpr int kMomentaryBlocks = 4;   // 4 x 100 ms = 400 ms

    // Istogramma per Loudness Integrato: da -70.0 a +10.0 LUFS con passo 0.05 LU (1600 bin)
    static constexpr double kIntHistMinLu  = -70.0;
    static constexpr double kIntHistMaxLu  = 10.0;
    static constexpr double kIntHistStepLu = 0.05;
    static constexpr int    kIntHistBins   = 1600;

    // Istogramma per LRA (EBU Tech 3342): da -70.0 a +10.0 LUFS con passo 0.1 LU (800 bin)
    static constexpr double kLraHistMinLu  = -70.0;
    static constexpr double kLraHistMaxLu  = 10.0;
    static constexpr double kLraHistStepLu = 0.1;
    static constexpr int    kLraHistBins   = 800;

    void computeKWeightingCoefficients();
    void commitSubBlock();
    void updateIntegratedAndLra();

    static double energyToLufs(double z) noexcept;

    double sampleRate = 48000.0;
    bool   isMono     = false;

    // Due stadi biquad in cascata per canale (Stage 1 High-Shelf + Stage 2 RLB High-Pass)
    Biquad shelfL, shelfR;
    Biquad hpfL, hpfR;

    // Accumulatore del sotto-blocco corrente da 100 ms
    int    hopSamples = 4800;
    int    hopCounter = 0;
    double accumL2    = 0.0;
    double accumR2    = 0.0;

    // Ring buffer degli ultimi 30 sotto-blocchi da 100 ms
    std::array<double, kShortTermBlocks> subBlocks{};
    int      subBlockWriteIdx = 0;
    uint64_t totalSubBlocks   = 0;

    // Istogrammi a dimensione fissa per Integrated LUFS e LRA
    std::array<HistogramBin, kIntHistBins> intHist{};
    std::array<uint64_t, kLraHistBins>     lraHist{};
    uint64_t totalLraBlocks = 0;

    // Storico a scorrimento 60 secondi (600 punti da 100 ms)
    std::array<float, AnalysisSnapshot::kHistoryPoints> stHistory{};
    int stHistoryWriteIdx = 0;

    // Valori correnti calcolati
    double currentMomentaryLufs  = -std::numeric_limits<double>::infinity();
    double currentShortTermLufs  = -std::numeric_limits<double>::infinity();
    double currentIntegratedLufs = -std::numeric_limits<double>::infinity();
    double currentLraLu          = 0.0;
    double shortTermMin          = std::numeric_limits<double>::infinity();
    double shortTermMax          = -std::numeric_limits<double>::infinity();
    double activeAudioSeconds    = 0.0;
    double elapsedSeconds        = 0.0;
};

} // namespace plf

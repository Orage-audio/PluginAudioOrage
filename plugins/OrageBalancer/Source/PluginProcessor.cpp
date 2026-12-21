#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace plf
{

OrageBalancerAudioProcessor::OrageBalancerAudioProcessor(bool startBackgroundThread)
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      backgroundThreadEnabled(startBackgroundThread),
      fifoPreL(static_cast<size_t>(kFifoCapacity), 0.0f),
      fifoPreR(static_cast<size_t>(kFifoCapacity), 0.0f),
      fifoPostL(static_cast<size_t>(kFifoCapacity), 0.0f),
      fifoPostR(static_cast<size_t>(kFifoCapacity), 0.0f)
{
    setLatencySamples(0);

    loudnessMeter.prepare(currentSampleRate, false);
    preEqLoudnessMeter.prepare(currentSampleRate, false);
    truePeakMeter.prepare(currentSampleRate, false);
    bandAnalyzer.prepare(currentSampleRate, false);
    stereoAnalyzer.prepare(currentSampleRate, false);
    plateauDetector.reset();
    adaptiveEq.prepare(currentSampleRate, false);

    if (backgroundThreadEnabled)
    {
        analysisThread = std::make_unique<AnalysisThread>(*this);
        analysisThread->startThread(juce::Thread::Priority::normal);
    }
}

OrageBalancerAudioProcessor::~OrageBalancerAudioProcessor()
{
    if (analysisThread != nullptr)
    {
        analysisThread->signalThreadShouldExit();
        analysisThread->notify();
        analysisThread->stopThread(1500);
        analysisThread.reset();
    }
}

bool OrageBalancerAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();

    if (in != out)
        return false;

    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void OrageBalancerAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    setLatencySamples(0);

    const bool wasRunning = (analysisThread != nullptr && analysisThread->isThreadRunning());
    if (wasRunning)
    {
        analysisThread->signalThreadShouldExit();
        analysisThread->notify();
        analysisThread->stopThread(1500);
    }

    currentSampleRate = (sampleRate > 1000.0) ? sampleRate : 48000.0;
    monoMode          = (getTotalNumInputChannels() == 1);

    fifo.reset();
    std::fill(fifoPreL.begin(), fifoPreL.end(), 0.0f);
    std::fill(fifoPreR.begin(), fifoPreR.end(), 0.0f);
    std::fill(fifoPostL.begin(), fifoPostL.end(), 0.0f);
    std::fill(fifoPostR.begin(), fifoPostR.end(), 0.0f);

    loudnessMeter.prepare(currentSampleRate, monoMode);
    preEqLoudnessMeter.prepare(currentSampleRate, monoMode);
    truePeakMeter.prepare(currentSampleRate, monoMode);
    bandAnalyzer.prepare(currentSampleRate, monoMode);
    stereoAnalyzer.prepare(currentSampleRate, monoMode);
    const auto cfgNow = getSettingsCopy();
    plateauDetector.reset();
    adaptiveEq.prepare(currentSampleRate, monoMode, cfgNow.eqEnabled);
    adaptiveEq.updateCeilingForSettings(cfgNow);

    plateauTickAccumSec = 0.0;
    silenceAccumSec     = 0.0;
    processedResetGen   = resetGeneration.load(std::memory_order_acquire);
    processedResetEqGen = resetEqGeneration.load(std::memory_order_acquire);

    publishSnapshot(getSettingsCopy());

    if (wasRunning)
        analysisThread->startThread(juce::Thread::Priority::normal);
}

void OrageBalancerAudioProcessor::releaseResources()
{
}

void OrageBalancerAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midiMessages*/)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    bool playing = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            playHeadSeen.store(true, std::memory_order_relaxed);
            playing = pos->getIsPlaying();
        }
    }
    transportPlaying.store(playing, std::memory_order_relaxed);

    if (numSamples <= 0 || numChannels <= 0)
        return;

    const bool  eqActive       = eqEnabledAtomic.load(std::memory_order_relaxed);
    const bool  spectralActive = eqSpectralAtomic.load(std::memory_order_relaxed);
    const bool  dynamicsActive = eqDynamicsAtomic.load(std::memory_order_relaxed);
    const float amount01       = eqAmount01Atomic.load(std::memory_order_relaxed);

    const int toWrite = std::min(numSamples, fifo.getFreeSpace());
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;

    if (toWrite > 0)
    {
        fifo.prepareToWrite(toWrite, start1, size1, start2, size2);
        const float* dryL = buffer.getReadPointer(0);
        const float* dryR = (numChannels > 1) ? buffer.getReadPointer(1) : dryL;

        if (size1 > 0)
        {
            std::memcpy(fifoPreL.data() + start1, dryL, static_cast<size_t>(size1) * sizeof(float));
            std::memcpy(fifoPreR.data() + start1, dryR, static_cast<size_t>(size1) * sizeof(float));
        }
        if (size2 > 0)
        {
            std::memcpy(fifoPreL.data() + start2, dryL + size1, static_cast<size_t>(size2) * sizeof(float));
            std::memcpy(fifoPreR.data() + start2, dryR + size1, static_cast<size_t>(size2) * sizeof(float));
        }
    }

    if (eqActive || adaptiveEq.isBypassRampActive())
        adaptiveEq.processAudioBlock(buffer, eqActive, spectralActive, dynamicsActive, amount01);

    if (toWrite > 0)
    {
        const float* postL = buffer.getReadPointer(0);
        const float* postR = (numChannels > 1) ? buffer.getReadPointer(1) : postL;

        if (size1 > 0)
        {
            std::memcpy(fifoPostL.data() + start1, postL, static_cast<size_t>(size1) * sizeof(float));
            std::memcpy(fifoPostR.data() + start1, postR, static_cast<size_t>(size1) * sizeof(float));
        }
        if (size2 > 0)
        {
            std::memcpy(fifoPostL.data() + start2, postL + size1, static_cast<size_t>(size2) * sizeof(float));
            std::memcpy(fifoPostR.data() + start2, postR + size1, static_cast<size_t>(size2) * sizeof(float));
        }

        fifo.finishedWrite(size1 + size2);
    }
}

void OrageBalancerAudioProcessor::AnalysisThread::run()
{
    while (!threadShouldExit())
    {
        owner.drainFifoInternal();
        wait(15);
    }
}

void OrageBalancerAudioProcessor::drainAnalysisSynchronously()
{
    drainFifoInternal();
}

void OrageBalancerAudioProcessor::resetAllDspModules(bool alsoResetEq)
{
    loudnessMeter.reset();
    preEqLoudnessMeter.reset();
    truePeakMeter.reset();
    bandAnalyzer.reset();
    stereoAnalyzer.reset();
    plateauDetector.reset();
    plateauTickAccumSec = 0.0;
    silenceAccumSec     = 0.0;

    if (alsoResetEq)
        adaptiveEq.resetLearnedCurve();
}

void OrageBalancerAudioProcessor::drainFifoInternal()
{
    const TargetSettings cfg = getSettingsCopy();

    if (pendingCurveLoad.exchange(false, std::memory_order_acq_rel))
    {
        adaptiveEq.loadSavedCurve(cfg.eqSavedBandGainsDb, cfg.eqSavedAutoGainDb, cfg.eqSavedLoudnessTrimDb);
        publishSnapshot(cfg);
    }

    const uint64_t reqEqGen = resetEqGeneration.load(std::memory_order_acquire);
    if (reqEqGen != processedResetEqGen)
    {
        processedResetEqGen = reqEqGen;
        adaptiveEq.resetLearnedCurve();
        publishSnapshot(cfg);
    }

    const uint64_t reqResolveGen = reSolveGeneration.load(std::memory_order_acquire);
    if (reqResolveGen != processedReSolveGen)
    {
        processedReSolveGen = reqResolveGen;
        if (!cfg.eqLocked)
            adaptiveEq.reSolveForSettings(cfg);
        publishSnapshot(cfg);
    }

    const uint64_t reqGen = resetGeneration.load(std::memory_order_acquire);
    if (reqGen != processedResetGen)
    {
        processedResetGen = reqGen;
        resetAllDspModules(!cfg.eqLocked);

        const int stale = fifo.getNumReady();
        if (stale > 0)
        {
            int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
            fifo.prepareToRead(stale, s1, n1, s2, n2);
            fifo.finishedRead(n1 + n2);
        }

        publishSnapshot(cfg);
        return;
    }

    bool anyProcessed = false;
    const bool hasPlayHead  = playHeadSeen.load(std::memory_order_relaxed);
    const bool isPlayingNow = transportPlaying.load(std::memory_order_relaxed);
    const bool canLearnEq   = (!hasPlayHead || isPlayingNow);
    const double silenceThreshLin = std::pow(10.0, cfg.silenceThresholdDb / 20.0);

    while (fifo.getNumReady() > 0)
    {
        const int toRead = std::min(kChunkSize, fifo.getNumReady());
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToRead(toRead, start1, size1, start2, size2);

        const int count = size1 + size2;
        if (size1 > 0)
        {
            std::memcpy(chunkPreL.data(),  fifoPreL.data() + start1,  static_cast<size_t>(size1) * sizeof(float));
            std::memcpy(chunkPreR.data(),  fifoPreR.data() + start1,  static_cast<size_t>(size1) * sizeof(float));
            std::memcpy(chunkPostL.data(), fifoPostL.data() + start1, static_cast<size_t>(size1) * sizeof(float));
            std::memcpy(chunkPostR.data(), fifoPostR.data() + start1, static_cast<size_t>(size1) * sizeof(float));
        }
        if (size2 > 0)
        {
            std::memcpy(chunkPreL.data() + size1,  fifoPreL.data() + start2,  static_cast<size_t>(size2) * sizeof(float));
            std::memcpy(chunkPreR.data() + size1,  fifoPreR.data() + start2,  static_cast<size_t>(size2) * sizeof(float));
            std::memcpy(chunkPostL.data() + size1, fifoPostL.data() + start2, static_cast<size_t>(size2) * sizeof(float));
            std::memcpy(chunkPostR.data() + size1, fifoPostR.data() + start2, static_cast<size_t>(size2) * sizeof(float));
        }
        fifo.finishedRead(count);

        if (count <= 0)
            break;

        anyProcessed = true;

        float prePeakMax = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const float aL = std::abs(chunkPreL[static_cast<size_t>(i)]);
            const float aR = monoMode ? 0.0f : std::abs(chunkPreR[static_cast<size_t>(i)]);
            const float m  = std::max(aL, aR);
            if (m > prePeakMax) prePeakMax = m;
        }
        preEqLoudnessMeter.processSamples(chunkPreL.data(), chunkPreR.data(), count);
        adaptiveEq.processPreEqSamples(chunkPreL.data(), chunkPreR.data(), count,
                                       preEqLoudnessMeter.getShortTermLufs(),
                                       loudnessMeter.getShortTermLufs(),
                                       static_cast<double>(prePeakMax),
                                       canLearnEq, cfg);

        loudnessMeter.processSamples(chunkPostL.data(), chunkPostR.data(), count);
        truePeakMeter.processSamples(chunkPostL.data(), chunkPostR.data(), count, cfg.truePeakRedThreshold);
        const double stLufs = loudnessMeter.getShortTermLufs();
        bandAnalyzer.processSamples(chunkPostL.data(), chunkPostR.data(), count, stLufs, cfg);
        stereoAnalyzer.processSamples(chunkPostL.data(), chunkPostR.data(), count, cfg);

        float chunkMaxAbs = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const float aL = std::abs(chunkPostL[static_cast<size_t>(i)]);
            const float aR = monoMode ? 0.0f : std::abs(chunkPostR[static_cast<size_t>(i)]);
            const float m  = std::max(aL, aR);
            if (m > chunkMaxAbs) chunkMaxAbs = m;
        }

        const double chunkSec = static_cast<double>(count) / currentSampleRate;
        if (isPlayingNow && static_cast<double>(chunkMaxAbs) < silenceThreshLin)
            silenceAccumSec += chunkSec;
        else
            silenceAccumSec = 0.0;

        plateauTickAccumSec += chunkSec;
        while (plateauTickAccumSec >= 0.1)
        {
            plateauTickAccumSec -= 0.1;
            AnalysisSnapshot bandSnap;
            bandAnalyzer.writeToSnapshot(bandSnap, cfg.window);
            const std::array<double, 5> bandsPct = {
                bandSnap.subPct,
                bandSnap.bassiPct,
                bandSnap.lowMidPct,
                bandSnap.mediPct,
                bandSnap.ariaPct
            };
            plateauDetector.update(0.1, loudnessMeter.getShortTermLufs(), bandsPct, bandSnap.bandsValid, cfg);
        }
    }

    if (anyProcessed)
    {
        publishSnapshot(cfg);
    }
    else
    {
        const juce::SpinLock::ScopedLockType sl(snapshotLock);
        latestSnapshot.transportPlaying = isPlayingNow;
        if (!isPlayingNow)
        {
            silenceAccumSec = 0.0;
            latestSnapshot.silenceTailAlert = false;
            latestSnapshot.currentSilenceSeconds = 0.0;
        }
    }
}

void OrageBalancerAudioProcessor::publishSnapshot(const TargetSettings& cfg)
{
    AnalysisSnapshot snap;
    loudnessMeter.writeToSnapshot(snap);
    truePeakMeter.writeToSnapshot(snap);
    bandAnalyzer.writeToSnapshot(snap, cfg.window);
    stereoAnalyzer.writeToSnapshot(snap, cfg.window);
    plateauDetector.writeToSnapshot(snap, cfg);
    adaptiveEq.writeToSnapshot(snap, cfg);

    snap.transportPlaying      = transportPlaying.load(std::memory_order_relaxed);
    snap.currentSilenceSeconds = silenceAccumSec;
    snap.silenceTailAlert      = (snap.transportPlaying && silenceAccumSec >= cfg.silenceSeconds);

    const juce::SpinLock::ScopedLockType sl(snapshotLock);
    latestSnapshot = snap;
}

void OrageBalancerAudioProcessor::requestReset()
{
    resetGeneration.fetch_add(1, std::memory_order_release);
    if (analysisThread != nullptr)
        analysisThread->notify();
}

void OrageBalancerAudioProcessor::requestResetEqCurve()
{
    resetEqGeneration.fetch_add(1, std::memory_order_release);
    if (analysisThread != nullptr)
        analysisThread->notify();
}

TargetSettings OrageBalancerAudioProcessor::getSettingsCopy() const
{
    const juce::SpinLock::ScopedLockType sl(settingsLock);
    return settings;
}

void OrageBalancerAudioProcessor::updateSettings(const TargetSettings& newSettings)
{
    bool targetChanged = false;
    {
        const juce::SpinLock::ScopedLockType sl(settingsLock);
        targetChanged = (settings.referenceCurve != newSettings.referenceCurve
                      || std::abs(settings.subGreenMin - newSettings.subGreenMin) > 0.01
                      || std::abs(settings.subGreenMax - newSettings.subGreenMax) > 0.01
                      || std::abs(settings.under250GreenMin - newSettings.under250GreenMin) > 0.01
                      || std::abs(settings.under250GreenMax - newSettings.under250GreenMax) > 0.01
                      || std::abs(settings.eqMaxGainDb - newSettings.eqMaxGainDb) > 0.01);
        settings = newSettings;
    }
    eqEnabledAtomic.store(newSettings.eqEnabled, std::memory_order_relaxed);
    eqSpectralAtomic.store(newSettings.eqSpectralEnabled, std::memory_order_relaxed);
    eqDynamicsAtomic.store(newSettings.eqDynamicsEnabled, std::memory_order_relaxed);
    eqAmount01Atomic.store(static_cast<float>(juce::jlimit(0.0, 1.0, newSettings.eqAmountPct / 100.0)),
                           std::memory_order_relaxed);
    adaptiveEq.updateCeilingForSettings(newSettings);
    if (targetChanged)
    {
        reSolveGeneration.fetch_add(1, std::memory_order_release);
        if (analysisThread != nullptr)
            analysisThread->notify();
        else if (!newSettings.eqLocked)
            adaptiveEq.reSolveForSettings(newSettings);
    }
    publishSnapshot(newSettings);
}

AnalysisSnapshot OrageBalancerAudioProcessor::getSnapshotCopy() const
{
    const juce::SpinLock::ScopedLockType sl(snapshotLock);
    return latestSnapshot;
}

void OrageBalancerAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    TargetSettings cfg = getSettingsCopy();
    cfg.eqSavedBandGainsDb    = adaptiveEq.getLearnedBandGainsDb();
    cfg.eqSavedAutoGainDb     = adaptiveEq.getLearnedAutoGainDb();
    cfg.eqSavedLoudnessTrimDb = adaptiveEq.getLearnedLoudnessTrimDb();
    if (auto xml = cfg.toXml())
        copyXmlToBinary(*xml, destData);
}

void OrageBalancerAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    if (auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        TargetSettings loaded = getSettingsCopy();
        loaded.fromXml(*xml);
        updateSettings(loaded);
        pendingCurveLoad.store(true, std::memory_order_release);
        if (!backgroundThreadEnabled)
            adaptiveEq.loadSavedCurve(loaded.eqSavedBandGainsDb, loaded.eqSavedAutoGainDb, loaded.eqSavedLoudnessTrimDb);
        publishSnapshot(loaded);
    }
}

juce::String OrageBalancerAudioProcessor::formatReportText(const AnalysisSnapshot& snap, const TargetSettings& cfg)
{
    auto fmtVal = [](double val, int decimals, const juce::String& unit) -> juce::String
    {
        if (!std::isfinite(val))
            return "-inf " + unit;
        return juce::String(val, decimals) + " " + unit;
    };

    auto fmtTime = [](double sec) -> juce::String
    {
        const int total = std::max(0, static_cast<int>(std::floor(sec)));
        const int m = total / 60;
        const int s = total % 60;
        return juce::String::formatted("%02d:%02d", m, s);
    };

    const juce::String modeStr = (cfg.mode == Mode::Master) ? "MASTER (dopo limiter)" : "MIX (prima del limiter)";
    juce::String winStr = "10 s";
    if (cfg.window == IntegrationWindow::Sec3) winStr = "3 s";
    else if (cfg.window == IntegrationWindow::SinceReset) winStr = "Dall'ultimo reset";

    const bool programActive = std::isfinite(snap.shortTermLufs) && snap.shortTermLufs > cfg.bandGateLufs;

    const auto intEval  = cfg.evaluateIntegratedLufs(snap.integratedLufs, snap.activeAudioSeconds);
    const auto tpEval   = cfg.evaluateTruePeakMax(snap.truePeakMaxDb, snap.overLatched);
    const auto spEval   = cfg.evaluateMixSamplePeakMax(snap.samplePeakMaxDb);
    const auto subEval  = cfg.evaluateSubBand(snap.subPct, programActive && snap.bandsValid);
    const auto u250Eval = cfg.evaluateUnder250Band(snap.under250Pct, programActive && snap.bandsValid);
    const auto ariaEval = cfg.evaluateAriaBand(snap.ariaPct, programActive && snap.bandsValid);
    const auto corrEval = cfg.evaluateCorrelation(snap.correlationWindowed, snap.monoWarningActive, programActive);

    juce::String r;
    r << "=== ORAGE BALANCER — REPORT ANALISI ===\n";
    r << "Curva Target: " << getReferenceCurveProfile(cfg.referenceCurve).name
      << " | Modalita: " << modeStr << " | Finestra bande/stereo: " << winStr
      << " | Tempo trascorso: " << fmtTime(snap.elapsedSeconds) << "\n\n";

    r << "[LOUDNESS ITU-R BS.1770]\n";
    r << "- Integrato:   " << fmtVal(snap.integratedLufs, 1, "LUFS")
      << " [" << intEval.statusLabel << (intEval.reason.isNotEmpty() ? (" - " + intEval.reason) : "") << "]\n";
    r << "- Short-Term:  " << fmtVal(snap.shortTermLufs, 1, "LUFS")
      << " (Min: " << fmtVal(snap.shortTermMin, 1, "LUFS")
      << " / Max: " << fmtVal(snap.shortTermMax, 1, "LUFS") << ")\n";
    r << "- Momentaneo:  " << fmtVal(snap.momentaryLufs, 1, "LUFS") << "\n";
    r << "- LRA:         " << juce::String(snap.lraLu, 1) << " LU\n";
    r << "- PSR/Cresta:  " << (snap.psrValid ? (juce::String(snap.psrDb, 1) + " dB") : "--") << "\n\n";

    r << "[PICCHI]\n";
    r << "- True Peak Max (4x): " << fmtVal(snap.truePeakMaxDb, 2, "dBTP")
      << (snap.overLatched ? " [OVER > -0.5 dBTP]" : "")
      << (cfg.mode == Mode::Master ? (" [" + tpEval.statusLabel + "]") : "") << "\n";
    r << "- Sample Peak Max:    " << fmtVal(snap.samplePeakMaxDb, 2, "dBFS")
      << (cfg.mode == Mode::Mix ? (" [" + spEval.statusLabel + "]") : "") << "\n\n";

    r << "[DISTRIBUZIONE BANDE (% ENERGIA)]\n";
    r << "- SUB (20-60 Hz):      " << juce::String(snap.subPct, 1) << "% [" << subEval.statusLabel << "]\n";
    r << "- BASSI (60-250 Hz):   " << juce::String(snap.bassiPct, 1) << "%\n";
    r << "- SOTTO 250 Hz:        " << juce::String(snap.under250Pct, 1) << "% [" << u250Eval.statusLabel << "]\n";
    r << "- LOW-MID (250-500):   " << juce::String(snap.lowMidPct, 1) << "%\n";
    r << "- MEDI (500-2000 Hz):  " << juce::String(snap.mediPct, 1) << "%\n";
    r << "- ARIA (> 2 kHz):      " << juce::String(snap.ariaPct, 1) << "% [" << ariaEval.statusLabel << "]"
      << (snap.dropNoAirLatched ? " [DROP SENZA ARIA]" : "") << "\n";
    r << "- ARIA ALTA (> 8 kHz): " << juce::String(snap.ariaAltaPct, 1) << "%\n\n";

    r << "[IMMAGINE STEREO & STATO]\n";
    r << "- Correlazione L/R:    " << juce::String(snap.correlationWindowed, 2)
      << " (1s: " << juce::String(snap.correlation1s, 2) << ") [" << corrEval.statusLabel << "]\n";
    r << "- Side %:              " << juce::String(snap.sidePctWindowed, 1) << "%\n";
    r << "- Sezione ferma da:    " << fmtTime(snap.plateauSeconds) << " (indicazione orientativa)\n";
    if (snap.monoWarningActive)
        r << "- Avviso Mono:         ATTIVO (correlazione < 0 sostenuta)\n";
    if (snap.silenceTailAlert)
        r << "- Silenzio / Coda?:    RILEVATO\n";

    r << "\n[BILANCIATORE ADATTIVO (EQ + LOUDNESS / TRUE PEAK)]\n";
    r << "- Stato:               " << (snap.eqEnabled ? "ATTIVO" : "BYPASS (bit-identico)")
      << (snap.eqLocked ? " | CURVA BLOCCATA" : " | Apprendimento attivo") << "\n";
    r << "- Moduli attivi:       EQ=" << (snap.eqSpectralEnabled ? "ON" : "OFF")
      << " | LUFS/TP=" << (snap.eqDynamicsEnabled ? "ON" : "OFF") << "\n";
    r << "- Intensita:           " << juce::String(snap.eqAmountPct, 0) << "% | Auto-Gain EQ: "
      << juce::String(snap.eqAutoGainDb, 2) << " dB | Loudness Trim: "
      << juce::String(snap.eqLoudnessTrimDb, 2) << " dB | Limiter GR: "
      << juce::String(snap.eqLimiterGrDb, 2) << " dB\n";
    r << "- Apprendimento:       " << juce::String(snap.eqPrecisionPct, 0) << "% (" << fmtTime(snap.eqLearnedSeconds) << ")\n";
    r << "- Bande (dB):          ";
    for (int b = 0; b < AnalysisSnapshot::kEqBands; ++b)
    {
        if (b > 0) r << ", ";
        r << AdaptiveEqEngine::getBandLabel(b) << " "
          << (snap.eqBandGainsDb[static_cast<size_t>(b)] >= 0.0 ? "+" : "")
          << juce::String(snap.eqBandGainsDb[static_cast<size_t>(b)], 1);
    }
    r << "\n";

    return r;
}

juce::AudioProcessorEditor* OrageBalancerAudioProcessor::createEditor()
{
    return new OrageBalancerAudioProcessorEditor(*this);
}

} // namespace plf

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new plf::OrageBalancerAudioProcessor();
}

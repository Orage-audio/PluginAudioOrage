#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ChromaEngine.h"
#include <vector>

namespace ChromaCosm
{

struct CosmPreset
{
    juce::String name;
    juce::String factoryDefaultName;
    int factoryIndex = -1;
    bool isFactory = false;
    bool isOverridden = false;
    juce::File file;

    int chromaOrder = 0;
    int calibration = 1;
    int charType = 0; float charTilt = 0.50f, charAmt = 0.00f, charVol = 0.75f;
    int moveType = 0; float moveRate = 0.35f, moveAmt = 0.00f, moveDrift = 0.25f, moveVol = 0.75f;
    int diffType = 0; float diffTime = 0.40f, diffAmt = 0.00f, diffDrift = 0.25f, diffVol = 0.75f;
    int textType = 0; float textTilt = 0.50f, textAmt = 0.00f, textVol = 0.75f;
    float chromaMix = 1.00f;
    float globalTilt = 0.50f;
    float outputLevel = 0.75f;
};

class CosmPresetManager
{
public:
    explicit CosmPresetManager (juce::AudioProcessorValueTreeState& state)
        : apvts (state)
    {
        initFactoryPresets();
        reloadAllPresets();
    }

    static juce::File getPresetsDirectory()
    {
        auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        auto dir = docs.getChildFile ("PLF Antigravity").getChildFile ("PLF Little Cosm").getChildFile ("Presets");
        if (!dir.exists())
            dir.createDirectory();
        return dir;
    }

    static juce::File getFactoryOverridesDirectory()
    {
        auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        auto dir = docs.getChildFile ("PLF Antigravity").getChildFile ("PLF Little Cosm").getChildFile ("FactoryOverrides");
        if (!dir.exists())
            dir.createDirectory();
        return dir;
    }

    static juce::String sanitizeFileName (const juce::String& name)
    {
        auto clean = juce::File::createLegalFileName (name).trim();
        if (clean.isEmpty())
            clean = "Preset";
        return clean;
    }

    const std::vector<CosmPreset>& getPresets() const { return presets; }
    int getNumPresets() const { return static_cast<int> (presets.size()); }
    int getCurrentIndex() const { return currentIndex; }

    bool isCurrentFactory() const
    {
        return currentIndex >= 0 && currentIndex < static_cast<int> (presets.size())
            && presets[static_cast<size_t> (currentIndex)].isFactory;
    }

    bool isCurrentOverridden() const
    {
        return currentIndex >= 0 && currentIndex < static_cast<int> (presets.size())
            && presets[static_cast<size_t> (currentIndex)].isOverridden;
    }

    juce::String getCurrentPresetName() const
    {
        if (currentIndex >= 0 && currentIndex < static_cast<int> (presets.size()))
            return presets[static_cast<size_t> (currentIndex)].name;
        return "Custom";
    }

    int findPresetIndexByName (const juce::String& name) const
    {
        for (int i = 0; i < static_cast<int> (presets.size()); ++i)
            if (presets[static_cast<size_t> (i)].name.equalsIgnoreCase (name.trim()))
                return i;
        return -1;
    }

    void setCurrentPresetNameOnly (const juce::String& name)
    {
        const int idx = findPresetIndexByName (name);
        if (idx >= 0)
            currentIndex = idx;
    }

    void updateLoadedSnapshot() { loadedSignature = captureSignature(); }

    bool isCurrentPresetModified() const
    {
        if (loadedSignature.isEmpty())
            return false;
        return captureSignature() != loadedSignature;
    }

    //==========================================================================
    CosmPreset captureFromCurrentState (const juce::String& name) const
    {
        CosmPreset p;
        p.name = name;
        auto getI = [this] (const char* id, int def) { if (auto* v = apvts.getRawParameterValue (id)) return static_cast<int> (v->load()); return def; };
        auto getF = [this] (const char* id, float def) { if (auto* v = apvts.getRawParameterValue (id)) return v->load(); return def; };

        p.chromaOrder = getI ("chromaOrder", 0);
        p.calibration = getI ("chromaCalib", 1);
        p.charType    = getI ("charType", 0);    p.charTilt  = getF ("charTilt", 0.50f);  p.charAmt   = getF ("charAmount", 0.0f);  p.charVol = getF ("charVol", 0.75f);
        p.moveType    = getI ("moveType", 0);    p.moveRate  = getF ("moveRate", 0.35f);  p.moveAmt   = getF ("moveAmount", 0.0f);  p.moveDrift = getF ("moveDrift", 0.25f); p.moveVol = getF ("moveVol", 0.75f);
        p.diffType    = getI ("diffType", 0);    p.diffTime  = getF ("diffTime", 0.40f);  p.diffAmt   = getF ("diffAmount", 0.0f);  p.diffDrift = getF ("diffDrift", 0.25f); p.diffVol = getF ("diffVol", 0.75f);
        p.textType    = getI ("textType", 0);    p.textTilt  = getF ("textTilt", 0.50f);  p.textAmt   = getF ("textAmount", 0.0f);  p.textVol = getF ("textVol", 0.75f);
        p.chromaMix   = getF ("chromaMix", 1.0f);
        p.globalTilt  = getF ("globalTilt", 0.50f);
        p.outputLevel = getF ("chromaLevel", 0.75f);
        return p;
    }

    static std::unique_ptr<juce::XmlElement> buildPresetXml (const CosmPreset& p)
    {
        auto root = std::make_unique<juce::XmlElement> ("PLFLittleCosmPreset");
        root->setAttribute ("version", 1);
        root->setAttribute ("name", p.name);

        auto addAttr = [&root] (const char* k, double v) { root->setAttribute (k, v); };
        root->setAttribute ("chromaOrder", p.chromaOrder);
        root->setAttribute ("calibration", p.calibration);
        root->setAttribute ("charType", p.charType); addAttr ("charTilt", p.charTilt); addAttr ("charAmt", p.charAmt); addAttr ("charVol", p.charVol);
        root->setAttribute ("moveType", p.moveType); addAttr ("moveRate", p.moveRate); addAttr ("moveAmt", p.moveAmt); addAttr ("moveDrift", p.moveDrift); addAttr ("moveVol", p.moveVol);
        root->setAttribute ("diffType", p.diffType); addAttr ("diffTime", p.diffTime); addAttr ("diffAmt", p.diffAmt); addAttr ("diffDrift", p.diffDrift); addAttr ("diffVol", p.diffVol);
        root->setAttribute ("textType", p.textType); addAttr ("textTilt", p.textTilt); addAttr ("textAmt", p.textAmt); addAttr ("textVol", p.textVol);
        addAttr ("chromaMix", p.chromaMix);
        addAttr ("globalTilt", p.globalTilt);
        addAttr ("outputLevel", p.outputLevel);
        return root;
    }

    static bool parsePresetXml (const juce::XmlElement& root, CosmPreset& out)
    {
        if (!root.hasTagName ("PLFLittleCosmPreset"))
            return false;

        out.name = root.getStringAttribute ("name", "Imported Preset").trim();
        if (out.name.isEmpty())
            out.name = "Imported Preset";

        out.chromaOrder = root.getIntAttribute ("chromaOrder", 0);
        out.calibration = root.getIntAttribute ("calibration", 1);

        out.charType  = root.getIntAttribute ("charType", 0);
        out.charTilt  = static_cast<float> (root.getDoubleAttribute ("charTilt", 0.50));
        out.charAmt   = static_cast<float> (root.getDoubleAttribute ("charAmt", 0.00));
        out.charVol   = static_cast<float> (root.getDoubleAttribute ("charVol", 0.75));

        out.moveType  = root.getIntAttribute ("moveType", 0);
        out.moveRate  = static_cast<float> (root.getDoubleAttribute ("moveRate", 0.35));
        out.moveAmt   = static_cast<float> (root.getDoubleAttribute ("moveAmt", 0.00));
        out.moveDrift = static_cast<float> (root.getDoubleAttribute ("moveDrift", 0.25));
        out.moveVol   = static_cast<float> (root.getDoubleAttribute ("moveVol", 0.75));

        out.diffType  = root.getIntAttribute ("diffType", 0);
        out.diffTime  = static_cast<float> (root.getDoubleAttribute ("diffTime", 0.40));
        out.diffAmt   = static_cast<float> (root.getDoubleAttribute ("diffAmt", 0.00));
        out.diffDrift = static_cast<float> (root.getDoubleAttribute ("diffDrift", 0.25));
        out.diffVol   = static_cast<float> (root.getDoubleAttribute ("diffVol", 0.75));

        out.textType  = root.getIntAttribute ("textType", 0);
        out.textTilt  = static_cast<float> (root.getDoubleAttribute ("textTilt", 0.50));
        out.textAmt   = static_cast<float> (root.getDoubleAttribute ("textAmt", 0.00));
        out.textVol   = static_cast<float> (root.getDoubleAttribute ("textVol", 0.75));

        out.chromaMix   = static_cast<float> (root.getDoubleAttribute ("chromaMix", 1.00));
        out.globalTilt  = static_cast<float> (root.getDoubleAttribute ("globalTilt", 0.50));
        out.outputLevel = static_cast<float> (root.getDoubleAttribute ("outputLevel", 0.75));
        return true;
    }

    //==========================================================================
    void reloadAllPresets()
    {
        const juce::String previousName = getCurrentPresetName();
        presets.clear();

        // 1. Factory presets (+ persistent FactoryOverrides if edited or renamed)
        for (size_t i = 0; i < factoryPresets.size(); ++i)
        {
            auto entry = factoryPresets[i];
            const auto ovFile = getFactoryOverrideFile (static_cast<int> (i));
            if (ovFile.existsAsFile())
            {
                if (auto xml = juce::XmlDocument::parse (ovFile))
                {
                    CosmPreset parsed;
                    if (parsePresetXml (*xml, parsed))
                    {
                        parsed.factoryDefaultName = entry.factoryDefaultName;
                        parsed.factoryIndex = entry.factoryIndex;
                        parsed.isFactory = true;
                        parsed.isOverridden = true;
                        parsed.file = ovFile;
                        entry = parsed;
                    }
                }
            }
            presets.push_back (entry);
        }

        // 2. User presets from Documents/PLF Antigravity/PLF Little Cosm/Presets
        juce::Array<juce::File> userFiles;
        auto dir = getPresetsDirectory();
        dir.findChildFiles (userFiles, juce::File::findFiles, false, "*.plfpreset");
        dir.findChildFiles (userFiles, juce::File::findFiles, false, "*.xml");

        struct FileSort { int compareElements (const juce::File& a, const juce::File& b) const { return a.getFileName().compareNatural (b.getFileName()); } } sorter;
        userFiles.sort (sorter);

        for (const auto& f : userFiles)
        {
            if (auto xml = juce::XmlDocument::parse (f))
            {
                CosmPreset parsed;
                if (parsePresetXml (*xml, parsed))
                {
                    if (parsed.name == "Imported Preset")
                        parsed.name = f.getFileNameWithoutExtension();
                    parsed.isFactory = false;
                    parsed.isOverridden = false;
                    parsed.factoryIndex = -1;
                    parsed.file = f;
                    presets.push_back (parsed);
                }
            }
        }

        const int foundIdx = findPresetIndexByName (previousName);
        if (foundIdx >= 0)
            currentIndex = foundIdx;
        else
            currentIndex = juce::jlimit (0, juce::jmax (0, static_cast<int> (presets.size()) - 1), currentIndex);
    }

    bool loadPreset (int index)
    {
        if (index < 0 || index >= static_cast<int> (presets.size()))
            return false;

        currentIndex = index;
        const auto& pr = presets[static_cast<size_t> (index)];

        auto setParam = [this] (const char* id, float val)
        {
            if (auto* p = apvts.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (val));
        };

        setParam ("chromaOrder", static_cast<float> (pr.chromaOrder));
        setParam ("chromaCalib", static_cast<float> (pr.calibration));

        setParam ("charType",   static_cast<float> (pr.charType));
        setParam ("charTilt",   pr.charTilt);
        setParam ("charAmount", pr.charAmt);
        setParam ("charVol",    pr.charVol);

        setParam ("moveType",   static_cast<float> (pr.moveType));
        setParam ("moveRate",   pr.moveRate);
        setParam ("moveAmount", pr.moveAmt);
        setParam ("moveDrift",  pr.moveDrift);
        setParam ("moveVol",    pr.moveVol);

        setParam ("diffType",   static_cast<float> (pr.diffType));
        setParam ("diffTime",   pr.diffTime);
        setParam ("diffAmount", pr.diffAmt);
        setParam ("diffDrift",  pr.diffDrift);
        setParam ("diffVol",    pr.diffVol);

        setParam ("textType",   static_cast<float> (pr.textType));
        setParam ("textTilt",   pr.textTilt);
        setParam ("textAmount", pr.textAmt);
        setParam ("textVol",    pr.textVol);

        setParam ("chromaMix",   pr.chromaMix);
        setParam ("globalTilt",  pr.globalTilt);
        setParam ("chromaLevel", pr.outputLevel);

        loadedSignature = captureSignature();
        return true;
    }

    bool saveNewUserPreset (const juce::String& requestedName)
    {
        auto cleanName = sanitizeFileName (requestedName);
        auto dir = getPresetsDirectory();
        juce::File target = dir.getChildFile (cleanName + ".plfpreset");

        int suffix = 2;
        while (target.existsAsFile())
        {
            cleanName = sanitizeFileName (requestedName) + " " + juce::String (suffix++);
            target = dir.getChildFile (cleanName + ".plfpreset");
        }

        const auto entry = captureFromCurrentState (cleanName);
        if (!buildPresetXml (entry)->writeTo (target))
            return false;

        reloadAllPresets();
        const int idx = findPresetIndexByName (cleanName);
        if (idx >= 0)
            currentIndex = idx;
        loadedSignature = captureSignature();
        return true;
    }

    bool overwriteCurrentPreset()
    {
        if (currentIndex < 0 || currentIndex >= static_cast<int> (presets.size()))
            return false;

        auto& cur = presets[static_cast<size_t> (currentIndex)];
        auto entry = captureFromCurrentState (cur.name);
        auto xml = buildPresetXml (entry);

        if (cur.isFactory)
        {
            auto ovFile = getFactoryOverrideFile (cur.factoryIndex);
            if (!xml->writeTo (ovFile))
                return false;
        }
        else
        {
            juce::File target = cur.file.existsAsFile()
                ? cur.file
                : getPresetsDirectory().getChildFile (sanitizeFileName (cur.name) + ".plfpreset");
            if (!xml->writeTo (target))
                return false;
        }

        reloadAllPresets();
        loadedSignature = captureSignature();
        return true;
    }

    bool renameCurrentPreset (const juce::String& newName)
    {
        if (currentIndex < 0 || currentIndex >= static_cast<int> (presets.size()))
            return false;

        auto cleanName = sanitizeFileName (newName);
        auto& cur = presets[static_cast<size_t> (currentIndex)];

        if (cur.isFactory)
        {
            auto entry = captureFromCurrentState (cleanName);
            auto ovFile = getFactoryOverrideFile (cur.factoryIndex);
            if (!buildPresetXml (entry)->writeTo (ovFile))
                return false;
        }
        else
        {
            juce::File oldFile = cur.file;
            juce::File newFile = getPresetsDirectory().getChildFile (cleanName + ".plfpreset");
            int suffix = 2;
            while (newFile.existsAsFile() && newFile != oldFile)
            {
                cleanName = sanitizeFileName (newName) + " " + juce::String (suffix++);
                newFile = getPresetsDirectory().getChildFile (cleanName + ".plfpreset");
            }

            auto entry = captureFromCurrentState (cleanName);
            if (!buildPresetXml (entry)->writeTo (newFile))
                return false;

            if (oldFile.existsAsFile() && oldFile != newFile)
                oldFile.deleteFile();
        }

        reloadAllPresets();
        const int idx = findPresetIndexByName (cleanName);
        if (idx >= 0)
            currentIndex = idx;
        loadedSignature = captureSignature();
        return true;
    }

    bool deleteOrRestoreCurrentPreset()
    {
        if (currentIndex < 0 || currentIndex >= static_cast<int> (presets.size()))
            return false;

        const auto& cur = presets[static_cast<size_t> (currentIndex)];
        if (cur.isFactory)
        {
            if (!cur.isOverridden)
                return false;

            auto ovFile = getFactoryOverrideFile (cur.factoryIndex);
            if (ovFile.existsAsFile())
                ovFile.deleteFile();

            const int keepIdx = currentIndex;
            reloadAllPresets();
            return loadPreset (keepIdx);
        }

        if (cur.file.existsAsFile())
            cur.file.deleteFile();

        const int nextIdx = juce::jmax (0, currentIndex - 1);
        reloadAllPresets();
        return loadPreset (nextIdx);
    }

    bool importPresetFromFile (const juce::File& file)
    {
        if (!file.existsAsFile())
            return false;

        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr)
            return false;

        CosmPreset parsed;
        if (!parsePresetXml (*xml, parsed))
            return false;

        if (parsed.name == "Imported Preset")
            parsed.name = file.getFileNameWithoutExtension();

        auto cleanName = sanitizeFileName (parsed.name);
        auto dir = getPresetsDirectory();
        juce::File target = dir.getChildFile (cleanName + ".plfpreset");
        int suffix = 2;
        while (target.existsAsFile())
        {
            cleanName = sanitizeFileName (parsed.name) + " " + juce::String (suffix++);
            target = dir.getChildFile (cleanName + ".plfpreset");
        }

        parsed.name = cleanName;
        if (!buildPresetXml (parsed)->writeTo (target))
            return false;

        reloadAllPresets();
        const int idx = findPresetIndexByName (cleanName);
        if (idx >= 0)
            return loadPreset (idx);

        return false;
    }

    bool exportPresetToFile (const juce::File& targetFile) const
    {
        auto outFile = targetFile.hasFileExtension ("plfpreset;xml")
            ? targetFile
            : targetFile.withFileExtension (".plfpreset");

        const juce::String nameToUse = outFile.getFileNameWithoutExtension().isNotEmpty()
            ? outFile.getFileNameWithoutExtension()
            : getCurrentPresetName();

        const auto entry = captureFromCurrentState (nameToUse);
        return buildPresetXml (entry)->writeTo (outFile);
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    std::vector<CosmPreset> factoryPresets;
    std::vector<CosmPreset> presets;
    int currentIndex = 0;
    juce::String loadedSignature;

    static juce::File getFactoryOverrideFile (int factoryIdx)
    {
        return getFactoryOverridesDirectory().getChildFile ("factory_" + juce::String (factoryIdx) + ".xml");
    }

    juce::String captureSignature() const
    {
        juce::String sig;
        sig.preallocateBytes (512);
        static const char* ids[] = {
            "chromaOrder", "chromaCalib",
            "charType", "charTilt", "charAmount", "charVol",
            "moveType", "moveRate", "moveAmount", "moveDrift", "moveVol",
            "diffType", "diffTime", "diffAmount", "diffDrift", "diffVol",
            "textType", "textTilt", "textAmount", "textVol",
            "chromaMix", "globalTilt", "chromaLevel"
        };
        for (const char* id : ids)
            if (auto* v = apvts.getRawParameterValue (id))
                sig << id << "=" << juce::String (v->load(), 3) << ";";
        return sig;
    }

    void addFactory (int idx, const juce::String& n, int order, int calib,
                     int cT, float cTl, float cA, float cV,
                     int mT, float mR, float mA, float mD, float mV,
                     int dT, float dTm, float dA, float dD, float dV,
                     int tT, float tTl, float tA, float tV,
                     float mix, float gTilt, float out)
    {
        CosmPreset p;
        p.name = n; p.factoryDefaultName = n; p.factoryIndex = idx; p.isFactory = true; p.isOverridden = false;
        p.chromaOrder = order; p.calibration = calib;
        p.charType = cT; p.charTilt = cTl; p.charAmt = cA; p.charVol = cV;
        p.moveType = mT; p.moveRate = mR; p.moveAmt = mA; p.moveDrift = mD; p.moveVol = mV;
        p.diffType = dT; p.diffTime = dTm; p.diffAmt = dA; p.diffDrift = dD; p.diffVol = dV;
        p.textType = tT; p.textTilt = tTl; p.textAmt = tA; p.textVol = tV;
        p.chromaMix = mix; p.globalTilt = gTilt; p.outputLevel = out;
        factoryPresets.push_back (p);
    }

    void initFactoryPresets()
    {
        factoryPresets.clear();
        addFactory ( 0, "00. Init / Bypass Clean",            0, 1, ChromaEngine::Char_Off,     0.50f, 0.00f, 0.75f, ChromaEngine::Move_Off,     0.35f, 0.00f, 0.00f, 0.75f, ChromaEngine::Diff_Off,     0.40f, 0.00f, 0.00f, 0.75f, ChromaEngine::Text_Off,          0.50f, 0.00f, 0.75f, 1.00f, 0.50f, 0.75f);
        addFactory ( 1, "01. Warm Studer Master Tape",        0, 1, ChromaEngine::Char_Sweeten, 0.50f, 0.32f, 0.75f, ChromaEngine::Move_Vibrato, 0.28f, 0.22f, 0.35f, 0.75f, ChromaEngine::Diff_Reels,   0.40f, 0.42f, 0.38f, 0.75f, ChromaEngine::Text_Cassette,     0.48f, 0.30f, 0.75f, 0.88f, 0.52f, 0.75f);
        addFactory ( 2, "02. 1968 Vintage Tube Console",      0, 1, ChromaEngine::Char_Drive,   0.54f, 0.48f, 0.75f, ChromaEngine::Move_Off,     0.25f, 0.00f, 0.10f, 0.75f, ChromaEngine::Diff_Reels,   0.22f, 0.25f, 0.20f, 0.75f, ChromaEngine::Text_Squash,       0.50f, 0.35f, 0.75f, 1.00f, 0.48f, 0.78f);
        addFactory ( 3, "03. Little AlterVoice Vocal Doubler",0, 1, ChromaEngine::Char_Sweeten, 0.52f, 0.38f, 0.75f, ChromaEngine::Move_Doubler, 0.35f, 0.55f, 0.30f, 0.75f, ChromaEngine::Diff_Space,   0.35f, 0.30f, 0.20f, 0.75f, ChromaEngine::Text_Squash,       0.55f, 0.40f, 0.75f, 0.85f, 0.54f, 0.75f);
        addFactory ( 4, "04. Bonobo Organic Tape Drift",      0, 1, ChromaEngine::Char_Sweeten, 0.50f, 0.28f, 0.75f, ChromaEngine::Move_Vibrato, 0.30f, 0.38f, 0.55f, 0.75f, ChromaEngine::Diff_Reels,   0.52f, 0.50f, 0.45f, 0.75f, ChromaEngine::Text_Cassette,     0.42f, 0.40f, 0.75f, 0.82f, 0.48f, 0.75f);
        addFactory ( 5, "05. Kiasmos Neoclassical Swell",     0, 1, ChromaEngine::Char_Swell,   0.50f, 0.45f, 0.75f, ChromaEngine::Move_Vibrato, 0.22f, 0.25f, 0.30f, 0.75f, ChromaEngine::Diff_Space,   0.75f, 0.65f, 0.35f, 0.75f, ChromaEngine::Text_Filter,       0.62f, 0.25f, 0.75f, 0.78f, 0.52f, 0.75f);
        addFactory ( 6, "06. 80s Dimension Chorus & Slap",    0, 1, ChromaEngine::Char_Sweeten, 0.52f, 0.25f, 0.75f, ChromaEngine::Move_Doubler, 0.48f, 0.65f, 0.25f, 0.75f, ChromaEngine::Diff_Cascade, 0.28f, 0.32f, 0.20f, 0.75f, ChromaEngine::Text_Filter,       0.55f, 0.15f, 0.75f, 0.90f, 0.55f, 0.75f);
        addFactory ( 7, "07. Lo-Fi VHS Midnight Memories",    1, 1, ChromaEngine::Char_Sweeten, 0.48f, 0.35f, 0.75f, ChromaEngine::Move_Vibrato, 0.25f, 0.42f, 0.65f, 0.75f, ChromaEngine::Diff_Reels,   0.45f, 0.45f, 0.50f, 0.75f, ChromaEngine::Text_Broken,       0.52f, 0.48f, 0.75f, 0.85f, 0.42f, 0.75f);
        addFactory ( 8, "08. Cosmic Deep Space Reverb",       0, 1, ChromaEngine::Char_Howl,    0.58f, 0.28f, 0.75f, ChromaEngine::Move_Pitch,   0.20f, 0.28f, 0.35f, 0.75f, ChromaEngine::Diff_Space,   0.88f, 0.75f, 0.40f, 0.75f, ChromaEngine::Text_Filter,       0.65f, 0.20f, 0.75f, 0.75f, 0.50f, 0.75f);
        addFactory ( 9, "09. Velvet Overdrive & Tremolo",     0, 2, ChromaEngine::Char_Drive,   0.52f, 0.58f, 0.75f, ChromaEngine::Move_Tremolo, 0.55f, 0.60f, 0.20f, 0.75f, ChromaEngine::Diff_Reels,   0.35f, 0.30f, 0.25f, 0.75f, ChromaEngine::Text_Squash,       0.50f, 0.35f, 0.75f, 1.00f, 0.50f, 0.75f);
        addFactory (10, "10. Hendrix Fuzz & Analog Phaser",    0, 1, ChromaEngine::Char_Fuzz,    0.45f, 0.65f, 0.75f, ChromaEngine::Move_Phaser,  0.32f, 0.55f, 0.30f, 0.75f, ChromaEngine::Diff_Cascade, 0.30f, 0.25f, 0.20f, 0.75f, ChromaEngine::Text_Squash,       0.50f, 0.40f, 0.75f, 0.92f, 0.46f, 0.72f);
        addFactory (11, "11. Ambient Drone Sustainer (Hold)",  2, 1, ChromaEngine::Char_Swell,   0.55f, 0.50f, 0.75f, ChromaEngine::Move_Pitch,   0.25f, 0.35f, 0.45f, 0.75f, ChromaEngine::Diff_Space,   0.92f, 0.85f, 0.50f, 0.75f, ChromaEngine::Text_Cassette,     0.48f, 0.35f, 0.75f, 0.80f, 0.52f, 0.75f);
        addFactory (12, "12. Broken Radio 1950s Tube",        0, 1, ChromaEngine::Char_Fuzz,    0.38f, 0.45f, 0.75f, ChromaEngine::Move_Tremolo, 0.35f, 0.30f, 0.40f, 0.75f, ChromaEngine::Diff_Reels,   0.20f, 0.20f, 0.35f, 0.75f, ChromaEngine::Text_Interference, 0.62f, 0.55f, 0.75f, 0.90f, 0.38f, 0.75f);
        addFactory (13, "13. Rhodes Warm Chorus & Swell",     3, 1, ChromaEngine::Char_Sweeten, 0.52f, 0.30f, 0.75f, ChromaEngine::Move_Vibrato, 0.38f, 0.45f, 0.40f, 0.75f, ChromaEngine::Diff_Reels,   0.45f, 0.42f, 0.35f, 0.75f, ChromaEngine::Text_Cassette,     0.50f, 0.25f, 0.75f, 0.85f, 0.52f, 0.75f);
        addFactory (14, "14. Acoustic Guitar Air & Body",     0, 1, ChromaEngine::Char_Sweeten, 0.55f, 0.25f, 0.75f, ChromaEngine::Move_Doubler, 0.20f, 0.25f, 0.25f, 0.75f, ChromaEngine::Diff_Reels,   0.30f, 0.22f, 0.20f, 0.75f, ChromaEngine::Text_Filter,       0.55f, 0.15f, 0.75f, 0.70f, 0.56f, 0.75f);
        addFactory (15, "15. Sub-Bass Tube Saturator",        0, 1, ChromaEngine::Char_Drive,   0.42f, 0.52f, 0.75f, ChromaEngine::Move_Off,     0.20f, 0.00f, 0.00f, 0.75f, ChromaEngine::Diff_Off,     0.30f, 0.00f, 0.00f, 0.75f, ChromaEngine::Text_Squash,       0.45f, 0.45f, 0.75f, 1.00f, 0.42f, 0.78f);
        addFactory (16, "16. Drum Bus Glue & Punch",          1, 1, ChromaEngine::Char_Sweeten, 0.50f, 0.40f, 0.75f, ChromaEngine::Move_Off,     0.20f, 0.00f, 0.00f, 0.75f, ChromaEngine::Diff_Off,     0.30f, 0.00f, 0.00f, 0.75f, ChromaEngine::Text_Squash,       0.52f, 0.50f, 0.75f, 0.85f, 0.50f, 0.78f);
        addFactory (17, "17. Reverse Tape Cloud Swell",       0, 1, ChromaEngine::Char_Swell,   0.52f, 0.40f, 0.75f, ChromaEngine::Move_Vibrato, 0.22f, 0.30f, 0.40f, 0.75f, ChromaEngine::Diff_Reverse, 0.60f, 0.55f, 0.35f, 0.75f, ChromaEngine::Text_Cassette,     0.45f, 0.35f, 0.75f, 0.80f, 0.50f, 0.75f);
        addFactory (18, "18. Solina 70s String Ensemble",     0, 1, ChromaEngine::Char_Sweeten, 0.52f, 0.25f, 0.75f, ChromaEngine::Move_Doubler, 0.42f, 0.60f, 0.35f, 0.75f, ChromaEngine::Diff_Space,   0.60f, 0.45f, 0.30f, 0.75f, ChromaEngine::Text_Cassette,     0.50f, 0.20f, 0.75f, 0.85f, 0.54f, 0.75f);
        addFactory (19, "19. Cyberpunk Neon Distortion",      0, 1, ChromaEngine::Char_Howl,    0.55f, 0.65f, 0.75f, ChromaEngine::Move_Phaser,  0.40f, 0.50f, 0.35f, 0.75f, ChromaEngine::Diff_Cascade, 0.45f, 0.40f, 0.30f, 0.75f, ChromaEngine::Text_Broken,       0.60f, 0.45f, 0.75f, 0.90f, 0.52f, 0.72f);
        addFactory (20, "20. Interstellar Dark Cavern",       0, 1, ChromaEngine::Char_Off,     0.50f, 0.00f, 0.75f, ChromaEngine::Move_Pitch,   0.20f, 0.30f, 0.40f, 0.75f, ChromaEngine::Diff_Space,   0.95f, 0.88f, 0.45f, 0.75f, ChromaEngine::Text_Filter,       0.40f, 0.25f, 0.75f, 0.80f, 0.45f, 0.75f);
        addFactory (21, "21. Ethereal Vocal Shimmer",         0, 1, ChromaEngine::Char_Sweeten, 0.56f, 0.30f, 0.75f, ChromaEngine::Move_Pitch,   0.30f, 0.45f, 0.35f, 0.75f, ChromaEngine::Diff_Space,   0.75f, 0.60f, 0.30f, 0.75f, ChromaEngine::Text_Filter,       0.65f, 0.18f, 0.75f, 0.75f, 0.58f, 0.75f);
        addFactory (22, "22. Vintage Vinyl Dust & Flutter",   0, 1, ChromaEngine::Char_Sweeten, 0.48f, 0.25f, 0.75f, ChromaEngine::Move_Vibrato, 0.28f, 0.35f, 0.60f, 0.75f, ChromaEngine::Diff_Reels,   0.35f, 0.30f, 0.45f, 0.75f, ChromaEngine::Text_Cassette,     0.50f, 0.45f, 0.75f, 0.80f, 0.46f, 0.75f);
        addFactory (23, "23. Master Bus Final Gloss",         1, 3, ChromaEngine::Char_Sweeten, 0.52f, 0.20f, 0.75f, ChromaEngine::Move_Off,     0.20f, 0.00f, 0.00f, 0.75f, ChromaEngine::Diff_Off,     0.30f, 0.00f, 0.00f, 0.75f, ChromaEngine::Text_Squash,       0.52f, 0.22f, 0.75f, 0.95f, 0.52f, 0.76f);
    }
};

} // namespace ChromaCosm

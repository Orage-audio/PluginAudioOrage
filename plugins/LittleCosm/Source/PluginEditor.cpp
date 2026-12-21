#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
ChromaCosmAudioProcessorEditor::KnobStation ChromaCosmAudioProcessorEditor::computeKnobStation (
    float x, float y, float w, float knobSize, float scale)
{
    KnobStation ks;
    const float titleH = 15.0f * scale;
    const float gap1   = 3.0f * scale;
    const float gap2   = 3.5f * scale;
    const float scaleH = 10.0f * scale;
    const float gap3   = 3.0f * scale;
    const float ledH   = 17.0f * scale;
    const float ledW   = juce::jmin (w - 8.0f * scale, 56.0f * scale);

    ks.titleBounds = juce::Rectangle<float> (x, y, w, titleH);

    float sliderY = y + titleH + gap1;
    float sliderX = x + (w - knobSize) * 0.5f;
    ks.sliderBounds = juce::Rectangle<int> (
        static_cast<int> (std::round (sliderX)),
        static_cast<int> (std::round (sliderY)),
        static_cast<int> (std::round (knobSize)),
        static_cast<int> (std::round (knobSize))
    );

    float scaleY = sliderY + knobSize + gap2;
    // Generous inward margin so scale labels never collide with neighboring columns
    ks.scaleBounds = juce::Rectangle<float> (x + 7.0f * scale, scaleY, w - 14.0f * scale, scaleH);

    float ledY = scaleY + scaleH + gap3;
    float ledX = x + (w - ledW) * 0.5f;
    ks.ledBounds = juce::Rectangle<float> (ledX, ledY, ledW, ledH);

    return ks;
}

static void drawKnobStation (juce::Graphics& g,
                             const ChromaCosmAudioProcessorEditor::KnobStation& ks,
                             const juce::Colour& titleCol,
                             const juce::String& title,
                             const juce::String& minLbl,
                             const juce::String& maxLbl,
                             const juce::String& valStr,
                             float scale)
{
    // 1. Single Clean Bold Uppercase Title
    g.setColour (titleCol);
    auto titleFont = juce::Font (11.5f * scale, juce::Font::bold);
    titleFont.setHorizontalScale (0.95f);
    g.setFont (titleFont);
    g.drawText (title, ks.titleBounds, juce::Justification::centred);

    // 2. Scale Boundary Labels (e.g. MIN / MAX, WARM / BRT) - condensed and padded
    if (minLbl.isNotEmpty() && maxLbl.isNotEmpty())
    {
        g.setColour (titleCol.withAlpha (0.70f));
        auto scaleFont = juce::Font (7.8f * scale, juce::Font::bold);
        scaleFont.setHorizontalScale (0.86f);
        g.setFont (scaleFont);
        auto scaleR = ks.scaleBounds;
        g.drawText (minLbl, scaleR.removeFromLeft (scaleR.getWidth() * 0.46f), juce::Justification::centredLeft);
        g.drawText (maxLbl, scaleR.removeFromRight (scaleR.getWidth() * 0.46f), juce::Justification::centredRight);
    }

    // 3. Recessed Dark Acrylic LED Readout Window
    g.setColour (juce::Colour (0xFF0B0202));
    g.fillRoundedRectangle (ks.ledBounds, 3.0f * scale);
    g.setColour (juce::Colour (0xFF280505));
    g.drawRoundedRectangle (ks.ledBounds, 3.0f * scale, 1.0f);

    // Glowing Red Digits
    g.setColour (juce::Colour (0x33FF2020));
    g.setFont (juce::Font (11.0f * scale, juce::Font::bold));
    g.drawText (valStr, ks.ledBounds.expanded (1.0f * scale), juce::Justification::centred);

    g.setColour (juce::Colour (0xFFFF2E2E));
    g.drawText (valStr, ks.ledBounds, juce::Justification::centred);
}

//==============================================================================
ChromaCosmAudioProcessorEditor::ChromaCosmAudioProcessorEditor (ChromaCosmAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&lookAndFeel);

    // Resizable Window with Fixed Aspect Ratio (Soundtoys / Little AlterBoy Rack Style)
    setResizable (true, true);
    setResizeLimits (900, 530, 1920, 1130);
    getConstrainer()->setFixedAspectRatio (1020.0 / 600.0);
    setSize (1020, 600);

    tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 600);

    //==========================================================================
    // Top Bar: Presets & Routing
    //==========================================================================
    refreshPresetList();
    presetBox.onChange = [this]
    {
        if (isLoadingPreset) return;
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
        {
            isLoadingPreset = true;
            audioProcessor.loadPreset (idx);
            refreshPresetList();
            isLoadingPreset = false;
            repaint();
        }
    };
    addAndMakeVisible (presetBox);
    registerControlDescription (presetBox, "PRESET SELECTION", "Seleziona o naviga tra i 24 preset di fabbrica e i preset utente personalizzati.");

    prevPresetBtn.onClick = [this]
    {
        const int total = audioProcessor.getPresetManager().getNumPresets();
        if (total <= 0) return;
        const int cur = audioProcessor.getPresetManager().getCurrentIndex();
        presetBox.setSelectedId (((cur - 1 + total) % total) + 1, juce::sendNotificationSync);
    };
    addAndMakeVisible (prevPresetBtn);

    nextPresetBtn.onClick = [this]
    {
        const int total = audioProcessor.getPresetManager().getNumPresets();
        if (total <= 0) return;
        const int cur = audioProcessor.getPresetManager().getCurrentIndex();
        presetBox.setSelectedId (((cur + 1) % total) + 1, juce::sendNotificationSync);
    };
    addAndMakeVisible (nextPresetBtn);

    // Consolidated Preset Menu Button (Save, Save New, Rename, Delete, Import, Export)
    presetMenuBtn.onClick = [this] { showSaveMenu(); };
    addAndMakeVisible (presetMenuBtn);
    registerControlDescription (presetMenuBtn, "MENU PRESET", "Gestione preset completa: Salva modifiche, Salva nuovo preset, Rinomina, Importa ed Esporta.");

    // Routing Order
    chromaOrderBox.addItemList ({
        "1. CHAR > MOVE > DIFF > TEXT (Standard)",
        "2. TEXT > CHAR > MOVE > DIFF (Pre-Filter)",
        "3. DIFF > CHAR > MOVE > TEXT (Drive Reverb)",
        "4. MOVE > DIFF > CHAR > TEXT (Vintage Vibe)",
        "5. CHAR > DIFF > MOVE > TEXT (Post-Echo)",
        "6. CHAR > MOVE > TEXT > DIFF (Tape Pre-Space)",
        "7. MOVE > CHAR > DIFF > TEXT (Phaser Drive)",
        "8. TEXT > DIFF > MOVE > CHAR (Reverse Flow)"
    }, 1);
    addAndMakeVisible (chromaOrderBox);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "chromaOrder", chromaOrderBox));
    registerControlDescription (chromaOrderBox, "ROUTING DEI 4 MOTORI",
        "Modifica in tempo reale l'ordine seriale dei 4 moduli: Character, Movement, Diffusion e Texture.");

    // Input Calibration
    chromaCalibBox.addItemList ({ "CALIB: LO-GAIN", "CALIB: LINE (0dB)", "CALIB: HOT/INST", "CALIB: HIGH HEADROOM" }, 1);
    addAndMakeVisible (chromaCalibBox);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "chromaCalib", chromaCalibBox));
    registerControlDescription (chromaCalibBox, "INPUT CALIBRATION",
        "Calibrazione dell'headroom analogico: adatta l'ingresso a chitarre, sintetizzatori di linea o mix di mastering.");

    tapTempoBtn.onClick = [this] { audioProcessor.triggerTapTempo(); };
    addAndMakeVisible (tapTempoBtn);
    registerControlDescription (tapTempoBtn, "TAP TEMPO", "Clicca a tempo per impostare i delay e le modulazioni a orecchio o sincronizzati alla DAW.");

    openGuideBtn.onClick = [this]
    {
        guideOverlay.setVisible (true);
        guideOverlay.toFront (true);
    };
    addAndMakeVisible (openGuideBtn);
    registerControlDescription (openGuideBtn, "MANUALE INTEGRATO", "Apre la guida interattiva con spiegazione completa dei 20 algoritmi e dei controlli.");

    //==========================================================================
    // Module A: CHARACTER (Mustard Yellow Panel)
    //==========================================================================
    const juce::Colour yellowAccent (0xFFD97706);
    setupKnob (charAmtKnob,  "charAmount", yellowAccent, "DRIVE: Controlla il livello di saturazione e distorsione armonica del modulo Character.");
    setupKnob (charTiltKnob, "charTilt",   yellowAccent, "COLOR: Tilt EQ analogico pre/post saturazione (WARM per basse calde, BRIGHT per brillantezza).");
    setupKnob (charVolKnob,  "charVol",    yellowAccent, "LEVEL: Volume di uscita indipendente dello stadio Character per bilanciare il gain staging.");

    //==========================================================================
    // Module B: MOVEMENT (Petrol Teal Panel)
    //==========================================================================
    const juce::Colour tealAccent (0xFF06B6D4);
    setupKnob (moveRateKnob,  "moveRate",   tealAccent, "SPEED: Velocita LFO di modulazione (da 0.1 Hz molto lenta a 18 Hz rapida).");
    setupKnob (moveAmtKnob,   "moveAmount", tealAccent, "DEPTH: Intensita e profondita di modulazione per Doubler, Vibrato, Phaser, Tremolo o Pitch.");
    setupKnob (moveDriftKnob, "moveDrift",  tealAccent, "DRIFT: Wow & flutter organico e instabilita a nastro con rumore perlin/termico.");

    //==========================================================================
    // Module C: DIFFUSION (Crimson Red Panel)
    //==========================================================================
    const juce::Colour redAccent (0xFFE11D48);
    setupKnob (diffTimeKnob,  "diffTime",   redAccent, "TIME: Tempo di delay o dimensione della stanza di riverbero (Space plate).");
    setupKnob (diffAmtKnob,   "diffAmount", redAccent, "REPEATS: Feedback di ritardo e densita di riflessioni (fino al riverbero infinito).");
    setupKnob (diffDriftKnob, "diffDrift",  redAccent, "WOW: Modulazione di nastro magnetico e flutter sui ritardi di diffusione.");

    //==========================================================================
    // Module D: TEXTURE (Olive Slate Panel)
    //==========================================================================
    const juce::Colour greenAccent (0xFF10B981);
    setupKnob (textTiltKnob, "textTilt",   greenAccent, "FILTER: Frequenza di taglio del filtro risonante Cytomic TPT (da LPF scuro a HPF aperto).");
    setupKnob (textAmtKnob,  "textAmount", greenAccent, "GRIT: Compressione ottica Squash, saturazione nastro Cassette o disturbo Broken.");
    setupKnob (textVolKnob,  "textVol",    greenAccent, "WEAR: Intensita di usura analogica, hiss e deterioramento della testina di lettura.");

    //==========================================================================
    // Master Section (Dark Anodized Console)
    //==========================================================================
    const juce::Colour masterAccent (0xFFF3F4F6);
    setupKnob (globalTiltKnob,  "globalTilt",  masterAccent, "TILT EQ: Equalizzatore a bilancia master della console (da scuro analogico ad aperto e cristallino).");
    setupKnob (chromaLevelKnob, "chromaLevel", masterAccent, "OUTPUT: Guadagno master di uscita da -12 dB a +12 dB con protezione anti-clipping.");
    setupKnob (chromaMixKnob,   "chromaMix",   juce::Colour (0xFF38BDF8), "MIX: Miscela Dry/Wet globale (0% solo segnale originale, 100% completamente processato).");

    // Master Pushbuttons
    chromaCaptureBtn.setButtonText ("CAPTURE");
    addAndMakeVisible (chromaCaptureBtn);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "chromaCapture", chromaCaptureBtn));
    registerControlDescription (chromaCaptureBtn, "CAPTURE LOOPER",
        "Pulsante infinito che congela l'audio istantaneo in un drone/pad etereo fluttuante.");

    chromaBypassBtn.setButtonText ("BYPASS");
    addAndMakeVisible (chromaBypassBtn);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "chromaBypass", chromaBypassBtn));
    registerControlDescription (chromaBypassBtn, "MASTER BYPASS", "Bypassa all'istante l'intero motore audio per il confronto A/B trasparente.");

    // Auto-update badge & Interactive Guide Overlay
    addChildComponent (updateBadge);
    addChildComponent (guideOverlay);
    guideOverlay.setVisible (false);

    startTimerHz (30);
}

ChromaCosmAudioProcessorEditor::~ChromaCosmAudioProcessorEditor()
{
    stopTimer();
    activeFileChooser.reset();
    setLookAndFeel (nullptr);
}

void ChromaCosmAudioProcessorEditor::setupKnob (juce::Slider& s, const juce::String& paramID, juce::Colour accentColour, const juce::String& desc)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
    addAndMakeVisible (s);

    sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, paramID, s));

    registerControlDescription (s, paramID.toUpperCase(), desc);
}

void ChromaCosmAudioProcessorEditor::registerControlDescription (juce::Component& comp, const juce::String& title, const juce::String& desc)
{
    compDescriptions.push_back ({ &comp, title, desc });
}

juce::Rectangle<int> ChromaCosmAudioProcessorEditor::getBannerRepaintBounds() const
{
    const float W = static_cast<float> (getWidth());
    const float H = static_cast<float> (getHeight());
    const float scale = juce::jmin (W / 1020.0f, H / 600.0f);
    const float woodW = 28.0f * scale;
    const float bottomY = H - 36.0f * scale;
    return juce::Rectangle<float> (woodW + 380.0f * scale, bottomY, W - woodW * 2.0f - 580.0f * scale, 24.0f * scale)
        .getSmallestIntegerContainer().expanded (4);
}

juce::Rectangle<int> ChromaCosmAudioProcessorEditor::getScopeRepaintBounds() const
{
    const float W = static_cast<float> (getWidth());
    const float H = static_cast<float> (getHeight());
    const float scale = juce::jmin (W / 1020.0f, H / 600.0f);
    const float woodW = 28.0f * scale;
    const float contentX = woodW + 12.0f * scale;
    const float contentY = 56.0f * scale;
    const float contentW = W - contentX * 2.0f;
    const float panelGap = 8.0f * scale;
    const float totalGaps = panelGap * 4.0f;
    const float modW = (contentW - totalGaps) * 0.195f;
    const float masterW = contentW - (modW * 4.0f + totalGaps);
    const float masterX = contentX + 4.0f * (modW + panelGap);
    return juce::Rectangle<float> (masterX + 8.0f * scale, contentY + 30.0f * scale, masterW - 16.0f * scale, 60.0f * scale)
        .getSmallestIntegerContainer().expanded (2);
}

uint64_t ChromaCosmAudioProcessorEditor::computeUiParamSignature() const
{
    static const char* ids[] = {
        "chromaOrder", "chromaCalib",
        "charType", "charTilt", "charAmount", "charVol",
        "moveType", "moveRate", "moveAmount", "moveDrift", "moveVol",
        "diffType", "diffTime", "diffAmount", "diffDrift", "diffVol",
        "textType", "textTilt", "textAmount", "textVol",
        "chromaMix", "globalTilt", "chromaLevel"
    };
    uint64_t h = 14695981039346656037ull;
    for (const char* id : ids)
    {
        if (auto* v = audioProcessor.apvts.getRawParameterValue (id))
        {
            const uint32_t q = static_cast<uint32_t> (std::lround (v->load() * 1000.0f));
            h ^= q;
            h *= 1099511628211ull;
        }
    }
    return h;
}

void ChromaCosmAudioProcessorEditor::timerCallback()
{
    if (audioProcessor.consumePendingUiSync())
    {
        refreshPresetList();
        lastUiParamSig = 0;
        repaint();
    }

    const int prog = audioProcessor.getCurrentProgram();
    if (presetBox.getSelectedId() != prog + 1)
        presetBox.setSelectedId (prog + 1, juce::dontSendNotification);

    const bool modified = audioProcessor.isPresetModified();
    if (modified != lastObservedModified)
    {
        lastObservedModified = modified;
        updatePresetDisplayName();
    }

    const uint64_t uiSig = computeUiParamSignature();
    if (uiSig != lastUiParamSig)
    {
        lastUiParamSig = uiSig;
        repaint();
        return;
    }

    // Repaint only oscilloscope screen when audio is playing
    const float inM  = audioProcessor.getInputLevel();
    const float outM = audioProcessor.getOutputLevel();
    const bool audioActive = (inM > 0.0005f || outM > 0.0005f || lastInMeter > 0.0005f || lastOutMeter > 0.0005f);
    lastInMeter = inM;
    lastOutMeter = outM;
    if (audioActive)
        repaint (getScopeRepaintBounds());
}

void ChromaCosmAudioProcessorEditor::refreshPresetList()
{
    auto& pm = audioProcessor.getPresetManager();
    const auto& presets = pm.getPresets();
    const int curIdx = pm.getCurrentIndex();
    lastObservedModified = audioProcessor.isPresetModified();

    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < static_cast<int> (presets.size()); ++i)
    {
        const auto& p = presets[static_cast<size_t> (i)];
        juce::String label = p.isFactory ? p.name : ("[User] " + p.name);
        if (i == curIdx && lastObservedModified)
            label = "* " + label;
        presetBox.addItem (label, i + 1);
    }

    if (curIdx >= 0 && curIdx < static_cast<int> (presets.size()))
        presetBox.setSelectedId (curIdx + 1, juce::dontSendNotification);
}

void ChromaCosmAudioProcessorEditor::updatePresetDisplayName()
{
    auto& pm = audioProcessor.getPresetManager();
    const int curIdx = pm.getCurrentIndex();
    const auto& presets = pm.getPresets();
    if (curIdx >= 0 && curIdx < static_cast<int> (presets.size()))
    {
        const auto& p = presets[static_cast<size_t> (curIdx)];
        juce::String label = p.isFactory ? p.name : ("[User] " + p.name);
        if (lastObservedModified)
            label = "* " + label;
        presetBox.changeItemText (curIdx + 1, label);
        presetBox.setText (label, juce::dontSendNotification);
    }
}

void ChromaCosmAudioProcessorEditor::showPromptWindow (
    const juce::String& title,
    const juce::String& prompt,
    const juce::String& initialText,
    std::function<void (const juce::String&)> onConfirm)
{
    auto* aw = new juce::AlertWindow (title, prompt, juce::MessageBoxIconType::NoIcon);
    aw->addTextEditor ("name", initialText, "Preset Name:");
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<ChromaCosmAudioProcessorEditor> safeThis (this);
    juce::Component::SafePointer<juce::AlertWindow> safeAw (aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create (
        [safeThis, safeAw, cb = std::move (onConfirm)] (int result)
        {
            if (result == 1 && safeThis != nullptr && safeAw != nullptr)
            {
                const juce::String text = safeAw->getTextEditorContents ("name").trim();
                if (text.isNotEmpty())
                    cb (text);
            }
        }), true);
}

void ChromaCosmAudioProcessorEditor::showSaveMenu()
{
    auto& pm = audioProcessor.getPresetManager();
    const juce::String curName = pm.getCurrentPresetName();
    const bool isFactory = pm.isCurrentFactory();
    const bool isOverridden = pm.isCurrentOverridden();

    juce::PopupMenu menu;
    menu.addItem (1, isFactory
        ? ("Sovrascrivi '" + curName + "' (Salva Modifiche)")
        : ("Salva / Sovrascrivi '" + curName + "'"));
    menu.addItem (2, "Salva come Nuovo Preset...");
    menu.addSeparator();
    menu.addItem (3, "Rinomina '" + curName + "'...");
    if (!isFactory)
        menu.addItem (4, "Elimina '" + curName + "'");
    else if (isOverridden)
        menu.addItem (4, "Ripristina Preset Originale");
    menu.addSeparator();
    menu.addItem (5, "Importa Preset (.plfpreset / .xml)...");
    menu.addItem (6, "Esporta Preset Corrente (.plfpreset)...");

    juce::Component::SafePointer<ChromaCosmAudioProcessorEditor> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetMenuBtn),
        [safeThis] (int choice)
        {
            if (safeThis == nullptr || choice == 0) return;
            auto& mgr = safeThis->audioProcessor.getPresetManager();
            if (choice == 1)
            {
                if (mgr.overwriteCurrentPreset())
                {
                    safeThis->refreshPresetList();
                    safeThis->repaint();
                }
            }
            else if (choice == 2)
            {
                safeThis->onSaveNewClicked();
            }
            else if (choice == 3)
            {
                safeThis->onRenameClicked();
            }
            else if (choice == 4)
            {
                safeThis->isLoadingPreset = true;
                if (mgr.deleteOrRestoreCurrentPreset())
                {
                    safeThis->refreshPresetList();
                    safeThis->lastUiParamSig = 0;
                    safeThis->repaint();
                }
                safeThis->isLoadingPreset = false;
            }
            else if (choice == 5)
            {
                safeThis->onImportClicked();
            }
            else if (choice == 6)
            {
                safeThis->onExportClicked();
            }
        });
}

void ChromaCosmAudioProcessorEditor::onSaveNewClicked()
{
    const auto suggestion = audioProcessor.getPresetManager().getCurrentPresetName() + " Custom";
    juce::Component::SafePointer<ChromaCosmAudioProcessorEditor> safeThis (this);
    showPromptWindow ("Salva come Nuovo Preset", "Inserisci il nome per il nuovo preset:", suggestion,
        [safeThis] (const juce::String& name)
        {
            if (safeThis == nullptr) return;
            if (safeThis->audioProcessor.getPresetManager().saveNewUserPreset (name))
                safeThis->refreshPresetList();
        });
}

void ChromaCosmAudioProcessorEditor::onRenameClicked()
{
    const auto curName = audioProcessor.getPresetManager().getCurrentPresetName();
    juce::Component::SafePointer<ChromaCosmAudioProcessorEditor> safeThis (this);
    showPromptWindow ("Rinomina Preset", "Inserisci nuovo nome per '" + curName + "':", curName,
        [safeThis] (const juce::String& name)
        {
            if (safeThis == nullptr) return;
            if (safeThis->audioProcessor.getPresetManager().renameCurrentPreset (name))
                safeThis->refreshPresetList();
        });
}

void ChromaCosmAudioProcessorEditor::onImportClicked()
{
    activeFileChooser = std::make_shared<juce::FileChooser> (
        "Importa PLF Little Cosm Preset",
        ChromaCosm::CosmPresetManager::getPresetsDirectory(),
        "*.plfpreset;*.xml");

    juce::Component::SafePointer<ChromaCosmAudioProcessorEditor> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis] (const juce::FileChooser& chooser)
        {
            if (safeThis == nullptr) return;
            auto f = chooser.getResult();
            if (!f.existsAsFile()) return;
            safeThis->isLoadingPreset = true;
            if (safeThis->audioProcessor.getPresetManager().importPresetFromFile (f))
            {
                safeThis->refreshPresetList();
                safeThis->lastUiParamSig = 0;
                safeThis->repaint();
            }
            safeThis->isLoadingPreset = false;
        });
}

void ChromaCosmAudioProcessorEditor::onExportClicked()
{
    const auto defName = ChromaCosm::CosmPresetManager::sanitizeFileName (
        audioProcessor.getPresetManager().getCurrentPresetName()) + ".plfpreset";
    activeFileChooser = std::make_shared<juce::FileChooser> (
        "Esporta PLF Little Cosm Preset",
        ChromaCosm::CosmPresetManager::getPresetsDirectory().getChildFile (defName),
        "*.plfpreset");

    juce::Component::SafePointer<ChromaCosmAudioProcessorEditor> safeThis (this);
    activeFileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis] (const juce::FileChooser& chooser)
        {
            if (safeThis == nullptr) return;
            auto f = chooser.getResult();
            if (f != juce::File())
                safeThis->audioProcessor.getPresetManager().exportPresetToFile (f);
        });
}

void ChromaCosmAudioProcessorEditor::mouseMove (const juce::MouseEvent& event)
{
    updateHoverBannerFromPoint (event.getPosition());
}

void ChromaCosmAudioProcessorEditor::updateHoverBannerFromPoint (juce::Point<int> pt)
{
    for (const auto& box : interactiveBoxes)
    {
        if (box.bounds.contains (pt))
        {
            if (currentHoverTitle != box.hoverTitle || currentHoverText != box.hoverDesc)
            {
                currentHoverTitle = box.hoverTitle;
                currentHoverText  = box.hoverDesc;
                repaint (getBannerRepaintBounds());
            }
            return;
        }
    }

    for (const auto& cd : compDescriptions)
    {
        if (cd.comp != nullptr && cd.comp->isVisible())
        {
            if (cd.comp->getBounds().contains (pt))
            {
                if (currentHoverTitle != cd.title || currentHoverText != cd.desc)
                {
                    currentHoverTitle = cd.title;
                    currentHoverText  = cd.desc;
                    repaint (getBannerRepaintBounds());
                }
                return;
            }
        }
    }
}

void ChromaCosmAudioProcessorEditor::mouseDown (const juce::MouseEvent& event)
{
    auto pt = event.getPosition();
    for (const auto& box : interactiveBoxes)
    {
        if (box.bounds.contains (pt))
        {
            if (auto* p = audioProcessor.apvts.getParameter (box.paramID))
            {
                p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (box.choiceIndex)));
                currentHoverTitle = box.hoverTitle;
                currentHoverText  = box.hoverDesc;
                repaint();
                return;
            }
        }
    }
}

//==============================================================================
void ChromaCosmAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float W = static_cast<float> (getWidth());
    const float H = static_cast<float> (getHeight());
    const float scale = juce::jmin (W / 1020.0f, H / 600.0f);

    // 1. Vintage Mahogany Wood Outer Cheeks (Soundtoys Side Panels)
    const float woodW = 28.0f * scale;

    auto drawWoodCheek = [&g] (float x, float y, float w, float h, bool isRight)
    {
        juce::ColourGradient woodGrad (juce::Colour (0xFF4A2311), x, y,
                                       juce::Colour (0xFF241007), x + w, y, false);
        woodGrad.addColour (0.35, juce::Colour (0xFF582A14));
        woodGrad.addColour (0.75, juce::Colour (0xFF36180A));
        g.setGradientFill (woodGrad);
        g.fillRect (x, y, w, h);

        // Subtle vertical wood grain lines
        g.setColour (juce::Colour (0x1A000000));
        for (float lx = x + 3.0f; lx < x + w - 2.0f; lx += 4.0f)
            g.drawVerticalLine (static_cast<int> (lx), y, y + h);

        // Edge highlights & shadow
        g.setColour (isRight ? juce::Colour (0x44000000) : juce::Colour (0x44FFFFFF));
        g.drawVerticalLine (static_cast<int> (x), y, y + h);
        g.setColour (isRight ? juce::Colour (0x44FFFFFF) : juce::Colour (0x44000000));
        g.drawVerticalLine (static_cast<int> (x + w - 1.0f), y, y + h);
    };

    drawWoodCheek (0.0f, 0.0f, woodW, H, false);
    drawWoodCheek (W - woodW, 0.0f, woodW, H, true);

    // 2. Heavy Metal Industrial Faceplate (Inside Wood Frame)
    auto chassisRect = juce::Rectangle<float> (woodW, 0.0f, W - woodW * 2.0f, H);
    juce::ColourGradient faceGrad (juce::Colour (0xFF1A1B22), chassisRect.getX(), 0.0f,
                                   juce::Colour (0xFF101115), chassisRect.getX(), H, false);
    g.setGradientFill (faceGrad);
    g.fillRect (chassisRect);

    // Bezel shadow from wood
    g.setColour (juce::Colour (0x88000000));
    g.drawVerticalLine (static_cast<int> (woodW), 0.0f, H);
    g.drawVerticalLine (static_cast<int> (W - woodW), 0.0f, H);

    // 3. Realistic Metallic Flathead Screws in the 4 Corners
    auto drawScrew = [&g] (float cx, float cy, float r)
    {
        g.setColour (juce::Colour (0x55000000));
        g.fillEllipse (cx - r + 1.5f, cy - r + 2.0f, r * 2.0f, r * 2.0f);

        juce::ColourGradient screwGrad (juce::Colour (0xFF8A8D9A), cx - r * 0.5f, cy - r * 0.5f,
                                        juce::Colour (0xFF3A3C44), cx + r * 0.5f, cy + r * 0.5f, true);
        g.setGradientFill (screwGrad);
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);

        g.setColour (juce::Colour (0xFFB0B4C4));
        g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 0.8f);

        // Screwdriver slot
        g.setColour (juce::Colour (0xFF14151A));
        g.drawLine (cx - r * 0.65f, cy, cx + r * 0.65f, cy, 1.8f);
    };

    const float screwMarginX = woodW + 16.0f * scale;
    const float screwMarginY = 18.0f * scale;
    const float screwR = 6.5f * scale;
    drawScrew (screwMarginX, screwMarginY, screwR);
    drawScrew (W - screwMarginX, screwMarginY, screwR);
    drawScrew (screwMarginX, H - screwMarginY, screwR);
    drawScrew (W - screwMarginX, H - screwMarginY, screwR);

    // 4. Top Rack Toolbar (Recessed Preset Display & Branding)
    auto topBarRect = juce::Rectangle<float> (woodW + 36.0f * scale, 8.0f * scale, W - (woodW + 36.0f * scale) * 2.0f, 40.0f * scale);
    g.setColour (juce::Colour (0xFF13141A));
    g.fillRoundedRectangle (topBarRect, 6.0f * scale);
    g.setColour (juce::Colour (0xFF2B2E3C));
    g.drawRoundedRectangle (topBarRect, 6.0f * scale, 1.0f);

    // 5. Four Distinctive Vintage Colored Module Blocks + Master Section
    const float contentX = woodW + 12.0f * scale;
    const float contentY = 56.0f * scale;
    const float contentW = W - contentX * 2.0f;
    const float contentH = H - contentY - 42.0f * scale;

    const float panelGap = 8.0f * scale;
    const float totalGaps = panelGap * 4.0f;
    const float modW = (contentW - totalGaps) * 0.195f;
    const float masterW = contentW - (modW * 4.0f + totalGaps);

    struct PanelDef
    {
        juce::String name;
        juce::String letter;
        juce::Colour colTop, colBot;
        juce::Colour textCol;
        juce::Colour accentCol;
        int activeAlgo;
        std::vector<juce::String> algos;
    };

    int curChar = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("charType")->load());
    int curMove = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("moveType")->load());
    int curDiff = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("diffType")->load());
    int curText = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("textType")->load());

    std::vector<PanelDef> panels = {
        // [A] CHARACTER: Vintage Mustard Yellow / Ochre
        { "CHARACTER", "[A]", juce::Colour (0xFFC89224), juce::Colour (0xFFA87216), juce::Colour (0xFF16171C), juce::Colour (0xFFD97706), curChar,
          { "OFF", "DRIVE", "SWEETEN", "FUZZ", "HOWL", "SWELL" } },
        // [B] MOVEMENT: Deep Petrol Teal / Slate Cyan
        { "MOVEMENT",  "[B]", juce::Colour (0xFF185868), juce::Colour (0xFF103E4A), juce::Colour (0xFFF5F5EE), juce::Colour (0xFF06B6D4), curMove,
          { "OFF", "DOUBLER", "VIBRATO", "PHASER", "TREMOLO", "PITCH" } },
        // [C] DIFFUSION: Warm Vintage Crimson Red
        { "DIFFUSION", "[C]", juce::Colour (0xFF9E2323), juce::Colour (0xFF7A1616), juce::Colour (0xFFFFF5EE), juce::Colour (0xFFFF3333), curDiff,
          { "OFF", "CASCADE", "REELS", "SPACE", "COLLAGE", "REVERSE" } },
        // [D] TEXTURE: Deep Forest Olive Slate
        { "TEXTURE",   "[D]", juce::Colour (0xFF244432), juce::Colour (0xFF183222), juce::Colour (0xFFEAF5EE), juce::Colour (0xFF10B981), curText,
          { "OFF", "FILTER", "SQUASH", "CASSETTE", "BROKEN", "INTERFERE" } }
    };

    auto curOrder = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("chromaOrder")->load());
    const auto orderSlots = ChromaCosm::ChromaEngine::getRoutingOrder (curOrder);

    const float btnStartY = contentY + 30.0f * scale;
    const float btnH = 20.0f * scale;
    const float btnGap = 4.0f * scale;
    const float knobRow1Y = btnStartY + 3.0f * (btnH + btnGap) + 12.0f * scale;
    const float knobRow2Y = knobRow1Y + 110.0f * scale;
    const float halfW = (modW - 16.0f * scale) * 0.5f;

    for (int pIdx = 0; pIdx < 4; ++pIdx)
    {
        const auto& p = panels[pIdx];
        float px = contentX + pIdx * (modW + panelGap);
        auto pRect = juce::Rectangle<float> (px, contentY, modW, contentH);

        // Beveled colored modular panel card
        juce::ColourGradient panelGrad (p.colTop, px, contentY,
                                        p.colBot, px, contentY + contentH, false);
        g.setGradientFill (panelGrad);
        g.fillRoundedRectangle (pRect, 6.0f * scale);

        // Inner shadow and subtle metallic edge
        g.setColour (juce::Colour (0x33FFFFFF));
        g.drawRoundedRectangle (pRect.reduced (0.8f), 6.0f * scale, 1.0f);
        g.setColour (juce::Colour (0x44000000));
        g.drawRoundedRectangle (pRect, 6.0f * scale, 1.4f);

        // Header: Module Name & Pos Badge
        int posInChain = 1;
        for (int s = 0; s < 4; ++s)
            if (orderSlots[s] == pIdx)
                posInChain = s + 1;

        g.setColour (p.textCol);
        g.setFont (juce::Font (13.0f * scale, juce::Font::bold));
        g.drawText (p.letter + " " + p.name, px + 8.0f * scale, contentY + 7.0f * scale, modW - 50.0f * scale, 18.0f * scale, juce::Justification::left);

        // Position Badge (e.g. #1, #2)
        auto badgeRect = juce::Rectangle<float> (px + modW - 36.0f * scale, contentY + 7.0f * scale, 28.0f * scale, 18.0f * scale);
        g.setColour (juce::Colour (0x33000000));
        g.fillRoundedRectangle (badgeRect, 4.0f * scale);
        g.setColour (p.textCol);
        g.setFont (juce::Font (11.0f * scale, juce::Font::bold));
        g.drawText ("#" + juce::String (posInChain), badgeRect, juce::Justification::centred);

        // Tactile Mode Pushbuttons (2 cols x 3 rows)
        const float btnW = (modW - 18.0f * scale) * 0.5f;

        for (int a = 0; a < 6; ++a)
        {
            int col = a % 2;
            int row = a / 2;
            float bx = (col == 0) ? (px + 7.0f * scale) : (px + 11.0f * scale + btnW);
            float by = btnStartY + row * (btnH + btnGap);
            auto btnRect = juce::Rectangle<float> (bx, by, btnW, btnH);

            bool isSelected = (p.activeAlgo == a);

            // Tactile Button Chassis
            g.setColour (isSelected ? juce::Colour (0xFF181A22) : juce::Colour (0x33000000));
            g.fillRoundedRectangle (btnRect, 3.5f * scale);
            g.setColour (isSelected ? p.accentCol : juce::Colour (0x33FFFFFF));
            g.drawRoundedRectangle (btnRect, 3.5f * scale, 1.0f);

            // Backlit Square LED Jewel
            auto ledRect = juce::Rectangle<float> (btnRect.getX() + 5.0f * scale, btnRect.getCentreY() - 3.5f * scale, 7.0f * scale, 7.0f * scale);
            if (isSelected)
            {
                g.setColour (p.accentCol);
                g.fillRoundedRectangle (ledRect, 2.0f * scale);
                // Glowing bloom
                g.setColour (p.accentCol.withAlpha (0.45f));
                g.drawRoundedRectangle (ledRect.expanded (1.5f), 2.0f * scale, 1.0f);
            }
            else
            {
                g.setColour (juce::Colour (0xFF353844));
                g.fillRoundedRectangle (ledRect, 2.0f * scale);
            }

            // Button Label with slight condensing so long words never clip
            g.setColour (isSelected ? juce::Colour (0xFFFFFFFF) : p.textCol.withAlpha (0.85f));
            g.setFont (juce::Font (8.8f * scale, isSelected ? juce::Font::bold : juce::Font::plain).withHorizontalScale (0.92f));
            g.drawText (p.algos[a], btnRect.getX() + 15.0f * scale, btnRect.getY(), btnRect.getWidth() - 17.0f * scale, btnRect.getHeight(), juce::Justification::centredLeft);
        }

        // Draw Knobs via Symmetrical Stations (Exact match with resized())
        const float st1X = px + 6.0f * scale;
        const float st2X = px + modW - 6.0f * scale - halfW;
        const float st3X = px + (modW - halfW) * 0.5f;

        auto st1 = computeKnobStation (st1X, knobRow1Y, halfW, 52.0f * scale, scale);
        auto st2 = computeKnobStation (st2X, knobRow1Y, halfW, 52.0f * scale, scale);
        auto st3 = computeKnobStation (st3X, knobRow2Y, halfW, 50.0f * scale, scale);

        if (pIdx == 0) // CHARACTER
        {
            float amt = audioProcessor.apvts.getRawParameterValue ("charAmount")->load();
            float tilt = audioProcessor.apvts.getRawParameterValue ("charTilt")->load();
            float vol = audioProcessor.apvts.getRawParameterValue ("charVol")->load();

            drawKnobStation (g, st1, p.textCol, "DRIVE", "MIN", "MAX", juce::String (amt * 10.0f, 1), scale);
            drawKnobStation (g, st2, p.textCol, "COLOR", "WARM", "BRT", (tilt < 0.48f ? "WARM" : (tilt > 0.52f ? "BRIGHT" : "FLAT")), scale);
            drawKnobStation (g, st3, p.textCol, "LEVEL", "0%", "100%", juce::String (static_cast<int> (vol * 100.0f)) + "%", scale);
        }
        else if (pIdx == 1) // MOVEMENT
        {
            float rate = audioProcessor.apvts.getRawParameterValue ("moveRate")->load();
            float amt = audioProcessor.apvts.getRawParameterValue ("moveAmount")->load();
            float drift = audioProcessor.apvts.getRawParameterValue ("moveDrift")->load();

            drawKnobStation (g, st1, p.textCol, "SPEED", "SLOW", "FAST", juce::String (0.12f * std::pow (55.0f, rate), 1) + " Hz", scale);
            drawKnobStation (g, st2, p.textCol, "DEPTH", "0%", "100%", juce::String (static_cast<int> (amt * 100.0f)) + "%", scale);
            drawKnobStation (g, st3, p.textCol, "DRIFT", "MIN", "MAX", juce::String (static_cast<int> (drift * 100.0f)) + "%", scale);
        }
        else if (pIdx == 2) // DIFFUSION
        {
            float time = audioProcessor.apvts.getRawParameterValue ("diffTime")->load();
            float amt = audioProcessor.apvts.getRawParameterValue ("diffAmount")->load();
            float drift = audioProcessor.apvts.getRawParameterValue ("diffDrift")->load();

            drawKnobStation (g, st1, p.textCol, "TIME", "SHORT", "LONG", juce::String (static_cast<int> ((0.055f + time * time * 1.15f) * 1000.0f)) + " ms", scale);
            drawKnobStation (g, st2, p.textCol, "REPEATS", "MIN", "MAX", juce::String (static_cast<int> (amt * 100.0f)) + "%", scale);
            drawKnobStation (g, st3, p.textCol, "WOW", "0%", "100%", juce::String (static_cast<int> (drift * 100.0f)) + "%", scale);
        }
        else if (pIdx == 3) // TEXTURE
        {
            float tilt = audioProcessor.apvts.getRawParameterValue ("textTilt")->load();
            float amt = audioProcessor.apvts.getRawParameterValue ("textAmount")->load();
            float vol = audioProcessor.apvts.getRawParameterValue ("textVol")->load();

            drawKnobStation (g, st1, p.textCol, "FILTER", "DARK", "BRT", juce::String (static_cast<int> (110.0f * std::pow (125.0f, tilt))) + " Hz", scale);
            drawKnobStation (g, st2, p.textCol, "GRIT", "CLEAN", "CRUSH", juce::String (static_cast<int> (amt * 100.0f)) + "%", scale);
            drawKnobStation (g, st3, p.textCol, "WEAR", "0%", "100%", juce::String (static_cast<int> (vol * 100.0f)) + "%", scale);
        }
    }

    // 6. Section 5: MASTER CONSOLE (Right Section)
    const float masterX = contentX + 4.0f * (modW + panelGap);
    auto masterRect = juce::Rectangle<float> (masterX, contentY, masterW, contentH);

    juce::ColourGradient mGrad (juce::Colour (0xFF181A22), masterX, contentY,
                                juce::Colour (0xFF0E0F14), masterX, contentY + contentH, false);
    g.setGradientFill (mGrad);
    g.fillRoundedRectangle (masterRect, 6.0f * scale);
    g.setColour (juce::Colour (0xFF2F3240));
    g.drawRoundedRectangle (masterRect, 6.0f * scale, 1.2f);

    // Header
    g.setColour (juce::Colour (0xFFF3F4F6));
    g.setFont (juce::Font (13.0f * scale, juce::Font::bold));
    g.drawText ("MASTER CONSOLE", masterX + 12.0f * scale, contentY + 7.0f * scale, masterW - 24.0f * scale, 18.0f * scale, juce::Justification::left);

    // Oscilloscope & Level Meter Screen
    auto scopeBox = juce::Rectangle<float> (masterX + 8.0f * scale, contentY + 30.0f * scale, masterW - 16.0f * scale, 60.0f * scale);
    g.setColour (juce::Colour (0xFF07080C));
    g.fillRoundedRectangle (scopeBox, 5.0f * scale);
    g.setColour (juce::Colour (0xFF262936));
    g.drawRoundedRectangle (scopeBox, 5.0f * scale, 1.0f);

    // CRT subtle grid
    g.setColour (juce::Colour (0x1500E5FF));
    g.drawHorizontalLine (static_cast<int> (scopeBox.getY() + 22.0f * scale), scopeBox.getX(), scopeBox.getRight());
    g.drawVerticalLine (static_cast<int> (scopeBox.getCentreX()), scopeBox.getY(), scopeBox.getY() + 44.0f * scale);

    // Waveform trace (upper CRT area)
    std::array<float, 128> scopeData;
    audioProcessor.getScopeData (scopeData);
    juce::Path wavePath;
    float stepX = scopeBox.getWidth() / 128.0f;
    float midY = scopeBox.getY() + 22.0f * scale;
    wavePath.startNewSubPath (scopeBox.getX(), midY);
    for (int s = 0; s < 128; ++s)
    {
        float yVal = midY - scopeData[s] * (18.0f * scale);
        wavePath.lineTo (scopeBox.getX() + s * stepX, juce::jlimit (scopeBox.getY() + 2.0f, scopeBox.getY() + 42.0f * scale, yVal));
    }
    g.setColour (juce::Colour (0xFF00E5FF));
    g.strokePath (wavePath, juce::PathStrokeType (1.5f * scale));

    // Peak Meter Section (lower CRT area)
    g.setColour (juce::Colour (0xFF1E212D));
    g.drawHorizontalLine (static_cast<int> (scopeBox.getBottom() - 17.0f * scale), scopeBox.getX() + 4.0f * scale, scopeBox.getRight() - 4.0f * scale);

    float inMeter = audioProcessor.getInputLevel();
    float outMeter = audioProcessor.getOutputLevel();

    auto drawMeter = [&g, scale] (float x, float y, float w, float h, float level, const juce::String& lbl)
    {
        g.setColour (juce::Colour (0xFF717585));
        g.setFont (juce::Font (7.5f * scale, juce::Font::bold));
        g.drawText (lbl, x, y - 1.0f, 16.0f * scale, h, juce::Justification::centredLeft);

        float barX = x + 18.0f * scale;
        float barW = w - 18.0f * scale;
        g.setColour (juce::Colour (0xFF12131A));
        g.fillRoundedRectangle (barX, y, barW, h, 1.5f);

        float fillW = barW * juce::jlimit (0.0f, 1.0f, level);
        if (fillW > 1.0f)
        {
            juce::Colour c = (level > 0.85f) ? juce::Colour (0xFFFF3333) : ((level > 0.65f) ? juce::Colour (0xFFF59E0B) : juce::Colour (0xFF10B981));
            g.setColour (c);
            g.fillRoundedRectangle (barX, y, fillW, h, 1.5f);
        }
    };

    const float meterY = scopeBox.getBottom() - 12.0f * scale;
    const float halfMeterW = (scopeBox.getWidth() - 16.0f * scale) * 0.5f;
    drawMeter (scopeBox.getX() + 6.0f * scale, meterY, halfMeterW, 5.0f * scale, inMeter, "IN");
    drawMeter (scopeBox.getX() + 10.0f * scale + halfMeterW, meterY, halfMeterW, 5.0f * scale, outMeter, "OUT");

    // Master Knobs via Symmetrical Stations
    const float mKnobRow1Y = contentY + 104.0f * scale;
    const float mKnobRow2Y = mKnobRow1Y + 108.0f * scale;
    const float mHalfW = (masterW - 18.0f * scale) * 0.5f;
    const float mst1X = masterX + 6.0f * scale;
    const float mst2X = masterX + masterW - 6.0f * scale - mHalfW;
    const float mst3W = masterW - 28.0f * scale;
    const float mst3X = masterX + 14.0f * scale;

    auto mst1 = computeKnobStation (mst1X, mKnobRow1Y, mHalfW, 46.0f * scale, scale);
    auto mst2 = computeKnobStation (mst2X, mKnobRow1Y, mHalfW, 46.0f * scale, scale);
    auto mst3 = computeKnobStation (mst3X, mKnobRow2Y, mst3W,  58.0f * scale, scale);

    float tilt = audioProcessor.apvts.getRawParameterValue ("globalTilt")->load();
    float outLevel = audioProcessor.apvts.getRawParameterValue ("chromaLevel")->load();
    float mix = audioProcessor.apvts.getRawParameterValue ("chromaMix")->load();

    float tiltDb = (tilt - 0.5f) * 12.0f;
    float outDb = (outLevel - 0.75f) * 24.0f;

    drawKnobStation (g, mst1, juce::Colour (0xFFF3F4F6), "TILT EQ", "DARK", "BRT", (tiltDb > 0.05f ? "+" : "") + juce::String (tiltDb, 1) + " dB", scale);
    drawKnobStation (g, mst2, juce::Colour (0xFFF3F4F6), "OUTPUT", "-12dB", "+12dB", (outDb > 0.05f ? "+" : "") + juce::String (outDb, 1) + " dB", scale);
    drawKnobStation (g, mst3, juce::Colour (0xFF38BDF8), "MIX", "DRY", "WET", juce::String (static_cast<int> (mix * 100.0f)) + "%", scale);

    // 7. Bottom Branding Bar (Soundtoys Iconic Lowercase Typography)
    const float bottomY = H - 36.0f * scale;

    // "little cosm" logo
    g.setFont (juce::Font (19.0f * scale, juce::Font::bold));
    g.setColour (juce::Colour (0xFFE11D48)); // Warm Crimson Red "little"
    g.drawText ("little", woodW + 18.0f * scale, bottomY, 50.0f * scale, 24.0f * scale, juce::Justification::left);

    g.setColour (juce::Colour (0xFFF3F4F6)); // White "cosm"
    g.drawText ("cosm", woodW + 66.0f * scale, bottomY, 60.0f * scale, 24.0f * scale, juce::Justification::left);

    g.setFont (juce::Font (11.0f * scale));
    g.setColour (juce::Colour (0xFF9CA3AF));
    g.drawText ("4-module analog color & texture engine", woodW + 128.0f * scale, bottomY + 2.0f * scale, 240.0f * scale, 22.0f * scale, juce::Justification::left);

    // Right logo: "PLF ANTIGRAVITY"
    g.setFont (juce::Font (12.0f * scale, juce::Font::bold));
    g.setColour (juce::Colour (0xFFF3F4F6));
    g.drawText ("PLF ANTIGRAVITY", W - woodW - 190.0f * scale, bottomY, 170.0f * scale, 22.0f * scale, juce::Justification::right);

    // Bottom Interactive Hover Status Banner (Coordinates 100% match getBannerRepaintBounds())
    auto bannerRect = juce::Rectangle<float> (woodW + 380.0f * scale, bottomY, W - woodW * 2.0f - 580.0f * scale, 24.0f * scale);
    g.setColour (juce::Colour (0xFF0E0F14));
    g.fillRoundedRectangle (bannerRect, 4.0f * scale);
    g.setColour (juce::Colour (0xFF272936));
    g.drawRoundedRectangle (bannerRect, 4.0f * scale, 1.0f);

    g.setFont (juce::Font (10.5f * scale, juce::Font::bold));
    g.setColour (juce::Colour (0xFFD97706));
    g.drawText (currentHoverTitle + ":", bannerRect.getX() + 8.0f * scale, bannerRect.getY(), 130.0f * scale, bannerRect.getHeight(), juce::Justification::centredLeft);

    g.setFont (juce::Font (10.0f * scale));
    g.setColour (juce::Colour (0xFFE5E7EB));
    g.drawText (currentHoverText, bannerRect.getX() + 142.0f * scale, bannerRect.getY(), bannerRect.getWidth() - 148.0f * scale, bannerRect.getHeight(), juce::Justification::centredLeft, true);
}

//==============================================================================
void ChromaCosmAudioProcessorEditor::resized()
{
    const float W = static_cast<float> (getWidth());
    const float H = static_cast<float> (getHeight());
    const float scale = juce::jmin (W / 1020.0f, H / 600.0f);
    const float woodW = 28.0f * scale;

    guideOverlay.setBounds (getLocalBounds());

    // Top Bar Controls (Streamlined, balanced, perfectly anchored)
    auto topBarRect = juce::Rectangle<float> (woodW + 36.0f * scale, 8.0f * scale, W - (woodW + 36.0f * scale) * 2.0f, 40.0f * scale);
    const float topY = topBarRect.getY() + 7.0f * scale;
    const float topH = 26.0f * scale;

    float curX = topBarRect.getX() + 8.0f * scale;
    prevPresetBtn.setBounds   (static_cast<int> (curX), static_cast<int> (topY), static_cast<int> (24.0f * scale),  static_cast<int> (topH));
    curX += 26.0f * scale;
    presetBox.setBounds       (static_cast<int> (curX), static_cast<int> (topY), static_cast<int> (185.0f * scale), static_cast<int> (topH));
    curX += 187.0f * scale;
    nextPresetBtn.setBounds   (static_cast<int> (curX), static_cast<int> (topY), static_cast<int> (24.0f * scale),  static_cast<int> (topH));
    curX += 28.0f * scale;
    presetMenuBtn.setBounds   (static_cast<int> (curX), static_cast<int> (topY), static_cast<int> (78.0f * scale),  static_cast<int> (topH));
    curX += 86.0f * scale;

    chromaOrderBox.setBounds  (static_cast<int> (curX), static_cast<int> (topY), static_cast<int> (210.0f * scale), static_cast<int> (topH));
    curX += 218.0f * scale;

    chromaCalibBox.setBounds  (static_cast<int> (curX), static_cast<int> (topY), static_cast<int> (136.0f * scale), static_cast<int> (topH));

    // Right-pinned utilities in Top Bar
    openGuideBtn.setBounds    (static_cast<int> (topBarRect.getRight() - 84.0f * scale),  static_cast<int> (topY), static_cast<int> (76.0f * scale), static_cast<int> (topH));
    tapTempoBtn.setBounds     (static_cast<int> (topBarRect.getRight() - 136.0f * scale), static_cast<int> (topY), static_cast<int> (44.0f * scale), static_cast<int> (topH));
    updateBadge.setBounds     (static_cast<int> (W - woodW - 144.0f * scale), static_cast<int> (H - 31.0f * scale), static_cast<int> (130.0f * scale), static_cast<int> (21.0f * scale));
    guideOverlay.toFront (false);

    // Module Bounds & Knob Placements
    const float contentX = woodW + 12.0f * scale;
    const float contentY = 56.0f * scale;
    const float contentW = W - contentX * 2.0f;
    const float contentH = H - contentY - 42.0f * scale;

    const float panelGap = 8.0f * scale;
    const float totalGaps = panelGap * 4.0f;
    const float modW = (contentW - totalGaps) * 0.195f;
    const float masterW = contentW - (modW * 4.0f + totalGaps);

    const float btnStartY = contentY + 30.0f * scale;
    const float btnH = 20.0f * scale;
    const float btnGap = 4.0f * scale;
    const float knobRow1Y = btnStartY + 3.0f * (btnH + btnGap) + 12.0f * scale;
    const float knobRow2Y = knobRow1Y + 110.0f * scale;
    const float halfW = (modW - 16.0f * scale) * 0.5f;

    // Helper: place sliders using identical geometry as paint()
    auto assignStation = [this, knobRow1Y, knobRow2Y, halfW, scale, modW] (
        float px, juce::Slider& s1, juce::Slider& s2, juce::Slider& s3)
    {
        const float st1X = px + 6.0f * scale;
        const float st2X = px + modW - 6.0f * scale - halfW;
        const float st3X = px + (modW - halfW) * 0.5f;

        auto st1 = computeKnobStation (st1X, knobRow1Y, halfW, 52.0f * scale, scale);
        auto st2 = computeKnobStation (st2X, knobRow1Y, halfW, 52.0f * scale, scale);
        auto st3 = computeKnobStation (st3X, knobRow2Y, halfW, 50.0f * scale, scale);

        s1.setBounds (st1.sliderBounds);
        s2.setBounds (st2.sliderBounds);
        s3.setBounds (st3.sliderBounds);
    };

    // Strip A [CHARACTER]
    assignStation (contentX + 0.0f * (modW + panelGap), charAmtKnob, charTiltKnob, charVolKnob);

    // Strip B [MOVEMENT]
    assignStation (contentX + 1.0f * (modW + panelGap), moveRateKnob, moveAmtKnob, moveDriftKnob);

    // Strip C [DIFFUSION]
    assignStation (contentX + 2.0f * (modW + panelGap), diffTimeKnob, diffAmtKnob, diffDriftKnob);

    // Strip D [TEXTURE]
    assignStation (contentX + 3.0f * (modW + panelGap), textTiltKnob, textAmtKnob, textVolKnob);

    // Master Console
    float mX = contentX + 4.0f * (modW + panelGap);
    const float mKnobRow1Y = contentY + 104.0f * scale;
    const float mKnobRow2Y = mKnobRow1Y + 108.0f * scale;
    const float mHalfW = (masterW - 18.0f * scale) * 0.5f;
    const float mst1X = mX + 6.0f * scale;
    const float mst2X = mX + masterW - 6.0f * scale - mHalfW;
    const float mst3W = masterW - 28.0f * scale;
    const float mst3X = mX + 14.0f * scale;

    auto mst1 = computeKnobStation (mst1X, mKnobRow1Y, mHalfW, 46.0f * scale, scale);
    auto mst2 = computeKnobStation (mst2X, mKnobRow1Y, mHalfW, 46.0f * scale, scale);
    auto mst3 = computeKnobStation (mst3X, mKnobRow2Y, mst3W,  58.0f * scale, scale);

    globalTiltKnob.setBounds  (mst1.sliderBounds);
    chromaLevelKnob.setBounds (mst2.sliderBounds);
    chromaMixKnob.setBounds   (mst3.sliderBounds);

    // Master Footswitch Buttons
    const float footBtnY = contentY + contentH - 42.0f * scale;
    const float footBtnW = (masterW - 22.0f * scale) * 0.5f;
    chromaCaptureBtn.setBounds (static_cast<int> (mX + 7.0f * scale), static_cast<int> (footBtnY),
                                static_cast<int> (footBtnW), static_cast<int> (32.0f * scale));
    chromaBypassBtn.setBounds  (static_cast<int> (mX + 15.0f * scale + footBtnW), static_cast<int> (footBtnY),
                                static_cast<int> (footBtnW), static_cast<int> (32.0f * scale));

    // Update Clickable Hitboxes for the 6 Algorithm pushbuttons per module
    interactiveBoxes.clear();

    struct ModChoiceDesc
    {
        juce::String paramID;
        std::vector<std::pair<juce::String, juce::String>> choices;
    };

    std::vector<ModChoiceDesc> modChoices = {
        { "charType", {
            { "OFF",     "Modulo Character disattivato (bypass)." },
            { "DRIVE",   "Saturazione calda a valvole asimmetrica per calore e corpo." },
            { "SWEETEN", "Compressione dinamica a nastro e arricchimento armonico." },
            { "FUZZ",    "Distorsione analogica al germanio graffiante e carica." },
            { "HOWL",    "Saturazione risonante calda che urla sulle frequenze medie." },
            { "SWELL",   "Inviluppo dinamico che crea fade-in ed effetti pad orchestrali." }
        }},
        { "moveType", {
            { "OFF",     "Modulo Movement disattivato (bypass)." },
            { "DOUBLER", "Raddoppio stereo micro-detunato per dare spazialita e larghezza." },
            { "VIBRATO", "Vibrato organico a nastro con Wow & Flutter instabile." },
            { "PHASER",  "Phaser analogico vintage a 4 stadi con feedback setoso." },
            { "TREMOLO", "Modulazione di ampiezza ottica ritmica sincronizzata." },
            { "PITCH",   "Piccolo detune continuo a spirale per dare dimensione epica." }
        }},
        { "diffType", {
            { "OFF",     "Modulo Diffusion disattivato (bypass)." },
            { "CASCADE", "Delay a cascata stereo con rimbalzi ritmici tridimensionali." },
            { "REELS",   "Eco a bobina magnetica Reel-to-Reel con smorzamento naturale." },
            { "SPACE",   "Riverbero plate profondo con code fluttuanti ed eteree." },
            { "COLLAGE", "Diffusione multi-tap frammentata con echi incrociati." },
            { "REVERSE", "Riproduzione a nastro al contrario con code backwards." }
        }},
        { "textType", {
            { "OFF",         "Modulo Texture disattivato (bypass)." },
            { "FILTER",      "Filtro risonante Cytomic TPT LPF/HPF analogico da studio." },
            { "SQUASH",      "Compressore ottico vintage con pompaggio caldo e punch." },
            { "CASSETTE",    "Emulazione cassetta a nastro Lo-Fi con usura e flutter." },
            { "BROKEN",      "Degrado meccanico stile vinile graffiato e bobine usurate." },
            { "INTERFERE",   "Disturbo radiofonico AM e interferenza vintage da studio." }
        }}
    };

    for (int pIdx = 0; pIdx < 4; ++pIdx)
    {
        float px = contentX + pIdx * (modW + panelGap);
        const float btnW = (modW - 18.0f * scale) * 0.5f;

        const auto& mc = modChoices[pIdx];

        for (int a = 0; a < 6; ++a)
        {
            int col = a % 2;
            int row = a / 2;
            float bx = (col == 0) ? (px + 7.0f * scale) : (px + 11.0f * scale + btnW);
            float by = btnStartY + row * (btnH + btnGap);
            auto r = juce::Rectangle<int> (static_cast<int> (bx),
                                           static_cast<int> (by),
                                           static_cast<int> (btnW), static_cast<int> (btnH));

            interactiveBoxes.push_back ({
                r, mc.paramID, a, mc.choices[a].first,
                mc.paramID.toUpperCase() + ": " + mc.choices[a].first,
                mc.choices[a].second
            });
        }
    }
}

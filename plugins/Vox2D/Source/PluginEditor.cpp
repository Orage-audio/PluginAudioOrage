#include "PluginEditor.h"

namespace
{
    constexpr float kMinGraphDb = -48.0f;
    constexpr float kMaxGraphDb = 6.0f;

    inline float dbToNorm (float db) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db - kMinGraphDb) / (kMaxGraphDb - kMinGraphDb));
    }
}

Vox2DAudioProcessorEditor::Vox2DAudioProcessorEditor (Vox2DAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), guideOverlay (customLookAndFeel)
{
    setLookAndFeel (&customLookAndFeel);
    tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 350);
    tooltipWindow->setLookAndFeel (&customLookAndFeel);

    //==========================================================================
    // 1. Header Bar: Presets, Key, Quick Scale Tabs (Maggiore/Minore/Crom/MIDI)
    //==========================================================================
    const auto& presets = audioProcessor.getPresets();
    for (int i = 0; i < static_cast<int> (presets.size()); ++i)
        presetBox.addItem (presets[static_cast<size_t> (i)].name, i + 1);

    presetBox.setSelectedId (audioProcessor.getCurrentPresetIndex() + 1, juce::dontSendNotification);
    presetBox.setLookAndFeel (&customLookAndFeel);
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
            audioProcessor.loadPreset (idx);
    };
    addAndMakeVisible (presetBox);

    prevPresetBtn.setLookAndFeel (&customLookAndFeel);
    nextPresetBtn.setLookAndFeel (&customLookAndFeel);
    prevPresetBtn.onClick = [this]
    {
        const int n = presetBox.getNumItems();
        if (n > 0)
            presetBox.setSelectedId (((presetBox.getSelectedId() - 2 + n) % n) + 1, juce::sendNotification);
    };
    nextPresetBtn.onClick = [this]
    {
        const int n = presetBox.getNumItems();
        if (n > 0)
            presetBox.setSelectedId ((presetBox.getSelectedId() % n) + 1, juce::sendNotification);
    };
    addAndMakeVisible (prevPresetBtn);
    addAndMakeVisible (nextPresetBtn);

    rootBox.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    rootBox.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (rootBox);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "ROOT_NOTE", rootBox));

    auto setupScaleTab = [this] (juce::TextButton& btn, int scaleIndex, const juce::String& title, const juce::String& desc)
    {
        btn.getProperties().set ("scaleTab", true);
        btn.setLookAndFeel (&customLookAndFeel);
        btn.onClick = [this, scaleIndex]
        {
            if (auto* param = audioProcessor.apvts.getParameter ("SCALE_TYPE"))
                param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (scaleIndex)));
            syncScaleTabStates();
        };
        addAndMakeVisible (btn);
        registerHoverInfo (btn, title, "Selezione Scala Auto-Tune & Armonie", desc);
    };

    setupScaleTab (scaleMajBtn,   0, "SCALA MAGGIORE",  "Blocca l'Auto-Tune e le Armonie sulla scala Maggiore della tonalita scelta.");
    setupScaleTab (scaleMinBtn,   1, "SCALA MINORE",    "Blocca l'Auto-Tune e le Armonie sulla scala Minore naturale della tonalita scelta.");
    setupScaleTab (scaleChromBtn, 2, "SCALA CROMATICA", "Corregge su tutti i 12 semitoni senza forzare una scala specifica.");
    setupScaleTab (scaleMidiBtn,  3, "BLOCCO MIDI",     "Forza l'intonazione della voce sulle note che suoni dalla tastiera MIDI.");

    guideBtn.setLookAndFeel (&customLookAndFeel);
    guideBtn.onClick = [this]
    {
        guideOverlay.setVisible (true);
        guideOverlay.toFront (true);
    };
    addAndMakeVisible (guideBtn);

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.getProperties().set ("bypassBtn", true);
    bypassBtn.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (bypassBtn);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "BYPASS", bypassBtn));

    //==========================================================================
    // 2. Display Deck Controls: Dolcezza Cambio Note, VocAlign Capture & Morph
    //==========================================================================
    humanizeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    humanizeSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    humanizeSlider.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (humanizeSlider);
    sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, "TUNE_HUMANIZE", humanizeSlider));
    registerHoverInfo (humanizeSlider, "DOLCEZZA CAMBIO NOTE", "Morbidezza Transizioni & Vibrato",
                       "Con ROBOT spento, rende il passaggio tra le note fluido, trasparente e impercettibile preservando vibrato e micro-inflessioni.");

    captureAlignBtn.getProperties().set ("primary", true);
    captureAlignBtn.setLookAndFeel (&customLookAndFeel);
    captureAlignBtn.onClick = [this]
    {
        if (auto* pAlignOn = audioProcessor.apvts.getParameter ("MOD_ALIGN"))
            if (pAlignOn->getValue() < 0.5f)
                pAlignOn->setValueNotifyingHost (1.0f);
        preferAlignView = true;
        audioProcessor.toggleAlignCapture();
        repaint();
    };
    addAndMakeVisible (captureAlignBtn);
    registerHoverInfo (captureAlignBtn, "CATTURA AUDIO (VOCALIGN)", "1. Cattura  2. Play in Ableton  3. Stop",
                       "Registra Guida (Sidechain) e Doppia voce, allinea con DTW+WSOLA e si salva automaticamente dentro il progetto di Ableton!");

    clearAlignBtn.setLookAndFeel (&customLookAndFeel);
    clearAlignBtn.onClick = [this]
    {
        audioProcessor.clearAlignCapture();
        repaint();
    };
    addAndMakeVisible (clearAlignBtn);
    registerHoverInfo (clearAlignBtn, "PULISCI CATTURA", "Cancella Buffer Allineamento",
                       "Cancella l'audio catturato in memoria per tornare alla voce live o registrare una nuova sezione.");

    viewFilterBtn.getProperties().set ("scaleTab", true);
    viewFilterBtn.setLookAndFeel (&customLookAndFeel);
    viewFilterBtn.onClick = [this] { preferAlignView = false; repaint(); };
    addAndMakeVisible (viewFilterBtn);
    registerHoverInfo (viewFilterBtn, "VISTA FILTRO & DRIVE", "Grafico Interattivo",
                       "Mostra la curva interattiva di Filtro Radio/Megafono e Saturazione (trascinabile solo partendo dentro il grafico).");

    viewAlignBtn.getProperties().set ("scaleTab", true);
    viewAlignBtn.setLookAndFeel (&customLookAndFeel);
    viewAlignBtn.onClick = [this] { preferAlignView = true; repaint(); };
    addAndMakeVisible (viewAlignBtn);
    registerHoverInfo (viewAlignBtn, "VISTA FORME D'ONDA ALLINEA", "Confronto Guida vs Doppia Allineata",
                       "Mostra le forme d'onda catturate (Ambra = Guida Sidechain, Verde = Doppia Allineata WSOLA) e il cursore live.");

    morphBtn.setClickingTogglesState (true);
    morphBtn.getProperties().set ("primary", true);
    morphBtn.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (morphBtn);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "CHORUS_MORPH", morphBtn));

    //==========================================================================
    // 3. 9 Modular ON/OFF Switches
    //==========================================================================
    setupModToggle (modAlignBtn,   "MOD_ALIGN",   "MODULO ALLINEA (VOCALIGN)", "Accendi / Spegni Riproduzione Allineata",
                    "Attiva o esclude la riproduzione della doppia voce warpata con DTW + WSOLA (0.0 ms, salvata nel progetto).", 1);
    setupModToggle (modTuneBtn,    "MOD_TUNE",    "MODULO INTONAZIONE",         "Accendi / Spegni Auto-Tune Trasparente",
                    "Intonazione piena e naturale (zero perdita di corpo); usa DOLCEZZA NOTE per la morbidezza o ROBOT per l'Hard-Tune aggressivo.", 0);
    setupModToggle (modFormantBtn, "MOD_FORMANT", "MODULO FORMANTE",            "Accendi / Spegni Timbro Gola",
                    "Attiva o disattiva lo spostamento delle formanti vocali (voce piu profonda o piu brillante).", 0);
    setupModToggle (modFilterBtn,  "MOD_FILTER",  "MODULO FILTRO",              "Accendi / Spegni Radio / Megafono",
                    "Attiva o disattiva il filtro passa-banda stile telefono, radio vintage e megafono.", 0);
    setupModToggle (modDriveBtn,   "MOD_DRIVE",   "MODULO SATURAZIONE",         "Accendi / Spegni Tube & Tape Drive",
                    "Attiva o disattiva la saturazione analogica a valvola/nastro con Auto-Gain.", 2);
    setupModToggle (modHarmonyBtn, "MOD_HARMONY", "MODULO ARMONIE",             "Accendi / Spegni Coro Virtuale",
                    "Attiva o disattiva il generatore di armonie fino a 3 voci coerenti con la scala scelta.", 0);
    setupModToggle (modSpaceBtn,   "MOD_SPACE",   "MODULO STEREO",              "Accendi / Spegni Micro-Pitch Doubler",
                    "Allarga la voce in stereo con un doubler pulito che lascia il centro solido.", 2);
    setupModToggle (modDelayBtn,   "MOD_DELAY",   "MODULO DELAY VOCALE",        "Accendi / Spegni Eco Sync BPM + Ducking",
                    "Delay dedicato alla voce sincronizzato al BPM di Ableton con filtro analogico e ducking automatico mentre canti.", 2);
    setupModToggle (modReverbBtn,  "MOD_REVERB",  "MODULO RIVERBERO VOCALE",    "Accendi / Spegni Room / Plate / Chamber / Hall",
                    "Riverbero 8-FDN da studio con EQ vocale Abbey Road, Pre-Delay e ducking delicato per non impastare le parole.", 0);

    //==========================================================================
    // 4. 9 Rotary Knobs + Sub-Controls
    //==========================================================================
    setupKnob (alignKnob,     "ALIGN_AMOUNT",
               "PRECISIONE ALLINEA", "Tightness DTW + WSOLA",
               "Dosa quanto strettamente il warping DTW+WSOLA aggancia le sillabe della doppia voce alla Guida (ricalcola al volo!).", false, 1);
    setupKnob (tuneKnob,      "TUNE_SPEED",
               "VELOCITA INTONAZIONE", "Trasparente (Robot OFF) / 0ms (Robot ON)",
               "Con ROBOT spento intona in modo morbido e quasi impercettibile; con ROBOT acceso blocca istantaneamente le note.", false, 0);
    setupKnob (formantKnob,   "FORMANT",
               "TIMBRO FORMANTE", "Profondo (-100%) / Brillante (+100%)",
               "Modifica la dimensione della gola senza cambiare l'intonazione: scuro/corposo a sinistra, chiaro/leggero a destra.", true, 0);
    setupKnob (megaphoneKnob, "MEGAPHONE",
               "FILTRO RADIO / MEGAFONO", "Banda Telefonica & Cono 1.8kHz",
               "Stringe basse e alte frequenze con risonanza conica centrale per effetti telefono, radio lo-fi o megafono.", false, 0);
    setupKnob (driveKnob,     "DRIVE",
               "SATURAZIONE VALVOLA", "Calore Analogico con Auto-Gain",
               "Aggiunge armoniche calde a valvola e nastro (da leggero polish 18% a distorsione rock/lo-fi) senza sbalzi di volume.", false, 2);
    setupKnob (harmonyKnob,   "HARMONY",
               "LIVELLO ARMONIE", "Coro Diatonico / MIDI",
               "Miscela fino a 3 voci armonizzate calcolate automaticamente nella tonalita e scala impostate in alto.", false, 0);
    setupKnob (spaceKnob,     "STEREO_SPACE",
               "AMPIEZZA STEREO", "Micro-Pitch Doubler Pulito",
               "Allarga la voce sui lati lasciando la voce centrale presente e naturale.", false, 2);
    setupKnob (delayKnob,     "DELAY_MIX",
               "MIX DELAY VOCALE", "Ripetizioni Calde con Auto-Ducking",
               "Regola quantita e coda dell'eco vocale: si abbassa leggermente mentre canti e fiorisce nelle pause tra le parole.", false, 2);
    setupKnob (reverbKnob,    "REVERB_MIX",
               "MIX RIVERBERO VOCALE", "Da Intima Room a Concert Hall",
               "Dosa la quantita e la profondita dello spazio vocale (Room, EMT 140 Plate, Abbey Road Chamber, Lexicon Concert Hall).", false, 0);

    autoPhaseBtn.setClickingTogglesState (true);
    autoPhaseBtn.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (autoPhaseBtn);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "ALIGN_AUTO_PHASE", autoPhaseBtn));

    robotBtn.setClickingTogglesState (true);
    robotBtn.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (robotBtn);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "ROBOT_MODE", robotBtn));

    voicingBox.addItemList ({
        "Duetto (+3a)",
        "Coro (3a + 5a)",
        "Ottava Bassa",
        "Ottave (-/+1)",
        "Quinte & Ottave"
    }, 1);
    voicingBox.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (voicingBox);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "VOICING_MODE", voicingBox));

    delayTypeBox.addItemList ({
        "Tape Slap",
        "1/8 Sync",
        "1/4 Ballad",
        "Ping-Pong"
    }, 1);
    delayTypeBox.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (delayTypeBox);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "DELAY_TYPE", delayTypeBox));

    reverbTypeBox.addItemList ({
        "Studio Room",
        "Vintage Plate",
        "Warm Chamber",
        "Concert Hall"
    }, 1);
    reverbTypeBox.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (reverbTypeBox);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "REVERB_TYPE", reverbTypeBox));

    // Register hover help texts
    registerHoverInfo (presetBox,     "PRESET STUDIO",       "8 Configurazioni Vocali Pronte",
                       "Scegli tra Voce Cantautorato (Plate + 1/4), Intima Room, Pop Ballad Hall, Doppia Voce Sidechain, Corale, Megafono o Robot.");
    registerHoverInfo (prevPresetBtn, "PRESET PRECEDENTE",   "Navigazione Rapida", "Carica il preset precedente della lista.");
    registerHoverInfo (nextPresetBtn, "PRESET SUCCESSIVO",   "Navigazione Rapida", "Carica il preset successivo della lista.");
    registerHoverInfo (rootBox,       "TONALITA (KEY)",      "Nota Fondamentale",  "Imposta la tonalita del brano (C..B) per Auto-Tune e Armonie.");
    registerHoverInfo (guideBtn,      "GUIDA STUDIO",        "Manuale & Setup VocAlign",
                       "Apre la guida integrata con spiegazione dei 9 moduli e procedura per Cattura + Salvataggio in Ableton Live.");
    registerHoverInfo (bypassBtn,     "BYPASS GENERALE",     "Confronto Originale / Effettato",
                       "Esclude istantaneamente l'intera catena per ascoltare la voce originale nuda.");
    registerHoverInfo (morphBtn,      "APRI RITORNELLO",     "Macro Strofa -> Ritornello",
                       "Apre il filtro e amplia Stereo, Armonie, Delay e Riverbero per passare dalla strofa al ritornello con un click.");
    registerHoverInfo (autoPhaseBtn,  "AUTO FASE 180",       "Micro-Fase & Polarita Automatica",
                       "Allinea la micro-fase dopo il warping WSOLA e inverte automaticamente la polarita se rileva cancellazione con la Guida.");
    registerHoverInfo (robotBtn,      "MODALITA ROBOT",      "Passa da Trasparente ad Aggressivo",
                       "Spento = Auto-Tune naturale e quasi impercettibile | Acceso = Hard-Tune 0 ms aggressivo + sintesi robotica.");
    registerHoverInfo (voicingBox,    "ACCORDO ARMONIE",     "Disposizione Voci Coro",
                       "Scegli gli intervalli del coro: Duetto +3a, Coro 3a+5a, Ottava Bassa, Ottave o Quinte.");
    registerHoverInfo (delayTypeBox,  "STILE DELAY VOCALE",  "Sync al BPM di Ableton Live",
                       "Tape Slap (95/118ms), 1/8 Sync (Pop ritmico), 1/4 Ballad (Cantautorato classico), Ping-Pong (Ritornelli larghi).");
    registerHoverInfo (reverbTypeBox, "STILE RIVERBERO",     "Da Room Intima a Concert Hall",
                       "Studio Room (acustica intima), Vintage Plate (EMT 140 pop), Warm Chamber (Abbey Road), Concert Hall (Lexicon 480L).");

    addChildComponent (guideOverlay);
    addMouseListener (this, true);

    if (audioProcessor.getAlignState() != Vox2D::VocalAlignEngine::State::Idle)
        preferAlignView = true;

    addChildComponent (updateBadge);
    syncScaleTabStates();
    setResizable (true, true);
    setResizeLimits (980, 520, 1800, 1020);
    setSize (1180, 620);
    startTimerHz (30);
}

Vox2DAudioProcessorEditor::~Vox2DAudioProcessorEditor()
{
    stopTimer();
    removeMouseListener (this);
    if (tooltipWindow != nullptr)
        tooltipWindow->setLookAndFeel (nullptr);

    presetBox.setLookAndFeel (nullptr);
    prevPresetBtn.setLookAndFeel (nullptr);
    nextPresetBtn.setLookAndFeel (nullptr);
    rootBox.setLookAndFeel (nullptr);
    scaleMajBtn.setLookAndFeel (nullptr);
    scaleMinBtn.setLookAndFeel (nullptr);
    scaleChromBtn.setLookAndFeel (nullptr);
    scaleMidiBtn.setLookAndFeel (nullptr);
    guideBtn.setLookAndFeel (nullptr);
    bypassBtn.setLookAndFeel (nullptr);

    humanizeSlider.setLookAndFeel (nullptr);
    captureAlignBtn.setLookAndFeel (nullptr);
    clearAlignBtn.setLookAndFeel (nullptr);
    viewFilterBtn.setLookAndFeel (nullptr);
    viewAlignBtn.setLookAndFeel (nullptr);
    morphBtn.setLookAndFeel (nullptr);

    modAlignBtn.setLookAndFeel (nullptr);
    modTuneBtn.setLookAndFeel (nullptr);
    modFormantBtn.setLookAndFeel (nullptr);
    modFilterBtn.setLookAndFeel (nullptr);
    modDriveBtn.setLookAndFeel (nullptr);
    modHarmonyBtn.setLookAndFeel (nullptr);
    modSpaceBtn.setLookAndFeel (nullptr);
    modDelayBtn.setLookAndFeel (nullptr);
    modReverbBtn.setLookAndFeel (nullptr);

    alignKnob.setLookAndFeel (nullptr);
    tuneKnob.setLookAndFeel (nullptr);
    formantKnob.setLookAndFeel (nullptr);
    megaphoneKnob.setLookAndFeel (nullptr);
    driveKnob.setLookAndFeel (nullptr);
    harmonyKnob.setLookAndFeel (nullptr);
    spaceKnob.setLookAndFeel (nullptr);
    delayKnob.setLookAndFeel (nullptr);
    reverbKnob.setLookAndFeel (nullptr);

    autoPhaseBtn.setLookAndFeel (nullptr);
    robotBtn.setLookAndFeel (nullptr);
    voicingBox.setLookAndFeel (nullptr);
    delayTypeBox.setLookAndFeel (nullptr);
    reverbTypeBox.setLookAndFeel (nullptr);

    setLookAndFeel (nullptr);
}

void Vox2DAudioProcessorEditor::registerHoverInfo (juce::Component& comp,
                                                   const juce::String& title,
                                                   const juce::String& role,
                                                   const juce::String& desc)
{
    if (auto* stc = dynamic_cast<juce::SettableTooltipClient*> (&comp))
        stc->setTooltip (title + " (" + role + "):\n" + desc);
    hoverDescriptions.push_back ({ &comp, title, role, desc });
}

void Vox2DAudioProcessorEditor::setupKnob (juce::Slider& slider,
                                           const juce::String& paramID,
                                           const juce::String& title,
                                           const juce::String& shortRole,
                                           const juce::String& description,
                                           bool isBipolar, int accentTag)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("bipolar", isBipolar);
    slider.getProperties().set ("accentTag", accentTag);
    slider.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (slider);

    sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, paramID, slider));

    registerHoverInfo (slider, title, shortRole, description);
}

void Vox2DAudioProcessorEditor::setupModToggle (juce::TextButton& btn,
                                                const juce::String& paramID,
                                                const juce::String& title,
                                                const juce::String& role,
                                                const juce::String& desc,
                                                int ledTag)
{
    btn.setClickingTogglesState (true);
    btn.getProperties().set ("modPower", true);
    btn.getProperties().set ("ledTag", ledTag);
    btn.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (btn);

    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, paramID, btn));

    registerHoverInfo (btn, title, role, desc);
}

void Vox2DAudioProcessorEditor::syncScaleTabStates()
{
    const int sc = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("SCALE_TYPE")->load());
    scaleMajBtn.setToggleState   (sc == 0, juce::dontSendNotification);
    scaleMinBtn.setToggleState   (sc == 1, juce::dontSendNotification);
    scaleChromBtn.setToggleState (sc == 2, juce::dontSendNotification);
    scaleMidiBtn.setToggleState  (sc == 3, juce::dontSendNotification);
}

bool Vox2DAudioProcessorEditor::isShowingAlignView() const noexcept
{
    const auto st = audioProcessor.getAlignState();
    if (st == Vox2D::VocalAlignEngine::State::Armed
        || st == Vox2D::VocalAlignEngine::State::Capturing
        || st == Vox2D::VocalAlignEngine::State::Processing)
        return true;
    return preferAlignView;
}

void Vox2DAudioProcessorEditor::timerCallback()
{
    audioProcessor.pushHistoryFromUI();
    syncScaleTabStates();

    const bool alignOn   = audioProcessor.apvts.getRawParameterValue ("MOD_ALIGN")->load()   > 0.5f;
    const bool tuneOn    = audioProcessor.apvts.getRawParameterValue ("MOD_TUNE")->load()    > 0.5f;
    const bool robotOn   = audioProcessor.apvts.getRawParameterValue ("ROBOT_MODE")->load()  > 0.5f;
    const bool formantOn = audioProcessor.apvts.getRawParameterValue ("MOD_FORMANT")->load() > 0.5f;
    const bool filterOn  = audioProcessor.apvts.getRawParameterValue ("MOD_FILTER")->load()  > 0.5f;
    const bool driveOn   = audioProcessor.apvts.getRawParameterValue ("MOD_DRIVE")->load()   > 0.5f;
    const bool harmonyOn = audioProcessor.apvts.getRawParameterValue ("MOD_HARMONY")->load() > 0.5f;
    const bool spaceOn   = audioProcessor.apvts.getRawParameterValue ("MOD_SPACE")->load()   > 0.5f;
    const bool delayOn   = audioProcessor.apvts.getRawParameterValue ("MOD_DELAY")->load()   > 0.5f;
    const bool reverbOn  = audioProcessor.apvts.getRawParameterValue ("MOD_REVERB")->load()  > 0.5f;

    alignKnob.getProperties().set      ("moduleActive", alignOn);
    tuneKnob.getProperties().set       ("moduleActive", tuneOn);
    humanizeSlider.getProperties().set ("moduleActive", tuneOn && ! robotOn);
    formantKnob.getProperties().set    ("moduleActive", formantOn);
    megaphoneKnob.getProperties().set  ("moduleActive", filterOn);
    driveKnob.getProperties().set      ("moduleActive", driveOn);
    harmonyKnob.getProperties().set    ("moduleActive", harmonyOn);
    spaceKnob.getProperties().set      ("moduleActive", spaceOn);
    delayKnob.getProperties().set      ("moduleActive", delayOn);
    reverbKnob.getProperties().set     ("moduleActive", reverbOn);

    autoPhaseBtn.setAlpha  (alignOn   ? 1.0f : 0.42f);
    robotBtn.setAlpha      (tuneOn    ? 1.0f : 0.42f);
    voicingBox.setAlpha    (harmonyOn ? 1.0f : 0.42f);
    delayTypeBox.setAlpha  (delayOn   ? 1.0f : 0.42f);
    reverbTypeBox.setAlpha (reverbOn  ? 1.0f : 0.42f);

    const auto st = audioProcessor.getAlignState();
    if (st == Vox2D::VocalAlignEngine::State::Armed)
        captureAlignBtn.setButtonText ("PREMI PLAY...");
    else if (st == Vox2D::VocalAlignEngine::State::Capturing)
        captureAlignBtn.setButtonText ("STOP (" + juce::String (audioProcessor.getCapturedDurationSec(), 1) + "s)");
    else if (st == Vox2D::VocalAlignEngine::State::Processing)
        captureAlignBtn.setButtonText ("WARPING...");
    else
        captureAlignBtn.setButtonText (st == Vox2D::VocalAlignEngine::State::Ready ? "RICATTURA" : "CATTURA");

    const bool showAlign = isShowingAlignView();
    viewFilterBtn.setToggleState (! showAlign, juce::dontSendNotification);
    viewAlignBtn.setToggleState  (showAlign,   juce::dontSendNotification);

    repaint();
}

void Vox2DAudioProcessorEditor::updateFilterDriveFromOled (juce::Point<int> pt)
{
    if (spectrumGraphBounds.getWidth() <= 10 || spectrumGraphBounds.getHeight() <= 10)
        return;

    const float normX = juce::jlimit (0.0f, 1.0f,
        static_cast<float> (pt.x - spectrumGraphBounds.getX()) / static_cast<float> (spectrumGraphBounds.getWidth()));
    const float normY = juce::jlimit (0.0f, 1.0f,
        1.0f - static_cast<float> (pt.y - spectrumGraphBounds.getY()) / static_cast<float> (spectrumGraphBounds.getHeight()));

    if (auto* pFilterOn = audioProcessor.apvts.getParameter ("MOD_FILTER"))
        if (pFilterOn->getValue() < 0.5f)
            pFilterOn->setValueNotifyingHost (1.0f);

    if (auto* pMega = audioProcessor.apvts.getParameter ("MEGAPHONE"))
        pMega->setValueNotifyingHost (normX);
    if (auto* pDrive = audioProcessor.apvts.getParameter ("DRIVE"))
        pDrive->setValueNotifyingHost (normY);
}

void Vox2DAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    isDraggingSpectrum = false;
    if (e.originalComponent == this && ! isShowingAlignView())
    {
        const auto pt = e.getEventRelativeTo (this).getPosition();
        if (spectrumGraphBounds.contains (pt))
        {
            isDraggingSpectrum = true;
            updateFilterDriveFromOled (pt);
        }
    }
}

void Vox2DAudioProcessorEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (isDraggingSpectrum && e.originalComponent == this && ! isShowingAlignView())
    {
        const auto pt = e.getEventRelativeTo (this).getPosition();
        updateFilterDriveFromOled (pt);
    }
}

void Vox2DAudioProcessorEditor::mouseUp (const juce::MouseEvent&)
{
    isDraggingSpectrum = false;
}

void Vox2DAudioProcessorEditor::mouseMove (const juce::MouseEvent& e)
{
    const auto pt = e.getEventRelativeTo (this).getPosition();

    for (const auto& hd : hoverDescriptions)
    {
        if (hd.comp != nullptr && hd.comp->getBounds().contains (pt))
        {
            infoHeader = hd.title + "  -  " + hd.role;
            infoBody   = hd.text;
            return;
        }
    }

    if (pitchPanelBounds.contains (pt))
    {
        infoHeader = "INTONAZIONE LIVE & DOLCEZZA NOTE  -  Auto-Tune Trasparente / Robot";
        infoBody   = "Mostra nota e centesimi in tempo reale. Regola DOLCEZZA NOTE per transizioni naturali quasi impercettibili.";
        return;
    }

    if (centerOledBounds.contains (pt))
    {
        if (isShowingAlignView())
        {
            infoHeader = "VOCALIGN DTW + WSOLA  -  Forme d'Onda Guida (Ambra) vs Doppia Allineata (Verde)";
            infoBody   = "Premi CATTURA, fai PLAY in Ableton e premi STOP: la cattura si salva anche dentro il progetto Ableton (.als)!";
        }
        else
        {
            infoHeader = "CURVA FILTRO & SATURAZIONE  -  Grafico Interattivo";
            infoBody   = "Clicca e trascina dentro il riquadro (Orizzontale = Filtro Radio/Megafono, Verticale = Saturazione Drive).";
        }
        return;
    }

    if (meterPanelBounds.contains (pt))
    {
        infoHeader = "METER INGRESSO / USCITA / STEREO  -  Controllo Dinamica";
        infoBody   = "Monitora livelli e apertura stereo. Clicca APRI RITORNELLO per aprire filtro, armonie, stereo, delay e riverbero.";
        return;
    }
}

void Vox2DAudioProcessorEditor::renderCachedChassis (int width, int height)
{
    using namespace OrageTheme;
    cachedBackground = juce::Image (juce::Image::ARGB, juce::jmax (1, width), juce::jmax (1, height), true);
    juce::Graphics g (cachedBackground);

    g.fillAll (BG_BLACK);

    const auto bodyArea = juce::Rectangle<int> (0, headerBounds.getBottom(),
                                                width, infoFooterBounds.getY() - headerBounds.getBottom());
    g.setColour (BG_CARDSTOCK);
    g.fillRect (bodyArea);
    drawCardstockGrain (g, bodyArea);

    g.setColour (HAIRLINE);
    g.drawHorizontalLine (headerBounds.getBottom(),     0.0f, static_cast<float> (width));
    g.drawHorizontalLine (displayDeckBounds.getBottom(), 0.0f, static_cast<float> (width));
    g.drawHorizontalLine (infoFooterBounds.getY(),      0.0f, static_cast<float> (width));

    g.drawVerticalLine (pitchPanelBounds.getRight(),
                        static_cast<float> (displayDeckBounds.getY()),
                        static_cast<float> (displayDeckBounds.getBottom()));
    g.drawVerticalLine (centerOledBounds.getRight(),
                        static_cast<float> (displayDeckBounds.getY()),
                        static_cast<float> (displayDeckBounds.getBottom()));

    // 9 Modular Columns separated by crisp 1px vertical hairlines
    for (int i = 1; i < 9; ++i)
    {
        const int xDiv = modulesDeckBounds.getX() + (modulesDeckBounds.getWidth() * i) / 9;
        g.drawVerticalLine (xDiv,
                            static_cast<float> (modulesDeckBounds.getY()),
                            static_cast<float> (modulesDeckBounds.getBottom()));
    }
}

void Vox2DAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    const int headerH = 62;
    const int footerH = 44;
    const int bodyH   = h - headerH - footerH;
    const int dispH   = juce::jmax (204, static_cast<int> (bodyH * 0.49f));

    headerBounds      = juce::Rectangle<int> (0, 0, w, headerH);
    displayDeckBounds = juce::Rectangle<int> (0, headerH, w, dispH);
    modulesDeckBounds = juce::Rectangle<int> (0, displayDeckBounds.getBottom(), w, bodyH - dispH);
    infoFooterBounds  = juce::Rectangle<int> (0, h - footerH, w, footerH);

    const int pitchW  = juce::jlimit (224, 315, static_cast<int> (w * 0.23f));
    const int meterW  = juce::jlimit (226, 315, static_cast<int> (w * 0.235f));
    const int centerW = w - pitchW - meterW;

    pitchPanelBounds  = juce::Rectangle<int> (0, displayDeckBounds.getY(), pitchW, dispH);
    centerOledBounds  = juce::Rectangle<int> (pitchW, displayDeckBounds.getY(), centerW, dispH);
    meterPanelBounds  = juce::Rectangle<int> (pitchW + centerW, displayDeckBounds.getY(), meterW, dispH);

    // Top control strip inside Center Display: Capture + Clear + View tabs
    const int topY   = centerOledBounds.getY() + 10;
    const int topH   = 24;
    const int cRight = centerOledBounds.getRight() - 14;

    const int capW = 98;
    const int clrW = 64;
    const int tabW = 62;

    clearAlignBtn.setBounds   (cRight - clrW, topY, clrW, topH);
    captureAlignBtn.setBounds (clearAlignBtn.getX() - 4 - capW, topY, capW, topH);
    viewAlignBtn.setBounds    (captureAlignBtn.getX() - 10 - tabW, topY, tabW, topH);
    viewFilterBtn.setBounds   (viewAlignBtn.getX() - 2 - tabW, topY, tabW, topH);

    spectrumGraphBounds = centerOledBounds.reduced (14, 10).withTrimmedTop (32).withTrimmedBottom (26);

    renderCachedChassis (w, h);

    // 2. Header Bar Controls
    constexpr int ctrlY = 27;
    constexpr int ctrlH = 26;

    const int leftBrandEnd = 166;
    const int rightEnd     = w - 34;

    const int bypW       = 74;
    const int guideW     = 68;
    const int scaleAreaW = juce::jlimit (220, 280, static_cast<int> ((rightEnd - leftBrandEnd) * 0.29f));
    const int rootW      = 54;
    const int navBtnW    = 24;
    const int presetW    = juce::jmax (180, (rightEnd - leftBrandEnd) - (bypW + guideW + scaleAreaW + rootW + navBtnW * 2 + 34));

    int cx = leftBrandEnd;
    presetBox.setBounds     (cx, ctrlY, presetW, ctrlH); cx += presetW + 3;
    prevPresetBtn.setBounds (cx, ctrlY, navBtnW, ctrlH); cx += navBtnW + 2;
    nextPresetBtn.setBounds (cx, ctrlY, navBtnW, ctrlH); cx += navBtnW + 10;
    rootBox.setBounds       (cx, ctrlY, rootW,   ctrlH); cx += rootW   + 6;

    const int tabMajW = static_cast<int> (scaleAreaW * 0.31f);
    const int tabMinW = static_cast<int> (scaleAreaW * 0.27f);
    const int tabChrW = static_cast<int> (scaleAreaW * 0.22f);
    const int tabMidW = scaleAreaW - tabMajW - tabMinW - tabChrW - 6;

    scaleMajBtn.setBounds   (cx, ctrlY, tabMajW, ctrlH); cx += tabMajW + 2;
    scaleMinBtn.setBounds   (cx, ctrlY, tabMinW, ctrlH); cx += tabMinW + 2;
    scaleChromBtn.setBounds (cx, ctrlY, tabChrW, ctrlH); cx += tabChrW + 2;
    scaleMidiBtn.setBounds  (cx, ctrlY, tabMidW, ctrlH);

    bypassBtn.setBounds (rightEnd - bypW, ctrlY, bypW, ctrlH);
    guideBtn.setBounds  (bypassBtn.getX() - 6 - guideW, ctrlY, guideW, ctrlH);

    // 3. Display Deck Interactive Controls
    humanizeSlider.setBounds (pitchPanelBounds.getX() + 16, pitchPanelBounds.getBottom() - 32,
                              pitchPanelBounds.getWidth() - 32, 22);

    morphBtn.setBounds (meterPanelBounds.getX() + 14, meterPanelBounds.getBottom() - 38,
                        meterPanelBounds.getWidth() - 28, 28);

    // 4. 9 Modular Columns (Exact integer pixel spans so no gaps or overlaps!)
    juce::TextButton* modBtns[9] = {
        &modAlignBtn, &modTuneBtn, &modFormantBtn, &modFilterBtn, &modDriveBtn,
        &modHarmonyBtn, &modSpaceBtn, &modDelayBtn, &modReverbBtn
    };
    juce::Slider* modKnobs[9] = {
        &alignKnob, &tuneKnob, &formantKnob, &megaphoneKnob, &driveKnob,
        &harmonyKnob, &spaceKnob, &delayKnob, &reverbKnob
    };

    const int modY    = modulesDeckBounds.getY();
    const int modH    = modulesDeckBounds.getHeight();
    const int toggleY = modY + 12;
    const int toggleH = 26;
    const int subH    = 24;
    const int subY    = modY + modH - subH - 12;
    const int knobY   = toggleY + toggleH + 22;
    const int knobH   = juce::jmax (84, subY - knobY - 8);

    auto getColBounds = [this] (int idx) -> std::pair<int, int>
    {
        const int x0 = modulesDeckBounds.getX() + (modulesDeckBounds.getWidth() * idx) / 9;
        const int x1 = modulesDeckBounds.getX() + (modulesDeckBounds.getWidth() * (idx + 1)) / 9;
        return { x0, x1 - x0 };
    };

    for (int i = 0; i < 9; ++i)
    {
        const auto [colX, colW] = getColBounds (i);
        modBtns[i]->setBounds  (colX + 8, toggleY, colW - 16, toggleH);
        modKnobs[i]->setBounds (colX + 5, knobY,   colW - 10, knobH);
    }

    {
        const auto [c0x, c0w] = getColBounds (0);
        autoPhaseBtn.setBounds (c0x + 8, subY, c0w - 16, subH);
    }
    {
        const auto [c1x, c1w] = getColBounds (1);
        robotBtn.setBounds (c1x + 8, subY, c1w - 16, subH);
    }
    {
        const auto [c5x, c5w] = getColBounds (5);
        voicingBox.setBounds (c5x + 6, subY, c5w - 12, subH);
    }
    {
        const auto [c7x, c7w] = getColBounds (7);
        delayTypeBox.setBounds (c7x + 6, subY, c7w - 12, subH);
    }
    {
        const auto [c8x, c8w] = getColBounds (8);
        reverbTypeBox.setBounds (c8x + 6, subY, c8w - 12, subH);
    }

    updateBadge.setBounds (infoFooterBounds.getRight() - 142, infoFooterBounds.getY() + 11, 130, 22);
    guideOverlay.setBounds (getLocalBounds());
    guideOverlay.toFront (false);
}

void Vox2DAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace OrageTheme;

    if (cachedBackground.isValid())
        g.drawImageAt (cachedBackground, 0, 0);

    //==========================================================================
    // 1. Header Brand Wordmark & Technical Labels
    //==========================================================================
    g.setColour (TEXT_WHITE);
    g.setFont (getOrageLogoFont (24.0f));
    g.drawText ("Orage", 16, 10, 74, 26, juce::Justification::centredLeft, false);

    g.setColour (AMBER_ACCENT);
    g.setFont (getOrageLogoFont (20.0f));
    g.drawText ("VOX", 88, 12, 58, 24, juce::Justification::centredLeft, false);

    g.setColour (TEXT_SECONDARY);
    g.setFont (montserratItalic (9.8f));
    g.drawText ("Suite Vocale Modulare", 16, 39, 144, 14, juce::Justification::centredLeft, false);

    g.setColour (TEXT_SECONDARY);
    g.setFont (montserratSemiBold (9.0f, 0.14f));
    g.drawText ("PRESET", presetBox.getX(),   10, presetBox.getWidth(), 13, juce::Justification::centredLeft);
    g.drawText ("KEY",    rootBox.getX(),     10, rootBox.getWidth(),   13, juce::Justification::centredLeft);
    g.drawText ("SCALA",  scaleMajBtn.getX(), 10, 160,                  13, juce::Justification::centredLeft);

    const bool isBypassed   = audioProcessor.apvts.getRawParameterValue ("BYPASS")->load()        > 0.5f;
    const bool modAlign     = audioProcessor.apvts.getRawParameterValue ("MOD_ALIGN")->load()     > 0.5f;
    const bool modTune      = audioProcessor.apvts.getRawParameterValue ("MOD_TUNE")->load()      > 0.5f;
    const bool robotOn      = audioProcessor.apvts.getRawParameterValue ("ROBOT_MODE")->load()    > 0.5f;
    const bool modFilter    = audioProcessor.apvts.getRawParameterValue ("MOD_FILTER")->load()    > 0.5f;
    const bool modDrive     = audioProcessor.apvts.getRawParameterValue ("MOD_DRIVE")->load()     > 0.5f;
    const bool modSpace     = audioProcessor.apvts.getRawParameterValue ("MOD_SPACE")->load()     > 0.5f;
    const bool chorusMorph  = audioProcessor.apvts.getRawParameterValue ("CHORUS_MORPH")->load()  > 0.5f;
    const float tuneSpeed   = audioProcessor.apvts.getRawParameterValue ("TUNE_SPEED")->load();
    const float tuneSmooth  = audioProcessor.apvts.getRawParameterValue ("TUNE_HUMANIZE")->load();
    const float megaphone   = audioProcessor.apvts.getRawParameterValue ("MEGAPHONE")->load();
    const float drive       = audioProcessor.apvts.getRawParameterValue ("DRIVE")->load();
    const float stereoSpace = audioProcessor.apvts.getRawParameterValue ("STEREO_SPACE")->load();

    drawFunctionalLed (g, static_cast<float> (getWidth() - 17), 39.0f, 4.0f,
                       isBypassed ? LED_RED : LED_AMBER, true);

    //==========================================================================
    // 2. Left Display Panel: Real-Time Auto-Tune Pitch & Dolcezza Note
    //==========================================================================
    const float inDb       = audioProcessor.getInputLevelDb();
    const float outDb      = audioProcessor.getOutputLevelDb();
    const float detMidi    = audioProcessor.getDetectedMidiFloat();
    const int   tgtMidi    = audioProcessor.getTargetMidiNote();
    const float confidence = audioProcessor.getVoicedConfidence();
    const float detHz      = audioProcessor.getDetectedFreqHz();
    const bool  hasVoice   = (confidence > 0.16f && inDb > -48.0f);

    const int px = pitchPanelBounds.getX();
    const int py = pitchPanelBounds.getY();
    const int pw = pitchPanelBounds.getWidth();

    g.setColour (TEXT_SECONDARY);
    g.setFont (montserratSemiBold (9.2f, 0.12f));
    const juce::String tuneModeTag = (! modTune) ? "INTONAZIONE OFF"
                                                 : (robotOn ? "AUTO-TUNE : ROBOT" : "AUTO-TUNE : NATURALE");
    g.drawText (tuneModeTag, px + 16, py + 12, pw - 42, 14, juce::Justification::centredLeft);

    drawFunctionalLed (g, static_cast<float> (px + pw - 20), static_cast<float> (py + 19), 3.4f,
                       robotOn ? LED_BLUE : LED_AMBER, modTune && ! isBypassed);

    const juce::String noteStr = Vox2DAudioProcessor::midiNoteToName (tgtMidi);
    g.setColour (hasVoice ? (modTune ? (robotOn ? LED_BLUE : AMBER_ACCENT) : TEXT_PRIMARY) : TEXT_MUTED);
    g.setFont (montserratSemiBold (42.0f, 0.02f));
    g.drawText (hasVoice ? noteStr : "--", px, py + 32, pw, 46, juce::Justification::centred);

    const float centsErr = hasVoice ? juce::jlimit (-50.0f, 50.0f, (detMidi - static_cast<float> (tgtMidi)) * 100.0f) : 0.0f;
    g.setColour (hasVoice ? TEXT_PRIMARY : TEXT_SECONDARY);
    g.setFont (montserratRegular (11.0f, 0.02f));
    const juce::String freqTxt = hasVoice
        ? (juce::String (detHz, 1) + " Hz   " + (centsErr >= 0.0f ? "+" : "") + juce::String (static_cast<int> (centsErr)) + " c")
        : "In attesa di voce...";
    g.drawText (freqTxt, px + 12, py + 84, pw - 24, 16, juce::Justification::centred);

    const juce::Rectangle<float> centBar (static_cast<float> (px + 18), static_cast<float> (py + 110),
                                          static_cast<float> (pw - 36), 10.0f);
    g.setColour (BG_BLACK);
    g.fillRoundedRectangle (centBar, 3.0f);
    g.setColour (HAIRLINE_STRONG);
    g.drawRoundedRectangle (centBar, 3.0f, 1.0f);

    const float midX = centBar.getCentreX();
    g.setColour (TEXT_WHITE.withAlpha (0.55f));
    g.drawVerticalLine (static_cast<int> (midX), centBar.getY() - 2.0f, centBar.getBottom() + 2.0f);

    if (hasVoice)
    {
        const float factor = modTune ? (robotOn ? 0.10f : (1.0f - tuneSpeed * 0.0065f)) : 1.0f;
        const float nx = juce::jlimit (centBar.getX() + 4.0f, centBar.getRight() - 4.0f,
                                       midX + (centsErr / 50.0f) * (centBar.getWidth() * 0.46f) * factor);
        g.setColour (std::abs (centsErr) < 10.0f ? LED_GREEN : AMBER_ACCENT);
        g.fillRoundedRectangle (nx - 3.5f, centBar.getY() + 1.5f, 7.0f, centBar.getHeight() - 3.0f, 2.0f);
    }

    const bool smoothActive = (modTune && ! robotOn);
    g.setColour (smoothActive ? TEXT_SECONDARY : TEXT_MUTED);
    g.setFont (montserratSemiBold (9.2f, 0.12f));
    g.drawText ("DOLCEZZA NOTE", px + 16, humanizeSlider.getY() - 16, pw - 80, 14, juce::Justification::centredLeft);

    g.setColour (smoothActive ? TEXT_PRIMARY : TEXT_MUTED);
    g.setFont (montserratSemiBold (9.8f, 0.03f));
    g.drawText (robotOn ? "ROBOT" : (juce::String (static_cast<int> (std::round (tuneSmooth))) + " %"),
                px + pw - 68, humanizeSlider.getY() - 16, 52, 14, juce::Justification::centredRight);

    //==========================================================================
    // 3. Center Display Panel: VocAlign Dual Waveforms OR Filter/Drive Graph
    //==========================================================================
    const int cx = centerOledBounds.getX();
    const int cy = centerOledBounds.getY();

    const auto alignState = audioProcessor.getAlignState();
    const bool scLive     = audioProcessor.isSidechainLive();
    const float shiftMs   = audioProcessor.getAlignShiftMs();
    const float phaseCorr = audioProcessor.getPhaseCorrelation();
    const bool polInv     = audioProcessor.isPolarityInverted();
    const float capDur    = audioProcessor.getCapturedDurationSec();

    const int statusTextMaxW = juce::jmax (80, viewFilterBtn.getX() - (cx + 34));
    juce::Colour stLedCol = LED_OFF;
    bool stLedLit = false;
    juce::String stText;
    juce::Colour stTxtCol = TEXT_SECONDARY;

    if (alignState == Vox2D::VocalAlignEngine::State::Armed)
    {
        stLedCol = LED_AMBER; stLedLit = true; stTxtCol = AMBER_ACCENT;
        stText = "PRONTO : Premi PLAY in Ableton";
    }
    else if (alignState == Vox2D::VocalAlignEngine::State::Capturing)
    {
        stLedCol = LED_RED; stLedLit = true; stTxtCol = LED_RED;
        stText = "CATTURA IN CORSO (" + juce::String (capDur, 1) + " s)...";
    }
    else if (alignState == Vox2D::VocalAlignEngine::State::Processing)
    {
        stLedCol = LED_AMBER; stLedLit = true; stTxtCol = AMBER_ACCENT;
        stText = "ELABORAZIONE DTW + WSOLA...";
    }
    else if (alignState == Vox2D::VocalAlignEngine::State::Ready)
    {
        stLedCol = modAlign ? LED_GREEN : LED_AMBER; stLedLit = true;
        stTxtCol = modAlign ? LED_GREEN : TEXT_SECONDARY;
        if (! audioProcessor.hadGuideInCapture())
            stText = "ATTENZIONE : Nessun Sidechain catturato!";
        else
            stText = (modAlign ? "ALLINEATO (" : "PRONTO [OFF] (")
                   + juce::String (capDur, 1) + "s | " + juce::String (shiftMs, 1) + " ms)";
    }
    else
    {
        stLedCol = scLive ? LED_GREEN : LED_OFF; stLedLit = scLive;
        stTxtCol = scLive ? LED_GREEN : TEXT_SECONDARY;
        stText = scLive ? "SIDECHAIN RILEVATO : Premi CATTURA" : "ALLINEA : Premi CATTURA + PLAY";
    }

    drawFunctionalLed (g, static_cast<float> (cx + 20), static_cast<float> (cy + 22), 3.6f, stLedCol, stLedLit);
    g.setColour (stTxtCol);
    g.setFont (montserratSemiBold (9.2f, 0.06f));
    g.drawText (stText, cx + 30, cy + 14, statusTextMaxW, 16, juce::Justification::centredLeft, true);

    g.setColour (BG_BLACK);
    g.fillRoundedRectangle (spectrumGraphBounds.toFloat(), 6.0f);
    g.setColour (HAIRLINE);
    g.drawRoundedRectangle (spectrumGraphBounds.toFloat(), 6.0f, 1.0f);

    const int sx = spectrumGraphBounds.getX();
    const int sy = spectrumGraphBounds.getY();
    const int sw = spectrumGraphBounds.getWidth();
    const int sh = spectrumGraphBounds.getHeight();

    if (isShowingAlignView())
    {
        const int midLaneY = sy + sh / 2;
        g.setColour (HAIRLINE);
        g.drawHorizontalLine (midLaneY, static_cast<float> (sx + 4), static_cast<float> (sx + sw - 4));

        Vox2D::VocalAlignEngine::WaveformSnapshot snap;
        audioProcessor.getAlignWaveformSnapshot (snap);

        const int topCenterY = sy + sh / 4 + 4;
        const int botCenterY = sy + (3 * sh) / 4 + 2;
        const float maxHalfH = static_cast<float> (sh) * 0.21f;

        if (alignState == Vox2D::VocalAlignEngine::State::Ready)
        {
            const float binW = static_cast<float> (sw - 12) / static_cast<float> (Vox2D::VocalAlignEngine::kWaveBins);
            for (int b = 0; b < Vox2D::VocalAlignEngine::kWaveBins; ++b)
            {
                const float bx = static_cast<float> (sx + 6) + static_cast<float> (b) * binW;
                const float bw = juce::jmax (1.2f, binW - 0.5f);

                const float gh = juce::jmax (1.0f, snap.guidePeaks[static_cast<size_t> (b)] * maxHalfH);
                g.setColour (AMBER_ACCENT.withAlpha (0.85f));
                g.fillRect (bx, static_cast<float> (topCenterY) - gh, bw, gh * 2.0f);

                const float doh = juce::jmax (1.0f, snap.dubOrigPeaks[static_cast<size_t> (b)] * maxHalfH);
                g.setColour (TEXT_MUTED.withAlpha (0.32f));
                g.fillRect (bx, static_cast<float> (botCenterY) - doh, bw, doh * 2.0f);

                const float dah = juce::jmax (1.0f, snap.dubAlignedPeaks[static_cast<size_t> (b)] * maxHalfH);
                g.setColour (modAlign ? LED_GREEN.withAlpha (0.88f) : TEXT_SECONDARY.withAlpha (0.45f));
                g.fillRect (bx, static_cast<float> (botCenterY) - dah, bw, dah * 2.0f);
            }

            if (snap.playheadNorm >= 0.0f && snap.playheadNorm <= 1.0f)
            {
                const float phX = static_cast<float> (sx + 6) + snap.playheadNorm * static_cast<float> (sw - 12);
                g.setColour (TEXT_WHITE.withAlpha (0.92f));
                g.drawLine (phX, static_cast<float> (sy + 4), phX, static_cast<float> (sy + sh - 4), 1.6f);
            }
        }
        else
        {
            g.setColour (TEXT_SECONDARY);
            g.setFont (montserratRegular (11.0f, 0.02f));
            const juce::String msg = (alignState == Vox2D::VocalAlignEngine::State::Armed)
                ? "In attesa del PLAY di Ableton Live per catturare Guida (Sidechain) e Doppia voce..."
                : (alignState == Vox2D::VocalAlignEngine::State::Capturing
                    ? "Cattura in corso... Premi STOP in Ableton (o lascia finire il loop) per allineare con DTW + WSOLA"
                    : "1) Collega la voce guida al Sidechain   2) Clicca CATTURA   3) Premi PLAY e poi STOP in Ableton");
            g.drawFittedText (msg, spectrumGraphBounds.reduced (16, 12), juce::Justification::centred, 3);
        }

        g.setFont (montserratSemiBold (8.2f, 0.10f));
        g.setColour (AMBER_ACCENT);
        g.drawText ("GUIDA (SIDECHAIN)", sx + 8, sy + 4, 150, 12, juce::Justification::centredLeft);
        g.setColour (modAlign ? LED_GREEN : TEXT_SECONDARY);
        g.drawText ("DOPPIA ALLINEATA (WSOLA)  [grigio = originale]", sx + 8, midLaneY + 3, 290, 12, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (juce::Colour (0x12FFFFFF));
        for (int k = 1; k <= 3; ++k)
            g.drawHorizontalLine (sy + (sh * k) / 4, static_cast<float> (sx + 4), static_cast<float> (sx + sw - 4));
        for (int k = 1; k <= 5; ++k)
            g.drawVerticalLine (sx + (sw * k) / 6, static_cast<float> (sy + 4), static_cast<float> (sy + sh - 4));

        std::array<Vox2DAudioProcessor::HistoryPoint, Vox2DAudioProcessor::kHistorySize> hist;
        audioProcessor.getHistorySnapshot (hist);

        juce::Path voxPath, voxFill;
        const float plotLeft = static_cast<float> (sx + 6);
        const float plotW    = static_cast<float> (sw - 12);
        const float stepX    = plotW / static_cast<float> (Vox2DAudioProcessor::kHistorySize - 1);

        for (int i = 0; i < Vox2DAudioProcessor::kHistorySize; ++i)
        {
            const float ptX  = plotLeft + static_cast<float> (i) * stepX;
            const float outY = static_cast<float> (sy + sh - 6) - dbToNorm (hist[static_cast<size_t> (i)].outDb) * static_cast<float> (sh - 24);
            if (i == 0)
            {
                voxPath.startNewSubPath (ptX, outY);
                voxFill.startNewSubPath (ptX, static_cast<float> (sy + sh - 4));
                voxFill.lineTo (ptX, outY);
            }
            else
            {
                voxPath.lineTo (ptX, outY);
                voxFill.lineTo (ptX, outY);
            }
        }
        voxFill.lineTo (plotLeft + plotW, static_cast<float> (sy + sh - 4));
        voxFill.closeSubPath();

        g.setColour (LED_BLUE.withAlpha (0.16f));
        g.fillPath (voxFill);
        g.setColour (LED_BLUE.withAlpha (0.72f));
        g.strokePath (voxPath, juce::PathStrokeType (1.4f));

        const float effMega   = modFilter ? juce::jlimit (0.0f, 1.0f, (megaphone * 0.01f) * (chorusMorph ? 0.35f : 1.0f)) : 0.0f;
        const float driveNorm = modDrive  ? (drive * 0.01f) : 0.0f;

        juce::Path megaCurve, megaFill;
        const int numCurvePts = 80;
        for (int i = 0; i <= numCurvePts; ++i)
        {
            const float normF = static_cast<float> (i) / static_cast<float> (numCurvePts);
            const float ptX   = plotLeft + normF * plotW;

            const float lowCutPos  = effMega * 0.34f;
            const float highCutPos = 1.0f - effMega * 0.28f;

            float resp = 0.50f + 0.24f * driveNorm;
            if (normF < lowCutPos)
            {
                const float d = (lowCutPos - normF) / juce::jmax (0.08f, 0.22f - effMega * 0.10f);
                resp -= d * d * 0.55f;
            }
            if (normF > highCutPos)
            {
                const float d = (normF - highCutPos) / juce::jmax (0.08f, 0.22f - effMega * 0.10f);
                resp -= d * d * 0.55f;
            }
            const float hornDist = (normF - 0.58f) / 0.11f;
            resp += effMega * 0.28f * std::exp (-hornDist * hornDist);
            resp = juce::jlimit (0.06f, 0.94f, resp);

            const float ptY = static_cast<float> (sy + sh - 6) - resp * static_cast<float> (sh - 22);
            if (i == 0)
            {
                megaCurve.startNewSubPath (ptX, ptY);
                megaFill.startNewSubPath (ptX, static_cast<float> (sy + sh - 4));
                megaFill.lineTo (ptX, ptY);
            }
            else
            {
                megaCurve.lineTo (ptX, ptY);
                megaFill.lineTo (ptX, ptY);
            }
        }
        megaFill.lineTo (plotLeft + plotW, static_cast<float> (sy + sh - 4));
        megaFill.closeSubPath();

        const float curveAlpha = (modFilter || modDrive) ? 1.0f : 0.32f;
        g.setColour (AMBER_ACCENT.withAlpha (0.14f * curveAlpha));
        g.fillPath (megaFill);
        g.setColour (AMBER_ACCENT.withAlpha (0.95f * curveAlpha));
        g.strokePath (megaCurve, juce::PathStrokeType (1.8f));

        if (modFilter || modDrive)
        {
            const float handleX = plotLeft + (megaphone * 0.01f) * plotW;
            const float handleY = static_cast<float> (sy + sh - 10) - (drive * 0.01f) * static_cast<float> (sh - 26);
            drawFunctionalLed (g, handleX, handleY, 4.0f, AMBER_ACCENT, true);
        }

        g.setColour (TEXT_SECONDARY);
        g.setFont (montserratSemiBold (8.5f, 0.08f));
        g.drawText ("CURVA FILTRO & SATURAZIONE (Trascina dentro il riquadro)", sx + 10, sy + 6, sw - 20, 12, juce::Justification::centredLeft);
    }

    // Bottom Sync / Phase Correlation Meter inside Center Display
    const int phaseY    = spectrumGraphBounds.getBottom() + 8;
    const int phaseBarX = sx + 94;
    const int phaseBarW = sw - 188;

    const bool alignReady = (alignState == Vox2D::VocalAlignEngine::State::Ready && audioProcessor.hadGuideInCapture());
    g.setColour (alignReady ? TEXT_PRIMARY : TEXT_MUTED);
    g.setFont (montserratSemiBold (8.6f, 0.08f));
    g.drawText ("SYNC / FASE", sx, phaseY, 88, 14, juce::Justification::centredLeft);

    const juce::Rectangle<float> pBar (static_cast<float> (phaseBarX), static_cast<float> (phaseY + 2),
                                       static_cast<float> (phaseBarW), 10.0f);
    g.setColour (BG_BLACK);
    g.fillRoundedRectangle (pBar, 3.0f);
    g.setColour (HAIRLINE_STRONG);
    g.drawRoundedRectangle (pBar, 3.0f, 1.0f);

    const float pMidX = pBar.getCentreX();
    g.setColour (TEXT_MUTED);
    g.drawVerticalLine (static_cast<int> (pMidX), pBar.getY(), pBar.getBottom());

    if (alignReady)
    {
        const float clamped = juce::jlimit (-1.0f, 1.0f, phaseCorr);
        const float fillX   = (clamped >= 0.0f) ? pMidX : (pMidX + clamped * (pBar.getWidth() * 0.5f));
        const float fillW   = std::abs (clamped) * (pBar.getWidth() * 0.5f);
        g.setColour (clamped >= 0.35f ? LED_GREEN : (clamped >= 0.0f ? LED_AMBER : LED_RED));
        g.fillRoundedRectangle (fillX, pBar.getY() + 1.5f, juce::jmax (3.0f, fillW), pBar.getHeight() - 3.0f, 2.0f);
    }

    g.setColour (alignReady ? (phaseCorr >= 0.35f ? LED_GREEN : AMBER_ACCENT) : TEXT_MUTED);
    g.setFont (montserratSemiBold (9.0f, 0.02f));
    const juce::String corrTxt = alignReady
        ? ((phaseCorr >= 0.0f ? "+" : "") + juce::String (phaseCorr, 2) + (polInv ? " [INV]" : " [OK]"))
        : "--";
    g.drawText (corrTxt, phaseBarX + phaseBarW + 6, phaseY, 88, 14, juce::Justification::centredRight);

    //==========================================================================
    // 4. Right Display Panel: Studio Metering Deck + Apri Ritornello
    //==========================================================================
    const int mx = meterPanelBounds.getX();
    const int my = meterPanelBounds.getY();
    const int mw = meterPanelBounds.getWidth();

    const int barColW = (mw - 28) / 3;
    const int barW    = juce::jmin (46, barColW - 12);
    const int barY    = my + 32;
    const int barH    = juce::jmax (70, morphBtn.getY() - barY - 28);

    auto drawStudioMeter = [&] (int colIdx, const juce::String& title, float normVal, const juce::String& readout, juce::Colour col)
    {
        const int colCenter = mx + 14 + colIdx * barColW + barColW / 2;
        const int bx        = colCenter - barW / 2;

        g.setColour (TEXT_SECONDARY);
        g.setFont (montserratSemiBold (8.8f, 0.12f));
        g.drawText (title, bx - 12, my + 12, barW + 24, 14, juce::Justification::centred);

        g.setColour (BG_BLACK);
        g.fillRoundedRectangle (static_cast<float> (bx), static_cast<float> (barY),
                                static_cast<float> (barW), static_cast<float> (barH), 4.0f);

        const float fillH = juce::jlimit (0.0f, 1.0f, normVal) * static_cast<float> (barH - 4);
        g.setColour (col);
        g.fillRoundedRectangle (static_cast<float> (bx + 4),
                                static_cast<float> (barY + barH - 2) - fillH,
                                static_cast<float> (barW - 8), fillH, 2.0f);

        g.setColour (HAIRLINE);
        g.drawRoundedRectangle (static_cast<float> (bx), static_cast<float> (barY),
                                static_cast<float> (barW), static_cast<float> (barH), 4.0f, 1.0f);

        g.setColour (TEXT_PRIMARY);
        g.setFont (montserratSemiBold (9.5f, 0.02f));
        g.drawText (readout, bx - 10, barY + barH + 5, barW + 20, 15, juce::Justification::centred);
    };

    const juce::String inTxt  = (inDb <= -58.0f)  ? "-inf" : (juce::String (inDb, 1) + " dB");
    const juce::String outTxt = (outDb <= -58.0f) ? "-inf" : (juce::String (outDb, 1) + " dB");
    const float stereoMetric  = audioProcessor.getStereoWidthMetric();
    const int widthPct        = modSpace
                              ? static_cast<int> (std::round (juce::jlimit (0.0f, 1.0f, stereoMetric + stereoSpace * 0.0045f) * 100.0f))
                              : static_cast<int> (std::round (juce::jlimit (0.0f, 1.0f, stereoMetric) * 100.0f));

    drawStudioMeter (0, "INGRESSO", dbToNorm (inDb),  inTxt,  AMBER_ACCENT);
    drawStudioMeter (1, "USCITA",   dbToNorm (outDb), outTxt, TEXT_WHITE);
    drawStudioMeter (2, "STEREO",   static_cast<float> (widthPct) * 0.01f, juce::String (widthPct) + " %", LED_BLUE);

    //==========================================================================
    // 5. Lower 9-Module Rack: Sub-Headers & Technical Subtitles
    //==========================================================================
    const char* knobTitles[9] = {
        "PRECISIONE", "VELOCITA", "TIMBRO", "MEGAFONO", "DRIVE", "CORO", "AMPIEZZA", "DELAY", "REVERB"
    };
    const char* bottomLabels[9] = {
        "", "", "Profondo / Chiaro", "Radio / Megafono", "Valvola & Nastro", "", "Micro Doubler", "", ""
    };
    const bool modStates[9] = {
        modAlign,
        modTune,
        audioProcessor.apvts.getRawParameterValue ("MOD_FORMANT")->load() > 0.5f,
        modFilter,
        modDrive,
        audioProcessor.apvts.getRawParameterValue ("MOD_HARMONY")->load() > 0.5f,
        modSpace,
        audioProcessor.apvts.getRawParameterValue ("MOD_DELAY")->load()   > 0.5f,
        audioProcessor.apvts.getRawParameterValue ("MOD_REVERB")->load()  > 0.5f
    };

    const int titleY  = modulesDeckBounds.getY() + 43;
    const int subLblY = modulesDeckBounds.getBottom() - 32;

    for (int i = 0; i < 9; ++i)
    {
        const int colX = modulesDeckBounds.getX() + (modulesDeckBounds.getWidth() * i) / 9;
        const int colW = (modulesDeckBounds.getX() + (modulesDeckBounds.getWidth() * (i + 1)) / 9) - colX;

        g.setColour (modStates[i] ? TEXT_PRIMARY : TEXT_MUTED);
        g.setFont (montserratSemiBold (9.2f, 0.12f));
        g.drawText (knobTitles[i], colX + 2, titleY, colW - 4, 14, juce::Justification::centred);

        if (bottomLabels[i][0] != '\0')
        {
            g.setColour (modStates[i] ? TEXT_SECONDARY : TEXT_MUTED);
            g.setFont (montserratItalic (9.4f));
            g.drawText (bottomLabels[i], colX + 2, subLblY, colW - 4, 16, juce::Justification::centred);
        }
    }

    //==========================================================================
    // 6. Bottom Contextual Info & Zero-Latency Readout
    //==========================================================================
    const int fy = infoFooterBounds.getY();
    const int fh = infoFooterBounds.getHeight();

    const juce::Rectangle<float> iBadge (16.0f, static_cast<float> (fy + 10), 46.0f, 24.0f);
    g.setColour (AMBER_PRIMARY.withAlpha (0.16f));
    g.fillRoundedRectangle (iBadge, 4.0f);
    g.setColour (AMBER_ACCENT);
    g.drawRoundedRectangle (iBadge, 4.0f, 1.0f);
    g.setFont (montserratSemiBold (9.5f, 0.10f));
    g.drawText ("INFO", iBadge.toNearestInt(), juce::Justification::centred);

    const int latW = 165;
    g.setColour (LED_GREEN);
    g.setFont (montserratSemiBold (9.8f, 0.04f));
    g.drawText ("Latenza: 0.0 ms (Live)", getWidth() - latW - 16, fy, latW, fh, juce::Justification::centredRight);

    const int infoTextW = getWidth() - latW - 102;
    g.setColour (AMBER_ACCENT);
    g.setFont (montserratSemiBold (10.0f, 0.03f));
    g.drawText (infoHeader, 72, fy + 5, infoTextW, 16, juce::Justification::centredLeft, true);

    g.setColour (TEXT_PRIMARY);
    g.setFont (montserratRegular (10.0f, 0.01f));
    g.drawText (infoBody, 72, fy + 22, infoTextW, 16, juce::Justification::centredLeft, true);
}

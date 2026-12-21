---
name: orage-vst-architect
description: "Standard ufficiale Orage Audio per la progettazione, sviluppo DSP, interfaccia grafica Orage e collaudo anti-bug/anti-glitch di plugin musicali VST3 e Standalone (C++ / JUCE). Usa questa skill OGNI volta che progetti, crei, modifichi o migliori un plugin audio o MIDI dentro questa repository."
---

# Orage VST Architect — Standard Costruttivo Plugin VST3 & Standalone

Lo scopo di ogni plugin **Orage Audio** è offrire uno strumento da studio immediato che porti il musicista al risultato in **pochi semplici passi**, con **qualità sonora professionale**, **estetica coerente Orage Audio** e **affidabilità assoluta** (zero crash, zero click/glitch, zero stuck notes).

---

## 1. Identità, Struttura e Moduli Condivisi della Repository

Ogni nuovo plugin nasce nella propria cartella `plugins/<NomePlugin>/`:
- **CMake / Identità VST3 obbligatoria (`plugins/<NomePlugin>/CMakeLists.txt`):**
  - `COMPANY_NAME "Orage Audio"` *(obbligatorio: raggruppa tutti i plugin nella cartella `Orage Audio` in Ableton Live e nelle altre DAW!)*
  - `PLUGIN_MANUFACTURER_CODE Orag`
  - `PLUGIN_CODE <4 caratteri univoci>` *(controlla gli altri `CMakeLists.txt` per non duplicare il codice!)*
  - `FORMATS VST3 Standalone`
  - Guardia JUCE obbligatoria per compatibilità con la super-build root:
    ```cmake
    if (NOT TARGET juce::juce_audio_utils)
        # carica JUCE da C:/JUCE/JUCE o $ENV{JUCE_PATH}
    endif()
    ```
- **Moduli condivisi pronti all'uso in `shared/` (USALI SEMPRE nei nuovi plugin!):**
  1. `shared/OrageTheme.h` + `shared/OrageLogoFont.h` — LookAndFeel ufficiale Orage (`#000000`, `#141417`, `#C88318`/`#D99B32`, bottoni `4px`, knob hardware, LED funzionali, wordmark `Fugaz One`).
  2. `shared/OrageUpdateChecker.h` — Badge `OrageUpdateBadge` per controllo automatico aggiornamenti online e lancio 1-clic dell'installer pre-selezionato su questo plugin.

---

## 2. Fase 1 — Studio Preventivo & Filosofia "Sweet-Spot Design"

Prima di scrivere codice DSP:
1. **Studia i riferimenti storici e tecnici della categoria:**
   - Effetti audio (delay, riverbero, compressori, saturatori, pitch/vocal, filtri): analizza le architetture classiche (es. topologie FDN, saturazione asimmetrica con auto-gain, pre-delay + filtraggio code, ducking, crossover phase-coherent, WSOLA/YIN per pitch).
   - Generatori MIDI / sequencer: studia le articolazioni reali dei synth (slide/legato con sovrapposizione gate, accenti, ghost notes, micro-timing pocket, scale e voice-leading musicale).
2. **Filosofia "Pochi Semplici Passi":**
   - Niente muri di 40 parametri oscuri: progetta moduli chiari attivabili `ON/OFF` e controlli musicali calibrati perché sia difficile farlo suonare male.
   - All'apertura, il plugin deve **suonare già benissimo** con un preset iniziale equilibrato e compensazione automatica del volume (Auto-Gain / level-matching dove sensato).

---

## 3. Fase 2 — Qualità Audio, MIDI e Sicurezza Realtime (Anti-Glitch & Anti-Crash)

### A. Regole Realtime Audio (`processBlock`)
1. **Denormal Protection:** inizia sempre `processBlock` con `juce::ScopedNoDenormals noDenormals;`.
2. **Zero Allocazioni & Zero Mutex sul Thread Audio:**
   - **MAI** chiamare `new`, `malloc`, `std::vector::push_back/resize`, `juce::String` o `std::mutex::lock()` in `processBlock()`.
   - **Buffer grandi sullo HEAP, mai sullo stack!** Non dichiarare mai `std::array<float, 100000>` come membro di classe di `PluginProcessor` o di un engine DSP (causa `STACK_OVERFLOW` su Windows!). Usa `std::vector<float>` pre-allocati in `prepareToPlay()`.
3. **Zero Click & Zero Zipper Noise:**
   - Smussa sempre i parametri continui (`juce::SmoothedValue<float>` o one-pole RC).
   - Applica un breve crossfade (5–15 ms) quando si accende/spegne un modulo o si cambia algoritmo.
4. **Stabilità DSP:**
   - Limita le frequenze di taglio (`20 Hz .. sampleRate * 0.44`).
   - Nei loop di feedback (delay, riverberi, filtri risonanti), aggiungi sempre DC/HPF blocker (20–40 Hz) e soft clipping (`std::tanh`), più una guardia finale anti-`NaN`/`Inf` (`if (!std::isfinite(x)) x = 0.0f;`).
   - Gestisci qualsiasi `sampleRate` (`44.1k .. 192k`), `numSamples == 0`, mono e stereo.

### B. Precisione MIDI (per plugin MIDI / Synth)
- Traccia sempre ogni `Note On` e garantisci `Note Off` su stop del transport, cambio pattern o cambio canale (**zero stuck notes**).
- Per slide/legato monofonico, invia il nuovo `Note On` prima del `Note Off` precedente.

### C. Salvataggio Stato DAW
- Implementa sempre correttamente `getStateInformation` e `setStateInformation` (inclusi eventuali dati extra/buffer catturati se il plugin ne usa) così riaprendo il progetto su Ableton Live / DAW tutto torna identico.

---

## 4. Fase 3 — Grafica Orage & Ergonomia

- Leggi e applica sempre `.agents/skills/orage-design-system/SKILL.md`.
- Usa `shared/OrageTheme.h` e `shared/OrageLogoFont.h` come base visiva (palette `#000000` + `#141417`, ambra `#C88318` / `#D99B32`, bottoni `4px` con testo nero sui primari, LED solo funzionali, etichette umane in italiano).
- Integra sempre `OrageUpdate::OrageUpdateBadge` da `shared/OrageUpdateChecker.h` (con `addChildComponent(updateBadge)` così resta invisibile finché non esce un aggiornamento).
- In `~PluginEditor()`, chiama **sempre** `stopTimer()` e `setLookAndFeel(nullptr)` su tutti i componenti figli prima della distruzione per evitare crash alla chiusura della finestra VST.
- Usa solo ASCII pulito nelle stringhe C++ (niente caratteri Unicode grezzi tipo `°` o `—` che possono fare mojibake su MSVC CP1252, a meno che il target non compili con `/utf-8`).

---

## 5. Fase 4 — Collaudo Obbligatorio Prima della Consegna / Rilascio

Non dichiarare mai pronto un plugin finché non hai verificato:
1. **Audit APVTS:** tutti gli ID parametro coincidono esattamente (case-sensitive) tra `createParameterLayout()`, `getRawParameterValue()` e gli `Attachment` UI.
2. **Compilazione Release pulita:** sia `VST3` che `Standalone` compilano in `Release` senza errori.
3. **Test Audio / Smoke Test:**
   - Avvia brevemente lo Standalone (`Release`) o un test DSP per verificare che si apra, renderizzi senza crash, produca audio pulito senza `NaN`/`Inf` e si chiuda pulitamente.
4. **Ispezione Visiva Reale (`docs/<id>_preview.png`):**
   - Genera uno screenshot reale ad alta risoluzione della GUI (senza barra finestra Standalone) e **ispezionalo visivamente** per verificare zero testi troncati, zero sovrapposizioni e pieno rispetto dello stile Orage.
5. **Pubblicazione secondo `AGENTS.md`:**
   - Aggiorna `installer/stage/`, `BUNDLE_MANIFEST.json`, `CHANGELOG.md`, `docs/index.html`, esegui `.\installer\build_bundle.ps1` e fai `git pull --rebase` + `git commit` + `git push origin main`.
   - **RICORDA:** sul sito web niente marchi commerciali di terzi usati come esempio in chat e niente gergo tecnico inutile; consenti solo riferimenti storici generici liberi da copyright (*plate vintage, nastro magnetico, compressore ottico, saturazione valvolare*, ecc.).

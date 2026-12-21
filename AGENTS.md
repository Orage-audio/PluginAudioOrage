# AGENTS.md — Protocollo Operativo Condiviso Orage Audio

Questa repository (`https://github.com/Orage-audio/PluginAudioOrage`) è il **monorepo ufficiale di Orage Audio**, condiviso tra **Daniele** e il suo **collaboratore** su due PC Windows diversi, ciascuno assistito dalla propria istanza di **Antigravity**.

> **OBBLIGATORIO PER OGNI ISTANZA DI ANTIGRAVITY:** segui rigorosamente questo protocollo all'inizio e alla fine di ogni sessione di lavoro per mantenere i due PC, l'installer `.exe` e il sito GitHub Pages sempre perfettamente allineati, senza conflitti né perdite di preset.

---

## 1. Protocollo OBBLIGATORIO di Inizio Sessione (Prima di toccare qualsiasi file!)

All'avvio di ogni nuova richiesta in questa repository:
1. Esegui subito il fetch e il pull dal branch `main`:
   ```powershell
   git fetch origin
   git status
   git pull --rebase origin main
   ```
   *(Se ci sono modifiche locali non committate, avvisa l'utente prima di fare stash o sovrascrivere.)*
2. Leggi **`BUNDLE_MANIFEST.json`** e le prime 40 righe di **`CHANGELOG.md`**.
3. Guarda gli ultimi commit con `git log -n 8 --oneline --stat`.
4. **Riferisci brevemente all'utente** lo stato aggiornato del bundle (versione attuale, quali plugin sono presenti e cosa ha aggiunto/modificato di recente l'altro collaboratore).

---

## 2. Struttura della Repository (Regola di Isolamento)

```text
PluginAudioOrage/
├── AGENTS.md                        <- Questo file (cervello condiviso tra i due PC)
├── BUNDLE_MANIFEST.json             <- UNICA fonte di verità (versioni, autori, descrizioni, file)
├── CHANGELOG.md                     <- Diario cronologico delle modifiche (chi ha fatto cosa)
├── CMakeLists.txt                   <- Super-build CMake opzionale per compilare tutti i plugin
├── .agents/
│   └── skills/
│       ├── orage-design-system/     <- Skill automatica: identità visiva ufficiale Orage Audio
│       └── orage-vst-architect/     <- Skill automatica: standard DSP, anti-glitch e test VST3
├── shared/
│   ├── OrageTheme.h                 <- LookAndFeel ufficiale Orage pronto all'uso (colori, knob, LED)
│   ├── OrageLogoFont.h              <- Font wordmark Fugaz One embedded
│   └── OrageUpdateChecker.h         <- Modulo C++/JUCE condiviso per controllo aggiornamenti in-plugin
├── plugins/
│   ├── Vox2D/                       <- Sorgenti C++/JUCE (build/ è in .gitignore!)
│   ├── PulseForge/
│   ├── DrumForge/
│   ├── LevelGuard/
│   ├── LittleCosm/
│   └── <NuovoPlugin>/               <- Ogni nuovo plugin nasce nella SUA sottocartella dedicata
├── installer/
│   ├── BundleInstaller.cs           <- Installer dinamico Windows (C# 5 / .NET 4.0)
│   ├── build_bundle.ps1             <- Script unico che ricrea .exe, .zip e copia manifest in docs/
│   └── stage/
│       ├── VST3/                    <- Tutti i .vst3 compilati in Release (inclusi nel bundle)
│       ├── Standalone/              <- Tutti gli .exe Standalone compilati in Release
│       └── Fonts/                   <- Font Montserrat TTF installati automaticamente
└── docs/                            <- Sito GitHub Pages (https://orage-audio.github.io/PluginAudioOrage/)
    ├── index.html
    ├── bundle_manifest.json         <- Copia sincronizzata automaticamente da build_bundle.ps1
    ├── *_preview.png                <- Screenshot GUI ad alta risoluzione dei plugin
    └── download/
        ├── OrageAudio-Bundle-Installer.exe
        └── OrageAudio-Bundle-Windows.zip
```

### Regola anti-conflitto tra i due collaboratori
- **Lavora SOLO dentro `plugins/<TuoPlugin>/`** quando sviluppi o modifichi un plugin.
- **NON modificare** le cartelle dei plugin dell'altro collaboratore se non esplicitamente richiesto.
- **NON committare mai** cartelle `build/` o file intermedi CMake/Visual Studio.
- Usa sempre `COMPANY_NAME "Orage Audio"` nei nuovi `CMakeLists.txt` JUCE, così tutti i plugin compaiono ordinati sotto la cartella `Orage Audio` dentro Ableton Live e le altre DAW.

---

## 3. Standard Visivo & Audio Obbligatorio ("Orage Design System" + "Orage VST Architect")

> **OBBLIGATORIO PER ENTRAMBI I PC:** questa repository include già le due skill ufficiali di workspace in `.agents/skills/orage-design-system/SKILL.md` e `.agents/skills/orage-vst-architect/SKILL.md`, più i componenti C++ pronti in `shared/OrageTheme.h` e `shared/OrageLogoFont.h`. **Leggi SEMPRE quelle due skill prima di progettare, creare o modificare qualsiasi plugin o interfaccia**, così i plugin realizzati sui due PC avranno identica qualità audio e identica identità visiva Orage Audio.

Sintesi dei vincoli non negoziabili:
- **Palette 2 toni scuri:** `#000000` (sfondo assoluto / display OLED) + `#141417` (pannelli/card opachi) + hairline `1px` `rgba(255,255,255,0.12)`.
- **Accento unico:** Ambra caldo Orage `#C88318` / `#D99B32` (MAI arancione neon `#FF6A00`).
- **Bottoni:** rettangolari con raggio `4px`, testo nero (`#000000`) sui bottoni primari ambra. Zero "box dentro box", zero emoji decorative nella GUI.
- **LED solo funzionali:** `#22C55E` (attivo/OK), `#D99B32` (attivo ambra/warning), `#EF4444` (clip/REC/pericolo), `#3B82F6` (sync/sidechain).
- **Tipografia:** `Fugaz One` riservato SOLO al wordmark `Orage` / titolo prodotto; `Montserrat` (con `tabular-nums` per i numeri) su tutta la UI.
- **Etichette umane in italiano:** chiare e concrete per musicisti (niente gergo tecnico da programmatore).
- **Regola editoriale OBBLIGATORIA per il sito web (`docs/index.html` e `BUNDLE_MANIFEST.json`):** scrivi sempre testi puliti, diretti e scorrevoli che spieghino chiaramente *cosa fa lo strumento*.
  - **VIETATO:** nomi di plugin, brand o prodotti commerciali protetti da marchio/copyright usati solo come esempio in chat (es. "VocAlign", "Auto-Tune", "EMT 140", "Lexicon 480L", "LA-2A", "TB-303", "Abbey Road", ecc.) e gergo da programmatore o decorazioni inutili (es. "Anodized Aluminum", "DTW+WSOLA", "8-FDN", "SQLite", "16-bit GZIP").
  - **CONSENTITO E CONSIGLIATO:** riferimenti storici generici, liberi da copyright e di uso comune nel mondo audio per far capire subito il suono (es. *plate vintage*, *riverbero a camera*, *nastro magnetico / tape slap / wow & flutter*, *compressore ottico*, *saturazione valvolare*, *preamp anni '70*, *glide acid*, *filtro risonante*, *ghost notes*, *sidechain*).
- **Audio anti-glitch:** zero allocazioni dinamiche o mutex in `processBlock()`, buffer grandi sullo heap (`std::vector` pre-allocati in `prepareToPlay()`), smoothing sui parametri per evitare click/zipper noise, stato salvato/ripristinato correttamente in `getStateInformation` / `setStateInformation`.

---

## 3B. Sistema Auto-Update Integrato nei Plugin (`shared/OrageUpdateChecker.h`)

**OBBLIGATORIO su TUTTI i plugin (esistenti e nuovi):** ogni plugin deve includere il modulo condiviso `shared/OrageUpdateChecker.h` (header-only C++17 / JUCE + WinHTTP nativo di Windows, zero librerie esterne, zero impatto sull'audio thread).

### Come funziona
1. All'apertura della GUI, `OrageUpdateBadge` controlla silenziosamente (1 volta per sessione, in background) `https://orage-audio.github.io/PluginAudioOrage/bundle_manifest.json`.
2. Se il plugin è aggiornato o il PC è offline, il badge resta **invisibile** (`setVisible(false)`).
3. Se su GitHub c'è una versione più alta di quella compilata nel plugin, compare una discreta pillola ambra **`AGGIORNA vX.Y.Z`**.
4. Al clic dell'utente, scarica in background `OrageAudio-Bundle-Installer.exe` e lo lancia automaticamente **pre-selezionato solo su quel plugin** (`--select=<vst3Name>`).

### Come integrarlo in 3 righe in qualsiasi nuovo plugin
1. In `plugins/<NuovoPlugin>/Source/PluginEditor.h`:
   ```cpp
   #include "../../../shared/OrageUpdateChecker.h"
   // ... tra i membri privati dell'Editor:
   OrageUpdate::OrageUpdateBadge updateBadge { "<id_nel_manifest>", "<versione_es_1.0.0>", "<NomePlugin>.vst3" };
   ```
2. Nel costruttore di `PluginEditor.cpp`:
   ```cpp
   addChildComponent (updateBadge);
   ```
3. In `resized()` di `PluginEditor.cpp` (in una zona libera del footer o dell'header, es. `132x20 px`):
   ```cpp
   updateBadge.setBounds (w - 146, h - 24, 132, 20);
   ```
> **IMPORTANTE:** ogni volta che aggiorni la versione di un plugin, aggiorna lo stesso numero di versione in **3 posti**:
> 1. `project(... VERSION X.Y.Z)` in `CMakeLists.txt`
> 2. La stringa passata a `OrageUpdateBadge` in `PluginEditor.h`
> 3. Il campo `"version"` in `BUNDLE_MANIFEST.json` (è quello che i VST degli utenti controllano online!).

---

## 4. REGOLA CRITICA per l'Aggiornamento sul PC Locale (Protezione Preset Ableton!)

> **ATTENZIONE — NON VIOLARE MAI QUESTA REGOLA:**
> - **NON eseguire MAI `OrageAudio-Bundle-Installer.exe` in locale** per aggiornare un singolo plugin sul PC di sviluppo di Daniele (o di chi ha già il bundle installato con preset custom in Ableton).
> - **NON cancellare o resettare il database SQLite dei plugin di Ableton** (`Live-plugins-*.db`) sul PC locale di sviluppo, e **NON sovrascrivere gli altri `.vst3` non modificati**, altrimenti Ableton resetta i preset di default dell'utente!
> - **Cosa fare invece sul PC locale dopo aver compilato un plugin modificato/nuovo:**
>   Copia **SOLO** quel singolo `.vst3` compilato dentro:
>   `C:\Program Files\Common Files\VST3\Orage Audio\<NomePlugin>.vst3`
>   (Se Ableton è aperto e blocca il `.vst3`, usa il rename temporaneo sulla stessa cartella NTFS prima di copiare il file nuovo.)
> - **Nell'installer `.exe` (`docs/download/OrageAudio-Bundle-Installer.exe`)**, invece, mantieni SEMPRE tutti i plugin del bundle aggiornati, così chi lo scarica su un altro PC installa tutto in un clic.

---

## 5. Protocollo OBBLIGATORIO di Rilascio (Quando aggiungi o aggiorni un plugin)

Quando un plugin è pronto, testato e approvato dall'utente, esegui questi passaggi **in ordine**:

1. **Copia i binari Release nello stage dell'installer:**
   - Copia `<NomePlugin>.vst3` in `installer/stage/VST3/<NomePlugin>.vst3`
   - Copia `<NomePlugin>.exe` in `installer/stage/Standalone/<NomePlugin>.exe`
2. **Aggiorna/genera l'immagine di anteprima GUI:**
   - Salva uno screenshot pulito e nitido in `docs/<id>_preview.png` (es. via test `createComponentSnapshot` JUCE).
3. **Aggiorna `BUNDLE_MANIFEST.json`:**
   - Incrementa `bundleVersion` (es. `2.0.0` -> `2.1.0` per nuovo plugin, `2.0.1` per update di un plugin esistente).
   - Aggiorna `lastUpdated` e `lastUpdatedBy` (`"Daniele"` o nome collaboratore).
   - Aggiungi o aggiorna la voce del plugin dentro l'array `"plugins"` (versione, descrizione, highlights, nomi file `.vst3`/`.exe`, `previewImage`).
4. **Aggiorna `CHANGELOG.md`:**
   - Aggiungi in cima la nuova versione con data, autore e sintesi chiara di cosa è stato aggiunto o migliorato.
5. **Aggiorna il Sito Web (`docs/index.html`):**
   - Per aggiornamenti di plugin esistenti, aggiorna eventuali testi/versioni nella sezione dedicata.
   - Per un nuovo plugin, `docs/index.html` lo mostra già automaticamente leggendo `docs/bundle_manifest.json` nella sezione "Nuovi Moduli del Bundle", ma è ancora meglio aggiungere anche la sua tab nello stage Hero e una sezione completa coerente con gli altri plugin.
6. **Rigenera Installer `.exe` + `.zip` + manifest web:**
   ```powershell
   .\installer\build_bundle.ps1
   ```
   *(Questo script legge automaticamente tutto da `installer/stage/`, compila `docs/download/OrageAudio-Bundle-Installer.exe`, genera `docs/download/OrageAudio-Bundle-Windows.zip` e sincronizza `docs/bundle_manifest.json`. NON installa nulla sul PC locale!)*
7. **Sincronizza con GitHub (pull prima del push!):**
   ```powershell
   git pull --rebase origin main
   git add -A
   git commit -m "[NomeAutore] <NomePlugin> vX.Y.Z: breve descrizione"
   git push origin main
   ```
   *(Verifica che nessun singolo file superi i 50 MB prima di fare push.)*
8. **Aggiorna SOLO il plugin modificato sul PC locale** (se richiesto dall'utente) copiando solo quel `.vst3` in `C:\Program Files\Common Files\VST3\Orage Audio\`.

---

## 6. Note Tecniche Utili

- **JUCE path tipico Windows:** `C:/JUCE/JUCE` (se sul secondo PC JUCE è in un percorso diverso, passa `-DJUCE_PATH=...` o imposta la variabile d'ambiente `JUCE_DIR` prima di configurare CMake).
- **Compilatore Installer:** `C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe` (presente nativamente su tutti i PC Windows). `installer/BundleInstaller.cs` usa **rigorosamente sintassi C# 5** (niente string interpolation `$"..."`, niente `?.`) per compilare ovunque senza dipendenze esterne.
- **GitHub Pages:** pubblicato direttamente dalla cartella `/docs` del branch `main` all'indirizzo `https://orage-audio.github.io/PluginAudioOrage/`.

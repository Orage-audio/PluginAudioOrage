# Changelog — Orage Audio Studio Bundle

Tutte le modifiche ai plugin, all'installer e al sito web vengono registrate qui in ordine cronologico inverso.
**Regola per Antigravity (entrambi i PC):** aggiungi sempre una voce in cima a questo file prima di ogni `git push`.

---

## [2.3.1] — 2026-12-23 — Daniele
### Aggiornamento **DrumForge** (`v1.1.0`): Supporto Nativo Campionatore Hardware 10-Part (Multi-Ch 1–10 con Dinamica CC 7 & Single-Ch 48–57)
- **Due nuove modalità nel selettore `MIDI DRUM MAP` di DrumForge (`v1.1.0`):**
  - **Multi-Canale 1–10 (`Volca Sample 2 (Multi)`):** mappa automaticamente le 4 corsie e le articolazioni sulle 10 Parti (`Ch 1..10`) sfruttando il Choke Group hardware nativo su **Part 9 (Closed/Pedal Hat)** e **Part 10 (Open Hat)**, con invio automatico di **`CC 7 (Level)`** prima di ogni colpo per preservare ghost notes, accenti, flam e ratchet rolls anche su hardware che ignora la MIDI velocity.
  - **Single-Channel (`Volca Sample 2 (Single)`):** invia tutte e 10 le Parti su un unico canale MIDI scelto dall'utente tramite le note `48..57`, ideale in catene MIDI-DIN condivise con altri synth senza conflitti di canale.
- **UI & Routing USB rapido:** i pad e la 4ª manopola mostrano direttamente `Part 1..10` (`VOLCA PART`) nelle modalità dedicate; rilevamento automatico della porta USB MIDI hardware e propagazione rapida del routing dalla Lane 1 alle altre corsie.
- **Export MIDI aggiornato:** il Drag & Drop `.mid` su 8 battute include i canali `1..10` e gli eventi `CC 7` per mantenere le dinamiche anche in DAW.
- **Bundle & Sito Web:** aggiornati installer `OrageAudio-Bundle-Installer.exe`, archivio `.zip`, `BUNDLE_MANIFEST.json` e scheda `DrumForge v1.1` su `docs/index.html`.

---

## [2.3.0] — 2026-12-21 — Daniele
### Due Nuovi Plugin nel Bundle: **Orage Balancer** (`v1.1.0`) e **Orage Unmask** (`v1.0.0`) + Revisione Sito Web
- **Nuovo Plugin: Orage Balancer (`v1.1.0`) — Bilanciamento Tonale, Analisi Master/Mix & EQ Adattivo:**
  - Display di Bilanciamento Tonale a doppia vista (**FINE** con corridoio target continuo `20 Hz – 20 kHz` e **BROAD** a 4 macro-bande `LOW / LOW-MID / HIGH-MID / HIGH`).
  - **7 curvature di riferimento per macro-genere:** *All-Purpose*, *Modern Pop / Indie*, *Club / Bass Heavy*, *Rock / Alternative*, *Acoustic / Jazz*, *Lo-Fi / Warm*, *Orchestral / Cinematic*.
  - **Selettori indipendenti `PRE` (blu), `POST` (bianco/ambra) e `REF` (verde)** salvati nel progetto DAW.
  - Misurazione completa ITU-R BS.1770 (LUFS Integrato, Short-Term, Momentaneo, LRA, PSR), True Peak 4x FIR, 7 bande energetiche, correlazione stereo e Bilanciatore Adattivo a 8 bande + controllo LUFS/True-Peak a `0.0 ms` (bit-identico in bypass).
- **Nuovo Plugin: Orage Unmask (`v1.0.0`) — Scultore Spettrale Dinamico Sidechain:**
  - Scava in tempo reale fino a 4 bande di frequenza in conflitto sulla traccia di sottofondo guidato dal bus Sidechain (`CH 3/4`) a latenza `0.0 ms`.
  - Include modulo **Salva Attacchi** per proteggere transienti e batterie, filtro passa-alte sul sidechain e telemetria live dello spazio liberato in dB.
- **Sito Web riorganizzato per 8 plugin (`docs/index.html`):** navigazione snellita per categorie (*Creazione MIDI*, *Strumenti & Voce*, *Mix & Master*), filtro rapido nella panoramica, stage 4×2 nell'hero e schede chiare per tutti gli 8 strumenti.

---

## [2.2.0] — 2026-12-21 — Daniele
### Nuovo Plugin nel Bundle: **Orage Corda** (`v1.0.0`) — Guitar Channel Strip
- **Doppia sezione dedicata `ACUSTICA` / `ELETTRICA`:** voicing, frequenze EQ, saturazione preamp, compressore e spazi dedicati sia alla chitarra acustica/classica cantautoriale sia all'elettrica clean calda e blues-jazz.
- **Preamp, EQ a 4 bande & Dinamica:** calore a trasformatori o saturazione valvolare progressiva, Taglia Bassi, controllo Cassa/Corpo, Presenza/Morso, Aria/Brillantezza, **Seta Corde** dinamica anti-stridio (Acustica) o **Tono Cab** (Elettrica), più compressore **Ottico Morbido** / **Studio FET** con Auto-Gain, Mix parallelo e grafico GR live.
- **Modulo Timing & Human Warp trasparente:** Groove Meter sempre attivo a `0.0 ms` + cattura sincronizzata alla DAW con Human Warp continuo a fase agganciata e zone 1:1 attorno a ogni attacco (lascia intatti gli attacchi già dentro la finestra `Umanità` e salva la traccia nel progetto DAW).
- **Spazio dedicato:** Delay sincronizzato al BPM con Ducking e Riverbero a 4 ambienti (`Stanza Legno` / `Molla Vintage`, `Plate Caldo`, `Camera Studio`, `Sala Intima`), più 8 preset pronti e Auto-Update integrato (`OrageUpdateBadge`).
- **Bundle & Sito Web:** aggiunto `Orage Corda` nell'installer `.exe`, nell'archivio `.zip`, in `BUNDLE_MANIFEST.json` e nella pagina ufficiale del sito.

---

## [2.1.1] — 2026-12-21 — Daniele
### Fix Completo Auto-Tune Orage VOX (`Vox2D` v1.4.2)
- **Nuovo motore pitch-shifter a singolo tap puro con splice WSOLA agganciato in fase (`PitchSyncSpliceShifter`):** eliminati completamente i buchi d'audio, le interruzioni sui salti di nota e il comb-filtering con il segnale dry (`-0.2 dB` diff RMS complessivo, zero dropout sui salti melodici).
- **Rimosso il bug `glidedTargetMidi`:** la correzione lavora sempre sull'errore reale della nuova nota senza mai tirarla indietro verso la nota precedente; `DOLCEZZA NOTE` ora gestisce una finestra naturale di transizione e vibrato.
- **Pitch detector YIN potenziato:** aggiunto filtro mediano-3 e controllo anti-salto d'ottava per eliminare glitch su consonanti e attacchi.

---

## [2.1.0] — 2026-12-21 — Daniele
### Auto-Update Integrato in Tutti e 5 i Plugin (`shared/OrageUpdateChecker.h`)
- **Modulo condiviso `shared/OrageUpdateChecker.h`:** controllo silenzioso in background degli aggiornamenti all'apertura della finestra VST3/Standalone (zero impatto sull'audio, silenzioso offline). Quando esce una nuova versione compare la pillola ambra `AGGIORNA vX.Y.Z`: con un clic scarica l'installer e lo apre già pre-selezionato solo su quel plugin.
- **Integrato su tutti e 5 i plugin del bundle:**
  - `Vox2D` (`1.4.1`), `PulseForge` (`1.2.1`), `DrumForge` (`1.0.1`, vendor unificato a `Orage Audio`), `LevelGuard` (`1.2.1`), `PLF Little Cosm` (`1.1.1`).
- **Super-build CMake (`CMakeLists.txt` alla root) & `AGENTS.md`:** documentata la procedura di integrazione in 3 righe di `OrageUpdateChecker.h` per tutti i futuri plugin creati dal team.

---

## [2.0.1] — 2026-12-21 — Daniele
### Installer Selettivo dei Plugin & Pulizia Sito Web
- **Installer selettivo (`installer/BundleInstaller.cs`):** aggiunta lista interattiva con spunte per scegliere esattamente quali plugin installare o aggiornare (con pulsanti *Seleziona tutti* / *Deseleziona tutti* e opzione di pulizia cache Ableton mirata **solo** ai plugin spuntati, così i preset degli altri plugin restano intatti). La selezione viene mantenuta automaticamente anche dopo l'elevazione Amministratore UAC.
- **Sito Web (`docs/index.html`):** copy ripulito e reso scorrevole senza marchi esterni o gergo tecnico inutile.

---

## [2.0.0] — 2026-12-21 — Daniele
### Migrazione al Monorepo Condiviso `Orage-audio/PluginAudioOrage`
- **Architettura collaborativa:** creati `AGENTS.md`, `BUNDLE_MANIFEST.json`, `CHANGELOG.md` e struttura pulita `plugins/<NomePlugin>/` per lavorare in due PC diversi con Antigravity sempre sincronizzati.
- **Bundle completo a 5 plugin:**
  - `Vox2D` (Orage VOX) **v1.4.0** — Suite vocale modulare a 9 moduli (Vocal Align con cattura sidechain e salvataggio DAW, Auto-Tune trasparente + Robot, Formante, Filtro, Saturazione, Armonie, Stereo, Delay BPM-sync, Riverbero vocale).
  - `PulseForge` **v1.2.0** — Generatore poliritmico e armonico MIDI.
  - `DrumForge` **v1.0.0** — Nuovo ingresso nel bundle! Generatore di batterie organiche a 4 corsie su 8 battute con 8 stili producer e mapping Ableton Drum Rack.
  - `LevelGuard` **v1.2.0** — Controllo dinamico, auto-gain e protezione True Peak.
  - `PLF Little Cosm` **v1.1.0** — Riverbero atmosferico e texture spaziali.
- **Installer dinamico (`installer/BundleInstaller.cs` + `installer/build_bundle.ps1`):** impacchetta e installa automaticamente *tutti* i `.vst3` e `.exe` presenti in `installer/stage/` senza codice hardcoded.
- **Sito Web (`docs/index.html`):** aggiornato per ospitare tutti e 5 i plugin con anteprime reali e caricamento automatico dal manifest per futuri plugin aggiunti dal team.

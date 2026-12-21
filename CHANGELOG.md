# Changelog — Orage Audio Studio Bundle

Tutte le modifiche ai plugin, all'installer e al sito web vengono registrate qui in ordine cronologico inverso.
**Regola per Antigravity (entrambi i PC):** aggiungi sempre una voce in cima a questo file prima di ogni `git push`.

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

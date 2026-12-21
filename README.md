# Orage Audio — Studio Bundle

Collezione collaborativa di plugin audio e MIDI **VST3 + Standalone (Windows x64)** progettati con estetica hardware scura **Orage Audio**.

- **Sito Web & Download:** https://orage-audio.github.io/PluginAudioOrage/
- **Installer Windows Unico:** `docs/download/OrageAudio-Bundle-Installer.exe`

## Plugin inclusi nel Bundle (v2.0.0)

| Plugin | Versione | Ruolo | Descrizione breve |
| :--- | :---: | :--- | :--- |
| **Orage VOX (Vox2D)** | `1.4.0` | Vocal Suite | 9 moduli vocali ON/OFF a 0 ms: Vocal Align con sidechain capture, Auto-Tune trasparente/Robot, Formante, Filtro, Saturazione, Armonie, Stereo, Delay BPM e Riverbero. |
| **PulseForge** | `1.2.0` | MIDI Generator | Generatore poliritmico e armonico MIDI con controllo densità, swing e morphing. |
| **DrumForge** | `1.0.0` | Drum Generator | Generatore di batterie organiche a 4 corsie su 8 battute, 8 stili producer e mapping Ableton Drum Rack 16-Pad. |
| **LevelGuard** | `1.2.0` | Dynamics | Auto-gain trasparente e True Peak Limiter per mix, bus e live set. |
| **PLF Little Cosm** | `1.1.0` | Space & Texture | Riverbero atmosferico modulato e sound design spaziale. |

## Lavorare in Team con Antigravity

Questo progetto è pensato per essere sviluppato in parallelo da più PC usando **Antigravity**:
1. Ogni sessione inizia sincronizzando `main` (`git pull --rebase origin main`) e leggendo `AGENTS.md`, `BUNDLE_MANIFEST.json` e `CHANGELOG.md`.
2. Ogni plugin vive nella propria cartella `plugins/<NomePlugin>/`.
3. Per rigenerare l'installer `.exe`, lo `.zip` e aggiornare il manifest del sito basta eseguire:
   ```powershell
   .\installer\build_bundle.ps1
   ```
Per il protocollo completo, consulta [AGENTS.md](AGENTS.md).

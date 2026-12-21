---
name: orage-design-system
description: "Identità visiva, design system e standard estetico ufficiale di Orage Audio (stile obbligatorio di default per TUTTE le interfacce del team). Usa questa skill OGNI volta che progetti, crei, modifichi o ridisegni QUALSIASI interfaccia grafica: GUI di plugin audio/MIDI (VST3/Standalone), siti web, installer, pannelli o icone, salvo diversa richiesta esplicita."
---

# Orage Audio — Design System Ufficiale ("Industrial Analog Restraint")

Questo documento codifica il linguaggio visivo, tipografico, cromatico e interattivo ufficiale di **Orage Audio**, condiviso tra tutti i collaboratori del team e obbligatorio per ogni plugin del bundle.

> **Scorciatoia pronta per i plugin C++/JUCE:** nella repository sono già inclusi `shared/OrageTheme.h` e `shared/OrageLogoFont.h` con tutta la palette, i bottoni `4px`, i knob hardware, i LED e il font `Fugaz One` embedded. Includili direttamente nei nuovi plugin invece di reinventare il tema!

---

## 1. Filosofia Visiva ("Industrial Analog Restraint")

L'estetica Orage unisce il rigore minimale dell'hardware da studio moderno con il calore tattile dell'outboard analogico.

- **Essenziale, architettonico, mai decorativo:** ogni linea, colore e animazione deve spiegare il segnale audio o facilitare il controllo musicale.
- **VIETATO:**
  - Bottoni a pillola (`rounded-full`) sulle azioni primarie.
  - Arancione neon fluo (`#FF6A00`), colori arcobaleno/neon da "template AI" o testo con gradienti.
  - Glassmorphism decorativo, card annidate dentro card ("box nella box"), emoji decorative dentro le GUI dei plugin.
  - Gergo da programmatore o sigle oscure nelle etichette visibili al musicista.
- **OBBLIGATORIO:**
  - Spigoli controllati: raggio `4px` sui bottoni, `6–8px` sui display/contenitori principali.
  - Divisori netti hairline `1px` (`rgba(255, 255, 255, 0.12)`).
  - Tipografia compatta, leggibile e ad alto contrasto.
  - Etichette umane, concrete e comprensibili in **italiano** (o termini musicali universali come `Bypass`, `Mix`, `Drive`, `Delay`, `Reverb`, `Key`).

---

## 2. Sistema Cromatico Ufficiale

### Architettura a 2 toni scuri
- **Nero Assoluto (`#000000`):** sfondo principale, display OLED, zone ad alto contrasto (analizzatori, oscilloscopi, forme d'onda).
- **Grigio Cartoncino Opaco (`#141417`):** pannelli, barra superiore, strip dei moduli, contenitori secondari.
- **Superficie elevata / hover (`#1C1C22`):** solo per stato hover o controllo leggermente sollevato.
- **Linee Hairline:** `rgba(255, 255, 255, 0.12)` per divisori strutturali tra moduli, righe e colonne (`rgba(255, 255, 255, 0.20)` per bordi attivi/focus).

### Accento di Brand (Ambra caldo Orage — MAI neon)
- **Primario / Bottoni CTA:** `#C88318` (testo nero `#000000` semibold/bold per massimo contrasto).
- **Hover / Accento attivo, archi knob e linee attive su scuro:** `#D99B32`.
- **Accento attenuato / sfondi attivi leggeri:** `rgba(217, 155, 50, 0.14)`.

### Testi
- **Testo primario:** `#FFFFFF` / `#F2F4F8`
- **Testo secondario / etichette:** `#9A9FA9` / `#B8BDC7`
- **Testo su bottone primario ambra:** `#000000` (nero assoluto, mai bianco sull'ambra!).

### LED Funzionali (SOLO per stato reale o metering, mai decorativi)
- **Attivo / Signal / Safe / OK:** `#22C55E` (Verde)
- **0 dB / Attivo Ambra / Attenzione:** `#D99B32` (Ambra Orage)
- **Peak / Clip / REC / Bypass / Errore:** `#EF4444` (Rosso)
- **Sync / Sidechain / Modulazione:** `#3B82F6` (Blu)

---

## 3. Tipografia Ufficiale Orage

Due soli font su tutta la linea di prodotti:

1. **`Fugaz One`** *(Brand & Prodotto — embedded in `shared/OrageLogoFont.h`)*:
   - Riservato **esclusivamente** al wordmark **`Orage`** e al nome principale del prodotto nell'header (es. `Orage VOX`, `PulseForge`, `DrumForge`).
   - **MAI** usato per paragrafi, bottoni, menu o etichette di parametri.
2. **`Montserrat`** *(UI, Controlli, Numeri & Copy — pesi 400, 500, 600, 700; fallback pulito Segoe UI/sans)*:
   - **Etichette controlli:** `10px–11.5px`, Semibold/Bold, maiuscolo o compatto, mai troncato con `...`.
   - **Valori numerici / meter:** sempre leggibili e allineati (`tabular-nums` sul web, font pulito con cifre stabili sui plugin).

---

## 4. Regole Pratiche per GUI Plugin Audio/MIDI (JUCE)

- **Struttura chiara a 3 zone:**
  1. **Header Bar (in alto):** Wordmark `Orage` (`Fugaz One`) + Nome Prodotto, Selettore Preset (`<` `Preset` `>`), controlli globali principali (es. Scala/Key o Modalità), `? GUIDA` e `BYPASS`.
  2. **Centro Operativo / Display:** Visualizzatore utile e reattivo (spettro, forma d'onda, step matrix, curva di trasferimento) oppure i controlli macro principali.
  3. **Deck Controlli + Footer Info:** Manopole rotative `270°` (`-135°` .. `+135°`) con nome e valore sempre visibili, interruttori ON/OFF chiari per ogni modulo, e una barra footer contestuale in basso che spiega al passaggio del mouse cosa fa il controllo puntato (più lo spazio in basso a destra per `OrageUpdateBadge`).
- **Finestra ridimensionabile (consigliato sui nuovi plugin):** imposta `setResizable(true, true)` con limiti sensati (es. `setResizeLimits(...)`) e `resized()` proporzionale così si adatta bene sia ai portatili sia ai monitor 4K.
- **Zero sovrapposizioni & Guardie drag:** verifica matematicamente (e con screenshot reale!) che nessun testo, combo o knob si sovrapponga; se hai un display interattivo (es. curva filtro trascinabile), assicurati che trascinare un potenziometro vicino non attivi per sbaglio il display.
- **Riquadri di sezione Orage:** dove serve raggruppare i moduli, usa divisori sottili hairline `1px` o cornici pulite con titolo integrato senza mai accumulare "box dentro box".

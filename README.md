# REBELS Tune

Correzione dell'intonazione in tempo reale per voci (Rebels Under Rain). Formati: VST3 e Standalone (Windows, Mac), AU (Mac, per Logic Pro e GarageBand).

## Come funziona
- Rilevamento dell'altezza con l'algoritmo YIN (80-1000 Hz), affinato a frequenza di campionamento piena.
- La voce viene spostata con PSOLA sincrono con il periodo: il timbro (formanti) resta al suo posto invece di cambiare con l'altezza.
- **Latenza fissa di 42 ms**, comunicata alla DAW (compensazione automatica). Adatto al mixaggio, non al monitoraggio in cuffia mentre si canta.

## Controlli
- **KEY / SCALE**: tonalita' e scala (Chromatic, Major, Minor, Harmonic Minor, Pentatonic Major/Minor, Blues)
- **SPEED**: tempo di correzione (0 ms = effetto "robot", 400 ms = molto naturale)
- **AMOUNT**: quanta correzione applicare
- **VIBRATO**: quanto del vibrato naturale conservare (100% = intatto, 0% = voce piatta)
- **TOLERANCE**: zona in cent attorno alla nota in cui non si corregge
- **TUNING A4**: accordatura di riferimento (415-466 Hz)
- **MIX / GAIN**: bilanciamento con l'originale (ritardato della latenza) e livello d'uscita
- Il grafico mostra la voce (grigio) e la voce corretta (rosso) sulle note della scala.

## Limiti
- Funziona su voci cantate pulite e monofoniche. Urlati, growl e voci molto rauche non hanno un'altezza stabile e passano quasi invariati.
- Sotto gli 80 Hz il rilevamento non e' previsto. Niente ingresso MIDI per ora.
- Correzioni molto grandi (oltre 7 semitoni) vengono limitate.

## Build
GitHub Actions (Actions -> Build REBELS Tune -> Run workflow) produce `REBELS-Tune-Setup.exe` (Windows) e `REBELS-Tune.pkg` (Mac), piu' gli ZIP.
Test locale del motore: `cmake -S . -B build -DTUNE_BUILD_TESTS=ON && cmake --build build --target TuneTest && ./build/TuneTest_artefacts/Release/TuneTest`

## Installazione manuale
- Mac / Logic: copia `REBELS Tune.component` in `/Library/Audio/Plug-Ins/Components`, poi `sudo xattr -cr "/Library/Audio/Plug-Ins/Components/REBELS Tune.component"`, riavvia Logic. Verifica: `auval -v aufx Rbtu Rbur`.
- Windows: copia `REBELS Tune.vst3` in `C:\Program Files\Common Files\VST3` e fai la scansione dei plugin.

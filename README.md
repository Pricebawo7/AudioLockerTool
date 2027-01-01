![Hushlid](docs/banner.png)

# Hushlid

Hushlid setzt einen Deckel auf die Windows-Lautstärke. Du legst für ein Ausgabe- und ein Eingabegerät ein
Maximum fest. Hebt Windows, ein Spiel, Discord oder Zoom den Regler darüber, regelt Hushlid ihn sofort zurück.
Werte unterhalb des Limits bleiben unverändert.

**Klein und sparsam:** eine einzige exe mit rund 0,6 MB. Im Infobereich belegt sie etwa 2 MB privaten
Arbeitsspeicher (13 MB Arbeitssatz). Geschrieben in C++ direkt auf der Windows-API.

## Funktionen

- Eigenes Limit (0-100 %) für Lautsprecher/Kopfhörer und für das Mikrofon
- Reagiert auf Lautstärke-Ereignisse von Windows, zusätzlich Prüfung alle 500 ms
- Live-Anzeige der aktuellen Lautstärke mit Limit-Marke
- Infobereich (Tray): Öffnen, Pausieren, Beenden
- „Minimiert im Tray starten“ und „Mit Windows starten“ (ohne Admin-Rechte)
- Übersteht das Ab- und Anstecken von USB-Headsets
- Dunkle Oberfläche

## Installation

Es muss nichts installiert werden: `Hushlid.exe` in einen festen Ordner legen und starten.
Voraussetzung ist Windows 10 oder 11 (64 Bit).

Die Datei ist nicht signiert. Windows SmartScreen kann deshalb beim ersten Start warnen.

Schließen oder Minimieren legt das Fenster in den Infobereich. Beenden geht über Rechtsklick auf das Symbol.

**Entfernen:** erst „Mit Windows starten“ abwählen, Hushlid beenden, dann die exe und bei Bedarf den Ordner
`%AppData%\Hushlid` (Einstellungen) entfernen.

## Grenzen

- Begrenzt wird der Windows-Lautstärkeregler des Geräts. Hushlid ist kein Kompressor für das Tonsignal.
- Die Lautstärke einzelner Apps (Mixer, Discord-intern) bleibt unberührt.
- Hardware-Regler mancher Headsets wirken an Windows vorbei.
- Nur die ausgewählten Geräte werden überwacht.
- Kurze Spitzen von wenigen Millisekunden vor dem Herunterregeln sind möglich. **Kein zugesicherter Gehörschutz.**

## Selbst bauen

Nötig ist nur [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw):

```powershell
winget install MartinStorsjo.LLVM-MinGW.UCRT
powershell -ExecutionPolicy Bypass -File build.ps1 -Test
```

Das Ergebnis liegt in `publish\Hushlid.exe`. Ohne `-Test` wird nur gebaut.

Icon und Banner neu erzeugen (braucht zusätzlich das [.NET SDK 10](https://dotnet.microsoft.com/download)):

```powershell
dotnet run --project tools/IconGen -- .
```

## Aufbau

| Ordner | Inhalt |
|---|---|
| `src/core` | Limiter-Logik und Einstellungen, ohne Windows-Abhängigkeiten |
| `src/win` | Fenster, Tray, Audio-Anbindung (Core Audio), Autostart |
| `src/res` | Icons, Manifest, Versionsangaben |
| `tests` | Logik- und Fenster-Tests mit Attrappen statt echter Geräte |
| `tools/IconGen` | erzeugt Icon und Banner |

## Lizenz

[MIT](LICENSE).

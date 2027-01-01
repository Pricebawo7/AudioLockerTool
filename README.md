![Hushlid](docs/banner.png)

# Hushlid – volume limiter for Windows

**English** · [Deutsch](#deutsch)

Hushlid puts a lid on your Windows volume. Set a maximum for your speakers or headphones and for your
microphone. When Windows, a game, Discord, Zoom or anything else raises the slider above it, Hushlid turns
it back down right away. Lower values are left alone.

**Tiny:** a single portable exe of about 0.6 MB, no installation, no runtime. In the tray it uses about 2 MB
of private memory (13 MB working set). Written in C++ on the plain Windows API.

The user interface is available in **12 languages**: English, Deutsch, Español, Français, Italiano, Polski, Türkçe, Русский, Українська, 日本語, 中文, 한국어. It follows your Windows display language; you can switch at the top right of the window.

<img src="docs/screenshot.png" alt="Hushlid window with volume limits for output and microphone" width="380">

## What it helps with

- Limit the maximum volume of headphones or speakers
- Stop apps from changing your microphone volume (Discord, Zoom, Teams, games)
- Avoid sudden jumps to full volume after plugging in a USB headset

## Features

- Separate limit (0-100 %) for output device and microphone
- Reacts to Windows volume events, plus a check every 500 ms
- Live level display with a limit marker
- Tray icon: open, pause, quit
- Start minimized and start with Windows (no admin rights)
- Survives unplugging and replugging USB headsets
- Dark user interface
- 12 languages

## Download

**[Download Hushlid.exe](https://github.com/Pricebawo7/AudioLockerTool/releases/latest)**

## Usage

Put `Hushlid.exe` into a permanent folder and start it. Requires Windows 10 or 11 (64 bit).

The file is not signed, so Windows SmartScreen may warn on first start.

Closing or minimizing the window keeps Hushlid running in the tray. Quit by right-clicking the tray icon.

**Uninstall:** untick "Start with Windows", quit Hushlid, then delete the exe and, if you like, the settings
folder `%AppData%\Hushlid`.

## Limitations

- It limits the Windows volume slider of a device. It is not an audio compressor.
- Per-app volume (mixer, Discord internal) is not touched.
- Hardware volume wheels on some headsets bypass Windows.
- Only the selected devices are watched.
- Short spikes of a few milliseconds can occur before the volume is turned down. **No guaranteed hearing protection.**

## Build

You only need [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw):

```powershell
winget install MartinStorsjo.LLVM-MinGW.UCRT
powershell -ExecutionPolicy Bypass -File build.ps1 -Test
```

The result is `publish\Hushlid.exe`. Without `-Test` it only builds.

To regenerate icon and banner (also needs the [.NET SDK 10](https://dotnet.microsoft.com/download)):

```powershell
dotnet run --project tools/IconGen -- .
```

| Folder | Content |
|---|---|
| `src/core` | limiter logic, settings and all texts (`languages.cpp`), no Windows dependencies |
| `src/win` | window, tray, audio (Core Audio), autostart |
| `src/res` | icons, manifest, version info |
| `tests` | logic and window tests with fake devices |
| `tools/IconGen` | creates icon and banner |

---

## Deutsch

Hushlid setzt einen Deckel auf die Windows-Lautstärke. Du legst für ein Ausgabe- und ein Eingabegerät ein
Maximum fest. Hebt Windows, ein Spiel, Discord oder Zoom den Regler darüber, regelt Hushlid ihn sofort zurück.
Werte unterhalb des Limits bleiben unverändert.

**Klein und sparsam:** eine einzige exe mit rund 0,6 MB, ohne Installation. Im Infobereich belegt sie etwa 2 MB
privaten Arbeitsspeicher (13 MB Arbeitssatz).

### Funktionen

- Eigenes Limit (0-100 %) für Lautsprecher/Kopfhörer und für das Mikrofon
- Reagiert auf Lautstärke-Ereignisse von Windows, zusätzlich Prüfung alle 500 ms
- Live-Anzeige der aktuellen Lautstärke mit Limit-Marke
- Infobereich (Tray): Öffnen, Pausieren, Beenden
- „Minimiert im Tray starten“ und „Mit Windows starten“ (ohne Admin-Rechte)
- Übersteht das Ab- und Anstecken von USB-Headsets
- Dunkle Oberfläche
- 12 Sprachen (English, Deutsch, Español, Français, Italiano, Polski, Türkçe, Русский, Українська, 日本語, 中文, 한국어): richtet sich nach Windows, oben rechts umstellbar

### Download

**[Hushlid.exe herunterladen](https://github.com/Pricebawo7/AudioLockerTool/releases/latest)**

### Benutzen

`Hushlid.exe` in einen festen Ordner legen und starten. Voraussetzung ist Windows 10 oder 11 (64 Bit).

Die Datei ist nicht signiert. Windows SmartScreen kann deshalb beim ersten Start warnen.

Schließen oder Minimieren legt das Fenster in den Infobereich. Beenden geht über Rechtsklick auf das Symbol.

**Entfernen:** erst „Mit Windows starten“ abwählen, Hushlid beenden, dann die exe und bei Bedarf den Ordner
`%AppData%\Hushlid` (Einstellungen) entfernen.

### Grenzen

- Begrenzt wird der Windows-Lautstärkeregler des Geräts. Hushlid ist kein Kompressor für das Tonsignal.
- Die Lautstärke einzelner Apps (Mixer, Discord-intern) bleibt unberührt.
- Hardware-Regler mancher Headsets wirken an Windows vorbei.
- Nur die ausgewählten Geräte werden überwacht.
- Kurze Spitzen von wenigen Millisekunden vor dem Herunterregeln sind möglich. **Kein zugesicherter Gehörschutz.**

## License / Lizenz

[MIT](LICENSE). Compiler runtime in the exe: [third-party notices](THIRD-PARTY-NOTICES.txt).

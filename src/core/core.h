// Reine Logik ohne Windows: Limiter, Einstellungen, Autostart, Anzeigezustand.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace hushlid {

inline constexpr const wchar_t* kAppName = L"Hushlid";

enum class Flow { Output = 0, Input = 1 };

struct DeviceInfo {
    std::wstring id, name;
    bool operator==(const DeviceInfo&) const = default;
};

// Ein geöffnetes Gerät. Die Methoden melden false, wenn es inzwischen weg ist.
struct IAudioDevice {
    virtual ~IAudioDevice() = default;
    virtual const std::wstring& Id() const = 0;
    virtual bool GetVolume(float& percent) = 0;   // Windows-Regler, 0-100
    virtual bool SetVolume(float percent) = 0;
    virtual bool GetPeak(float& peak) = 0;   // Signal 0-1, gemessen vor dem Regler
    virtual bool GetVolumeDb(float& db) = 0;
    virtual bool SetVolumeDb(float db) = 0;
};

struct IAudioSystem {
    virtual ~IAudioSystem() = default;
    virtual std::vector<DeviceInfo> List(Flow flow) = 0;
    virtual std::wstring DefaultId(Flow flow) = 0;   // leer, wenn es keines gibt
    virtual std::unique_ptr<IAudioDevice> Open(const std::wstring& id) = 0;
};

// ---- Sprache ----

enum class Language { German, English, Spanish, French, Italian, Polish, Turkish, Russian, Ukrainian, Japanese, Chinese, Korean };
inline constexpr int kLanguageCount = 12;

struct Strings {
    const wchar_t *subtitle, *output, *input, *limiterOn, *maximum, *current;
    const wchar_t *noDevice, *notConnected, *off, *paused, *limiting, *watching, *missingSuffix;
    const wchar_t *startMinimized, *startWithWindows;
    const wchar_t *open, *pause, *resume, *exit, *pausedSuffix, *trayHint;
    const wchar_t *peakOn, *peakFrom, *damping;
};

const Strings& TextsFor(Language language);

const char* LanguageCode(Language language);
const wchar_t* LanguageName(Language language);
bool IsLanguageCode(const std::string& code);

// Wahl aus den Einstellungen, sonst die Windows-Anzeigesprache, sonst Englisch.
Language ResolveLanguage(const std::string& setting, const std::string& windowsCode);

// ---- Regel ----

inline constexpr float kTolerance = 0.5f;

inline bool IsAbove(float volume, int limit) { return volume > limit + kTolerance; }

// Regelt nur herunter, nie hinauf. written = true, wenn eingegriffen wurde.
// Rückgabe false, wenn das Gerät nicht mehr antwortet.
bool Enforce(IAudioDevice& device, int limit, bool& written);

// ---- Spitzen ----

// Pegelskala 0-100 für -40 dB bis 0 dB Vollausschlag.
inline constexpr float kPeakRangeDb = 40.0f;
float PeakThresholdDb(int threshold);
float PeakPercent(float peak);

// Liegt das Signal über der Schwelle, wird der Regler um den Überschuss gesenkt und
// danach langsam auf den vorherigen Wert zurückgefahren, nie höher.
class PeakGuard {
public:
    static constexpr long long kHoldMs = 600;
    static constexpr float kReleaseDbPerSecond = 15.0f;

    // cap = höchster Wert beim Zurückfahren. Rückgabe false, wenn das Gerät nicht antwortet.
    bool Step(IAudioDevice& device, int threshold, int cap, long long now);
    bool Release(IAudioDevice& device, int cap);
    bool Active() const { return reduction_ > 0; }
    float Level() const { return level_; }
    void ClearLevel() { level_ = 0; }

private:
    float base_ = 0, baseDb_ = 0, written_ = 0, reduction_ = 0, level_ = 0;
    long long holdUntil_ = 0, last_ = 0;
};

// ---- Einstellungen ----

struct ChannelSettings {
    bool enabled = false;
    std::wstring deviceId, deviceName;   // leer = noch nichts gewählt
    int limit = 50;
    bool peakEnabled = false;   // Spitzen dämpfen (nur Ausgabe)
    int peakLimit = 75;
    bool operator==(const ChannelSettings&) const = default;
};

struct Settings {
    ChannelSettings output, input;
    bool startMinimized = false;
    bool startWithWindows = false;
    bool closeHintShown = false;
    std::string language;   // Kürzel wie "de" oder leer = wie Windows
    bool operator==(const Settings&) const = default;
};

// Textformat "schluessel=wert" je Zeile (UTF-8). Unbekanntes und Kaputtes wird übergangen.
std::string Serialize(const Settings& settings);
Settings Parse(const std::string& text);

std::string ToUtf8(const std::wstring& text);
std::wstring FromUtf8(const std::string& text);

// ---- Autostart ----

struct IRunStore {
    virtual ~IRunStore() = default;
    virtual bool Get(const std::wstring& name, std::wstring& value) = 0;
    virtual void Set(const std::wstring& name, const std::wstring& value) = 0;
    virtual void Remove(const std::wstring& name) = 0;
};

class Autostart {
public:
    Autostart(IRunStore& store, std::wstring exePath) : store_(store), exe_(std::move(exePath)) {}
    std::wstring Command() const { return L"\"" + exe_ + L"\" --minimized"; }
    bool IsEnabled() const;
    void SetEnabled(bool enabled);
    void Repair();   // exe verschoben: vorhandenen Eintrag korrigieren, nie neu anlegen

private:
    IRunStore& store_;
    std::wstring exe_;
};

// ---- Überwachung ----

struct ChannelStatus {
    bool connected = false;
    std::wstring deviceId;
    float volume = 0;
    bool limiting = false;
    bool damping = false;
    bool operator==(const ChannelStatus&) const = default;
};

struct FlowState {
    std::vector<DeviceInfo> devices;
    std::wstring defaultId;
    ChannelStatus status;
    bool operator==(const FlowState&) const = default;
};

struct Snapshot {
    FlowState output, input;
    bool operator==(const Snapshot&) const = default;
    const FlowState& Of(Flow flow) const { return flow == Flow::Output ? output : input; }
};

// Überwacht je ein Ausgabe- und Eingabegerät. Läuft komplett auf einem Thread.
class LimiterService {
public:
    static constexpr long long kHitDisplayMs = 1500;

    LimiterService(IAudioSystem& system, std::function<long long()> clock) : system_(system), clock_(std::move(clock)) {}
    ~LimiterService() { Release(); }

    void Configure(Flow flow, const ChannelSettings& settings) { channels_[static_cast<int>(flow)].pending = settings; }
    void SetPaused(bool paused) { paused_ = paused; }
    bool Paused() const { return paused_; }
    void MarkDevicesDirty() { dirty_ = true; }

    // Regelt und liefert true, wenn sich der Zustand geändert hat.
    bool Tick();
    const Snapshot& Latest() const { return latest_; }

    // Spitzen: häufig aufrufen, solange WantsPeaks gilt. True, wenn Dämpfen beginnt oder endet.
    bool PeakTick();
    bool WantsPeaks() const;
    float PeakLevel() const { return channels_[0].guard.Level(); }
    void Release();   // gedämpfte Regler zurückstellen

private:
    struct Channel {
        ChannelSettings pending, applied;
        std::unique_ptr<IAudioDevice> device;
        long long lastHit = -1;
        float volume = 0;
        std::vector<DeviceInfo> devices;
        std::wstring defaultId;
        PeakGuard guard;
    };

    static int Cap(const ChannelSettings& s) { return s.enabled ? s.limit : 100; }
    void Drop(Channel& channel);
    void Relist();
    FlowState Update(Channel& channel);

    IAudioSystem& system_;
    std::function<long long()> clock_;
    Channel channels_[2];
    Snapshot latest_;
    bool hasLatest_ = false;
    bool dirty_ = true;
    bool paused_ = false;
};

// ---- Anzeige ----

// Beim ersten Start das Windows-Standardgerät vorwählen (Limiter bleibt aus). True, wenn geändert.
bool PreselectDefault(ChannelSettings& settings, const FlowState& state);

struct DeviceList {
    std::vector<DeviceInfo> items;
    int selected = -1;
};

// Auswahlliste; ein gespeichertes, fehlendes Gerät erscheint als "nicht verbunden".
DeviceList BuildDeviceList(const ChannelSettings& settings, const FlowState& state, const Strings& texts);

std::wstring StatusText(const ChannelSettings& settings, const ChannelStatus& status, bool paused, const Strings& texts);

}  // namespace hushlid

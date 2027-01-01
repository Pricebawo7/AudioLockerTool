// Programmsteuerung: Tray, Fenster, Zeitgeber. Alles läuft auf dem Oberflächen-Thread.
#pragma once
#include <windows.h>
#include <shellapi.h>

#include <functional>
#include <memory>
#include <string>

#include "../core/core.h"

namespace hushlid {

inline constexpr const wchar_t* kHostClass = L"Hushlid.Host";
inline constexpr UINT WM_APP_SHOW = WM_APP + 1;     // zweiter Start: Fenster zeigen
inline constexpr UINT WM_APP_VOLUME = WM_APP + 2;
inline constexpr UINT WM_APP_DEVICES = WM_APP + 3;
inline constexpr UINT WM_APP_TRAY = WM_APP + 4;

class MainWindow;

struct AppConfig {
    HINSTANCE instance = nullptr;
    std::wstring settingsPath;
    IRunStore* runStore = nullptr;
    std::wstring exePath;
    // Bekommt das Hilfsfenster, an das die Audio-Ereignisse gehen.
    std::function<std::unique_ptr<IAudioSystem>(HWND)> createAudio;
    bool tray = true;   // Prüfläufe ohne Tray-Symbol
    bool offscreen = false;   // Prüfläufe: Fenster außerhalb des Bildschirms, nie mit Fokus
    std::string systemLanguage;   // Windows-Anzeigesprache, z. B. "de"
};

class App {
public:
    explicit App(AppConfig config);
    ~App();

    bool Start();
    void Tick();
    void PeakTick();
    HWND Host() const { return host_; }

    // Für das Fenster
    HINSTANCE Instance() const { return config_.instance; }
    bool Offscreen() const { return config_.offscreen; }
    ChannelSettings& Channel(Flow flow) { return flow == Flow::Output ? settings_.output : settings_.input; }
    const FlowState& State(Flow flow) const { return service_->Latest().Of(flow); }
    bool Paused() const { return service_->Paused(); }
    bool StartMinimized() const { return settings_.startMinimized; }
    void SetStartMinimized(bool value);
    bool StartWithWindows() const { return autostart_.IsEnabled(); }
    void SetStartWithWindows(bool value);
    Language CurrentLanguage() const { return ResolveLanguage(settings_.language, config_.systemLanguage); }
    const Strings& T() const { return TextsFor(CurrentLanguage()); }
    void SetLanguage(Language language);
    // immediate = sofort anwenden; sonst verzögert (beim Ziehen soll nicht jeder Wert greifen)
    void Changed(bool immediate);

    void ShowWindow();
    void HideToTray();
    void TogglePause();
    void Flush();   // ausstehende Änderungen anwenden und speichern
    MainWindow* Window() const { return window_.get(); }

private:
    static LRESULT CALLBACK HostProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);
    void Configure();
    void Schedule();
    void Save();
    void UpdateTray(DWORD action);
    void TrayMenu();
    void ShowHint();

    AppConfig config_;
    Autostart autostart_;
    Settings settings_;
    std::unique_ptr<IAudioSystem> audio_;
    std::unique_ptr<LimiterService> service_;
    std::unique_ptr<MainWindow> window_;
    HWND host_ = nullptr;
    HICON iconActive_ = nullptr, iconPaused_ = nullptr;
    UINT taskbarCreated_ = 0;
    bool soonPending_ = false;
    bool peakTimer_ = false;
};

}  // namespace hushlid

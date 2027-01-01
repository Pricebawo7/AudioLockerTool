#include "app.h"

#include <algorithm>

#include "../res/resource.h"
#include "window.h"

namespace hushlid {
namespace {

constexpr UINT_PTR kTimerFallback = 1;   // falls ein Ereignis ausbleibt
constexpr UINT_PTR kTimerSoon = 2;       // bündelt Ereignisse, verhindert Dauerschleifen
constexpr UINT_PTR kTimerSave = 3;
constexpr UINT_PTR kTimerPeak = 4;       // nur beim Spitzen-Dämpfen
constexpr UINT kFallbackMs = 500;
constexpr UINT kSoonMs = 20;
constexpr UINT kSaveMs = 400;
constexpr UINT kPeakMs = 15;
constexpr UINT kTrayId = 1;
enum MenuId { kMenuOpen = 1, kMenuPause, kMenuExit };

std::wstring Directory(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

// Fehlende oder kaputte Datei ergibt Standardwerte.
Settings Load(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    std::string text(64 * 1024, '\0');
    DWORD read = 0;
    if (!ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr)) read = 0;
    CloseHandle(file);
    text.resize(read);
    return Parse(text);
}

// Erst in eine Temp-Datei schreiben, dann ersetzen.
bool Store(const std::wstring& path, const Settings& settings) {
    CreateDirectoryW(Directory(path).c_str(), nullptr);
    std::wstring temp = path + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    std::string text = Serialize(settings);
    DWORD written = 0;
    bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size();
    CloseHandle(file);
    return ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

}  // namespace

App::App(AppConfig config) : config_(std::move(config)), autostart_(*config_.runStore, config_.exePath) {}

bool App::Start() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = HostProc;
    wc.hInstance = config_.instance;
    wc.lpszClassName = kHostClass;
    RegisterClassW(&wc);

    // Unsichtbar, aber ein echtes Fenster: nur so kommt "Taskleiste neu erstellt" an.
    // Prüfläufe bekommen einen anderen Titel, damit der zweite Start sie nicht findet.
    host_ = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, config_.tray ? kAppName : L"test", WS_POPUP, 0, 0, 0, 0,
                            nullptr, nullptr, config_.instance, this);
    if (!host_) return false;

    autostart_.Repair();
    settings_ = Load(config_.settingsPath);

    audio_ = config_.createAudio(host_);
    service_ = std::make_unique<LimiterService>(*audio_, [] { return static_cast<long long>(GetTickCount64()); });
    Configure();

    int size = GetSystemMetrics(SM_CXSMICON);
    auto icon = [&](int id) {
        return static_cast<HICON>(LoadImageW(config_.instance, MAKEINTRESOURCEW(id), IMAGE_ICON, size, size, 0));
    };
    iconActive_ = icon(IDI_APP);
    iconPaused_ = icon(IDI_PAUSED);
    taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    UpdateTray(NIM_ADD);

    SetTimer(host_, kTimerFallback, kFallbackMs, nullptr);
    Tick();
    return true;
}

App::~App() {
    window_.reset();
    if (host_) {
        UpdateTray(NIM_DELETE);
        DestroyWindow(host_);
    }
    service_.reset();   // Geräte vor dem Audiosystem freigeben
    audio_.reset();
    if (iconActive_) DestroyIcon(iconActive_);
    if (iconPaused_) DestroyIcon(iconPaused_);
}

void App::Tick() {
    if (!service_) return;
    bool changed = service_->Tick();

    for (Flow flow : {Flow::Output, Flow::Input})
        if (PreselectDefault(Channel(flow), State(flow))) {
            Configure();
            Schedule();
            PostMessageW(host_, WM_APP_VOLUME, 0, 0);
        }

    if (changed && window_) window_->Refresh();

    // Der schnelle Zeitgeber läuft nur, solange Spitzen gedämpft werden sollen.
    bool wanted = service_->WantsPeaks();
    if (wanted != peakTimer_) {
        peakTimer_ = wanted;
        if (wanted) SetTimer(host_, kTimerPeak, kPeakMs, nullptr);
        else KillTimer(host_, kTimerPeak);
    }
}

void App::PeakTick() {
    if (!service_) return;
    if (service_->PeakTick()) Tick();
    if (window_) window_->SetLevel(service_->PeakLevel());
}

void App::Configure() {
    service_->Configure(Flow::Output, settings_.output);
    service_->Configure(Flow::Input, settings_.input);
}

void App::Schedule() { SetTimer(host_, kTimerSave, kSaveMs, nullptr); }

void App::Save() { Store(config_.settingsPath, settings_); }

void App::Flush() {
    KillTimer(host_, kTimerSave);
    Configure();
    Save();
    Tick();
}

void App::Changed(bool immediate) {
    Schedule();
    if (immediate) {
        Configure();
        Tick();
    }
    if (window_) window_->Refresh();
}

void App::SetStartMinimized(bool value) {
    settings_.startMinimized = value;
    Schedule();
}

void App::SetStartWithWindows(bool value) {
    autostart_.SetEnabled(value);
    settings_.startWithWindows = autostart_.IsEnabled();
    Schedule();
}

void App::SetLanguage(Language language) {
    settings_.language = LanguageCode(language);
    Schedule();
    UpdateTray(NIM_MODIFY);
    if (window_) window_->ApplyTexts();
}

void App::ShowWindow() {
    // Das Fenster gibt es nur, solange es sichtbar ist: im Tray bleibt der Speicher frei.
    if (!window_) {
        auto window = std::make_unique<MainWindow>(*this);
        if (!window->Create()) return;
        window_ = std::move(window);
    }
    window_->Show();
}

void App::HideToTray() {
    if (!window_) return;
    Flush();
    window_.reset();
    if (!settings_.closeHintShown) {
        ShowHint();
        settings_.closeHintShown = true;
        Save();
    }
}

void App::TogglePause() {
    service_->SetPaused(!service_->Paused());
    UpdateTray(NIM_MODIFY);
    Tick();
    if (window_) window_->Refresh();
}

void App::UpdateTray(DWORD action) {
    if (!config_.tray) return;
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = host_;
    data.uID = kTrayId;
    data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    data.uCallbackMessage = WM_APP_TRAY;
    bool paused = service_ && service_->Paused();
    data.hIcon = paused ? iconPaused_ : iconActive_;
    std::wstring tip = kAppName;
    if (paused) tip += T().pausedSuffix;
    lstrcpynW(data.szTip, tip.c_str(), ARRAYSIZE(data.szTip));
    Shell_NotifyIconW(action, &data);
}

void App::ShowHint() {
    if (!config_.tray) return;
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = host_;
    data.uID = kTrayId;
    data.uFlags = NIF_INFO;
    lstrcpynW(data.szInfoTitle, kAppName, ARRAYSIZE(data.szInfoTitle));
    lstrcpynW(data.szInfo, T().trayHint, ARRAYSIZE(data.szInfo));
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void App::TrayMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuOpen, T().open);
    AppendMenuW(menu, MF_STRING, kMenuPause, service_->Paused() ? T().resume : T().pause);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, T().exit);
    SetMenuDefaultItem(menu, kMenuOpen, FALSE);

    POINT point;
    GetCursorPos(&point);
    SetForegroundWindow(host_);   // sonst bleibt das Menü beim Klick daneben offen
    int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, host_, nullptr);
    DestroyMenu(menu);

    if (command == kMenuOpen) ShowWindow();
    else if (command == kMenuPause) TogglePause();
    else if (command == kMenuExit) {
        Flush();
        window_.reset();
        PostQuitMessage(0);
    }
}

LRESULT CALLBACK App::HostProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (app && app->host_ == window) return app->Handle(message, wParam, lParam);
    return DefWindowProcW(window, message, wParam, lParam);
}

LRESULT App::Handle(UINT message, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreated_ && message == taskbarCreated_) {
        UpdateTray(NIM_ADD);
        return 0;
    }

    switch (message) {
    case WM_APP_DEVICES:
        if (service_) service_->MarkDevicesDirty();
        [[fallthrough]];
    case WM_APP_VOLUME:
        if (!soonPending_) {
            soonPending_ = true;
            SetTimer(host_, kTimerSoon, kSoonMs, nullptr);
        }
        return 0;
    case WM_TIMER:
        if (wParam == kTimerPeak) {
            PeakTick();
            return 0;
        }
        if (wParam == kTimerSoon) {
            KillTimer(host_, kTimerSoon);
            soonPending_ = false;
        } else if (wParam == kTimerSave) {
            KillTimer(host_, kTimerSave);
            Configure();
            Save();
        }
        Tick();
        return 0;
    case WM_APP_SHOW:
        ShowWindow();
        return 0;
    case WM_APP_TRAY:
        if (LOWORD(lParam) == WM_LBUTTONUP) ShowWindow();
        else if (LOWORD(lParam) == WM_RBUTTONUP) TrayMenu();
        return 0;
    case WM_ENDSESSION:
        if (wParam) {
            Flush();
            service_->Release();   // Windows merkt sich sonst den gesenkten Wert
        }
        return 0;
    case WM_CLOSE:   // z. B. taskkill ohne /F
        Flush();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(host_, message, wParam, lParam);
}

}  // namespace hushlid

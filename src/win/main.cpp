// Einstieg: Einzelinstanz, Registry, echte Audiogeräte, Nachrichtenschleife.
#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <shlobj.h>

#include "app.h"
#include "audio.h"
#include "window.h"

using namespace hushlid;

namespace {

class RegistryRunStore final : public IRunStore {
public:
    bool Get(const std::wstring& name, std::wstring& value) override {
        wchar_t buffer[2048];
        DWORD size = sizeof(buffer);
        if (RegGetValueW(HKEY_CURRENT_USER, kKey, name.c_str(), RRF_RT_REG_SZ, nullptr, buffer, &size) != ERROR_SUCCESS)
            return false;
        value = buffer;
        return true;
    }
    // Sperrt eine Richtlinie den Schlüssel, passiert nichts; die Checkbox zeigt dann den echten Zustand.
    void Set(const std::wstring& name, const std::wstring& value) override {
        RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name.c_str(), REG_SZ, value.c_str(),
                        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    }
    void Remove(const std::wstring& name) override { RegDeleteKeyValueW(HKEY_CURRENT_USER, kKey, name.c_str()); }

private:
    static constexpr const wchar_t* kKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
};

// HUSHLID_DATA lenkt die Einstellungen für Prüfläufe in einen anderen Ordner.
std::wstring DataDirectory() {
    wchar_t buffer[MAX_PATH];
    DWORD length = GetEnvironmentVariableW(L"HUSHLID_DATA", buffer, MAX_PATH);
    if (length > 0 && length < MAX_PATH) return buffer;
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buffer))) return L".";
    return std::wstring(buffer) + L"\\" + kAppName;
}

bool HasArgument(const wchar_t* wanted) {
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    bool found = false;
    for (int i = 1; arguments && i < count; i++)
        if (lstrcmpiW(arguments[i], wanted) == 0) found = true;
    LocalFree(arguments);
    return found;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    bool minimized = HasArgument(L"--minimized");

    CreateMutexW(nullptr, FALSE, L"Local\\Hushlid.Single");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND running = FindWindowW(kHostClass, kAppName);
        if (running && !minimized) {
            AllowSetForegroundWindow(ASFW_ANY);
            PostMessageW(running, WM_APP_SHOW, 0, 0);
        }
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplus = 0;
    Gdiplus::GdiplusStartup(&gdiplus, &gdiplusInput, nullptr);

    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);

    int result = 0;
    {
        RegistryRunStore runStore;
        AppConfig config;
        config.instance = instance;
        config.settingsPath = DataDirectory() + L"\\settings.ini";
        config.runStore = &runStore;
        config.exePath = exe;
        wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"";   // z. B. "de-DE"
        if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), locale, ARRAYSIZE(locale), 0) > 2)
            config.systemLanguage = {static_cast<char>(locale[0]), static_cast<char>(locale[1])};
        config.createAudio = [](HWND host) { return CreateWindowsAudio(host, WM_APP_VOLUME, WM_APP_DEVICES); };

        App app(std::move(config));
        if (app.Start()) {
            if (!minimized && !app.StartMinimized()) app.ShowWindow();
            MSG message;
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                if (app.Window() && app.Window()->HandleDialogMessage(message)) continue;
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        } else {
            result = 1;
        }
    }

    Gdiplus::GdiplusShutdown(gdiplus);
    CoUninitialize();
    return result;
}

// Fenster-Test mit Attrappen: das Fenster liegt außerhalb des Bildschirms und nimmt keinen Fokus.
// Aufruf: uitest.exe [bild.png [en]]
//         uitest.exe blatt.png all     (ein Übersichtsblatt mit allen Sprachen)
#include <windows.h>
#include <commctrl.h>
#include <gdiplus.h>

#include <functional>
#include <string>

#include "../src/win/app.h"
#include "../src/win/window.h"
#include "fakes.h"

using namespace hushlid;

namespace {

void Pump(DWORD milliseconds) {
    ULONGLONG end = GetTickCount64() + milliseconds;
    do {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(5);
    } while (GetTickCount64() < end);
}

bool SavePng(HWND window, const wchar_t* path) {
    RECT rect;
    GetWindowRect(window, &rect);
    int width = rect.right - rect.left, height = rect.bottom - rect.top;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    SelectObject(dc, bitmap);
    PrintWindow(window, dc, 2 /* PW_RENDERFULLCONTENT */);

    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    bool ok;
    {
        Gdiplus::Bitmap image(bitmap, nullptr);
        ok = image.Save(path, &png, nullptr) == Gdiplus::Ok;
    }
    DeleteDC(dc);
    DeleteObject(bitmap);
    ReleaseDC(nullptr, screen);
    return ok;
}

std::wstring TextOf(HWND control) {
    wchar_t text[64];
    GetWindowTextW(control, text, ARRAYSIZE(text));
    return text;
}

// Passt die Beschriftung samt Häkchen in das Steuerelement?
bool Fits(HWND control) {
    wchar_t type[32], text[128];
    GetClassNameW(control, type, ARRAYSIZE(type));
    GetWindowTextW(control, text, ARRAYSIZE(text));
    RECT rect;
    GetClientRect(control, &rect);
    HDC dc = GetDC(control);
    SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0)));
    SIZE size{};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &size);
    ReleaseDC(control, dc);
    int box = lstrcmpiW(type, L"Button") == 0 ? MulDiv(26, static_cast<int>(GetDpiForWindow(control)), 96) : 0;
    return size.cx + box <= rect.right;
}

// Alle Sprachen nebeneinander in ein Bild (4 Spalten).
bool SaveSheet(HWND window, const wchar_t* path, const std::function<void(int)>& select) {
    RECT rect;
    GetWindowRect(window, &rect);
    int width = rect.right - rect.left, height = rect.bottom - rect.top, columns = 4;
    Gdiplus::Bitmap sheet(width * columns, height * ((kLanguageCount + columns - 1) / columns));
    Gdiplus::Graphics g(&sheet);
    HDC screen = GetDC(nullptr);
    for (int i = 0; i < kLanguageCount; i++) {
        select(i);
        SetFocus(nullptr);
        Pump(150);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
        HGDIOBJ old = SelectObject(dc, bitmap);
        PrintWindow(window, dc, 2);
        SelectObject(dc, old);
        {
            Gdiplus::Bitmap image(bitmap, nullptr);
            g.DrawImage(&image, (i % columns) * width, (i / columns) * height, width, height);
        }
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    ReleaseDC(nullptr, screen);
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    return sheet.Save(path, &png, nullptr) == Gdiplus::Ok;
}

std::string ReadAll(const std::wstring& path) {
    std::string text(4096, '\0');
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    DWORD read = 0;
    ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr);
    CloseHandle(file);
    text.resize(read);
    return text;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR gdiplus = 0;
    Gdiplus::GdiplusStartup(&gdiplus, &input, nullptr);

    // Eigener Temp-Ordner je Lauf; der Test löscht nichts und fasst die echte Datei nicht an.
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    std::wstring directory = std::wstring(temp) + L"HushlidTests";
    CreateDirectoryW(directory.c_str(), nullptr);
    directory += L"\\" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());

    // Sprache festlegen, damit der Lauf nicht von der Windows-Sprache abhängt.
    bool english = argc > 2 && std::wstring(argv[2]) == L"en";
    CreateDirectoryW(directory.c_str(), nullptr);
    HANDLE preset = CreateFileW((directory + L"\\settings.ini").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    DWORD written = 0;
    WriteFile(preset, english ? "language=en\n" : "language=de\n", 12, &written, nullptr);
    CloseHandle(preset);

    FakeRunStore runStore;
    FakeSystem* system = nullptr;
    AppConfig config;
    config.instance = GetModuleHandleW(nullptr);
    config.settingsPath = directory + L"\\settings.ini";
    config.runStore = &runStore;
    config.exePath = L"C:\\Test\\Hushlid.exe";
    config.tray = false;
    config.offscreen = true;
    FakeState *box = nullptr, *mic = nullptr;
    config.createAudio = [&](HWND) {
        auto fake = std::make_unique<FakeSystem>();
        box = &fake->Plug(Flow::Output, L"a", english ? L"Speakers (example device)" : L"Lautsprecher (Beispielgerät)", 72);
        mic = &fake->Plug(Flow::Input, L"m", english ? L"Microphone (USB headset)" : L"Mikrofon (USB-Headset)", 35);
        system = fake.get();
        return fake;
    };

    {
        App app(std::move(config));
        CHECK(app.Start());

        app.ShowWindow();
        CHECK(app.Window() != nullptr);
        HWND handle = app.Window()->Handle();
        Pump(100);

        auto control = [&](int id) { return app.Window()->Control(id); };

        // Standardgerät ist vorgewählt, nichts wird geregelt.
        CHECK(app.Channel(Flow::Output).deviceId == L"a");
        CHECK(box->writes == 0 && mic->writes == 0);

        // Regler auf 40, dann Limiter einschalten.
        HWND slider = control(kIdOutput + kIdSlider);
        SendMessageW(slider, TBM_SETPOS, TRUE, 40);
        SendMessageW(handle, WM_HSCROLL, TB_THUMBTRACK, reinterpret_cast<LPARAM>(slider));
        CHECK(TextOf(control(kIdOutput + kIdLimit)) == L"40");
        SendMessageW(control(kIdOutput + kIdEnabled), BM_CLICK, 0, 0);
        Pump(50);
        CHECK(box->volume == 40);

        // Anheben von außen wird beim nächsten Zeitgeber zurückgeholt.
        box->volume = 95;
        Pump(700);
        CHECK(box->volume == 40);

        // Zahlenfeld: zu große Werte werden auf 100 begrenzt.
        SetWindowTextW(control(kIdInput + kIdLimit), L"250");
        SendMessageW(handle, WM_COMMAND, MAKEWPARAM(kIdInput + kIdLimit, EN_KILLFOCUS),
                     reinterpret_cast<LPARAM>(control(kIdInput + kIdLimit)));
        CHECK(app.Channel(Flow::Input).limit == 100);
        CHECK(SendMessageW(control(kIdInput + kIdSlider), TBM_GETPOS, 0, 0) == 100);

        SendMessageW(control(kIdStartWithWindows), BM_CLICK, 0, 0);
        CHECK(runStore.values.count(L"Hushlid") == 1);

        // Gespeichert wird verzögert.
        Pump(600);
        Settings saved = Parse(ReadAll(directory + L"\\settings.ini"));
        CHECK(saved.output.enabled && saved.output.limit == 40 && saved.input.limit == 100 && saved.startWithWindows);

        app.TogglePause();
        box->volume = 90;
        Pump(600);
        CHECK(box->volume == 90);
        app.TogglePause();
        CHECK(box->volume == 40);

        // Spitzen dämpfen: Schwelle stellen, einschalten, lautes Signal senkt, leises gibt frei.
        HWND peakSlider = control(kIdOutput + kIdPeakSlider);
        SendMessageW(peakSlider, TBM_SETPOS, TRUE, 70);
        SendMessageW(handle, WM_HSCROLL, TB_THUMBTRACK, reinterpret_cast<LPARAM>(peakSlider));
        CHECK(TextOf(control(kIdOutput + kIdPeakLimit)) == L"70");
        SendMessageW(control(kIdOutput + kIdPeak), BM_CLICK, 0, 0);
        box->peak = 1.0f;
        Pump(200);
        CHECK(box->volume < 20);   // 12 dB unter 40 %
        box->peak = 0.05f;
        Pump(2500);
        CHECK(box->volume == 40);
        Pump(500);
        saved = Parse(ReadAll(directory + L"\\settings.ini"));
        CHECK(saved.output.peakEnabled && saved.output.peakLimit == 70);
        SendMessageW(control(kIdOutput + kIdPeak), BM_CLICK, 0, 0);
        CHECK(!app.Channel(Flow::Output).peakEnabled);

        if (argc > 1 && !(argc > 2 && std::wstring(argv[2]) == L"all")) {
            SendMessageW(control(kIdOutput + kIdPeak), BM_CLICK, 0, 0);
            box->peak = 0.9f;
            app.Channel(Flow::Input).limit = 60;
            app.Changed(true);
            box->volume = 40;
            Pump(300);   // Anzeige "Dämpft Spitze" mit Pegelbalken
            SetFocus(nullptr);   // kein Fokusrahmen vom letzten Testklick im Bild
            Pump(50);
            CHECK(SavePng(app.Window()->Handle(), argv[1]));
        }

        // Sprache im Fenster umstellen: Texte und gespeicherte Wahl wechseln.
        auto select = [&](int index) {
            SendMessageW(control(kIdLanguage), CB_SETCURSEL, index, 0);
            SendMessageW(app.Window()->Handle(), WM_COMMAND, MAKEWPARAM(kIdLanguage, CBN_SELCHANGE),
                         reinterpret_cast<LPARAM>(control(kIdLanguage)));
        };
        select(1);
        CHECK(TextOf(control(kIdStartWithWindows)) == L"Start with Windows");
        select(0);
        CHECK(TextOf(control(kIdStartWithWindows)) == L"Mit Windows starten");
        // In jeder Sprache passen die Beschriftungen.
        for (int i = 0; i < kLanguageCount; i++) {
            select(i);
            for (int id : {int{kIdStartMinimized}, int{kIdStartWithWindows}, kIdOutput + kIdEnabled, kIdInput + kIdEnabled,
                           kIdOutput + kIdPeak})
                CHECK(Fits(control(id)));
            for (HWND child = GetWindow(app.Window()->Handle(), GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
                wchar_t type[32];
                GetClassNameW(child, type, ARRAYSIZE(type));
                if (lstrcmpiW(type, L"Static") == 0) CHECK(Fits(child));
            }
        }
        if (argc > 2 && std::wstring(argv[2]) == L"all") CHECK(SaveSheet(app.Window()->Handle(), argv[1], select));
        select(1);
        Pump(600);
        CHECK(Parse(ReadAll(directory + L"\\settings.ini")).language == "en");

        // Schließen legt ins Tray und gibt das Fenster frei; erneutes Öffnen geht.
        SendMessageW(app.Window()->Handle(), WM_CLOSE, 0, 0);
        Pump(100);
        CHECK(app.Window() == nullptr);
        app.ShowWindow();
        CHECK(app.Window() != nullptr);
    }

    Gdiplus::GdiplusShutdown(gdiplus);
    CoUninitialize();
    return Summary("Fenster");
}

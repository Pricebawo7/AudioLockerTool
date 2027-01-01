// Hauptfenster: echte Windows-Steuerelemente (Tastatur, Screenreader), selbst dunkel gezeichnet.
#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "app.h"

namespace hushlid {

inline constexpr const wchar_t* kWindowClass = L"Hushlid.Window";

// Nummern der Steuerelemente: je Karte Basis + Art
enum ControlId {
    kIdOutput = 100,
    kIdInput = 200,
    kIdEnabled = 1,
    kIdDevice = 2,
    kIdSlider = 3,
    kIdLimit = 4,
    kIdPeak = 5,          // die drei nur in der Ausgabe-Karte
    kIdPeakSlider = 6,
    kIdPeakLimit = 7,
    kIdStartMinimized = 300,
    kIdStartWithWindows = 301,
    kIdLanguage = 302,
};

class MainWindow {
public:
    explicit MainWindow(App& app) : app_(app) {}
    ~MainWindow();

    bool Create();
    void Show();
    void Refresh();   // Anzeige an Einstellungen und Zustand angleichen
    void ApplyTexts();   // nach einem Sprachwechsel
    void SetLevel(float level);   // Balken "Ab Pegel"
    bool HandleDialogMessage(MSG& message);
    HWND Handle() const { return window_; }
    HWND Control(int id) const { return GetDlgItem(window_, id); }

private:
    struct Card {
        HWND title = nullptr, enabled = nullptr, device = nullptr, maximum = nullptr, slider = nullptr, limit = nullptr;
        std::vector<DeviceInfo> shown;
        float volume = -1;
        bool limiting = false;
        int marker = -1;
        std::wstring volumeText, statusText;
    };
    // Zusatz der Ausgabe-Karte
    struct Peaks {
        HWND enabled = nullptr, label = nullptr, slider = nullptr, limit = nullptr;
        float level = 0;
        int marker = -1;
        ULONGLONG drawn = 0;
    };

    static LRESULT CALLBACK Proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT OnMessage(UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT OnCustomDraw(NMHDR* header);
    void OnCommand(int id, int code);
    void OnSlider(HWND slider);
    void ApplyLimitText(HWND edit, int& value);
    void ApplyTypedNumbers(HWND focus);
    void SyncSlider(HWND slider, HWND edit, int value);
    RECT LevelRect() const;
    void CreateControls();
    void Layout();
    int TextWidth(const wchar_t* text, HFONT font) const;   // in Pixeln bei 96 dpi
    void CreateFonts();
    void Paint(HDC target);
    void PaintCard(HDC dc, int flow);
    void DrawCheckBox(HDC dc, HWND box, const RECT& rect, COLORREF back, bool focus);
    int S(int value) const { return MulDiv(value, dpi_, 96); }
    RECT R(int x, int y, int w, int h) const { return {S(x), S(y), S(x) + S(w), S(y) + S(h)}; }
    RECT CardInfoRect(int flow) const;

    App& app_;
    HWND window_ = nullptr;
    HWND startMinimized_ = nullptr, startWithWindows_ = nullptr, language_ = nullptr;
    Card cards_[2];
    Peaks peaks_;
    int dpi_ = 96;
    HFONT fontText_ = nullptr, fontBold_ = nullptr, fontTitle_ = nullptr;
    HBRUSH brushPage_ = nullptr, brushCard_ = nullptr, brushField_ = nullptr;
    HICON icon_ = nullptr;
};

}  // namespace hushlid

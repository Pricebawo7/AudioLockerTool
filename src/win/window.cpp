#include "window.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "../res/resource.h"

namespace hushlid {
namespace {

constexpr COLORREF kPage = RGB(0x17, 0x19, 0x1D);
constexpr COLORREF kCard = RGB(0x22, 0x25, 0x2B);
constexpr COLORREF kField = RGB(0x2C, 0x30, 0x38);
constexpr COLORREF kText = RGB(0xF2, 0xF4, 0xF8);
constexpr COLORREF kMuted = RGB(0x9A, 0xA3, 0xB2);
constexpr COLORREF kTrack = RGB(0x3A, 0x3F, 0x4A);
constexpr COLORREF kAccent = RGB(0x2E, 0xC4, 0xB6);
constexpr COLORREF kLimit = RGB(0xFF, 0x9F, 0x43);

// Maße bei 96 dpi
constexpr int kWidth = 444, kHeight = 656;
constexpr int kCardX = 20, kCardWidth = 404, kCardHeight = 192, kCardTop = 76, kCardGap = 12, kPadding = 16;
constexpr int kPeakHeight = 98;   // Zusatz "Spitzen dämpfen" in der Ausgabe-Karte

int CardHeight(int flow) { return flow == 0 ? kCardHeight + kPeakHeight : kCardHeight; }
int CardY(int flow) { return kCardTop + flow * (CardHeight(0) + kCardGap); }

Gdiplus::Color Color(COLORREF c) { return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c)); }

void RoundRect(Gdiplus::Graphics& g, COLORREF color, float x, float y, float w, float h, float radius) {
    if (w <= 0 || h <= 0) return;
    float d = std::min({radius * 2, w, h});
    Gdiplus::SolidBrush brush(Color(color));
    if (d <= 0) {
        g.FillRectangle(&brush, x, y, w, h);
        return;
    }
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    g.FillPath(&brush, &path);
}

void Fill(HDC dc, const RECT& rect, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void Text(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color, UINT flags) {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text.c_str(), -1, &rect, flags | DT_SINGLELINE | DT_NOPREFIX);
}

// Klick in die Schiene springt direkt dorthin (statt seitenweise).
LRESULT CALLBACK SliderProc(HWND slider, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR) {
    if (message == WM_LBUTTONDOWN) {
        RECT channel, thumb;
        SendMessageW(slider, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&channel));
        SendMessageW(slider, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
        int x = GET_X_LPARAM(lParam);
        int half = (thumb.right - thumb.left) / 2;
        int width = channel.right - channel.left - 2 * half;
        if ((x < thumb.left || x > thumb.right) && width > 0) {
            int position = std::clamp(MulDiv(x - channel.left - half, 100, width), 0, 100);
            SendMessageW(slider, TBM_SETPOS, TRUE, position);
            SendMessageW(GetParent(slider), WM_HSCROLL, TB_THUMBTRACK, reinterpret_cast<LPARAM>(slider));
        }
    }
    return DefSubclassProc(slider, message, wParam, lParam);
}

}  // namespace

MainWindow::~MainWindow() {
    if (window_) {
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        DestroyWindow(window_);
    }
    for (HGDIOBJ object : {static_cast<HGDIOBJ>(fontText_), static_cast<HGDIOBJ>(fontBold_), static_cast<HGDIOBJ>(fontTitle_),
                           static_cast<HGDIOBJ>(brushPage_), static_cast<HGDIOBJ>(brushCard_), static_cast<HGDIOBJ>(brushField_)})
        if (object) DeleteObject(object);
    if (icon_) DestroyIcon(icon_);
}

bool MainWindow::Create() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = Proc;
        wc.hInstance = app_.Instance();
        wc.lpszClassName = kWindowClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(app_.Instance(), MAKEINTRESOURCEW(IDI_APP));
        RegisterClassExW(&wc);
        registered = true;
    }

    brushPage_ = CreateSolidBrush(kPage);
    brushCard_ = CreateSolidBrush(kCard);
    brushField_ = CreateSolidBrush(kField);

    if (!CreateWindowExW(WS_EX_CONTROLPARENT, kWindowClass, kAppName,
                         WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, 0, 0, 0, 0,
                         nullptr, nullptr, app_.Instance(), this))
        return false;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(window_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

    CreateControls();
    ApplyTexts();

    // Mittig auf den Bildschirm mit der Maus; auf kleinen Bildschirmen etwas kleiner.
    POINT cursor;
    GetCursorPos(&cursor);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor);
    SetWindowPos(window_, nullptr, monitor.rcWork.left, monitor.rcWork.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    dpi_ = static_cast<int>(GetDpiForWindow(window_));
    int available = monitor.rcWork.bottom - monitor.rcWork.top;
    dpi_ = std::min(dpi_, std::max(72, MulDiv(available, 96, kHeight + 40)));

    Layout();
    RECT frame;
    GetWindowRect(window_, &frame);
    SetWindowPos(window_, nullptr,
                 monitor.rcWork.left + (monitor.rcWork.right - monitor.rcWork.left - (frame.right - frame.left)) / 2,
                 monitor.rcWork.top + std::max(0L, (available - (frame.bottom - frame.top)) / 2), 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    Refresh();
    return true;
}

void MainWindow::Show() {
    if (app_.Offscreen()) {
        SetWindowLongPtrW(window_, GWL_EXSTYLE, GetWindowLongPtrW(window_, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
        SetWindowPos(window_, nullptr, -20000, -20000, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        ::ShowWindow(window_, SW_SHOWNOACTIVATE);
        return;
    }
    ::ShowWindow(window_, IsIconic(window_) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(window_);
    if (!IsChild(window_, GetFocus())) SetFocus(cards_[0].enabled);
}

void MainWindow::CreateControls() {
    HINSTANCE instance = app_.Instance();
    auto make = [&](const wchar_t* type, const wchar_t* text, DWORD style, int id) {
        return CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, window_,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    };

    for (int flow = 0; flow < 2; flow++) {
        Card& card = cards_[flow];
        int base = flow == 0 ? kIdOutput : kIdInput;
        // Die Texte vor den Feldern dienen Screenreadern als deren Beschriftung.
        card.title = make(L"STATIC", L"", SS_NOPREFIX, 0);
        card.enabled = make(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, base + kIdEnabled);
        card.device = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP,
                           base + kIdDevice);
        card.maximum = make(L"STATIC", L"", SS_NOPREFIX, 0);
        card.slider = make(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | TBS_DOWNISLEFT | TBS_FIXEDLENGTH | WS_TABSTOP,
                           base + kIdSlider);
        card.limit = make(L"EDIT", L"", ES_RIGHT | ES_NUMBER | WS_TABSTOP, base + kIdLimit);

        SetWindowTheme(card.device, L"DarkMode_CFD", L"Combobox");
        SendMessageW(card.slider, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
        SendMessageW(card.slider, TBM_SETPAGESIZE, 0, 5);
        SetWindowSubclass(card.slider, SliderProc, 1, 0);
        SendMessageW(card.limit, EM_SETLIMITTEXT, 3, 0);

        if (flow != 0) continue;
        peaks_.enabled = make(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, base + kIdPeak);
        peaks_.label = make(L"STATIC", L"", SS_NOPREFIX, 0);
        peaks_.slider = make(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | TBS_DOWNISLEFT | TBS_FIXEDLENGTH | WS_TABSTOP,
                             base + kIdPeakSlider);
        peaks_.limit = make(L"EDIT", L"", ES_RIGHT | ES_NUMBER | WS_TABSTOP, base + kIdPeakLimit);
        SendMessageW(peaks_.slider, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
        SendMessageW(peaks_.slider, TBM_SETPAGESIZE, 0, 5);
        SetWindowSubclass(peaks_.slider, SliderProc, 1, 0);
        SendMessageW(peaks_.limit, EM_SETLIMITTEXT, 3, 0);
    }

    startMinimized_ = make(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, kIdStartMinimized);
    startWithWindows_ = make(L"BUTTON", L"", BS_AUTOCHECKBOX | WS_TABSTOP, kIdStartWithWindows);

    language_ = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP, kIdLanguage);
    SetWindowTheme(language_, L"DarkMode_CFD", L"Combobox");
    for (int i = 0; i < kLanguageCount; i++)
        SendMessageW(language_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LanguageName(static_cast<Language>(i))));
}

void MainWindow::ApplyTexts() {
    const Strings& t = app_.T();
    for (int flow = 0; flow < 2; flow++) {
        Card& card = cards_[flow];
        SetWindowTextW(card.title, flow == 0 ? t.output : t.input);
        SetWindowTextW(card.enabled, t.limiterOn);
        SetWindowTextW(card.maximum, t.maximum);
        SetWindowTextW(card.slider, t.maximum);
    }
    SetWindowTextW(peaks_.enabled, t.peakOn);
    SetWindowTextW(peaks_.label, t.peakFrom);
    SetWindowTextW(peaks_.slider, t.peakFrom);
    SetWindowTextW(startMinimized_, t.startMinimized);
    SetWindowTextW(startWithWindows_, t.startWithWindows);
    SendMessageW(language_, CB_SETCURSEL, static_cast<WPARAM>(app_.CurrentLanguage()), 0);
    Layout();   // Schrift und Breiten hängen von der Sprache ab
    Refresh();
    for (HWND child = GetWindow(window_, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        InvalidateRect(child, nullptr, TRUE);
}

void MainWindow::CreateFonts() {
    Language language = app_.CurrentLanguage();
    const wchar_t* face = language == Language::Japanese ? L"Yu Gothic UI"
                          : language == Language::Chinese ? L"Microsoft YaHei UI"
                          : language == Language::Korean ? L"Malgun Gothic"
                                                         : L"Segoe UI";
    auto font = [&](int height, int weight) {
        return CreateFontW(-S(height), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    };
    for (HFONT old : {fontText_, fontBold_, fontTitle_})
        if (old) DeleteObject(old);
    fontText_ = font(14, FW_NORMAL);
    fontBold_ = font(16, FW_SEMIBOLD);
    fontTitle_ = font(22, FW_BOLD);
}

void MainWindow::Layout() {
    CreateFonts();
    auto place = [&](HWND control, int x, int y, int w, int h, HFONT font) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        MoveWindow(control, S(x), S(y), S(w), S(h), TRUE);
    };

    for (int flow = 0; flow < 2; flow++) {
        Card& card = cards_[flow];
        int x = kCardX + kPadding, y = CardY(flow) + kPadding, width = kCardWidth - 2 * kPadding;
        const Strings& t = app_.T();
        int box = std::max(100, TextWidth(t.limiterOn, fontText_) + 34);   // 26 für das Häkchen
        place(card.title, x, y, width - box - 6, 24, fontBold_);
        place(card.enabled, x + width - box, y, box, 24, fontText_);
        SendMessageW(card.device, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(22));
        SendMessageW(card.device, CB_SETITEMHEIGHT, 0, S(26));
        place(card.device, x, y + 34, width, 260, fontText_);
        int label = std::max(66, TextWidth(t.maximum, fontText_) + 4);
        if (flow == 0) label = std::max(label, TextWidth(t.peakFrom, fontText_) + 4);
        place(card.maximum, x, y + 79, label, 20, fontText_);
        place(card.slider, x + label + 4, y + 74, width - label - 4 - 76, 30, fontText_);
        SendMessageW(card.slider, TBM_SETTHUMBLENGTH, S(22), 0);
        place(card.limit, x + width - 68, y + 79, 46, 20, fontText_);
        if (flow != 0) continue;
        place(peaks_.enabled, x, y + 180, width, 24, fontText_);
        place(peaks_.label, x, y + 215, label, 20, fontText_);
        place(peaks_.slider, x + label + 4, y + 210, width - label - 4 - 76, 30, fontText_);
        SendMessageW(peaks_.slider, TBM_SETTHUMBLENGTH, S(22), 0);
        place(peaks_.limit, x + width - 68, y + 215, 46, 20, fontText_);
    }

    SendMessageW(language_, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(20));
    SendMessageW(language_, CB_SETITEMHEIGHT, 0, S(24));
    place(language_, kCardX + kCardWidth - 110, 25, 110, 340, fontText_);

    int y = CardY(1) + kCardHeight + 14;
    place(startMinimized_, kCardX, y, kCardWidth, 24, fontText_);
    place(startWithWindows_, kCardX, y + 28, kCardWidth, 24, fontText_);

    if (icon_) DestroyIcon(icon_);
    icon_ = static_cast<HICON>(LoadImageW(app_.Instance(), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, S(36), S(36), 0));

    RECT size = {0, 0, S(kWidth), S(kHeight)};
    AdjustWindowRectExForDpi(&size, static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_STYLE)), FALSE,
                             static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_EXSTYLE)), GetDpiForWindow(window_));
    SetWindowPos(window_, nullptr, 0, 0, size.right - size.left, size.bottom - size.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(window_, nullptr, TRUE);
}

int MainWindow::TextWidth(const wchar_t* text, HFONT font) const {
    HDC dc = GetDC(window_);
    HGDIOBJ old = SelectObject(dc, font);
    SIZE size{};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &size);
    SelectObject(dc, old);
    ReleaseDC(window_, dc);
    return MulDiv(size.cx, 96, dpi_) + 1;
}

RECT MainWindow::CardInfoRect(int flow) const {
    return R(kCardX + kPadding, CardY(flow) + 124, kCardWidth - 2 * kPadding, 60);
}

RECT MainWindow::LevelRect() const { return R(kCardX + kPadding, CardY(0) + 258, kCardWidth - 2 * kPadding, 24); }

// Höchstens 25 Mal je Sekunde neu zeichnen; der Pegel fällt weich ab, damit man ihn lesen kann.
void MainWindow::SetLevel(float level) {
    ULONGLONG now = GetTickCount64();
    if (now - peaks_.drawn < 40) return;
    float shown = std::max(level, peaks_.level - 4);
    if (std::fabs(shown - peaks_.level) < 0.5f) return;
    peaks_.level = shown;
    peaks_.drawn = now;
    RECT rect = LevelRect();
    InvalidateRect(window_, &rect, FALSE);
}

void MainWindow::SyncSlider(HWND slider, HWND edit, int value) {
    if (static_cast<int>(SendMessageW(slider, TBM_GETPOS, 0, 0)) != value)
        SendMessageW(slider, TBM_SETPOS, TRUE, value);
    // Während im Feld getippt wird, nicht dazwischenschreiben.
    if (GetFocus() == edit) return;
    BOOL ok = FALSE;
    UINT shown = GetDlgItemInt(window_, GetDlgCtrlID(edit), &ok, FALSE);
    if (!ok || shown != static_cast<UINT>(value)) SetWindowTextW(edit, std::to_wstring(value).c_str());
}

void MainWindow::Refresh() {
    bool paused = app_.Paused();
    for (int flow = 0; flow < 2; flow++) {
        Card& card = cards_[flow];
        const ChannelSettings& settings = app_.Channel(static_cast<Flow>(flow));
        const FlowState& state = app_.State(static_cast<Flow>(flow));

        Button_SetCheck(card.enabled, settings.enabled ? BST_CHECKED : BST_UNCHECKED);

        DeviceList list = BuildDeviceList(settings, state, app_.T());
        if (list.items != card.shown) {
            card.shown = list.items;
            SendMessageW(card.device, CB_RESETCONTENT, 0, 0);
            for (const auto& device : list.items)
                SendMessageW(card.device, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(device.name.c_str()));
        }
        if (static_cast<int>(SendMessageW(card.device, CB_GETCURSEL, 0, 0)) != list.selected)
            SendMessageW(card.device, CB_SETCURSEL, list.selected, 0);

        SyncSlider(card.slider, card.limit, settings.limit);

        // Nur neu zeichnen, wenn sich etwas Sichtbares geändert hat.
        const ChannelStatus& status = state.status;
        std::wstring volumeText = status.connected
                                      ? app_.T().current + std::to_wstring(std::lround(status.volume)) + L" %"
                                      : app_.T().current + std::wstring(L"–");
        std::wstring statusText = StatusText(settings, status, paused, app_.T());
        if (card.volume != status.volume || card.limiting != status.limiting || card.marker != settings.limit
            || card.volumeText != volumeText || card.statusText != statusText) {
            card.volume = status.volume;
            card.limiting = status.limiting;
            card.marker = settings.limit;
            card.volumeText = volumeText;
            card.statusText = statusText;
            RECT rect = CardInfoRect(flow);
            InvalidateRect(window_, &rect, FALSE);
        }
    }
    const ChannelSettings& out = app_.Channel(Flow::Output);
    Button_SetCheck(peaks_.enabled, out.peakEnabled ? BST_CHECKED : BST_UNCHECKED);
    SyncSlider(peaks_.slider, peaks_.limit, out.peakLimit);
    bool metering = out.peakEnabled && !paused && app_.State(Flow::Output).status.connected;
    if (peaks_.marker != out.peakLimit || (!metering && peaks_.level > 0)) {
        peaks_.marker = out.peakLimit;
        if (!metering) peaks_.level = 0;
        RECT rect = LevelRect();
        InvalidateRect(window_, &rect, FALSE);
    }
    Button_SetCheck(startMinimized_, app_.StartMinimized() ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(startWithWindows_, app_.StartWithWindows() ? BST_CHECKED : BST_UNCHECKED);
}

bool MainWindow::HandleDialogMessage(MSG& message) {
    return window_ && IsDialogMessageW(window_, &message);
}

void MainWindow::ApplyLimitText(HWND edit, int& value) {
    BOOL ok = FALSE;
    UINT number = GetDlgItemInt(window_, GetDlgCtrlID(edit), &ok, FALSE);
    int result = ok ? static_cast<int>(std::min(number, 100u)) : value;
    SetWindowTextW(edit, std::to_wstring(result).c_str());
    if (result != value) {
        value = result;
        app_.Changed(false);
    }
}

// Eine gerade getippte Zahl übernehmen.
void MainWindow::ApplyTypedNumbers(HWND focus) {
    for (int flow = 0; flow < 2; flow++)
        if (focus == cards_[flow].limit) ApplyLimitText(focus, app_.Channel(static_cast<Flow>(flow)).limit);
    if (focus == peaks_.limit) ApplyLimitText(focus, app_.Channel(Flow::Output).peakLimit);
}

void MainWindow::OnCommand(int id, int code) {
    if (id == kIdStartMinimized && code == BN_CLICKED) {
        app_.SetStartMinimized(Button_GetCheck(startMinimized_) == BST_CHECKED);
        return;
    }
    if (id == kIdStartWithWindows && code == BN_CLICKED) {
        app_.SetStartWithWindows(Button_GetCheck(startWithWindows_) == BST_CHECKED);
        Refresh();   // sperrt eine Richtlinie den Eintrag, zeigt der Haken den echten Zustand
        return;
    }
    if (id == IDOK) {   // Eingabetaste im Zahlenfeld
        ApplyTypedNumbers(GetFocus());
        return;
    }

    if (id == kIdLanguage) {
        if (code == CBN_SELCHANGE)
            app_.SetLanguage(static_cast<Language>(SendMessageW(language_, CB_GETCURSEL, 0, 0)));
        return;
    }

    int flow = id / 100 - 1;
    if (flow < 0 || flow > 1) return;
    Card& card = cards_[flow];
    ChannelSettings& settings = app_.Channel(static_cast<Flow>(flow));

    switch (id % 100) {
    case kIdEnabled:
        if (code == BN_CLICKED) {
            settings.enabled = Button_GetCheck(card.enabled) == BST_CHECKED;
            app_.Changed(true);
        }
        break;
    case kIdDevice:
        if (code == CBN_SELCHANGE) {
            int index = static_cast<int>(SendMessageW(card.device, CB_GETCURSEL, 0, 0));
            if (index >= 0 && index < static_cast<int>(card.shown.size()) && card.shown[index].id != settings.deviceId) {
                settings.deviceId = card.shown[index].id;
                settings.deviceName = card.shown[index].name;
                app_.Changed(true);
            }
        }
        break;
    case kIdLimit:
        if (code == EN_KILLFOCUS) ApplyLimitText(card.limit, settings.limit);
        break;
    case kIdPeak:
        if (code == BN_CLICKED) {
            settings.peakEnabled = Button_GetCheck(peaks_.enabled) == BST_CHECKED;
            app_.Changed(true);
        }
        break;
    case kIdPeakLimit:
        if (code == EN_KILLFOCUS) ApplyLimitText(peaks_.limit, settings.peakLimit);
        break;
    }
}

void MainWindow::OnSlider(HWND slider) {
    if (slider == peaks_.slider) {
        int position = static_cast<int>(SendMessageW(slider, TBM_GETPOS, 0, 0));
        ChannelSettings& out = app_.Channel(Flow::Output);
        if (position == out.peakLimit) return;
        out.peakLimit = position;
        SetWindowTextW(peaks_.limit, std::to_wstring(position).c_str());
        app_.Changed(false);
        return;
    }
    for (int flow = 0; flow < 2; flow++) {
        if (cards_[flow].slider != slider) continue;
        int position = static_cast<int>(SendMessageW(slider, TBM_GETPOS, 0, 0));
        ChannelSettings& settings = app_.Channel(static_cast<Flow>(flow));
        if (position == settings.limit) return;
        settings.limit = position;
        SetWindowTextW(cards_[flow].limit, std::to_wstring(position).c_str());
        app_.Changed(false);
    }
}

void MainWindow::DrawCheckBox(HDC dc, HWND box, const RECT& rect, COLORREF back, bool focus) {
    Fill(dc, rect, back);
    bool checked = Button_GetCheck(box) == BST_CHECKED;
    float size = static_cast<float>(S(18));
    float x = static_cast<float>(rect.left + S(1));
    float y = rect.top + (rect.bottom - rect.top - size) / 2;
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        RoundRect(g, checked ? kAccent : kMuted, x, y, size, size, size / 4);
        if (!checked) {
            float line = size / 12;
            RoundRect(g, back, x + line, y + line, size - 2 * line, size - 2 * line, size / 5);
        } else {
            Gdiplus::Pen pen(Color(kPage), size / 8);
            pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
            Gdiplus::PointF points[] = {{x + size * 0.24f, y + size * 0.52f},
                                        {x + size * 0.43f, y + size * 0.70f},
                                        {x + size * 0.77f, y + size * 0.32f}};
            g.DrawLines(&pen, points, 3);
        }
    }
    wchar_t label[64];
    GetWindowTextW(box, label, ARRAYSIZE(label));
    RECT text = rect;
    text.left += S(26);
    Text(dc, label, text, fontText_, kText, DT_LEFT | DT_VCENTER);
    if (focus) {
        SetTextColor(dc, kText);
        SetBkColor(dc, back);
        DrawFocusRect(dc, &text);
    }
}

LRESULT MainWindow::OnCustomDraw(NMHDR* header) {
    auto* draw = reinterpret_cast<NMCUSTOMDRAW*>(header);
    HWND control = header->hwndFrom;
    bool focus = (draw->uItemState & CDIS_FOCUS) && !(SendMessageW(control, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);

    for (HWND slider : {cards_[0].slider, cards_[1].slider, peaks_.slider}) {
        if (control != slider) continue;
        if (draw->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
        // Alles auf einmal: nach eigenen Einzelteilen würde die Trackbar den Hintergrund darüberfüllen.
        RECT client, channel, thumb;
        GetClientRect(control, &client);
        SendMessageW(control, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&channel));
        SendMessageW(control, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
        Fill(draw->hdc, client, kCard);

        Gdiplus::Graphics g(draw->hdc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float center = (thumb.left + thumb.right) / 2.0f, middle = client.bottom / 2.0f;
        float h = static_cast<float>(S(4)), d = static_cast<float>(S(16));
        float left = static_cast<float>(channel.left), width = static_cast<float>(channel.right - channel.left);
        RoundRect(g, kTrack, left, middle - h / 2, width, h, h / 2);
        RoundRect(g, kAccent, left, middle - h / 2, center - left, h, h / 2);
        if (focus) RoundRect(g, kText, center - d / 2 - S(2), middle - d / 2 - S(2), d + S(4), d + S(4), d);
        RoundRect(g, kAccent, center - d / 2, middle - d / 2, d, d, d);
        return CDRF_SKIPDEFAULT;
    }

    if (draw->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
    int id = static_cast<int>(header->idFrom);
    bool onCard = id < kIdStartMinimized;
    if (id % 100 == kIdEnabled || id % 100 == kIdPeak || !onCard) {
        RECT rect;
        GetClientRect(control, &rect);
        DrawCheckBox(draw->hdc, control, rect, onCard ? kCard : kPage, focus);
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
}

void MainWindow::PaintCard(HDC dc, int flow) {
    const Card& card = cards_[flow];
    int x = kCardX + kPadding, y = CardY(flow), width = kCardWidth - 2 * kPadding;
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        RoundRect(g, kCard, static_cast<float>(S(kCardX)), static_cast<float>(S(y)), static_cast<float>(S(kCardWidth)),
                  static_cast<float>(S(CardHeight(flow))), static_cast<float>(S(12)));
        RoundRect(g, kField, static_cast<float>(S(x + width - 72)), static_cast<float>(S(y + 91)),
                  static_cast<float>(S(54)), static_cast<float>(S(28)), static_cast<float>(S(6)));

        // Pegelbalken mit Marke beim Limit
        float left = static_cast<float>(S(x)), top = static_cast<float>(S(y + 138));
        float w = static_cast<float>(S(width)), h = static_cast<float>(S(10));
        RoundRect(g, kTrack, left, top, w, h, h / 2);
        float level = w * std::clamp(card.volume, 0.0f, 100.0f) / 100.0f;
        if (level >= 1) RoundRect(g, card.limiting ? kLimit : kAccent, left, top, std::max(level, h), h, h / 2);
        float marker = static_cast<float>(S(3));
        float mx = std::clamp(left + w * card.marker / 100.0f - marker / 2, left, left + w - marker);
        RoundRect(g, kText, mx, top - S(3), marker, h + S(6), marker / 2);

        if (flow == 0) {
            // Trennlinie, Zahlenfeld und Signalpegel mit Marke bei der Schwelle
            RoundRect(g, kTrack, left, static_cast<float>(S(y + 186)), w, static_cast<float>(S(1)), 0);
            RoundRect(g, kField, static_cast<float>(S(x + width - 72)), static_cast<float>(S(y + 227)),
                      static_cast<float>(S(54)), static_cast<float>(S(28)), static_cast<float>(S(6)));
            float peakTop = static_cast<float>(S(y + 266));
            RoundRect(g, kTrack, left, peakTop, w, h, h / 2);
            float peak = w * std::clamp(peaks_.level, 0.0f, 100.0f) / 100.0f;
            bool above = peaks_.level > peaks_.marker;
            if (peak >= 1) RoundRect(g, above ? kLimit : kAccent, left, peakTop, std::max(peak, h), h, h / 2);
            float px = std::clamp(left + w * peaks_.marker / 100.0f - marker / 2, left, left + w - marker);
            RoundRect(g, kText, px, peakTop - S(3), marker, h + S(6), marker / 2);
        }
    }
    if (flow == 0) Text(dc, L"%", R(x + width - 14, y + 231, 14, 20), fontText_, kText, DT_RIGHT | DT_VCENTER);
    Text(dc, L"%", R(x + width - 14, y + 95, 14, 20), fontText_, kText, DT_RIGHT | DT_VCENTER);
    RECT row = R(x, y + 156, width, 22);
    Text(dc, card.volumeText, row, fontText_, kMuted, DT_LEFT | DT_VCENTER);
    Text(dc, card.statusText, row, fontText_, card.limiting ? kLimit : kMuted, DT_RIGHT | DT_VCENTER);
}

void MainWindow::Paint(HDC target) {
    RECT client;
    GetClientRect(window_, &client);
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, client.right, client.bottom);
    HGDIOBJ old = SelectObject(dc, bitmap);

    Fill(dc, client, kPage);
    DrawIconEx(dc, S(20), S(20), icon_, S(36), S(36), 0, nullptr, DI_NORMAL);
    Text(dc, kAppName, R(68, 14, 300, 30), fontTitle_, kText, DT_LEFT | DT_VCENTER);
    Text(dc, app_.T().subtitle, R(68, 42, 236, 20), fontText_, kMuted, DT_LEFT | DT_VCENTER);
    PaintCard(dc, 0);
    PaintCard(dc, 1);

    BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

LRESULT CALLBACK MainWindow::Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->OnMessage(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT MainWindow::OnMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window_, &paint);
        Paint(dc);
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_PRINTCLIENT:
        Paint(reinterpret_cast<HDC>(wParam));
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_COMMAND:
        OnCommand(LOWORD(wParam), HIWORD(wParam));
        return 0;
    case WM_HSCROLL:
        OnSlider(reinterpret_cast<HWND>(lParam));
        return 0;
    case WM_NOTIFY: {
        auto* header = reinterpret_cast<NMHDR*>(lParam);
        if (header->code == NM_CUSTOMDRAW) return OnCustomDraw(header);
        break;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        bool page = lParam == reinterpret_cast<LPARAM>(startMinimized_) || lParam == reinterpret_cast<LPARAM>(startWithWindows_);
        SetTextColor(dc, kText);
        SetBkColor(dc, page ? kPage : kCard);
        return reinterpret_cast<LRESULT>(page ? brushPage_ : brushCard_);
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetTextColor(dc, kText);
        SetBkColor(dc, kField);
        return reinterpret_cast<LRESULT>(brushField_);
    }
    case WM_MEASUREITEM:
        reinterpret_cast<MEASUREITEMSTRUCT*>(lParam)->itemHeight = static_cast<UINT>(S(24));
        return TRUE;
    case WM_DRAWITEM: {
        auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        bool selected = (item->itemState & ODS_SELECTED) && !(item->itemState & ODS_COMBOBOXEDIT);
        Fill(item->hDC, item->rcItem, selected ? kTrack : kField);
        if (item->CtlID == kIdLanguage) {
            if (item->itemID < static_cast<UINT>(kLanguageCount)) {
                RECT rect = item->rcItem;
                rect.left += S(6);
                Text(item->hDC, LanguageName(static_cast<Language>(item->itemID)), rect, fontText_, kText, DT_LEFT | DT_VCENTER);
            }
        } else if (item->itemID != static_cast<UINT>(-1)) {
            Card& card = cards_[item->CtlID / 100 == 1 ? 0 : 1];
            if (item->itemID < card.shown.size()) {
                RECT rect = item->rcItem;
                rect.left += S(6);
                Text(item->hDC, card.shown[item->itemID].name, rect, fontText_, kText, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            }
        }
        return TRUE;
    }
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wParam);
        auto* suggested = reinterpret_cast<RECT*>(lParam);
        SetWindowPos(window_, nullptr, suggested->left, suggested->top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        Layout();
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_MINIMIZE || (wParam & 0xFFF0) == SC_CLOSE) {
            // Das Fenster wird dabei zerstört, deshalb erst nach dieser Nachricht.
            PostMessageW(window_, WM_APP, 0, 0);
            return 0;
        }
        break;
    case WM_CLOSE:
        PostMessageW(window_, WM_APP, 0, 0);
        return 0;
    case WM_APP:
        // Eine gerade getippte Zahl nicht verlieren.
        ApplyTypedNumbers(GetFocus());
        app_.HideToTray();   // löscht this
        return 0;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

}  // namespace hushlid

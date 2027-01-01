// Logik-Tests: keine echten Geräte, keine Registry, keine Dateien.
#include "fakes.h"

using namespace hushlid;

namespace {

long long g_now = 10'000;

ChannelSettings Watch(const std::wstring& id, const std::wstring& name, int limit, bool enabled = true) {
    return {enabled, id, name, limit};
}

LimiterService Service(FakeSystem& system) { return LimiterService(system, [] { return g_now; }); }

void Rule() {
    for (float volume : {40.0f, 50.0f, 50.4f}) {
        FakeState state{volume};
        FakeDevice device(L"a", state);
        bool written = true;
        CHECK(Enforce(device, 50, written));
        CHECK(!written && state.writes == 0);
    }
    {
        FakeState state{90};
        FakeDevice device(L"a", state);
        bool written = false;
        Enforce(device, 50, written);
        CHECK(written && state.volume == 50 && state.writes == 1);
    }
    for (float step : {6.0f, 30.0f}) {   // grobe Stufen
        FakeState state{100, step};
        FakeDevice device(L"a", state);
        bool written = false;
        Enforce(device, 50, written);
        CHECK(state.volume <= 50);
        int writes = state.writes;
        Enforce(device, 50, written);
        CHECK(!written && state.writes == writes);
    }
}

void Watching() {
    {   // nur das gewählte Gerät, Treffer wird gemeldet und verfällt
        FakeSystem system;
        FakeState& device = system.Plug(Flow::Output, L"a", L"Box", 80);
        FakeState& other = system.Plug(Flow::Output, L"b", L"Andere", 80);
        auto service = Service(system);
        service.Configure(Flow::Output, Watch(L"a", L"Box", 30));
        service.Tick();
        CHECK(device.volume == 30);
        CHECK(other.volume == 80);
        CHECK(service.Latest().output.status.limiting);
        g_now += 5000;
        service.Tick();
        CHECK(!service.Latest().output.status.limiting);
    }
    {   // Anheben von außen wird zurückgeholt, Leiseres bleibt
        FakeSystem system;
        FakeState& mic = system.Plug(Flow::Input, L"m", L"Mikro", 40);
        auto service = Service(system);
        service.Configure(Flow::Input, Watch(L"m", L"Mikro", 60));
        service.Tick();
        mic.volume = 100;
        service.Tick();
        CHECK(mic.volume == 60);
        mic.volume = 20;
        service.Tick();
        CHECK(mic.volume == 20);
    }
    {   // aus oder pausiert schreibt nicht
        FakeSystem system;
        FakeState& device = system.Plug(Flow::Output, L"a", L"Box", 80);
        auto service = Service(system);
        service.Configure(Flow::Output, Watch(L"a", L"Box", 30, false));
        service.Tick();
        CHECK(service.Latest().output.status.volume == 80);
        service.Configure(Flow::Output, Watch(L"a", L"Box", 30));
        service.SetPaused(true);
        service.Tick();
        CHECK(device.writes == 0);
        service.SetPaused(false);
        service.Tick();
        CHECK(device.volume == 30);
    }
    {   // abgezogen und mit neuer ID wieder angesteckt: über den Namen gefunden
        FakeSystem system;
        system.Plug(Flow::Output, L"a", L"Headset", 10);
        auto service = Service(system);
        service.Configure(Flow::Output, Watch(L"a", L"Headset", 30));
        service.Tick();
        system.Unplug(L"a");
        service.MarkDevicesDirty();
        service.Tick();
        CHECK(!service.Latest().output.status.connected);
        FakeState& replugged = system.Plug(Flow::Output, L"neu", L"Headset", 100);
        service.MarkDevicesDirty();
        service.Tick();
        CHECK(replugged.volume == 30);
        CHECK(service.Latest().output.status.deviceId == L"neu");
    }
    {   // doppelter Name wird nicht geraten
        FakeSystem system;
        FakeState& first = system.Plug(Flow::Output, L"x", L"Headset", 90);
        system.Plug(Flow::Output, L"y", L"Headset", 90);
        auto service = Service(system);
        service.Configure(Flow::Output, Watch(L"weg", L"Headset", 30));
        service.Tick();
        CHECK(!service.Latest().output.status.connected);
        CHECK(first.writes == 0);
    }
    {   // Gerät fällt mitten im Zugriff aus
        FakeSystem system;
        FakeState& device = system.Plug(Flow::Output, L"a", L"Box", 10);
        auto service = Service(system);
        service.Configure(Flow::Output, Watch(L"a", L"Box", 30));
        service.Tick();
        device.broken = true;
        service.Tick();
        CHECK(!service.Latest().output.status.connected);
        CHECK(!device.open);
    }
    {   // unveränderter Zustand meldet nichts
        FakeSystem system;
        system.Plug(Flow::Output, L"a", L"Box", 10);
        auto service = Service(system);
        CHECK(service.Tick());
        CHECK(!service.Tick());
    }
}

void Display() {
    const Strings& de = TextsFor(Language::German);
    FlowState state;
    state.devices = {{L"a", L"Box"}, {L"b", L"Andere"}};
    state.defaultId = L"b";

    ChannelSettings settings;
    CHECK(PreselectDefault(settings, state));
    CHECK(settings.deviceId == L"b" && settings.deviceName == L"Andere" && !settings.enabled);
    CHECK(!PreselectDefault(settings, state));

    CHECK(BuildDeviceList(settings, state, de).selected == 1);
    DeviceList missing = BuildDeviceList(Watch(L"weg", L"Headset", 30), state, de);
    CHECK(missing.items.size() == 3 && missing.selected == 2);
    CHECK(missing.items[2].name == L"Headset (nicht verbunden)");

    CHECK(StatusText(ChannelSettings{}, ChannelStatus{}, false, de) == L"Kein Gerät");
    CHECK(StatusText(settings, ChannelStatus{}, false, de) == L"Nicht verbunden");
    ChannelStatus connected{true, L"b", 40, false};
    CHECK(StatusText(settings, connected, false, de) == L"Aus");
    settings.enabled = true;
    CHECK(StatusText(settings, connected, true, de) == L"Pausiert");
    CHECK(StatusText(settings, connected, false, de) == L"Überwacht");
    connected.limiting = true;
    CHECK(StatusText(settings, connected, false, de) == L"Limit greift");
    CHECK(StatusText(settings, connected, false, TextsFor(Language::English)) == L"Limiting");

    CHECK(ResolveLanguage("", "de") == Language::German);
    CHECK(ResolveLanguage("", "ja") == Language::Japanese);
    CHECK(ResolveLanguage("", "nl") == Language::English);
    CHECK(ResolveLanguage("", "") == Language::English);
    CHECK(ResolveLanguage("en", "de") == Language::English);
    CHECK(ResolveLanguage("uk", "de") == Language::Ukrainian);

    // Jede Sprache ist vollständig und über ihr Kürzel wiederzufinden.
    for (int i = 0; i < kLanguageCount; i++) {
        Language language = static_cast<Language>(i);
        CHECK(ResolveLanguage(LanguageCode(language), "de") == language);
        CHECK(Parse(std::string("language=") + LanguageCode(language) + "\n").language == LanguageCode(language));
        const Strings& t = TextsFor(language);
        for (const wchar_t* text : {t.subtitle, t.output, t.input, t.limiterOn, t.maximum, t.current, t.noDevice,
                                    t.notConnected, t.off, t.paused, t.limiting, t.watching, t.missingSuffix,
                                    t.startMinimized, t.startWithWindows, t.open, t.pause, t.resume, t.exit,
                                    t.pausedSuffix, t.trayHint})
            CHECK(text && *text);
        CHECK(wcslen(t.trayHint) < 256 && wcslen(t.pausedSuffix) + 7 < 128);   // Grenzen von Windows
    }
}

void SettingsText() {
    Settings settings;
    settings.output = {true, L"{0.0.0}.{abc}", L"Lautsprecher (Gerät = 2) 🎧", 35};
    settings.input.limit = 80;
    settings.startMinimized = settings.startWithWindows = settings.closeHintShown = true;
    settings.language = "en";
    CHECK(Parse(Serialize(settings)) == settings);

    CHECK(Parse("") == Settings{});
    CHECK(Parse("{ kaputt") == Settings{});
    CHECK(Parse(std::string("\0\xff\xfe=\n=\n", 7)) == Settings{});

    Settings cleaned = Parse("output.limit=500\r\ninput.limit=-3\r\nunbekannt=1\n");
    CHECK(cleaned.output.limit == 100);
    CHECK(cleaned.input.limit == 0);
    CHECK(Parse("output.limit=abc\n").output.limit == 50);
    CHECK(Parse("language=xx\n").language.empty());
}

void AutostartEntry() {
    FakeRunStore store;
    Autostart autostart(store, L"C:\\Mein Ordner\\Hushlid.exe");
    autostart.SetEnabled(true);
    CHECK(store.values[L"Hushlid"] == L"\"C:\\Mein Ordner\\Hushlid.exe\" --minimized");
    autostart.SetEnabled(false);
    CHECK(!autostart.IsEnabled());

    autostart.Repair();
    CHECK(store.values.empty());   // legt nie neu an
    store.values[L"Hushlid"] = L"\"C:\\alt\\Hushlid.exe\" --minimized";
    autostart.Repair();
    CHECK(store.values[L"Hushlid"] == autostart.Command());
}

}  // namespace

int wmain() {
    SetConsoleOutputCP(CP_UTF8);
    Rule();
    Watching();
    Display();
    SettingsText();
    AutostartEntry();
    return Summary("Logik");
}

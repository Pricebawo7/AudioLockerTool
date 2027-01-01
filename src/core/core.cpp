#include "core.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace hushlid {

bool Enforce(IAudioDevice& device, int limit, bool& written) {
    written = false;
    float volume = 0;
    if (!device.GetVolume(volume)) return false;
    if (!IsAbove(volume, limit)) return true;

    // Geräte mit groben Stufen runden nach oben: dann schrittweise tiefer ansetzen.
    for (int back : {0, 1, 2, 4, 8, 16, 32, 64, 100}) {
        if (!device.SetVolume(static_cast<float>(std::max(0, limit - back)))) return false;
        written = true;
        if (!device.GetVolume(volume)) return false;
        if (!IsAbove(volume, limit)) break;
    }
    return true;
}

// ---- Spitzen ----

float PeakThresholdDb(int threshold) { return (threshold - 100) * kPeakRangeDb / 100.0f; }

float PeakPercent(float peak) {
    if (peak <= 0) return 0;
    return std::clamp(100.0f + 20.0f * std::log10(peak) * 100.0f / kPeakRangeDb, 0.0f, 100.0f);
}

bool PeakGuard::Step(IAudioDevice& device, int threshold, int cap, long long now) {
    float peak = 0, percent = 0;
    if (!device.GetPeak(peak)) return false;
    level_ = PeakPercent(peak);
    long long elapsed = std::min(now - last_, 100LL);
    last_ = now;

    float need = peak > 0 ? std::max(0.0f, 20.0f * std::log10(peak) - PeakThresholdDb(threshold)) : 0.0f;
    if (reduction_ <= 0 && need <= 0.5f) return true;   // Normalfall: nur den Pegel lesen

    if (!device.GetVolume(percent)) return false;
    // Hat jemand den Regler bewegt, ist das die neue Wahl.
    if (reduction_ > 0 && std::fabs(percent - written_) > kTolerance) reduction_ = 0;

    float target = reduction_;
    if (need > 0 && need >= reduction_ - 1.0f) {   // ohne Überschuss nie halten
        holdUntil_ = now + kHoldMs;
        if (need > reduction_ + 0.5f) target = need;
    } else if (now >= holdUntil_) {
        target = std::max(need, reduction_ - kReleaseDbPerSecond * elapsed / 1000.0f);
    }
    if (target == reduction_) return true;
    if (target < 0.25f) return Release(device, cap);

    if (reduction_ <= 0) {
        base_ = percent;
        if (!device.GetVolumeDb(baseDb_)) return false;
    }
    if (!device.SetVolumeDb(baseDb_ - target) || !device.GetVolume(written_)) return false;
    reduction_ = target;
    return true;
}

bool PeakGuard::Release(IAudioDevice& device, int cap) {
    if (reduction_ <= 0) return true;
    reduction_ = 0;
    float percent = 0;
    if (!device.GetVolume(percent)) return false;
    if (std::fabs(percent - written_) > kTolerance) return true;   // inzwischen selbst verstellt
    return device.SetVolume(std::min(base_, static_cast<float>(cap)));
}

// ---- UTF-8 ----

std::string ToUtf8(const std::wstring& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        unsigned c = static_cast<unsigned short>(text[i]);
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.size()) {
            unsigned low = static_cast<unsigned short>(text[i + 1]);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                i++;
            }
        }
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

std::wstring FromUtf8(const std::string& text) {
    std::wstring out;
    for (size_t i = 0; i < text.size();) {
        unsigned c = static_cast<unsigned char>(text[i++]);
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (extra) c &= 0x3F >> extra;
        for (; extra > 0 && i < text.size(); extra--) c = (c << 6) | (static_cast<unsigned char>(text[i++]) & 0x3F);
        if (c >= 0x10000) {
            c -= 0x10000;
            out += static_cast<wchar_t>(0xD800 + (c >> 10));
            out += static_cast<wchar_t>(0xDC00 + (c & 0x3FF));
        } else {
            out += static_cast<wchar_t>(c);
        }
    }
    return out;
}

// ---- Einstellungen ----

namespace {

void Write(std::string& out, const std::string& key, const std::string& value) {
    out += key;
    out += '=';
    for (char c : value)
        if (c != '\r' && c != '\n') out += c;
    out += '\n';
}

void WriteChannel(std::string& out, const std::string& prefix, const ChannelSettings& c) {
    Write(out, prefix + ".enabled", c.enabled ? "1" : "0");
    Write(out, prefix + ".device", ToUtf8(c.deviceId));
    Write(out, prefix + ".name", ToUtf8(c.deviceName));
    Write(out, prefix + ".limit", std::to_string(c.limit));
    Write(out, prefix + ".peak", c.peakEnabled ? "1" : "0");
    Write(out, prefix + ".peakLimit", std::to_string(c.peakLimit));
}

void ReadPercent(int& target, const std::string& value) {
    char* end = nullptr;
    long number = std::strtol(value.c_str(), &end, 10);
    if (end != value.c_str()) target = static_cast<int>(std::clamp(number, 0L, 100L));
}

void ReadChannel(ChannelSettings& c, const std::string& key, const std::string& value) {
    if (key == "enabled") c.enabled = value == "1";
    else if (key == "device") c.deviceId = FromUtf8(value);
    else if (key == "name") c.deviceName = FromUtf8(value);
    else if (key == "limit") ReadPercent(c.limit, value);
    else if (key == "peak") c.peakEnabled = value == "1";
    else if (key == "peakLimit") ReadPercent(c.peakLimit, value);
}

}  // namespace

std::string Serialize(const Settings& s) {
    std::string out;
    WriteChannel(out, "output", s.output);
    WriteChannel(out, "input", s.input);
    Write(out, "startMinimized", s.startMinimized ? "1" : "0");
    Write(out, "startWithWindows", s.startWithWindows ? "1" : "0");
    Write(out, "closeHintShown", s.closeHintShown ? "1" : "0");
    Write(out, "language", s.language);
    return out;
}

Settings Parse(const std::string& text) {
    Settings s;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();

        size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        std::string key = line.substr(0, equals), value = line.substr(equals + 1);

        if (key.rfind("output.", 0) == 0) ReadChannel(s.output, key.substr(7), value);
        else if (key.rfind("input.", 0) == 0) ReadChannel(s.input, key.substr(6), value);
        else if (key == "startMinimized") s.startMinimized = value == "1";
        else if (key == "startWithWindows") s.startWithWindows = value == "1";
        else if (key == "closeHintShown") s.closeHintShown = value == "1";
        else if (key == "language" && IsLanguageCode(value)) s.language = value;
    }
    return s;
}

// ---- Autostart ----

bool Autostart::IsEnabled() const {
    std::wstring value;
    return store_.Get(kAppName, value);
}

void Autostart::SetEnabled(bool enabled) {
    if (enabled) store_.Set(kAppName, Command());
    else if (IsEnabled()) store_.Remove(kAppName);
}

void Autostart::Repair() {
    std::wstring current;
    if (store_.Get(kAppName, current) && current != Command()) store_.Set(kAppName, Command());
}

// ---- Überwachung ----

bool LimiterService::Tick() {
    if (dirty_) {
        dirty_ = false;
        Relist();
    }

    Snapshot snapshot;
    snapshot.output = Update(channels_[0]);
    snapshot.input = Update(channels_[1]);

    if (hasLatest_ && snapshot == latest_) return false;
    latest_ = std::move(snapshot);
    hasLatest_ = true;
    return true;
}

bool LimiterService::WantsPeaks() const {
    const Channel& out = channels_[0];
    return !paused_ && out.pending.peakEnabled && out.device != nullptr;
}

bool LimiterService::PeakTick() {
    if (!WantsPeaks()) return false;
    Channel& out = channels_[0];
    bool before = out.guard.Active();
    if (!out.guard.Step(*out.device, out.pending.peakLimit, Cap(out.pending), clock_())) {
        out.device.reset();
        dirty_ = true;
        return true;
    }
    return before != out.guard.Active();
}

void LimiterService::Release() {
    for (Channel& channel : channels_)
        if (channel.device) channel.guard.Release(*channel.device, Cap(channel.pending));
}

void LimiterService::Drop(Channel& channel) {
    if (channel.device) channel.guard.Release(*channel.device, Cap(channel.pending));
    channel.guard = {};
    channel.device.reset();
}

void LimiterService::Relist() {
    for (int i = 0; i < 2; i++) {
        Channel& channel = channels_[i];
        Drop(channel);
        channel.devices = system_.List(static_cast<Flow>(i));
        channel.defaultId = system_.DefaultId(static_cast<Flow>(i));
    }
}

FlowState LimiterService::Update(Channel& channel) {
    const ChannelSettings& wanted = channel.pending;
    if (wanted.deviceId != channel.applied.deviceId || wanted.deviceName != channel.applied.deviceName) {
        Drop(channel);
        channel.lastHit = -1;
    }
    channel.applied = wanted;

    // Erst über die ID, ersatzweise über den eindeutigen Namen (anderer USB-Port, neue ID).
    if (!channel.device && !wanted.deviceId.empty()) {
        const DeviceInfo* found = nullptr;
        for (const auto& d : channel.devices)
            if (d.id == wanted.deviceId) found = &d;
        if (!found) {
            int matches = 0;
            for (const auto& d : channel.devices)
                if (d.name == wanted.deviceName) {
                    found = &d;
                    matches++;
                }
            if (matches != 1) found = nullptr;
        }
        if (found) channel.device = system_.Open(found->id);
    }

    if (channel.device) {
        bool ok = true;
        if (wanted.enabled && !paused_) {
            bool written = false;
            ok = Enforce(*channel.device, wanted.limit, written);
            if (written) channel.lastHit = clock_();
        }
        if (ok && (!wanted.peakEnabled || paused_)) {
            ok = channel.guard.Release(*channel.device, Cap(wanted));
            channel.guard.ClearLevel();
        }
        if (ok) ok = channel.device->GetVolume(channel.volume);
        if (!ok) {
            // Gerät mitten im Zugriff abgezogen: verwerfen und beim nächsten Lauf neu suchen.
            channel.guard = {};
            channel.device.reset();
            dirty_ = true;
        }
    }

    FlowState state;
    state.devices = channel.devices;
    state.defaultId = channel.defaultId;
    state.status.connected = channel.device != nullptr;
    if (channel.device) {
        state.status.deviceId = channel.device->Id();
        state.status.volume = channel.volume;
        state.status.limiting = wanted.enabled && !paused_ && channel.lastHit >= 0
                                && clock_() - channel.lastHit < kHitDisplayMs;
        state.status.damping = channel.guard.Active();
    }
    return state;
}

// ---- Anzeige ----

bool PreselectDefault(ChannelSettings& settings, const FlowState& state) {
    if (!settings.deviceId.empty()) return false;
    for (const auto& d : state.devices)
        if (d.id == state.defaultId) {
            settings.deviceId = d.id;
            settings.deviceName = d.name;
            return true;
        }
    return false;
}

DeviceList BuildDeviceList(const ChannelSettings& settings, const FlowState& state, const Strings& texts) {
    DeviceList list;
    list.items = state.devices;

    auto indexOf = [&](const std::wstring& id) {
        for (size_t i = 0; i < list.items.size(); i++)
            if (list.items[i].id == id) return static_cast<int>(i);
        return -1;
    };

    list.selected = indexOf(settings.deviceId);
    if (list.selected < 0) list.selected = indexOf(state.status.deviceId);
    if (list.selected < 0 && !settings.deviceId.empty()) {
        list.items.push_back({settings.deviceId, settings.deviceName + texts.missingSuffix});
        list.selected = static_cast<int>(list.items.size()) - 1;
    }
    return list;
}

std::wstring StatusText(const ChannelSettings& settings, const ChannelStatus& status, bool paused, const Strings& texts) {
    if (!status.connected) return settings.deviceId.empty() ? texts.noDevice : texts.notConnected;
    if (!settings.enabled && !settings.peakEnabled) return texts.off;
    if (paused) return texts.paused;
    if (status.damping) return texts.damping;
    return status.limiting ? texts.limiting : texts.watching;
}

}  // namespace hushlid

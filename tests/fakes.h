// Attrappen statt echter Geräte und Registry, dazu eine Mini-Prüfhilfe.
#pragma once
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <map>

#include "../src/core/core.h"

inline int g_checks = 0, g_failed = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        g_checks++;                                                            \
        if (!(condition)) {                                                    \
            g_failed++;                                                        \
            std::printf("FEHLER %s:%d  %s\n", __FILE__, __LINE__, #condition); \
        }                                                                      \
    } while (0)

inline int Summary(const char* name) {
    std::printf("%s: %d Prüfungen, %d Fehler\n", name, g_checks, g_failed);
    return g_failed ? 1 : 0;
}

struct FakeState {
    float volume = 0;
    float step = 0;   // > 0: Gerät rundet auf Stufen auf
    int writes = 0;
    bool broken = false;
    bool open = false;
    float peak = 0;
};

class FakeDevice final : public hushlid::IAudioDevice {
public:
    FakeDevice(std::wstring id, FakeState& state) : id_(std::move(id)), state_(state) { state_.open = true; }
    ~FakeDevice() override { state_.open = false; }
    const std::wstring& Id() const override { return id_; }
    bool GetVolume(float& percent) override {
        percent = state_.volume;
        return !state_.broken;
    }
    bool SetVolume(float percent) override {
        if (state_.broken) return false;
        state_.writes++;
        state_.volume = state_.step > 0 ? std::fmin(100.0f, std::ceil(percent / state_.step) * state_.step) : percent;
        return true;
    }
    bool GetPeak(float& peak) override {
        peak = state_.peak;
        return !state_.broken;
    }
    // Attrappe: 100 % = 0 dB, je Prozent ein halbes dB
    bool GetVolumeDb(float& db) override {
        db = (state_.volume - 100) * 0.5f;
        return !state_.broken;
    }
    bool SetVolumeDb(float db) override { return SetVolume(std::fmax(0.0f, 100 + db * 2)); }

private:
    std::wstring id_;
    FakeState& state_;
};

class FakeSystem final : public hushlid::IAudioSystem {
public:
    FakeState& Plug(hushlid::Flow flow, const std::wstring& id, const std::wstring& name, float volume) {
        devices_.push_back({flow, {id, name}});
        FakeState& state = states_[id];
        state = {};
        state.volume = volume;
        return state;
    }
    void Unplug(const std::wstring& id) {
        std::erase_if(devices_, [&](const auto& d) { return d.second.id == id; });
    }
    std::vector<hushlid::DeviceInfo> List(hushlid::Flow flow) override {
        std::vector<hushlid::DeviceInfo> result;
        for (const auto& d : devices_)
            if (d.first == flow) result.push_back(d.second);
        return result;
    }
    std::wstring DefaultId(hushlid::Flow flow) override {
        auto list = List(flow);
        return list.empty() ? L"" : list[0].id;
    }
    std::unique_ptr<hushlid::IAudioDevice> Open(const std::wstring& id) override {
        for (const auto& d : devices_)
            if (d.second.id == id) return std::make_unique<FakeDevice>(id, states_[id]);
        return nullptr;
    }

private:
    std::vector<std::pair<hushlid::Flow, hushlid::DeviceInfo>> devices_;
    std::map<std::wstring, FakeState> states_;
};

class FakeRunStore final : public hushlid::IRunStore {
public:
    std::map<std::wstring, std::wstring> values;
    bool Get(const std::wstring& name, std::wstring& value) override {
        auto found = values.find(name);
        if (found == values.end()) return false;
        value = found->second;
        return true;
    }
    void Set(const std::wstring& name, const std::wstring& value) override { values[name] = value; }
    void Remove(const std::wstring& name) override { values.erase(name); }
};

#include "audio.h"

#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>

#include <algorithm>
#include <atomic>
#include <cmath>

// Pegelmesser von Windows; die MinGW-Header deklarieren nur den Namen.
struct IAudioMeterInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32, float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD*) = 0;
};
__CRT_UUID_DECL(IAudioMeterInformation, 0xC02216F6, 0x8C67, 0x4B5B, 0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64)

namespace hushlid {
namespace {

template <class T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() { Reset(); }
    void Reset() {
        if (ptr_) ptr_->Release();
        ptr_ = nullptr;
    }
    T** Out() {
        Reset();
        return &ptr_;
    }
    T* Get() const { return ptr_; }
    T* operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }

private:
    T* ptr_ = nullptr;
};

// Gemeinsames IUnknown für die beiden Rückruf-Objekte.
template <class Interface>
class Callback : public Interface {
public:
    Callback(HWND window, UINT message) : window_(window), message_(message) {}
    virtual ~Callback() = default;

    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG left = --refs_;
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (iid == __uuidof(IUnknown) || iid == __uuidof(Interface)) {
            *object = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

protected:
    void Post() { PostMessageW(window_, message_, 0, 0); }

private:
    HWND window_;
    UINT message_;
    std::atomic<ULONG> refs_{1};
};

class VolumeCallback final : public Callback<IAudioEndpointVolumeCallback> {
public:
    using Callback::Callback;
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override {
        Post();
        return S_OK;
    }
};

class DeviceCallback final : public Callback<IMMNotificationClient> {
public:
    using Callback::Callback;
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { Post(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { Post(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { Post(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { Post(); return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

std::wstring DeviceId(IMMDevice* device) {
    LPWSTR id = nullptr;
    if (FAILED(device->GetId(&id)) || !id) return {};
    std::wstring result = id;
    CoTaskMemFree(id);
    return result;
}

std::wstring FriendlyName(IMMDevice* device) {
    ComPtr<IPropertyStore> store;
    if (FAILED(device->OpenPropertyStore(STGM_READ, store.Out()))) return {};
    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring result;
    if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR) result = value.pwszVal;
    PropVariantClear(&value);
    return result;
}

class Endpoint final : public IAudioDevice {
public:
    Endpoint(std::wstring id, HWND window, UINT message) : id_(std::move(id)), callback_(new VolumeCallback(window, message)) {}

    bool Attach(IMMDevice* device) {
        if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(volume_.Out()))))
            return false;
        device->AddRef();   // für den Pegelmesser, der erst bei Bedarf geöffnet wird
        *device_.Out() = device;
        float step = 0;
        if (FAILED(volume_->GetVolumeRange(&minDb_, &maxDb_, &step))) {
            minDb_ = -96;
            maxDb_ = 0;
        }
        return SUCCEEDED(volume_->RegisterControlChangeNotify(callback_));
    }

    ~Endpoint() override {
        if (volume_) volume_->UnregisterControlChangeNotify(callback_);
        callback_->Release();
    }

    const std::wstring& Id() const override { return id_; }

    bool GetVolume(float& percent) override {
        float scalar = 0;
        if (FAILED(volume_->GetMasterVolumeLevelScalar(&scalar))) return false;
        percent = scalar * 100.0f;
        return true;
    }

    bool SetVolume(float percent) override {
        return SUCCEEDED(volume_->SetMasterVolumeLevelScalar(std::clamp(percent / 100.0f, 0.0f, 1.0f), nullptr));
    }

    bool GetPeak(float& peak) override {
        if (!meter_ && FAILED(device_->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr,
                                                reinterpret_cast<void**>(meter_.Out()))))
            return false;
        return SUCCEEDED(meter_->GetPeakValue(&peak));
    }

    bool GetVolumeDb(float& db) override { return SUCCEEDED(volume_->GetMasterVolumeLevel(&db)); }

    bool SetVolumeDb(float db) override {
        return SUCCEEDED(volume_->SetMasterVolumeLevel(std::clamp(db, minDb_, maxDb_), nullptr));
    }

private:
    std::wstring id_;
    VolumeCallback* callback_;
    ComPtr<IMMDevice> device_;
    ComPtr<IAudioEndpointVolume> volume_;
    ComPtr<IAudioMeterInformation> meter_;
    float minDb_ = -96, maxDb_ = 0;
};

class WindowsAudio final : public IAudioSystem {
public:
    WindowsAudio(HWND window, UINT volumeMessage, UINT devicesMessage)
        : window_(window), volumeMessage_(volumeMessage), callback_(new DeviceCallback(window, devicesMessage)) {
        Connect();
    }

    ~WindowsAudio() override {
        if (enumerator_) enumerator_->UnregisterEndpointNotificationCallback(callback_);
        callback_->Release();
    }

    std::vector<DeviceInfo> List(Flow flow) override {
        std::vector<DeviceInfo> result;
        ComPtr<IMMDeviceCollection> devices;
        if (!Connect() || FAILED(enumerator_->EnumAudioEndpoints(ToDataFlow(flow), DEVICE_STATE_ACTIVE, devices.Out())))
            return result;
        UINT count = 0;
        devices->GetCount(&count);
        for (UINT i = 0; i < count; i++) {
            ComPtr<IMMDevice> device;
            if (FAILED(devices->Item(i, device.Out()))) continue;
            std::wstring id = DeviceId(device.Get());
            if (!id.empty()) result.push_back({id, FriendlyName(device.Get())});
        }
        return result;
    }

    std::wstring DefaultId(Flow flow) override {
        ComPtr<IMMDevice> device;
        if (!Connect() || FAILED(enumerator_->GetDefaultAudioEndpoint(ToDataFlow(flow), eMultimedia, device.Out()))) return {};
        return DeviceId(device.Get());
    }

    std::unique_ptr<IAudioDevice> Open(const std::wstring& id) override {
        ComPtr<IMMDevice> device;
        DWORD state = 0;
        if (!Connect() || FAILED(enumerator_->GetDevice(id.c_str(), device.Out()))) return nullptr;
        if (FAILED(device->GetState(&state)) || state != DEVICE_STATE_ACTIVE) return nullptr;
        auto endpoint = std::make_unique<Endpoint>(id, window_, volumeMessage_);
        if (!endpoint->Attach(device.Get())) return nullptr;
        return endpoint;
    }

private:
    // Direkt nach der Anmeldung kann der Audiodienst noch fehlen: dann später erneut versuchen.
    bool Connect() {
        if (enumerator_) return true;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                    reinterpret_cast<void**>(enumerator_.Out()))))
            return false;
        enumerator_->RegisterEndpointNotificationCallback(callback_);
        return true;
    }

    static EDataFlow ToDataFlow(Flow flow) { return flow == Flow::Output ? eRender : eCapture; }

    HWND window_;
    UINT volumeMessage_;
    DeviceCallback* callback_;
    ComPtr<IMMDeviceEnumerator> enumerator_;
};

}  // namespace

std::unique_ptr<IAudioSystem> CreateWindowsAudio(HWND notify, UINT volumeMessage, UINT devicesMessage) {
    return std::make_unique<WindowsAudio>(notify, volumeMessage, devicesMessage);
}

}  // namespace hushlid

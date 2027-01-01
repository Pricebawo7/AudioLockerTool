// Anbindung an Windows Core Audio.
#pragma once
#include <windows.h>

#include "../core/core.h"

namespace hushlid {

// Ereignisse kommen auf COM-Threads und werden nur als Nachricht an das Fenster gepostet:
// volumeMessage bei Lautstärkeänderung, devicesMessage bei Gerätewechsel.
std::unique_ptr<IAudioSystem> CreateWindowsAudio(HWND notify, UINT volumeMessage, UINT devicesMessage);

}  // namespace hushlid

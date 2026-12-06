#pragma once

#include <windows.h>

#include <string>
#include <string_view>

#include "localization.h"

namespace whatsapp_reply {

struct Draft {
    wchar_t title[201]{};
    wchar_t text[2001]{};
    DWORD english{};
};

inline std::wstring pipeName() {
    DWORD session{};
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    return L"\\\\.\\pipe\\DynamicIsland.WhatsAppReply." + std::to_wstring(session);
}

void compose(HWND owner, std::wstring_view title, Language language);

} // namespace whatsapp_reply

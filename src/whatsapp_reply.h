#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <string_view>

#include "localization.h"
#include "notification_inbox.h"

namespace whatsapp_reply {

inline constexpr int maxTextLength = 2000;

struct Draft {
    wchar_t title[201]{};
    wchar_t text[maxTextLength + 1]{};
    wchar_t preview[481]{};
    wchar_t toastTag[11]{};
    DWORD tagSeed{};
    DWORD english{};
};

inline std::wstring pipeName() {
    DWORD session{};
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    return L"\\\\.\\pipe\\DynamicIsland.WhatsAppReply.2." + std::to_wstring(session);
}

bool transfer(const AppNotification& item, const NotificationInbox& inbox, std::wstring_view text, Language language);
bool isDesktop(const AppNotification& item);
std::optional<bool> hasDesktopReply(const AppNotification& item);
bool sendDesktop(const AppNotification& item, const NotificationInbox& inbox, std::wstring_view text);

} // namespace whatsapp_reply

#pragma once

#include <optional>
#include <string_view>

#include "notification_inbox.h"

namespace whatsapp_reply {

inline constexpr int maxTextLength = 2000;

bool isDesktop(const AppNotification& item);
std::optional<bool> hasDesktopReply(const AppNotification& item);
bool sendDesktop(const AppNotification& item, const NotificationInbox& inbox, std::wstring_view text);

} // namespace whatsapp_reply

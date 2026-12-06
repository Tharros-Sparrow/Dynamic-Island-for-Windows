#pragma once

#include <string_view>

#include "notification_inbox.h"

namespace telegram_reply {

inline constexpr int maxTextLength = 4096;
bool send(const AppNotification& item, const NotificationInbox& inbox, std::wstring_view text);

} // namespace telegram_reply

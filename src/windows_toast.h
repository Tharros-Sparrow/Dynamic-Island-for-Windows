#pragma once

#include "notification_inbox.h"

#include <initializer_list>
#include <optional>

struct WindowsToast {
    std::wstring tag;
    std::vector<std::wstring> fields;
};

std::optional<WindowsToast> readWindowsToast(const AppNotification& item, std::initializer_list<const wchar_t*> selectors);

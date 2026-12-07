#pragma once

#include "notification_inbox.h"

#include <guiddef.h>

#include <initializer_list>
#include <optional>
#include <string_view>

std::optional<std::vector<std::wstring>> readWindowsToast(const AppNotification& item,
                                                          std::initializer_list<const wchar_t*> selectors);
bool activateWindowsToastReply(const GUID& activatorId, const AppNotification& item, const std::wstring& arguments,
                               const wchar_t* inputId, std::wstring_view text);

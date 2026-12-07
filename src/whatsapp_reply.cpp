#include "whatsapp_reply.h"

#include "windows_toast.h"

#include <cwchar>

namespace whatsapp_reply {
namespace {

constexpr wchar_t desktopAppId[] = L"5319275A.WhatsAppDesktop_cv1g1gvanyjgm!App";
constexpr wchar_t desktopInputId[] = L"quickReplyInputBoxId";
constexpr GUID desktopActivatorId{0xbebd6a5e, 0x1b14, 0x4a57, {0xa1, 0x95, 0xc7, 0x72, 0xd2, 0x8b, 0x6d, 0x15}};

std::optional<std::vector<std::wstring>> readDesktopReply(const AppNotification& item) {
    return readWindowsToast(item, {
        L"/toast/actions/input[@type='text' and @id='quickReplyInputBoxId'][last()=1]/@id",
        L"/toast/actions/action[@activationType='background' and @hint-inputId='quickReplyInputBoxId'][last()=1]/@arguments"
    });
}

bool hasDesktopAction(const std::vector<std::wstring>& fields) {
    return fields[0] == desktopInputId && !fields[1].empty();
}

} // namespace

bool isDesktop(const AppNotification& item) {
    return _wcsicmp(item.appId.c_str(), desktopAppId) == 0;
}

std::optional<bool> hasDesktopReply(const AppNotification& item) {
    const auto toast = readDesktopReply(item);
    if (!toast) return std::nullopt;
    return hasDesktopAction(*toast);
}

bool sendDesktop(const AppNotification& item, const NotificationInbox& inbox, std::wstring_view text) {
    if (item.reply != NotificationReply::WhatsAppDesktop || !isDesktop(item) || text.empty() ||
        text.size() > maxTextLength || !inbox.isCurrent(item)) return false;
    const auto toast = readDesktopReply(item);
    if (!toast || !hasDesktopAction(*toast) || !inbox.isCurrent(item)) return false;
    return activateWindowsToastReply(desktopActivatorId, item, (*toast)[1], desktopInputId, text);
}

} // namespace whatsapp_reply

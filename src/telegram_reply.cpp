#include "telegram_reply.h"

#include "windows_toast.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <limits>
#include <optional>

namespace telegram_reply {
namespace {

struct ReplyAction {
    std::wstring arguments;
    DWORD process{};
};

std::optional<ReplyAction> parseAction(std::wstring action, std::wstring_view launch) {
    constexpr std::wstring_view reply = L"action=reply&";
    constexpr std::wstring_view prefix = L"action=reply&pid=";
    if (!action.starts_with(prefix) || action.size() > 512 ||
        launch != L"action=open&" + action.substr(reply.size())) return {};
    const auto end = action.find(L'&', prefix.size());
    if (end == std::wstring::npos || end == prefix.size() || end - prefix.size() > 10) return {};
    const std::wstring_view process(action.data() + prefix.size(), end - prefix.size());
    if (!std::ranges::all_of(process, [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; })) return {};
    const auto pid = std::wcstoull(action.c_str() + prefix.size(), nullptr, 10);
    if (!pid || pid > std::numeric_limits<DWORD>::max()) return {};
    return ReplyAction{std::move(action), static_cast<DWORD>(pid)};
}

bool telegramIsRunning(DWORD pid) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!process) return false;
    wchar_t image[1024]{};
    DWORD size = static_cast<DWORD>(std::size(image));
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT && QueryFullProcessImageNameW(process, 0, image, &size);
    CloseHandle(process);
    if (!running) return false;
    const auto file = wcsrchr(image, L'\\');
    return file && _wcsicmp(file + 1, L"Telegram.exe") == 0;
}

constexpr GUID telegramActivatorId{0xf11932d3, 0x6110, 0x4bbc, {0x9b, 0x02, 0xb2, 0xec, 0x07, 0xa1, 0xbd, 0x19}};

} // namespace

bool send(const AppNotification& item, const NotificationInbox& inbox, std::wstring_view text) {
    if (item.reply != NotificationReply::Telegram || text.empty() || text.size() > maxTextLength || !inbox.isCurrent(item)) return false;
    const auto toast = readWindowsToast(item, {
        L"/toast/@launch",
        L"/toast/actions[input[@id='fastReply' and @type='text']]/action"
        L"[@activationType='background' and @hint-inputId='fastReply']/@arguments"
    });
    if (!toast) return false;
    const auto action = parseAction(toast->fields[1], toast->fields[0]);
    if (!action || !telegramIsRunning(action->process) || !inbox.isCurrent(item)) return false;

    return activateWindowsToastReply(telegramActivatorId, item, action->arguments, L"fastReply", text);
}

} // namespace telegram_reply

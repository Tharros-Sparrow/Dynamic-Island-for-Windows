#include "whatsapp_reply.h"

#include "windows_toast.h"

#include <algorithm>
#include <bit>
#include <iterator>

namespace whatsapp_reply {
namespace {

void attachOriginalToast(Draft& draft, const AppNotification& item, const NotificationInbox& inbox) {
    if (!inbox.isCurrent(item)) return;
    const auto toast = readWindowsToast(item, {L"/toast/@launch", L"/toast/visual/binding/text[1]", L"/toast/visual/binding/text[2]"});
    if (!toast || toast->tag.size() != 10 || !std::ranges::all_of(toast->tag, [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; })) return;
    const auto& launch = toast->fields[0];
    const auto& title = toast->fields[1];
    const auto& preview = toast->fields[2];
    constexpr std::wstring_view profileKey = L"\nprofile\n";
    const auto key = launch.find(profileKey);
    if (key == std::wstring::npos || launch.find(L"\"origin\":\"https://web.whatsapp.com\"") == std::wstring::npos ||
        title.empty() || title.size() >= std::size(draft.title) || preview.empty() || preview.size() >= std::size(draft.preview)) return;
    const auto start = key + profileKey.size();
    const auto end = launch.find(L'\n', start);
    if (end == std::wstring::npos || end == start || end - start > 1024) return;

    // Gecko hashes the profile, origin and web notification tag into the Windows tag.
    // Pass only the hash prefix to the extension, keeping the local profile path in the island.
    const auto prefix = launch.substr(start, end - start) + L"https://web.whatsapp.com#tag:";
    std::uint32_t seed{};
    for (const wchar_t unit : prefix) seed = (std::rotl(seed, 5) ^ static_cast<std::uint32_t>(unit)) * 0x9E3779B9u;
    std::ranges::fill(draft.title, L'\0');
    std::ranges::copy(title, draft.title);
    std::ranges::copy(preview, draft.preview);
    std::ranges::copy(toast->tag, draft.toastTag);
    draft.tagSeed = seed;
}

} // namespace

bool transfer(const AppNotification& item, const NotificationInbox& inbox, std::wstring_view text, Language language) {
    if (item.reply != NotificationReply::WhatsAppZen || text.empty() || text.size() > maxTextLength) return false;
    Draft draft;
    std::ranges::copy(std::wstring_view(item.title).substr(0, std::size(draft.title) - 1), draft.title);
    std::ranges::copy(text, draft.text);
    draft.english = language == Language::English;
    attachOriginalToast(draft, item, inbox);

    const auto name = pipeName();
    const HANDLE pipe = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    const bool success = WriteFile(pipe, &draft, sizeof(draft), &written, nullptr) && written == sizeof(draft);
    CloseHandle(pipe);
    return success;
}

} // namespace whatsapp_reply

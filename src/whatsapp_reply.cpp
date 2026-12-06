#include "whatsapp_reply.h"

#include "app_resources.h"

#include <algorithm>
#include <iterator>

namespace whatsapp_reply {
namespace {

bool transfer(const Draft& draft) {
    const auto name = pipeName();
    const HANDLE pipe = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    const bool success = WriteFile(pipe, &draft, sizeof(draft), &written, nullptr) && written == sizeof(draft);
    CloseHandle(pipe);
    return success;
}

struct ReplyDialog {
    Draft draft;
    const InterfaceText& strings;
};

INT_PTR CALLBACK dialogProcedure(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        const auto& state = *reinterpret_cast<ReplyDialog*>(lParam);
        SetWindowLongPtrW(dialog, DWLP_USER, lParam);
        SetWindowTextW(dialog, state.strings.replyInZen);
        SetDlgItemTextW(dialog, IDC_REPLY_RECIPIENT, state.draft.title[0] ? state.draft.title : L"WhatsApp Web");
        SetDlgItemTextW(dialog, IDOK, state.strings.replyOpenZen);
        SetDlgItemTextW(dialog, IDCANCEL, state.strings.replyCancel);
        SendDlgItemMessageW(dialog, IDC_REPLY_TEXT, EM_SETLIMITTEXT, std::size(state.draft.text) - 1, 0);
        EnableWindow(GetDlgItem(dialog, IDOK), FALSE);
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    auto& state = *reinterpret_cast<ReplyDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (LOWORD(wParam)) {
    case IDC_REPLY_TEXT:
        if (HIWORD(wParam) == EN_CHANGE) {
            GetDlgItemTextW(dialog, IDC_REPLY_TEXT, state.draft.text, static_cast<int>(std::size(state.draft.text)));
            EnableWindow(GetDlgItem(dialog, IDOK), std::wstring_view(state.draft.text).find_first_not_of(L" \t\r\n") !=
                                                   std::wstring_view::npos);
        }
        return TRUE;
    case IDOK:
        if (!IsWindowEnabled(GetDlgItem(dialog, IDOK))) return TRUE;
        if (transfer(state.draft)) EndDialog(dialog, IDOK);
        else MessageBoxW(dialog, state.strings.replyZenUnavailable, state.strings.replyInZen, MB_OK | MB_ICONINFORMATION);
        return TRUE;
    case IDCANCEL:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

} // namespace

void compose(HWND owner, std::wstring_view title, Language language) {
    ReplyDialog state{{}, interfaceText(language)};
    state.draft.english = language == Language::English;
    std::ranges::copy(title.substr(0, std::size(state.draft.title) - 1), state.draft.title);
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_WHATSAPP_REPLY), owner,
                    dialogProcedure, reinterpret_cast<LPARAM>(&state));
}

} // namespace whatsapp_reply

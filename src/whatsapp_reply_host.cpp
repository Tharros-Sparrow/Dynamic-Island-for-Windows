#include "whatsapp_reply.h"

#include <cstdint>

namespace {

std::string jsonString(std::wstring_view value) {
    const auto length = static_cast<int>(value.size());
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), length, nullptr, 0, nullptr, nullptr);
    std::string utf8(size, '\0');
    if (size) WideCharToMultiByte(CP_UTF8, 0, value.data(), length, utf8.data(), size, nullptr, nullptr);

    constexpr char hex[] = "0123456789abcdef";
    std::string result{"\""};
    for (const unsigned char character : utf8) {
        if (character < 0x20) {
            result += "\\u00";
            result += hex[character >> 4];
            result += hex[character & 15];
        } else {
            if (character == '"' || character == '\\') result += '\\';
            result += static_cast<char>(character);
        }
    }
    return result + '"';
}

bool writeFrame(HANDLE output, const whatsapp_reply::Draft& draft) {
    const auto json = "{\"title\":" + jsonString(draft.title) + ",\"text\":" + jsonString(draft.text) +
                      ",\"preview\":" + jsonString(draft.preview) + ",\"toastTag\":" + jsonString(draft.toastTag) +
                      ",\"tagSeed\":" + std::to_string(draft.tagSeed) + ",\"english\":" + (draft.english ? "true}" : "false}");
    const auto length = static_cast<std::uint32_t>(json.size());
    DWORD written{};
    return WriteFile(output, &length, sizeof(length), &written, nullptr) && written == sizeof(length) &&
           WriteFile(output, json.data(), length, &written, nullptr) && written == length;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(output) != FILE_TYPE_PIPE) return 1;

    const auto name = whatsapp_reply::pipeName();
    const auto pipe = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                      PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS,
                                      1, 0, sizeof(whatsapp_reply::Draft), 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) return 1;

    while (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
        whatsapp_reply::Draft draft{};
        DWORD received{};
        const bool gotDraft = ReadFile(pipe, &draft, sizeof(draft), &received, nullptr) && received == sizeof(draft);
        DisconnectNamedPipe(pipe);
        if (!gotDraft) continue;
        draft.title[200] = L'\0';
        draft.text[whatsapp_reply::maxTextLength] = L'\0';
        draft.preview[480] = L'\0';
        draft.toastTag[10] = L'\0';
        if (draft.text[0] && !writeFrame(output, draft)) break;
    }
    CloseHandle(pipe);
    return 0;
}

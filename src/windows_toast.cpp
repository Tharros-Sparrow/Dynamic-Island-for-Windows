#include "windows_toast.h"

#include <windows.h>
#include <msxml6.h>
#include <shlobj.h>

#include <algorithm>
#include <bit>
#include <cstring>
#include <memory>

namespace {

struct ToastUserInput { LPCWSTR key; LPCWSTR value; };

// MinGW does not ship notificationactivationcallback.h.
struct ToastActivationCallback : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Activate(LPCWSTR appId, LPCWSTR arguments, const ToastUserInput* input, ULONG count) = 0;
};

constexpr GUID toastCallbackId{0x53e31837, 0x6600, 0x4a81, {0x93, 0x95, 0x75, 0xcf, 0xfe, 0x74, 0x6f, 0x94}};

struct ToastRecord {
    std::wstring xml;
    std::wstring tag;
};

template<class T>
struct Release {
    void operator()(T* object) const { object->Release(); }
};

struct SqliteDb;
struct SqliteStatement;

class Sqlite {
    HMODULE dll_ = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);

public:
    ~Sqlite() { if (dll_) FreeLibrary(dll_); }

    int (*open)(const char*, SqliteDb**, int, const char*) = symbol<decltype(open)>("sqlite3_open_v2");
    int (*close)(SqliteDb*) = symbol<decltype(close)>("sqlite3_close");
    int (*prepare)(SqliteDb*, const char*, int, SqliteStatement**, const char**) =
        symbol<decltype(prepare)>("sqlite3_prepare_v2");
    int (*finish)(SqliteStatement*) = symbol<decltype(finish)>("sqlite3_finalize");
    int (*bindText)(SqliteStatement*, int, const char*, int, void (*)(void*)) =
        symbol<decltype(bindText)>("sqlite3_bind_text");
    int (*bindInteger)(SqliteStatement*, int, std::int64_t) = symbol<decltype(bindInteger)>("sqlite3_bind_int64");
    int (*step)(SqliteStatement*) = symbol<decltype(step)>("sqlite3_step");
    const void* (*columnBlob)(SqliteStatement*, int) = symbol<decltype(columnBlob)>("sqlite3_column_blob");
    int (*columnBytes)(SqliteStatement*, int) = symbol<decltype(columnBytes)>("sqlite3_column_bytes");

    explicit operator bool() const {
        return open && close && prepare && finish && bindText && bindInteger && step && columnBlob && columnBytes;
    }

private:
    template<class T> T symbol(const char* name) const {
        return dll_ ? std::bit_cast<T>(GetProcAddress(dll_, name)) : nullptr;
    }
};

std::string utf8(std::wstring_view value) {
    const int length = static_cast<int>(value.size());
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), length, nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    if (size) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), length, result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring decodePayload(const char* payload, int size) {
    std::wstring result;
    if (size >= 2 && size % 2 == 0 && ((payload[0] == '<' && !payload[1]) ||
        (static_cast<unsigned char>(payload[0]) == 0xff && static_cast<unsigned char>(payload[1]) == 0xfe))) {
        result.resize(size / sizeof(wchar_t));
        std::memcpy(result.data(), payload, size);
        while (!result.empty() && !result.back()) result.pop_back();
    } else {
        while (size > 0 && !payload[size - 1]) --size;
        const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, payload, size, nullptr, 0);
        result.resize(length);
        if (length) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, payload, size, result.data(), length);
    }
    if (!result.empty() && result.front() == L'\ufeff') result.erase(0, 1);
    if (result.find(L'\0') != std::wstring::npos) return {};
    return result;
}

ToastRecord notificationXml(const std::wstring& database, const AppNotification& item) {
    // UserNotificationListener supplies the ID, but only the original toast holds its reply action.
    // Query a single record by sender, ID and arrival time. Open the Windows store read-only.
    constexpr char query[] = "SELECT n.Payload, n.Tag FROM Notification AS n "
                             "JOIN NotificationHandler AS h ON h.RecordId=n.HandlerId "
                             "WHERE n.Id=?1 AND h.PrimaryId=?2 AND n.ArrivalTime=?3 AND n.Type='toast' COLLATE NOCASE LIMIT 1";
    constexpr int sqliteReadOnly = 1;
    constexpr int sqliteRow = 100;
    static const Sqlite sqlite;
    if (!sqlite) return {};

    const auto path = utf8(database);
    const auto sender = utf8(item.appId);
    if (path.empty() || sender.empty()) return {};
    SqliteDb* rawDb{};
    const int opened = sqlite.open(path.c_str(), &rawDb, sqliteReadOnly, nullptr);
    const std::unique_ptr<SqliteDb, decltype(sqlite.close)> db(rawDb, sqlite.close);
    if (opened != 0) return {};

    SqliteStatement* rawStatement{};
    const int prepared = sqlite.prepare(db.get(), query, -1, &rawStatement, nullptr);
    const std::unique_ptr<SqliteStatement, decltype(sqlite.finish)> statement(rawStatement, sqlite.finish);
    if (prepared != 0 || sqlite.bindInteger(statement.get(), 1, item.id) != 0 ||
        sqlite.bindText(statement.get(), 2, sender.c_str(), -1, nullptr) != 0 ||
        sqlite.bindInteger(statement.get(), 3, item.created) != 0 || sqlite.step(statement.get()) != sqliteRow) return {};

    const auto* payload = static_cast<const char*>(sqlite.columnBlob(statement.get(), 0));
    const int size = sqlite.columnBytes(statement.get(), 0);
    if (!payload || size <= 0 || size > 65536) return {};
    const auto* tag = static_cast<const char*>(sqlite.columnBlob(statement.get(), 1));
    const int tagSize = sqlite.columnBytes(statement.get(), 1);
    return {decodePayload(payload, size), tag && tagSize <= 64 ? decodePayload(tag, tagSize) : std::wstring{}};
}

std::wstring nodeText(IXMLDOMDocument2& document, const wchar_t* xpath) {
    BSTR selection = SysAllocString(xpath);
    IXMLDOMNode* rawNode{};
    const auto found = document.selectSingleNode(selection, &rawNode);
    SysFreeString(selection);
    const std::unique_ptr<IXMLDOMNode, Release<IXMLDOMNode>> node(rawNode);
    if (found != S_OK || !node) return {};
    BSTR rawText{};
    const auto read = node->get_text(&rawText);
    const std::wstring result = SUCCEEDED(read) && rawText ? std::wstring(rawText, SysStringLen(rawText)) : std::wstring{};
    SysFreeString(rawText);
    return result;
}

} // namespace

std::optional<WindowsToast> readWindowsToast(const AppNotification& item, std::initializer_list<const wchar_t*> selectors) {
    PWSTR local{};
    const auto folder = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local);
    const std::wstring database = SUCCEEDED(folder) && local ? std::wstring(local) + L"\\Microsoft\\Windows\\Notifications\\wpndatabase.db" : L"";
    CoTaskMemFree(local);
    if (database.empty()) return {};

    auto toast = notificationXml(database, item);
    if (toast.xml.empty()) return {};
    IXMLDOMDocument2* rawDocument{};
    const HRESULT created = CoCreateInstance(__uuidof(DOMDocument60), nullptr, CLSCTX_INPROC_SERVER,
                                              __uuidof(IXMLDOMDocument2), reinterpret_cast<void**>(&rawDocument));
    const std::unique_ptr<IXMLDOMDocument2, Release<IXMLDOMDocument2>> document(rawDocument);
    if (FAILED(created) || !document) return {};
    document->put_async(VARIANT_FALSE);
    document->put_resolveExternals(VARIANT_FALSE);
    BSTR source = SysAllocStringLen(toast.xml.data(), static_cast<UINT>(toast.xml.size()));
    VARIANT_BOOL valid{};
    const auto loaded = document->loadXML(source, &valid);
    SysFreeString(source);
    if (FAILED(loaded) || valid != VARIANT_TRUE) return {};

    WindowsToast result{std::move(toast.tag), {}};
    result.fields.reserve(selectors.size());
    for (const auto* selector : selectors) result.fields.push_back(nodeText(*document, selector));
    return result;
}

bool activateWindowsToastReply(const GUID& activatorId, const AppNotification& item, const std::wstring& arguments,
                               const wchar_t* inputId, std::wstring_view text) {
    ToastActivationCallback* rawActivator{};
    const auto connected = CoCreateInstance(activatorId, nullptr, CLSCTX_LOCAL_SERVER | CLSCTX_DISABLE_AAA,
                                            toastCallbackId, reinterpret_cast<void**>(&rawActivator));
    const std::unique_ptr<ToastActivationCallback, Release<ToastActivationCallback>> activator(rawActivator);
    if (FAILED(connected) || !activator) return false;

    std::wstring message(text);
    std::erase(message, L'\r');
    const ToastUserInput input{inputId, message.c_str()};
    return SUCCEEDED(activator->Activate(item.appId.c_str(), arguments.c_str(), &input, 1));
}

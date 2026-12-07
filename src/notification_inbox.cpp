#include "notification_inbox.h"

#include "notification_abi.h"
#include "whatsapp_reply.h"
#include "windows_toast.h"

#include <asyncinfo.h>
#include <roapi.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cwctype>
#include <map>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>

namespace {

using namespace notification_abi;
using namespace std::chrono_literals;

struct ReleaseInterface {
    void operator()(IUnknown* value) const { value->Release(); }
};

template<class T>
using ComPtr = std::unique_ptr<T, ReleaseInterface>;

template<class T>
ComPtr<T> acquire(auto get) {
    T* raw{};
    const HRESULT result = get(&raw);
    ComPtr<T> value(raw);
    if (FAILED(result)) value.reset();
    return value;
}

template<class T, std::size_t N>
HRESULT withLiteral(const wchar_t (&literal)[N], T action) {
    HSTRING_HEADER header{};
    HSTRING value{};
    const HRESULT result = WindowsCreateStringReference(literal, static_cast<UINT32>(N - 1), &header, &value);
    return SUCCEEDED(result) ? action(value) : result;
}

ComPtr<Listener> systemListener() {
    const auto factory = acquire<ListenerStatics>([](auto** output) {
        return withLiteral(L"Windows.UI.Notifications.Management.UserNotificationListener", [&](HSTRING name) {
            return RoGetActivationFactory(name, listenerStaticsId, reinterpret_cast<void**>(output));
        });
    });
    if (!factory) return {};
    return acquire<Listener>([&](auto** output) { return factory->get_Current(output); });
}

std::wstring notificationText(auto get, std::size_t limit) {
    HSTRING value{};
    const HRESULT result = get(&value);
    UINT32 length{};
    const auto* raw = WindowsGetStringRawBuffer(value, &length);
    std::wstring text;
    if (SUCCEEDED(result) && raw) {
        for (UINT32 i = 0; i < length && text.size() < limit; ++i) {
            if (std::iswspace(raw[i])) {
                if (!text.empty() && text.back() != L' ') text.push_back(L' ');
            } else {
                text.push_back(raw[i]);
            }
        }
        if (!text.empty() && text.back() == L' ') text.pop_back();
    }
    WindowsDeleteString(value);
    return text;
}

bool isZen(const AppNotification& entry) {
    return _wcsicmp(entry.source.c_str(), L"Zen") == 0 || _wcsicmp(entry.source.c_str(), L"Zen Browser") == 0 ||
           _wcsnicmp(entry.appId.c_str(), L"Zen-", 4) == 0 || _wcsnicmp(entry.appId.c_str(), L"Zen.", 4) == 0;
}

bool isWhatsAppAttribution(std::wstring_view line) {
    constexpr std::wstring_view whitespace = L" \t\r\n\u00a0";
    const auto end = line.find_last_not_of(whitespace);
    if (end == std::wstring_view::npos) return false;
    line = line.substr(0, end + 1);
    const auto separator = line.find_last_of(whitespace);
    const auto host = separator == std::wstring_view::npos ? line : line.substr(separator + 1);
    return host == L"web.whatsapp.com" || host == L"https://web.whatsapp.com";
}

std::optional<bool> isWhatsAppToast(const AppNotification& entry) {
    // The Windows listener can omit attribution from GetTextElements. Gecko also
    // records the page's origin in the original toast's launch arguments.
    const auto toast = readWindowsToast(entry, {
        L"/toast/@launch", L"/toast/visual/binding/text[@placement='attribution']", L"/toast/visual/binding/text[3]"
    });
    if (!toast) return std::nullopt;
    constexpr std::wstring_view originField = L",\"origin\":\"";
    const std::wstring_view launch = toast->fields[0];
    const auto field = launch.find(originField);
    if (field != std::wstring_view::npos) {
        auto origin = launch.substr(field + originField.size());
        origin = origin.substr(0, origin.find_first_of(L"\"^"));
        return origin == L"https://web.whatsapp.com";
    }
    const auto& attribution = toast->fields[1];
    return isWhatsAppAttribution(attribution.empty() ? toast->fields[2] : attribution);
}

struct ToastReplyCheck {
    std::optional<bool> available;
    std::chrono::steady_clock::time_point retryAfter{};
};

using ToastReplyChecks = std::map<NotificationKey, ToastReplyCheck>;

void identifyWhatsAppReply(AppNotification& entry, ToastReplyChecks& checks) {
    const bool desktop = whatsapp_reply::isDesktop(entry);
    if (!desktop && !isZen(entry)) return;
    auto& check = checks[entry.key()];
    const auto now = std::chrono::steady_clock::now();
    if (!check.available.has_value() && now >= check.retryAfter) {
        check.available = desktop ? whatsapp_reply::hasDesktopReply(entry) : isWhatsAppToast(entry);
        check.retryAfter = now + 5s;
    }
    const bool projectedAttribution = entry.reply == NotificationReply::WhatsAppZen;
    if (!check.available.value_or(projectedAttribution)) {
        entry.reply = NotificationReply::None;
    } else if (desktop) {
        entry.reply = NotificationReply::WhatsAppDesktop;
    } else {
        entry.source = L"WhatsApp Web";
        entry.reply = NotificationReply::WhatsAppZen;
    }
}

void readContent(ToastEntry& item, AppNotification& entry) {
    const auto app = acquire<AppInfo>([&](auto** output) { return item.get_AppInfo(output); });
    if (app) {
        entry.appId = notificationText([&](auto* text) { return app->get_AppUserModelId(text); }, 260);
        const auto display = acquire<AppDisplayInfo>([&](auto** output) { return app->get_DisplayInfo(output); });
        if (display) entry.source = notificationText([&](auto* text) { return display->get_DisplayName(text); }, 96);
    }

    if (entry.appId == L"Telegram.TelegramDesktop" || entry.appId.starts_with(L"Telegram.TelegramDesktop.")) {
        entry.reply = NotificationReply::Telegram;
    }

    const auto notification = acquire<Notification>([&](auto** output) { return item.get_Notification(output); });
    if (!notification) return;
    const auto visual = acquire<Visual>([&](auto** output) { return notification->get_Visual(output); });
    if (!visual) return;
    auto binding = acquire<Binding>([&](auto** output) {
        return withLiteral(L"ToastGeneric", [&](HSTRING name) { return visual->GetBinding(name, output); });
    });
    if (!binding) {
        const auto bindings = acquire<Bindings>([&](auto** output) { return visual->get_Bindings(output); });
        if (bindings) binding = acquire<Binding>([&](auto** output) { return bindings->GetAt(0, output); });
    }
    if (!binding) return;
    const auto text = acquire<VectorView<Text>>([&](auto** output) { return binding->GetTextElements(output); });
    UINT32 count{};
    if (!text || FAILED(text->get_Size(&count))) return;
    const bool zen = isZen(entry);
    for (UINT32 index = 0; index < std::min(count, 8u); ++index) {
        const auto value = acquire<Text>([&](auto** output) { return text->GetAt(index, output); });
        if (!value) continue;
        auto line = notificationText([&](auto* output) { return value->get_Text(output); }, entry.title.empty() ? 200 : 480);
        if (line.empty()) continue;
        // Gecko places the web origin after the title and message in its Windows toast.
        if (zen && index >= 2 && isWhatsAppAttribution(line)) {
            entry.reply = NotificationReply::WhatsAppZen;
            continue;
        }
        if (entry.title.empty()) {
            entry.title = std::move(line);
        } else if (entry.body.size() < 480) {
            if (!entry.body.empty()) entry.body += L" · ";
            entry.body += line;
            if (entry.body.size() >= 480) {
                entry.body.resize(480);
            }
        }
    }
}

using SystemNotifications = VectorView<ToastEntry>;

ComPtr<IAsyncInfo> asyncInfo(IUnknown& operation) {
    return acquire<IAsyncInfo>([&](auto** output) { return operation.QueryInterface(IID_PPV_ARGS(output)); });
}

ComPtr<SystemNotifications> currentNotifications(Listener& listener, std::stop_token stop) {
    const auto operation = acquire<AsyncOperation<SystemNotifications*>>([&](auto** output) {
        return listener.GetNotificationsAsync(Kinds::Toast, output);
    });
    if (!operation) return {};
    const auto info = asyncInfo(*operation);
    if (!info) return {};
    const auto deadline = std::chrono::steady_clock::now() + 1200ms;
    while (!stop.stop_requested() && std::chrono::steady_clock::now() < deadline) {
        AsyncStatus status{};
        if (FAILED(info->get_Status(&status))) return {};
        if (status == AsyncStatus::Completed) {
            return acquire<SystemNotifications>([&](auto** output) { return operation->GetResults(output); });
        }
        if (status != AsyncStatus::Started) return {};
        std::this_thread::sleep_for(15ms);
    }
    info->Cancel();
    return {};
}

std::vector<AppNotification> readInbox(SystemNotifications& notifications, std::vector<NotificationKey>& keys,
                                       ToastReplyChecks& checks, std::stop_token stop) {
    struct Candidate {
        ComPtr<ToastEntry> item;
        std::int64_t created;
        UINT32 id;
    };
    UINT32 count{};
    if (FAILED(notifications.get_Size(&count))) return {};
    std::vector<Candidate> candidates;
    for (UINT32 index = 0; index < count && !stop.stop_requested(); ++index) {
        auto item = acquire<ToastEntry>([&](auto** output) { return notifications.GetAt(index, output); });
        UINT32 id{};
        DateTime time{};
        if (item && SUCCEEDED(item->get_Id(&id)) && SUCCEEDED(item->get_CreationTime(&time))) {
            keys.push_back({id, time.ticks});
            candidates.push_back({std::move(item), time.ticks, id});
        }
    }
    std::ranges::sort(keys);
    std::erase_if(checks, [&](const auto& check) { return !std::ranges::binary_search(keys, check.first); });
    const auto end = candidates.begin() + std::min<std::size_t>(candidates.size(), 24);
    std::partial_sort(candidates.begin(), end, candidates.end(), [](const Candidate& a, const Candidate& b) {
        return a.created != b.created ? a.created > b.created : a.id > b.id;
    });
    std::vector<AppNotification> entries;
    entries.reserve(static_cast<std::size_t>(end - candidates.begin()));
    for (auto item = candidates.begin(); item != end && !stop.stop_requested(); ++item) {
        AppNotification entry;
        entry.id = item->id;
        entry.created = item->created;
        readContent(*item->item, entry);
        identifyWhatsAppReply(entry, checks);
        entries.push_back(std::move(entry));
    }
    return entries;
}

void removeNotifications(Listener& listener, std::span<const NotificationKey> keys, std::stop_token stop) {
    for (const auto& key : keys) {
        Access access{};
        if (stop.stop_requested() || FAILED(listener.GetAccessStatus(&access)) || access != Access::Allowed) return;
        const auto item = acquire<ToastEntry>([&](auto** output) { return listener.GetNotification(key.id, output); });
        DateTime created{};
        if (item && SUCCEEDED(item->get_CreationTime(&created)) && created.ticks == key.created) {
            listener.RemoveNotification(key.id);
        }
    }
}

NotificationSnapshot readSnapshot(Listener& listener, ToastReplyChecks& checks, std::stop_token stop) {
    Access access{};
    if (FAILED(listener.GetAccessStatus(&access))) return {NotificationStatus::Unavailable, {}};
    if (access == Access::Denied) return {NotificationStatus::Denied, {}};
    if (access != Access::Allowed) return {NotificationStatus::PermissionRequired, {}};

    const auto notifications = currentNotifications(listener, stop);
    if (!notifications) return {NotificationStatus::Unavailable, {}};
    // Permission may have changed while the system was gathering notifications.
    if (FAILED(listener.GetAccessStatus(&access)) || access != Access::Allowed) {
        return {NotificationStatus::PermissionRequired, {}};
    }
    NotificationSnapshot result{NotificationStatus::Ready, {}, {}};
    result.items = readInbox(*notifications, result.keys, checks, stop);
    return result;
}

} // namespace

struct NotificationInbox::State {
    mutable std::mutex mutex;
    std::condition_variable wake;
    bool refresh{};
    std::vector<NotificationKey> pending;
    std::shared_ptr<const NotificationSnapshot> latest = std::make_shared<NotificationSnapshot>();
    ComPtr<AsyncOperation<Access>> permission;
    ComPtr<IAsyncInfo> permissionInfo;
    std::jthread worker;

    ~State() { stop(); }

    void stop() {
        if (permissionInfo) permissionInfo->Cancel();
        permissionInfo.reset();
        permission.reset();
        if (worker.joinable()) {
            worker.request_stop();
            wake.notify_all();
            worker.join();
        }
        pending.clear();
        refresh = false;
    }

    void publish(NotificationSnapshot next) {
        const std::lock_guard lock(mutex);
        if (next != *latest) latest = std::make_shared<NotificationSnapshot>(std::move(next));
    }

    void poll(std::stop_token stop) {
        const HRESULT initialized = RoInitialize(RO_INIT_MULTITHREADED);
        if (FAILED(initialized)) {
            publish({NotificationStatus::Unavailable, {}});
            return;
        }
        {
            ComPtr<Listener> listener;
            ToastReplyChecks checks;
            while (!stop.stop_requested()) {
                if (!listener) listener = systemListener();
                std::vector<NotificationKey> actions;
                {
                    const std::lock_guard lock(mutex);
                    if (listener) actions.swap(pending);
                    refresh = false;
                }
                if (!actions.empty()) removeNotifications(*listener, actions, stop);
                auto result = listener ? readSnapshot(*listener, checks, stop) : NotificationSnapshot{NotificationStatus::Unavailable, {}};
                const bool ready = result.status == NotificationStatus::Ready;
                if (!ready) checks.clear();
                if (result.status == NotificationStatus::Unavailable) listener.reset();
                if (!stop.stop_requested()) publish(std::move(result));
                std::unique_lock lock(mutex);
                wake.wait_for(lock, ready ? 1000ms : 4500ms, [&] { return refresh || stop.stop_requested(); });
            }
        }
        RoUninitialize();
    }
};

NotificationInbox::NotificationInbox() : state_(std::make_unique<State>()) {}
NotificationInbox::~NotificationInbox() = default;

void NotificationInbox::setEnabled(bool enabled) {
    if (enabled == state_->worker.joinable()) return;
    if (enabled) {
        state_->publish({NotificationStatus::Loading, {}});
        state_->worker = std::jthread([state = state_.get()](std::stop_token stop) { state->poll(stop); });
    } else {
        state_->stop();
        state_->publish({});
    }
}

void NotificationInbox::requestAccess() {
    if (!state_->worker.joinable() || state_->permission) return;
    const auto listener = systemListener();
    if (!listener) {
        state_->publish({NotificationStatus::Unavailable, {}});
        return;
    }
    Access existing{};
    if (SUCCEEDED(listener->GetAccessStatus(&existing)) && existing == Access::Allowed) {
        return;
    }
    auto request = acquire<AsyncOperation<Access>>([&](auto** output) { return listener->RequestAccessAsync(output); });
    auto info = request ? asyncInfo(*request) : nullptr;
    if (!info) {
        state_->publish({NotificationStatus::Unavailable, {}});
        return;
    }
    state_->permission = std::move(request);
    state_->permissionInfo = std::move(info);
}

void NotificationInbox::checkPermissionRequest() {
    if (!state_->permissionInfo) return;
    AsyncStatus status{};
    const HRESULT result = state_->permissionInfo->get_Status(&status);
    if (SUCCEEDED(result) && status == AsyncStatus::Started) return;
    Access access{};
    if (SUCCEEDED(result) && status == AsyncStatus::Completed && SUCCEEDED(state_->permission->GetResults(&access))) {
        state_->publish({access == Access::Allowed ? NotificationStatus::Loading :
                         access == Access::Denied ? NotificationStatus::Denied : NotificationStatus::PermissionRequired, {}});
    } else {
        state_->publish({NotificationStatus::Unavailable, {}});
    }
    state_->permissionInfo.reset();
    state_->permission.reset();
    {
        const std::lock_guard lock(state_->mutex);
        state_->refresh = true;
    }
    state_->wake.notify_one();
}

void NotificationInbox::dismiss(std::span<const NotificationKey> keys) {
    const std::lock_guard lock(state_->mutex);
    if (state_->latest->status != NotificationStatus::Ready) return;
    for (const auto& key : keys) {
        if (state_->pending.size() >= 48) break;
        if (std::ranges::find(state_->latest->items, key, &AppNotification::key) != state_->latest->items.end() &&
            std::ranges::find(state_->pending, key) == state_->pending.end()) {
            state_->pending.push_back(key);
        }
    }
    if (state_->pending.empty()) return;
    state_->refresh = true;
    state_->wake.notify_one();
}

bool NotificationInbox::isCurrent(const AppNotification& notification) const {
    if (notification.isLocal() || !notification.id || notification.appId.empty()) return false;
    const auto listener = systemListener();
    Access access{};
    if (!listener || FAILED(listener->GetAccessStatus(&access)) || access != Access::Allowed) return false;
    const auto item = acquire<ToastEntry>([&](auto** output) { return listener->GetNotification(notification.id, output); });
    DateTime created{};
    if (!item || FAILED(item->get_CreationTime(&created)) || created.ticks != notification.created) return false;
    const auto app = acquire<AppInfo>([&](auto** output) { return item->get_AppInfo(output); });
    return app && notificationText([&](auto* text) { return app->get_AppUserModelId(text); }, 260) == notification.appId;
}

std::shared_ptr<const NotificationSnapshot> NotificationInbox::snapshot() const {
    if (state_->permission) {
        static const auto requesting = std::make_shared<NotificationSnapshot>(NotificationSnapshot{NotificationStatus::Requesting, {}});
        return requesting;
    }
    const std::lock_guard lock(state_->mutex);
    return state_->latest;
}

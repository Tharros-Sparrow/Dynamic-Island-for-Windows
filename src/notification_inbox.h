#pragma once

#include <compare>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

enum class NotificationStatus { Off, Requesting, Loading, PermissionRequired, Denied, Unavailable, Ready };

struct NotificationKey {
    std::uint32_t id{};
    std::int64_t created{};
    auto operator<=>(const NotificationKey&) const = default;
};

struct AppNotification {
    std::uint32_t id{};
    std::int64_t created{};
    std::wstring source;
    std::wstring title;
    std::wstring body;
    std::wstring appId;
    NotificationKey key() const { return {id, created}; }
    bool operator==(const AppNotification&) const = default;
};

struct NotificationSnapshot {
    NotificationStatus status{NotificationStatus::Off};
    std::vector<AppNotification> items;
    std::vector<NotificationKey> keys{};
    bool operator==(const NotificationSnapshot&) const = default;
};

class NotificationInbox {
public:
    NotificationInbox();
    ~NotificationInbox();

    void setEnabled(bool enabled);
    void requestAccess();
    void checkPermissionRequest();
    void dismiss(std::span<const NotificationKey> keys);
    std::shared_ptr<const NotificationSnapshot> snapshot() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

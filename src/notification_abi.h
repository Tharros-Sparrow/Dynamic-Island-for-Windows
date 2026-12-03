#pragma once

#include "winrt_abi.h"

namespace notification_abi {

using winrt_abi::AsyncOperation;

template<class T>
struct VectorView : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(UINT32, T**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(UINT32*) = 0;
};

struct DateTime { INT64 ticks; };

struct Text : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Text(HSTRING*) = 0;
};

struct Binding : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Template(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Template(HSTRING) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Language(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Language(HSTRING) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Hints(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTextElements(VectorView<Text>**) = 0;
};

struct Bindings : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(UINT32, Binding**) = 0;
};

struct Visual : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Language(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Language(HSTRING) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Bindings(Bindings**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetBinding(HSTRING, Binding**) = 0;
};

struct Notification : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_ExpirationTime(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ExpirationTime(IInspectable*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Visual(Visual**) = 0;
};

struct AppDisplayInfo : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DisplayName(HSTRING*) = 0;
};

struct AppInfo : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Id(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AppUserModelId(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DisplayInfo(AppDisplayInfo**) = 0;
};

struct ToastEntry : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Notification(Notification**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AppInfo(AppInfo**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Id(UINT32*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CreationTime(DateTime*) = 0;
};

enum class Access : INT32 { Unspecified, Allowed, Denied };
enum class Kinds : UINT32 { Toast = 1 };
struct EventToken { INT64 value; };

struct Listener : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RequestAccessAsync(AsyncOperation<Access>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAccessStatus(Access*) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NotificationChanged(IUnknown*, EventToken*) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NotificationChanged(EventToken) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNotificationsAsync(Kinds, AsyncOperation<VectorView<ToastEntry>*>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNotification(UINT32, ToastEntry**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearNotifications() = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveNotification(UINT32) = 0;
};

struct ListenerStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Current(Listener**) = 0;
};

inline constexpr GUID listenerStaticsId{0xff6123cf, 0x4386, 0x4aa3, {0xb7, 0x3d, 0xb8, 0x04, 0xe5, 0xb6, 0x3b, 0x23}};

} // namespace notification_abi

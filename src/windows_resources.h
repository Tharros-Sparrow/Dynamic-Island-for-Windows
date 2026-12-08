#pragma once

#include <roapi.h>
#include <winstring.h>

#include <memory>

struct ReleaseCom {
    void operator()(IUnknown* value) const noexcept { value->Release(); }
};

template<class T>
using ComPtr = std::unique_ptr<T, ReleaseCom>;

struct CloseWinHandle {
    void operator()(HANDLE value) const noexcept { CloseHandle(value); }
};

using WinHandle = std::unique_ptr<void, CloseWinHandle>;

struct DeleteHString {
    using pointer = HSTRING;
    void operator()(HSTRING value) const noexcept { WindowsDeleteString(value); }
};

using HString = std::unique_ptr<void, DeleteHString>;

template<class T>
ComPtr<T> acquireCom(auto get) {
    T* raw{};
    const auto result = get(&raw);
    ComPtr<T> value(raw);
    if (FAILED(result)) value.reset();
    return value;
}

class WinrtApartment {
public:
    explicit WinrtApartment(RO_INIT_TYPE mode = RO_INIT_MULTITHREADED) noexcept : result_(RoInitialize(mode)) {}
    ~WinrtApartment() { if (SUCCEEDED(result_)) RoUninitialize(); }
    WinrtApartment(const WinrtApartment&) = delete;
    WinrtApartment& operator=(const WinrtApartment&) = delete;

    explicit operator bool() const noexcept { return SUCCEEDED(result_); }

private:
    HRESULT result_;
};

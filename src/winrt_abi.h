#pragma once

#include <inspectable.h>
#include <winstring.h>

namespace winrt_abi {

// These interface prefixes match the Windows SDK's WinRT IDL on MSVC and MinGW.
template<class T>
struct AsyncOperation : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(IUnknown**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(T*) = 0;
};

} // namespace winrt_abi

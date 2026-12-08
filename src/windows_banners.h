#pragma once

#include <windows.h>

class WindowsBanners {
public:
    ~WindowsBanners();
    void update(bool suppress);
    void restore();

private:
    ULONGLONG nextScan_{};
    bool suppressing_{};
    bool restorePending_{};
};

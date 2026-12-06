#pragma once

#include <windows.h>

#include <string>

constexpr UINT replyRedrawMessage = WM_APP + 6;
constexpr UINT replySubmitMessage = WM_APP + 7;
constexpr UINT replyCancelMessage = WM_APP + 8;

struct ReplyEditorStyle {
    RECT bounds;
    const wchar_t* font;
    int fontSize;
    const wchar_t* placeholder;
    COLORREF background;
    COLORREF ink;
    COLORREF muted;
};

class NotificationReplyEditor {
public:
    NotificationReplyEditor() = default;
    ~NotificationReplyEditor();
    NotificationReplyEditor(const NotificationReplyEditor&) = delete;
    NotificationReplyEditor& operator=(const NotificationReplyEditor&) = delete;
    bool open(HWND owner, int textLimit);
    void close();
    void focus() const;
    void click(POINT point, UINT message, WPARAM buttons) const;
    HWND handle() const { return edit_; }
    std::wstring text() const;
    HBRUSH colors(HDC dc) const;
    void paint(HDC canvas, const ReplyEditorStyle& style);

private:
    static LRESULT CALLBACK subclass(HWND edit, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR context);

    HWND edit_{};
    HFONT font_{};
    int fontSize_{};
    const wchar_t* fontName_{};
    RECT bounds_{};
    COLORREF background_{};
    COLORREF ink_{};
    bool composing_{};
    bool redrawPending_{};
};

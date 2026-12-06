#include "notification_reply.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

NotificationReplyEditor::~NotificationReplyEditor() {
    close();
    if (font_) DeleteObject(font_);
}

bool NotificationReplyEditor::open(HWND owner, int textLimit) {
    close();
    edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_LEFT | ES_AUTOHSCROLL,
                            0, 0, 1, 1, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!edit_) return false;
    // The EDIT owns keyboard input and selection. Its pixels are printed into the layered island.
    const HRGN empty = CreateRectRgn(0, 0, 0, 0);
    if (!empty || !SetWindowRgn(edit_, empty, FALSE)) {
        if (empty) DeleteObject(empty);
        close();
        return false;
    }
    if (!SetWindowSubclass(edit_, subclass, 1, reinterpret_cast<DWORD_PTR>(this))) {
        close();
        return false;
    }
    if (font_) SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
    SendMessageW(edit_, EM_SETLIMITTEXT, textLimit, 0);
    SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    ShowWindow(edit_, SW_SHOWNA);
    return true;
}

void NotificationReplyEditor::close() {
    if (edit_) DestroyWindow(edit_);
    edit_ = nullptr;
    bounds_ = {};
    composing_ = false;
    redrawPending_ = false;
}

void NotificationReplyEditor::focus() const {
    if (edit_) SetFocus(edit_);
}

void NotificationReplyEditor::click(POINT point, UINT message, WPARAM buttons) const {
    if (!edit_ || IsRectEmpty(&bounds_)) return;
    focus();
    const LONG y = std::clamp(point.y, bounds_.top, bounds_.bottom - 1);
    SendMessageW(edit_, message, buttons, MAKELPARAM(point.x - bounds_.left, y - bounds_.top));
}

std::wstring NotificationReplyEditor::text() const {
    if (!edit_) return {};
    std::wstring text(GetWindowTextLengthW(edit_) + 1, L'\0');
    text.resize(GetWindowTextW(edit_, text.data(), static_cast<int>(text.size())));
    return text;
}

HBRUSH NotificationReplyEditor::colors(HDC dc) const {
    SetTextColor(dc, ink_);
    SetBkColor(dc, background_);
    SetDCBrushColor(dc, background_);
    return static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
}

void NotificationReplyEditor::paint(HDC canvas, const ReplyEditorStyle& style) {
    redrawPending_ = false;
    if (!edit_ || IsRectEmpty(&style.bounds)) return;
    background_ = style.background;
    ink_ = style.ink;
    if (!font_ || style.fontSize != fontSize_ || style.font != fontName_) {
        const auto font = CreateFontW(-style.fontSize, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, style.font);
        if (font) {
            SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
            if (font_) DeleteObject(font_);
            font_ = font;
            fontSize_ = style.fontSize;
            fontName_ = style.font;
        }
    }

    if (!EqualRect(&bounds_, &style.bounds)) {
        bounds_ = style.bounds;
        SetWindowPos(edit_, nullptr, bounds_.left, bounds_.top, bounds_.right - bounds_.left, bounds_.bottom - bounds_.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    }
    const int saved = SaveDC(canvas);
    if (!saved) return;
    IntersectClipRect(canvas, bounds_.left, bounds_.top, bounds_.right, bounds_.bottom);
    SetViewportOrgEx(canvas, bounds_.left, bounds_.top, nullptr);
    SendMessageW(edit_, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(canvas), PRF_CLIENT | PRF_ERASEBKGND);

    if (!composing_ && GetWindowTextLengthW(edit_) == 0) {
        RECT label{std::max(2, style.fontSize / 6), 0, bounds_.right - bounds_.left, bounds_.bottom - bounds_.top};
        SelectObject(canvas, font_ ? font_ : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(canvas, TRANSPARENT);
        SetTextColor(canvas, style.muted);
        DrawTextW(canvas, style.placeholder, -1, &label, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    GUITHREADINFO thread{};
    thread.cbSize = sizeof(thread);
    if (GetFocus() == edit_ && GetGUIThreadInfo(GetCurrentThreadId(), &thread) && thread.hwndCaret == edit_) {
        auto caret = thread.rcCaret;
        caret.right = std::max(caret.right, caret.left + 1);
        SetDCBrushColor(canvas, ink_);
        FillRect(canvas, &caret, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    RestoreDC(canvas, saved);
}

LRESULT CALLBACK NotificationReplyEditor::subclass(HWND edit, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR context) {
    auto& editor = *reinterpret_cast<NotificationReplyEditor*>(context);
    const HWND owner = GetParent(edit);
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(edit, subclass, id);
        editor.edit_ = nullptr;
        return DefSubclassProc(edit, message, wParam, lParam);
    }
    if (message == WM_IME_STARTCOMPOSITION) editor.composing_ = true;
    if (message == WM_IME_ENDCOMPOSITION) editor.composing_ = false;
    if (!editor.composing_ && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
        if (message == WM_KEYDOWN) {
            if (!(lParam & (1L << 30))) {
                SendMessageW(owner, wParam == VK_RETURN ? replySubmitMessage : replyCancelMessage, 0, 0);
            }
            return 0;
        }
        if (message == WM_CHAR) return 0;
    }
    if (message == WM_MOUSEWHEEL) return SendMessageW(owner, message, wParam, lParam);
    if (message == WM_KEYDOWN && wParam == 'A' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0) {
        SendMessageW(edit, EM_SETSEL, 0, -1);
        if (!editor.redrawPending_) editor.redrawPending_ = PostMessageW(owner, replyRedrawMessage, 0, 0) != FALSE;
        return 0;
    }
    if (message == WM_CHAR && wParam == 1) return 0;

    const auto result = DefSubclassProc(edit, message, wParam, lParam);
    switch (message) {
    case WM_MOUSEMOVE:
        if (!(wParam & MK_LBUTTON)) break;
        [[fallthrough]];
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
    case WM_KEYDOWN: case WM_CHAR: case WM_SETTEXT:
    case WM_PASTE: case WM_CUT: case WM_CLEAR: case WM_UNDO:
    case WM_SETFOCUS: case WM_KILLFOCUS:
    case WM_IME_COMPOSITION: case WM_IME_ENDCOMPOSITION:
        if (editor.edit_ == edit && !editor.redrawPending_) editor.redrawPending_ = PostMessageW(owner, replyRedrawMessage, 0, 0) != FALSE;
        break;
    }
    return result;
}

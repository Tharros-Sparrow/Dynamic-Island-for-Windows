let closeDraft;

const chatIdPattern = /^\d{3,32}(?:-\d{1,32})?@(?:c\.us|g\.us|lid|s\.whatsapp\.net)$/;
const editorSelector = 'footer [contenteditable="true"][role="textbox"]';

function chatId(value) {
    const id = typeof value === "string" ? value : value?._serialized;
    return typeof id === "string" && chatIdPattern.test(id) ? id : undefined;
}

function windowsTag(tag, seed) {
    // Continue Gecko's UTF-16 alert hash from the profile/origin prefix sent by the island.
    for (let index = 0; index < tag.length; ++index) {
        seed = Math.imul((seed << 5 | seed >>> 27) ^ tag.charCodeAt(index), 0x9e3779b9);
    }
    return String(seed >>> 0).padStart(10, "0");
}

async function notificationChat(request) {
    const registration = await navigator.serviceWorker?.getRegistration(location.href);
    const notifications = await registration?.getNotifications();
    const matches = notifications?.filter(notice => notice.tag && notice.title === request.title &&
        notice.body === request.preview && windowsTag(notice.tag, request.tagSeed) === request.toastTag);
    if (matches?.length !== 1) return;
    const [notice] = matches;
    const tagged = chatId(notice.tag);
    const explicit = chatId(notice.data?.chatId);
    if (tagged && explicit && tagged !== explicit) return;
    return explicit ?? tagged;
}

function visibleEditors(root) {
    return [...root.querySelectorAll(editorSelector)].filter(editor => editor.getClientRects().length);
}

function openChat() {
    const roots = document.querySelectorAll("#main");
    if (roots.length !== 1) return;
    const [main] = roots;
    const editors = visibleEditors(main);
    if (editors.length !== 1) return;
    const header = main.querySelector('header [data-testid="conversation-info-header-chat-title"]') ??
        main.querySelector('header span[dir="auto"][title]');
    const title = header?.textContent.trim();
    if (!title) return;
    const ids = new Set();
    for (const message of main.querySelectorAll("[data-id]")) {
        const prefix = /^(?:true|false)_([^_]+)_/.exec(message.getAttribute("data-id"));
        if (prefix) ids.add(prefix[1]);
    }
    if (ids.size !== 1) return;
    const [id] = ids;
    return { id: chatId(id), title, main, editor: editors[0] };
}

function sendButton(main) {
    const buttons = new Set([...main.querySelectorAll('footer [data-icon="send"], footer [data-icon="send-filled"], footer [data-icon="wds-ic-send-filled"]')]
        .map(icon => icon.closest("button"))
        .filter(button => button && !button.disabled && button.getAttribute("aria-disabled") !== "true" && button.getClientRects().length));
    return buttons.size === 1 ? [...buttons][0] : undefined;
}

function waitForSendButton(main, expires) {
    if (sendButton(main) || typeof MutationObserver !== "function" || Date.now() >= expires) return;
    return new Promise(resolve => {
        const observer = new MutationObserver(() => {
            if (sendButton(main)) done();
        });
        const timer = setTimeout(done, Math.min(1000, expires - Date.now()));
        function done() {
            clearTimeout(timer);
            observer.disconnect();
            resolve();
        }
        observer.observe(main, { childList: true, subtree: true, attributes: true,
            attributeFilter: ["disabled", "aria-disabled", "data-icon"] });
    });
}

async function sendVerified(request) {
    const timeoutAt = Math.max(0, request.expires - Date.now());
    if (!timeoutAt) return "fallback";
    let timer;
    const deadline = new Promise(resolve => { timer = setTimeout(resolve, timeoutAt); });
    let destination;
    try {
        destination = await Promise.race([notificationChat(request), deadline]);
    } catch {
        return "fallback";
    } finally {
        clearTimeout(timer);
    }
    if (!destination || Date.now() >= request.expires) return "fallback";
    const chat = openChat();
    if (chat?.id !== destination || chat.title !== request.title) return "fallback";
    const { editor, main } = chat;
    if (editor.innerText.trim() || editor.querySelector("img")) return "fallback";
    const text = request.text.replace(/\r\n/g, "\n");
    const before = document.activeElement;
    editor.focus({ preventScroll: true });
    const focused = openChat();
    if (document.activeElement !== editor || focused?.id !== destination || focused?.title !== chat.title || focused?.editor !== editor ||
        Date.now() >= request.expires || editor.innerText.trim() || editor.querySelector("img")) return "fallback";
    if (!document.execCommand("insertText", false, text)) return editor.innerText.trim() ? "prepared" : "fallback";

    // Let WhatsApp update its composer, then recheck its destination and the exact message before clicking Send.
    await waitForSendButton(main, request.expires);
    const current = openChat();
    if (Date.now() >= request.expires || current?.id !== destination || current?.title !== chat.title || current?.editor !== editor ||
        editor.innerText.replace(/\r\n/g, "\n").trimEnd() !== text.trimEnd()) return "prepared";
    const button = sendButton(main);
    if (!button) return "prepared";
    button.click();
    if (before && before !== editor && before.isConnected && document.activeElement === editor) before.focus({ preventScroll: true });
    return "submitted";
}

function showDraft(draft) {
    closeDraft?.();
    const english = draft.english;
    const host = document.createElement("div");
    const root = host.attachShadow({ mode: "closed" });
    const style = document.createElement("style");
    style.textContent = `
        :host { all: initial; position: fixed; right: 16px; bottom: 88px; z-index: 2147483647; }
        section { background: #192a26; color: #f0fff7; border: 1px solid #4d7161; border-radius: 12px;
            box-shadow: 0 8px 28px #0007; padding: 14px; width: min(320px, calc(100vw - 64px));
            font: 14px/1.45 system-ui, sans-serif; }
        h2 { font-size: 15px; margin: 0 28px 8px 0; overflow-wrap: anywhere; }
        p { margin: 6px 0; }
        textarea { box-sizing: border-box; width: 100%; min-height: 64px; resize: vertical; font: inherit;
            color: inherit; background: #10201c; border: 1px solid #4d7161; border-radius: 6px; padding: 6px; }
        button { border: 0; border-radius: 6px; padding: 6px 10px; cursor: pointer; font: inherit;
            background: #94dcc0; color: #122a20; }
        .close { position: absolute; top: 8px; right: 8px; background: transparent; color: inherit; }
        .status { color: #f5d894; }
    `;

    const panel = document.createElement("section");
    const heading = document.createElement("h2");
    heading.textContent = (english ? "Reply to notification from " : "Ответ на уведомление от ") + (draft.title || "WhatsApp Web");
    const help = document.createElement("p");
    const needsReview = draft.status === "prepared" || draft.status === "unconfirmed";
    help.textContent = needsReview
        ? (english ? "Check the open chat before sending again. The draft may already be in the message field." :
            "Проверьте открытый чат перед повторной отправкой. Черновик мог остаться в поле сообщения.")
        : (english ? "Open the intended chat, then insert your draft and send it in WhatsApp." :
            "Откройте нужный чат, затем вставьте черновик и отправьте его в WhatsApp.");
    const text = document.createElement("textarea");
    text.readOnly = true;
    text.value = draft.text;
    text.setAttribute("aria-label", english ? "Draft" : "Черновик");
    const insert = document.createElement("button");
    insert.type = "button";
    insert.textContent = english ? "Insert in open chat" : "Вставить в открытый чат";
    const status = document.createElement("p");
    status.className = "status";
    status.setAttribute("role", "status");
    const dismiss = document.createElement("button");
    dismiss.type = "button";
    dismiss.className = "close";
    dismiss.textContent = "×";
    dismiss.setAttribute("aria-label", english ? "Close" : "Закрыть");

    const timeout = setTimeout(close, Math.max(0, draft.expires - Date.now()));
    function close() {
        clearTimeout(timeout);
        host.remove();
        closeDraft = undefined;
    }

    dismiss.addEventListener("click", close);
    insert.addEventListener("click", event => {
        if (!event.isTrusted) return;
        const main = document.querySelector("#main");
        const editors = main ? visibleEditors(main) : [];
        if (editors.length !== 1) {
            status.textContent = english ? "Open a WhatsApp chat first." : "Сначала откройте чат WhatsApp.";
            return;
        }
        const [editor] = editors;
        if (editor.innerText.trim() || editor.querySelector("img")) {
            status.textContent = english ? "The message field already contains a draft." : "В поле сообщения уже есть черновик.";
            return;
        }
        editor.focus();
        if (document.activeElement === editor && document.execCommand("insertText", false, text.value.replace(/\r\n/g, "\n"))) {
            close();
        } else {
            status.textContent = english ? "Copy the draft and paste it into the chat." : "Скопируйте черновик и вставьте его в чат.";
            text.select();
        }
    });

    panel.append(heading, dismiss, help, text);
    if (!needsReview) panel.append(insert, status);
    root.append(style, panel);
    document.documentElement.append(host);
    closeDraft = close;
}

browser.runtime.onMessage.addListener((message, sender) => {
    if (sender.id !== browser.runtime.id || !message) return;
    if (message.type === "whatsapp-can-send") return Promise.resolve(true);
    if (Date.now() >= message.expires) return;
    if (message.type === "whatsapp-send") return sendVerified(message);
    if (message.type === "whatsapp-draft") {
        showDraft(message);
        return Promise.resolve(true);
    }
});

void browser.runtime.sendMessage({ type: "whatsapp-ready" });

let closeDraft;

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
    help.textContent = english ? "Open the intended chat, then insert your draft and send it in WhatsApp." :
        "Откройте нужный чат, затем вставьте черновик и отправьте его в WhatsApp.";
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
        const editors = [...document.querySelectorAll('#main footer [contenteditable="true"][role="textbox"]')]
            .filter(editor => editor.getClientRects().length);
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

    panel.append(heading, dismiss, help, text, insert, status);
    root.append(style, panel);
    document.documentElement.append(host);
    closeDraft = close;
}

browser.runtime.onMessage.addListener((message, sender) => {
    if (sender.id !== browser.runtime.id || message?.type !== "whatsapp-draft" || Date.now() >= message.expires) return;
    showDraft(message);
    return Promise.resolve(true);
});

void browser.runtime.sendMessage({ type: "whatsapp-ready" });

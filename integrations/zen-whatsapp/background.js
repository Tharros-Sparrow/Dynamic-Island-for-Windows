const whatsApp = "https://web.whatsapp.com/";
const draftLifetime = 5 * 60 * 1000;
let port;
let pending;
let requests = Promise.resolve();

function clearPending(request) {
    if (pending !== request) return;
    clearTimeout(request.timeout);
    pending = undefined;
}

async function deliver(tabId) {
    const request = pending;
    if (!request || request.tabId !== tabId || request.delivering) return;
    request.delivering = true;
    try {
        const received = await browser.tabs.sendMessage(tabId, request.draft, { frameId: 0 });
        if (received) clearPending(request);
    } catch {
        // A newly opened tab asks again when the content script starts.
    } finally {
        request.delivering = false;
    }
}

async function openDraft(message) {
    if (typeof message?.title !== "string" || message.title.length > 200 ||
        typeof message.text !== "string" || message.text.length > 2000 || !message.text.trim()) return;

    const request = {
        draft: { type: "whatsapp-draft", title: message.title, text: message.text, english: message.english === true, expires: Date.now() + draftLifetime }
    };
    if (pending) clearPending(pending);
    pending = request;
    request.timeout = setTimeout(() => clearPending(request), draftLifetime);

    const tabs = await browser.tabs.query({ url: `${whatsApp}*` });
    if (pending !== request) return;
    if (tabs.length === 1 && /^\d{10}$/.test(message.toastTag) && Number.isInteger(message.tagSeed) &&
        message.tagSeed >= 0 && message.tagSeed <= 0xffffffff && typeof message.preview === "string" && message.preview) {
        const tabId = tabs[0].id;
        const supported = await browser.tabs.sendMessage(tabId, { type: "whatsapp-can-send" }, { frameId: 0 }).catch(() => false);
        let timeout;
        const result = supported === true ? await Promise.race([browser.tabs.sendMessage(tabId, {
            ...request.draft, type: "whatsapp-send", preview: message.preview, toastTag: message.toastTag,
            tagSeed: message.tagSeed, expires: Date.now() + 5000
        }, { frameId: 0 }).catch(() => "unconfirmed"), new Promise(resolve => {
            timeout = setTimeout(() => resolve("unconfirmed"), 6000);
        })]).finally(() => clearTimeout(timeout)) : "fallback";
        if (result === "submitted") {
            clearPending(request);
            return;
        }
        if (result === "prepared" || result === "unconfirmed") request.draft.status = result;
    }
    if (pending !== request) return;
    tabs.sort((left, right) => (right.lastAccessed ?? 0) - (left.lastAccessed ?? 0));
    const tab = tabs[0] ?? await browser.tabs.create({ url: whatsApp, active: true });
    if (pending !== request) return;
    request.tabId = tab.id;
    await browser.tabs.update(tab.id, { active: true });
    await browser.windows.update(tab.windowId, { focused: true });
    await deliver(tab.id);
}

browser.runtime.onMessage.addListener((message, sender) => {
    if (message?.type !== "whatsapp-ready" || sender.id !== browser.runtime.id || sender.frameId !== 0 ||
        !sender.url?.startsWith(whatsApp) || !sender.tab) return;
    void deliver(sender.tab.id);
});

browser.tabs.onUpdated.addListener((tabId, change) => {
    if (change.status === "complete") void deliver(tabId);
});

function connect() {
    if (port) return;
    const connection = browser.runtime.connectNative("com.dynamic_island.whatsapp_reply");
    port = connection;
    void browser.browserAction.setBadgeText({ text: "" });
    connection.onMessage.addListener(message => {
        requests = requests.then(() => openDraft(message)).catch(() => browser.browserAction.setBadgeText({ text: "!" }));
    });
    connection.onDisconnect.addListener(() => {
        if (port !== connection) return;
        port = undefined;
        void browser.browserAction.setBadgeText({ text: "!" });
    });
}

browser.browserAction.onClicked.addListener(connect);
connect();

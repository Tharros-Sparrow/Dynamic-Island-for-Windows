#pragma once

#include <array>

enum class Language { Russian, English };

struct InterfaceText {
    const wchar_t* sound;
    const wchar_t* settings;
    const wchar_t* openIsland;
    const wchar_t* quit;
    const wchar_t* minimized;
    const wchar_t* noMinimized;
    const wchar_t* pinWindow;
    const wchar_t* unpinWindow;
    const wchar_t* pinPanel;
    const wchar_t* unpinPanel;
    const wchar_t* color;
    const wchar_t* textColor;
    const wchar_t* opacity;
    std::array<const wchar_t*, 3> settingsPages;
    const wchar_t* moveIsland;
    const wchar_t* moveIslandHint;
    const wchar_t* resizeIsland;
    const wchar_t* resizeIslandHint;
    const wchar_t* font;
    const wchar_t* fontSample;
    const wchar_t* back;
    const wchar_t* automatic;
    const wchar_t* automaticColor;
    const wchar_t* theme;
    const wchar_t* customTheme;
    const wchar_t* themeTextColor;
    std::array<const wchar_t*, 3> colorChannels;
    const wchar_t* appDisplay;
    std::array<const wchar_t*, 2> windowModes;
    std::array<const wchar_t*, 2> windowModeNames;
    const wchar_t* language;
    const wchar_t* autoMinimize;
    const wchar_t* showMixer;
    const wchar_t* showCompact;
    const wchar_t* noOutput;
    const wchar_t* noAudioApps;
    const wchar_t* masterVolume;
    const wchar_t* systemSounds;
    const wchar_t* appPrefix;
    const wchar_t* unnamedSession;
    const wchar_t* createWindowError;
    const wchar_t* launchError;
    const wchar_t* drawingError;
    const wchar_t* media;
    const wchar_t* noMedia;
    const wchar_t* untitledTrack;
    const wchar_t* previousTrack;
    const wchar_t* play;
    const wchar_t* pause;
    const wchar_t* nextTrack;
    const wchar_t* notifications;
    const wchar_t* notificationsOff;
    const wchar_t* notificationsEmpty;
    const wchar_t* notificationsRequesting;
    const wchar_t* notificationsLoading;
    const wchar_t* notificationsDenied;
    const wchar_t* notificationsUnavailable;
    const wchar_t* enableNotifications;
    const wchar_t* disableNotifications;
    const wchar_t* windowsSettings;
    const wchar_t* windowsApp;
    const wchar_t* quietNotifications;
    const wchar_t* mutedNotifications;
    const wchar_t* notificationBellHint;
    const wchar_t* clearNotifications;
    const wchar_t* dismissNotification;
    const wchar_t* openNotificationApp;
    const wchar_t* openNotificationFailed;
    const wchar_t* wirelessDevice;
    const wchar_t* hideWindowsBanners;
    const wchar_t* batteryLow;
    const wchar_t* batteryCritical;
    const wchar_t* chargeDevice;
    const wchar_t* dismiss;
    const wchar_t* spotifySave;
    const wchar_t* spotifyRemove;
    const wchar_t* yandexLike;
    const wchar_t* yandexUnlike;
    const wchar_t* spotifyToggleFavorite;
    const wchar_t* yandexToggleFavorite;
    const wchar_t* favoritePending;
    const wchar_t* favoriteSent;
    const wchar_t* favoriteUnavailable;
    const wchar_t* replyInZen;
    const wchar_t* replyOpenZen;
    const wchar_t* replyCancel;
    const wchar_t* replyZenUnavailable;
    const wchar_t* replyToTelegram;
    const wchar_t* replyLabel;
    const wchar_t* replySend;
    const wchar_t* replyTelegramUnavailable;
    const wchar_t* replyPlaceholder;
    const wchar_t* replyFailed;
    const wchar_t* replyWhatsAppDesktopUnavailable;
};

inline const InterfaceText& interfaceText(Language language) {
    static constexpr InterfaceText russian{
        L"Звук", L"Настройки", L"Открыть остров", L"Выход",
        L"Свёрнутые", L"Свёрнутых окон нет",
        L"Оставить окно открытым", L"Снять закрепление", L"Закрепить панель", L"Открепить панель",
        L"Цвет фона", L"Цвет текста", L"Непрозрачность фона",
        {L"Размер и положение", L"Оформление", L"Общие"},
        L"Перетащить остров", L"Отпустите у любого края экрана.",
        L"Изменить размер", L"Потяните ручку влево или вправо.",
        L"Шрифт", L"Пример текста", L"Назад", L"Авто", L"Автоматический цвет",
        L"Тема", L"Свои цвета", L"Цвет темы",
        {L"Красный", L"Зелёный", L"Синий"}, L"Отображение приложений",
        {L"Название и иконка приложения", L"Только иконка приложения"},
        {L"Название и иконка", L"Только иконка"},
        L"Язык", L"Автосворачивание окон", L"Показывать микшер", L"Компактный режим", L"Устройство вывода звука недоступно",
        L"Нет приложений со звуком", L"Общая громкость", L"Системные звуки", L"Приложение ", L"Аудиосеанс",
        L"Не удалось создать окно острова.", L"Не удалось запустить остров окон.", L"Не удалось инициализировать отрисовку.",
        L"Медиа", L"Нет активного воспроизведения", L"Трек без названия",
        L"Предыдущий трек", L"Воспроизвести", L"Пауза", L"Следующий трек",
        L"Уведомления", L"Разрешите доступ, чтобы видеть уведомления приложений Windows.",
        L"Пока нет уведомлений из Windows.", L"Подтвердите доступ в Windows.",
        L"Загружаем уведомления…", L"Проверьте разрешение на уведомления в параметрах Windows.",
        L"Windows не предоставила доступ к списку уведомлений.",
        L"Разрешить доступ", L"Отключить", L"Параметры Windows", L"Приложение Windows",
        L"Не беспокоить", L"Заглушено", L"Двойной щелчок переключает режим «Не беспокоить».",
        L"Очистить список", L"Убрать из центра уведомлений Windows", L"Открыть приложение",
        L"Windows не смогла открыть приложение.", L"Беспроводное устройство", L"Баннеры только в острове",
        L"Низкий заряд", L"Критически низкий заряд", L"Зарядите устройство", L"Закрыть уведомление",
        L"Добавить в любимые треки Spotify", L"Удалить из любимых треков Spotify",
        L"Поставить лайк в Яндекс Музыке", L"Убрать лайк в Яндекс Музыке",
        L"Переключить отметку в Spotify", L"Переключить лайк в Яндекс Музыке",
        L"Ожидаем подтверждения плеера…", L"Команда передана плееру. Отметку можно проверить в плеере.",
        L"Управление отметкой недоступно для текущего трека.",
        L"Ответить в WhatsApp", L"Отправить через Zen", L"Отмена",
        L"Откройте Zen и подключите расширение Dynamic Island · WhatsApp. Черновик можно передать повторно.",
        L"Ответить в Telegram", L"Ответить", L"Отправить",
        L"Быстрый ответ недоступен. Проверьте, что Telegram работает и в исходном уведомлении Windows есть поле ответа.",
        L"Сообщение…", L"Не удалось отправить. Черновик сохранён.",
        L"Быстрый ответ недоступен. Проверьте WhatsApp Desktop и попробуйте ответить на свежее уведомление."
    };
    static constexpr InterfaceText english{
        L"Sound", L"Settings", L"Open island", L"Exit",
        L"Minimized", L"No minimized windows",
        L"Keep window open", L"Unpin window", L"Pin panel open", L"Unpin panel",
        L"Background color", L"Text color", L"Background opacity",
        {L"Size and position", L"Appearance", L"General"},
        L"Move island", L"Drop near any screen edge.",
        L"Resize island", L"Drag the handle left or right.",
        L"Font", L"Text preview", L"Back", L"Auto", L"Automatic color",
        L"Theme", L"Custom colors", L"Theme color",
        {L"Red", L"Green", L"Blue"}, L"App display",
        {L"Application name and icon", L"Application icon only"},
        {L"Name and icon", L"Icon only"},
        L"Language", L"Auto-minimize windows", L"Show volume mixer", L"Compact mode", L"No audio output available",
        L"No apps with audio", L"Master volume", L"System sounds", L"Application ", L"Audio session",
        L"Could not create the island window.", L"Could not start the island.", L"Could not initialize rendering.",
        L"Media", L"No active playback", L"Untitled track",
        L"Previous track", L"Play", L"Pause", L"Next track",
        L"Notifications", L"Allow access to see notifications from Windows apps.",
        L"No Windows notifications available.", L"Confirm access in Windows.", L"Loading notifications…",
        L"Check notification access in Windows Settings.", L"Windows could not provide the notification list.",
        L"Allow access", L"Turn off", L"Windows Settings", L"Windows app",
        L"Do not disturb", L"Muted", L"Double-click to toggle Do not disturb.",
        L"Clear list", L"Dismiss from Windows Notification Center", L"Open app",
        L"Windows could not open the app.", L"Wireless device", L"Show banners only in the island",
        L"Low battery", L"Critical battery", L"Charge your device", L"Dismiss notification",
        L"Add to Spotify Liked Songs", L"Remove from Spotify Liked Songs",
        L"Like in Yandex Music", L"Remove like in Yandex Music",
        L"Toggle Liked Songs in Spotify", L"Toggle like in Yandex Music",
        L"Waiting for the player to confirm…", L"Command sent. Check the favorite state in the player.",
        L"Favorite control is unavailable for the current track.",
        L"Reply in WhatsApp", L"Send via Zen", L"Cancel",
        L"Open Zen and connect the Dynamic Island · WhatsApp extension. You can try transferring your draft again.",
        L"Reply in Telegram", L"Reply", L"Send",
        L"Quick reply is unavailable. Check that Telegram is running and the original Windows notification has a reply field.",
        L"Message…", L"Couldn’t send. Draft kept.",
        L"Quick reply is unavailable. Check WhatsApp Desktop and try replying to a new notification."
    };
    return language == Language::English ? english : russian;
}

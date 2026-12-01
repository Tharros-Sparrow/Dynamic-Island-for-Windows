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
    const wchar_t* size;
    std::array<const wchar_t*, 3> settingsPages;
    const wchar_t* edge;
    std::array<const wchar_t*, 2> edges;
    const wchar_t* alignment;
    std::array<const wchar_t*, 3> alignments;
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
};

inline const InterfaceText& interfaceText(Language language) {
    static constexpr InterfaceText russian{
        L"Звук", L"Настройки", L"Открыть остров", L"Выход",
        L"Свёрнутые", L"Свёрнутых окон нет",
        L"Оставить окно открытым", L"Снять закрепление", L"Закрепить панель", L"Открепить панель",
        L"Цвет фона", L"Цвет текста", L"Непрозрачность фона", L"Размер острова",
        {L"Размер и положение", L"Оформление", L"Общие"},
        L"Край экрана", {L"Сверху", L"Снизу"},
        L"Выравнивание", {L"Слева", L"По центру", L"Справа"},
        L"Шрифт", L"Пример текста", L"Назад", L"Авто", L"Автоматический цвет",
        L"Тема", L"Свои цвета", L"Цвет темы",
        {L"Красный", L"Зелёный", L"Синий"}, L"Отображение приложений",
        {L"Название и иконка приложения", L"Только иконка приложения"},
        {L"Название и иконка", L"Только иконка"},
        L"Язык", L"Автосворачивание окон", L"Показывать микшер", L"Компактный режим", L"Устройство вывода звука недоступно",
        L"Нет приложений со звуком", L"Общая громкость", L"Системные звуки", L"Приложение ", L"Аудиосеанс",
        L"Не удалось создать окно острова.", L"Не удалось запустить остров окон.", L"Не удалось инициализировать отрисовку.",
        L"Медиа", L"Нет активного воспроизведения", L"Трек без названия",
        L"Предыдущий трек", L"Воспроизвести", L"Пауза", L"Следующий трек"
    };
    static constexpr InterfaceText english{
        L"Sound", L"Settings", L"Open island", L"Exit",
        L"Minimized", L"No minimized windows",
        L"Keep window open", L"Unpin window", L"Pin panel open", L"Unpin panel",
        L"Background color", L"Text color", L"Background opacity", L"Island size",
        {L"Size and position", L"Appearance", L"General"},
        L"Screen edge", {L"Top", L"Bottom"}, L"Alignment", {L"Left", L"Center", L"Right"},
        L"Font", L"Text preview", L"Back", L"Auto", L"Automatic color",
        L"Theme", L"Custom colors", L"Theme color",
        {L"Red", L"Green", L"Blue"}, L"App display",
        {L"Application name and icon", L"Application icon only"},
        {L"Name and icon", L"Icon only"},
        L"Language", L"Auto-minimize windows", L"Show volume mixer", L"Compact mode", L"No audio output available",
        L"No apps with audio", L"Master volume", L"System sounds", L"Application ", L"Audio session",
        L"Could not create the island window.", L"Could not start the island.", L"Could not initialize rendering.",
        L"Media", L"No active playback", L"Untitled track",
        L"Previous track", L"Play", L"Pause", L"Next track"
    };
    return language == Language::English ? english : russian;
}

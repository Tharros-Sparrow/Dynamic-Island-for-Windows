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
    const wchar_t* opacity;
    const wchar_t* size;
    std::array<const wchar_t*, 3> sizes;
    const wchar_t* windowDisplay;
    std::array<const wchar_t*, 2> windowModes;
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
};

inline const InterfaceText& interfaceText(Language language) {
    static constexpr InterfaceText russian{
        L"Звук", L"Настройки", L"Открыть остров", L"Выход",
        L"Свёрнутые", L"Свёрнутых окон нет",
        L"Оставить окно открытым", L"Снять закрепление", L"Закрепить панель", L"Открепить панель",
        L"Цвет окна", L"Непрозрачность фона",
        L"Размер острова", {L"Малый", L"Средний", L"Большой"}, L"Отображение окон",
        {L"Название и иконка приложения", L"Только иконка приложения"},
        L"Язык", L"Автосворачивание окон", L"Показывать микшер", L"Компактный режим", L"Устройство вывода звука недоступно",
        L"Нет приложений со звуком", L"Общая громкость", L"Системные звуки", L"Приложение ", L"Аудиосеанс",
        L"Не удалось создать окно острова.", L"Не удалось запустить остров окон.", L"Не удалось инициализировать отрисовку."
    };
    static constexpr InterfaceText english{
        L"Sound", L"Settings", L"Open island", L"Exit",
        L"Minimized", L"No minimized windows",
        L"Keep window open", L"Unpin window", L"Pin panel open", L"Unpin panel",
        L"Window color", L"Background opacity",
        L"Island size", {L"Small", L"Medium", L"Large"}, L"Window display",
        {L"Application name and icon", L"Application icon only"},
        L"Language", L"Auto-minimize windows", L"Show volume mixer", L"Compact mode", L"No audio output available",
        L"No apps with audio", L"Master volume", L"System sounds", L"Application ", L"Audio session",
        L"Could not create the island window.", L"Could not start the island.", L"Could not initialize rendering."
    };
    return language == Language::English ? english : russian;
}

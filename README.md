# Dynamic Island for Windows

![Windows](https://img.shields.io/badge/Platform-Windows-0078D4)
![C++20](https://img.shields.io/badge/Language-C%2B%2B20-00599C)
![CMake](https://img.shields.io/badge/Build-CMake-419D58)

[English](#english) · [Русский](#русский)

[Download the app · Скачать приложение](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases) · [Download source code · Скачать исходный код](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/archive/refs/heads/main.zip)

## English

### Overview

Dynamic Island for Windows is a desktop utility inspired by Apple's Dynamic Island. It opens a customizable panel at the top of each monitor, where you can restore minimized windows and control volume.

### Features

- **Window management.** The **Minimized** tab lists supported minimized windows on the selected monitor. The utility hides their buttons on the Windows taskbar while it is running.
- **Compact mode.** A small strip shows the number of minimized windows on each monitor. It hides during fullscreen use. **Compact mode** is on by default and can be turned off in Settings.
- **Automatic minimization.** This is off by default. Enable **Auto-minimize windows** in Settings to minimize background windows automatically. Use the pin icon to keep a window open. Turning the option off restores the windows automatically minimized by the island.
- **Volume mixer.** Adjust the master volume of the default output device and the volume of applications with audio sessions on that device.
- **Appearance and language.** Change the color, background opacity, and panel size. Choose between names with icons and icons only, and show or hide the mixer. The interface starts in Russian. To switch to English, open **Настройки → Язык** and choose **English**. Settings are stored in `%LOCALAPPDATA%\Dynamic-Island-for-Windows\settings.ini`.

### Download and run

Download **Dynamic-Island-for-Windows-x64.zip** from **Assets** on the [Releases page](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases). Extract the archive and run `Dynamic-Island-for-Windows.exe`. No installation is required. Some older builds include `libwinpthread-1.dll`. Keep it beside the executable if present.

To download the source for a specific version, choose **Source code (zip)** in that release. [About GitHub releases](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases)

### Controls

- Hover near the top center of a monitor or click the compact strip to open the island. You can also press **Ctrl+Alt+Space** or click the notification area icon.
- Click the lock icon in the header to keep the panel open when the pointer leaves or another window takes focus. Click it again to unpin. Collapsing the panel clears the pin. Fullscreen use collapses a pinned panel on that monitor.
- Click a window row or icon to switch to that window. Open the settings using the gear icon.
- With the panel focused, use the **arrow keys** to select a window and **Enter** to switch to it. **Tab** switches between the window list and the mixer when the mixer is enabled. **Ctrl+,** toggles Settings, and **Esc** closes Settings or the panel.
- To quit, right-click the notification area icon and choose **Exit**. The app restores taskbar buttons it managed and opens the windows it automatically minimized.

### Build from source

You need Windows 10 or 11, CMake 3.20 or newer, and a C++20 toolchain. Run the build commands from the repository root.

```powershell
git clone https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows.git
Set-Location Dynamic-Island-for-Windows
```

#### MinGW-w64

Make sure CMake, Ninja, and the MinGW-w64 tools (`g++` and `windres`) are on your `PATH`.

```powershell
cmake -S . -B build/mingw -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++ -DCMAKE_RC_COMPILER=windres
cmake --build build/mingw
```

The executable is in `build/mingw`. CMake copies `libwinpthread-1.dll` beside it when the toolchain provides the DLL.

#### MSVC 2022

Use CMake 3.21 or newer for the Visual Studio 2022 generator. Install Visual Studio 2022 or Build Tools for Visual Studio 2022 with the **Desktop development with C++** workload and the Windows SDK. [CMake generator documentation](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html)

```powershell
cmake -S . -B build/msvc -G "Visual Studio 17 2022" -A x64
cmake --build build/msvc --config Release
```

The executable is in `build/msvc/Release`.

#### Package and publish a release

After the MSVC build above, create a portable Windows x64 ZIP locally.

```powershell
cpack --config build/msvc/CPackConfig.cmake -C Release -B dist -D CPACK_PACKAGE_FILE_NAME=Dynamic-Island-for-Windows-x64
```

The package is `dist/Dynamic-Island-for-Windows-x64.zip`. You can attach it to a release manually or let GitHub Actions build and publish it. For automatic publishing, commit your changes on `main`, then push the branch and a new version tag. For example, if `v0.2.0` is unused, run the following commands.

```powershell
git push origin main
git tag v0.2.0
git push origin v0.2.0
```

The **Windows release** workflow attaches the ZIP to the matching GitHub release. GitHub adds the source archives for that tag. [About GitHub releases](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases)

### Project status and feedback

The project is in early development. When reporting a bug, include your Windows version and the steps to reproduce it. [GitHub Issues](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/issues)

An independent project by [Tharros-Sparrow](https://github.com/Tharros-Sparrow).

---

## Русский

### О проекте

Dynamic Island for Windows — утилита для рабочего стола, вдохновлённая Dynamic Island от Apple. Она открывает настраиваемую панель в верхней части каждого монитора. Через неё можно восстанавливать свёрнутые окна и управлять громкостью.

### Возможности

- **Управление окнами.** Вкладка **Свёрнутые** показывает поддерживаемые свёрнутые окна выбранного монитора. Пока утилита работает, она скрывает их кнопки на панели задач Windows.
- **Компактный режим.** Небольшая полоска показывает число свёрнутых окон на каждом мониторе и скрывается при полноэкранном режиме. По умолчанию **Компактный режим** включён. Его можно отключить в настройках.
- **Автосворачивание.** По умолчанию режим выключен. Включите **Автосворачивание окон** в настройках, чтобы фоновые окна сворачивались автоматически. Значок закрепления позволяет оставить нужное окно открытым. При отключении режима остров восстанавливает окна, которые он свернул автоматически.
- **Микшер громкости.** Регулируйте общую громкость устройства вывода по умолчанию и громкость приложений с аудиосеансами на этом устройстве.
- **Внешний вид и язык.** Меняйте цвет, непрозрачность фона и размер панели. Можно выбрать отображение названий с иконками или только иконок, показать или скрыть микшер. По умолчанию интерфейс на русском. Английский можно выбрать в разделе **Настройки → Язык**. Настройки хранятся в `%LOCALAPPDATA%\Dynamic-Island-for-Windows\settings.ini`.

### Скачивание и запуск

Скачайте **Dynamic-Island-for-Windows-x64.zip** из раздела **Assets** на [странице релизов](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases). Распакуйте архив и запустите `Dynamic-Island-for-Windows.exe`. Установка не требуется. В некоторых старых сборках есть `libwinpthread-1.dll`. Если DLL входит в архив, оставьте её рядом с исполняемым файлом.

Чтобы скачать исходники конкретной версии, выберите **Source code (zip)** в её релизе. [О релизах GitHub](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases)

### Управление

- Наведите курсор на центр верхнего края монитора или щёлкните по компактной полоске, чтобы открыть остров. Также можно нажать **Ctrl+Alt+Пробел** или щёлкнуть по значку в системном трее.
- Нажмите на замок в заголовке, чтобы панель оставалась раскрытой при уходе курсора или смене активного окна. Повторное нажатие снимает закрепление. При сворачивании панели закрепление сбрасывается. При переходе в полноэкранный режим закреплённая панель на этом мониторе сворачивается.
- Щёлкните по строке или иконке нужного окна, чтобы переключиться на него. Настройки открываются кнопкой с шестерёнкой.
- Когда панель в фокусе, выберите окно **клавишами со стрелками** и нажмите **Enter**, чтобы переключиться на него. **Tab** переключает список окон и микшер, если микшер включён. **Ctrl+,** открывает и закрывает настройки, а **Esc** закрывает настройки или панель.
- Чтобы завершить работу, щёлкните правой кнопкой мыши по значку в системном трее и выберите **Выход**. Утилита возвращает кнопки на панель задач и восстанавливает окна, которые свернула автоматически.

### Сборка из исходников

Понадобятся Windows 10 или 11, CMake 3.20 или новее и инструменты сборки с поддержкой C++20. Выполняйте команды из корневой папки репозитория.

```powershell
git clone https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows.git
Set-Location Dynamic-Island-for-Windows
```

#### MinGW-w64

Убедитесь, что CMake, Ninja и инструменты MinGW-w64 (`g++` и `windres`) доступны через `PATH`.

```powershell
cmake -S . -B build/mingw -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++ -DCMAKE_RC_COMPILER=windres
cmake --build build/mingw
```

Исполняемый файл появится в `build/mingw`. CMake скопирует `libwinpthread-1.dll` рядом с ним, если DLL входит в состав инструментов сборки.

#### MSVC 2022

Для генератора Visual Studio 2022 нужен CMake 3.21 или новее. Установите Visual Studio 2022 или Build Tools для Visual Studio 2022 с рабочей нагрузкой **Разработка классических приложений на C++** и Windows SDK. [Документация генератора CMake](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html)

```powershell
cmake -S . -B build/msvc -G "Visual Studio 17 2022" -A x64
cmake --build build/msvc --config Release
```

Исполняемый файл появится в `build/msvc/Release`.

#### Упаковка и публикация релиза

После сборки с MSVC создайте переносимый ZIP для Windows x64.

```powershell
cpack --config build/msvc/CPackConfig.cmake -C Release -B dist -D CPACK_PACKAGE_FILE_NAME=Dynamic-Island-for-Windows-x64
```

Архив появится по пути `dist/Dynamic-Island-for-Windows-x64.zip`. Его можно прикрепить к релизу вручную или поручить сборку и публикацию GitHub Actions. Для автоматической публикации зафиксируйте изменения в `main`, отправьте ветку и новый тег версии. Например, если `v0.2.0` свободен, выполните следующие команды.

```powershell
git push origin main
git tag v0.2.0
git push origin v0.2.0
```

Процесс **Windows release** прикрепит ZIP к релизу с этим тегом. GitHub добавит архивы исходников этого тега. [О релизах GitHub](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases)

### Состояние проекта и обратная связь

Проект на ранней стадии разработки. Если сообщаете об ошибке, укажите версию Windows и шаги для её воспроизведения. [GitHub Issues](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/issues)

Независимый проект, автор — [Tharros-Sparrow](https://github.com/Tharros-Sparrow).

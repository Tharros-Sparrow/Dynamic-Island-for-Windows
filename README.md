# Dynamic Island for Windows

[English](#english) · [Русский](#русский)

## English

Dynamic Island for Windows is a native C++ desktop panel for Windows 10 and 11. It brings minimized apps, media controls, notifications, and wireless battery levels together at the edge of the screen.

### Download and run

Download `Dynamic-Island-for-Windows-x64.zip` from [GitHub Releases](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases), extract the archive to a folder, and run `Dynamic-Island-for-Windows.exe`. GitHub also provides source archives for each release tag.

Move the pointer to the compact island or press **Ctrl+Alt+Space** to open the panel. Use the gear icon to open settings. The **Layout** page has handles for dragging the island to an edge or corner and resizing it. The tray icon gives you access to the panel and the exit command.

### Features

- Compact and expanded layouts with horizontal or vertical docking, corner snapping, and panel pinning.
- Restore minimized apps from a list or an icon-only view. Automatic minimizing is optional.
- View the current track and control playback. Seeking depends on the player and track. The island can mark favorites in supported Spotify and Yandex Music sessions. The volume mixer adjusts individual audio sessions.
- View Windows notifications, dismiss them individually, and track notifications muted by Do Not Disturb. Double-click the bell to toggle Do Not Disturb.
- See the battery percentage for supported wireless devices. The island warns at low charge and colors battery indicators yellow below 30% and red below 20%.
- Customize the background, opacity, font, and text color. Gruvbox presets and English and Russian interfaces are available.

### Notifications and replies

Enable access in the island’s **Notifications** section and confirm the Windows permission prompt. The option to show banners only in the island controls Windows pop-up banners.

**Telegram Desktop.** Click **Reply** on the notification to type directly in its card. Quick replies use the original Windows notification’s reply action and require Telegram Desktop to be running.

**WhatsApp Web in Zen.** Use a build that includes `island-whatsapp-host.exe` and the `zen-whatsapp` folder. If your release ZIP predates the integration, build the current source using the commands below.

1. In PowerShell, from the extracted Windows bundle or build output folder, run `powershell -NoProfile -ExecutionPolicy Bypass -File .\zen-whatsapp\register.ps1` to register the local bridge for your Windows account. Run it again if you move the bundle to a different folder.
2. Download the [Mozilla-signed WhatsApp extension](https://addons.mozilla.org/firefox/downloads/file/5361996/4cfed661345440ff96a3-0.2.0.xpi). In Zen, open `about:addons`, use the gear menu, and choose **Install Add-on From File**. The signed extension stays installed after a restart. [Zen extension settings](https://docs.zen-browser.app/user-manual/extensions)
3. Keep WhatsApp Web signed in, allow site notifications, and use **Reply** in the island. With one WhatsApp Web tab open, the extension can send in the background when it verifies the active chat against the notification. If verification fails, the extension offers a draft for manual sending in WhatsApp Web.

### Build from source

Use CMake 3.21 or later with the Visual Studio 2022 generator, the **Desktop development with C++** workload, and a Windows SDK. Run these commands from the repository root in PowerShell. [Visual Studio 2022 generator documentation](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html)

```powershell
cmake -S . -B build/release -G "Visual Studio 17 2022" -A x64
cmake --build build/release --config Release
cpack --config build/release/CPackConfig.cmake -C Release -B dist -D "CPACK_PACKAGE_FILE_NAME=Dynamic-Island-for-Windows-x64"
```

The executable is in `build/release/Release/` and the ZIP is in `dist/`. In CLion, open the repository as a CMake project and load its CMake profile.

The [Windows release workflow](.github/workflows/windows-release.yml) builds the x64 ZIP and publishes it to GitHub Releases on a `v*` tag push. A manual workflow run produces a downloadable Actions artifact.

## Русский

Dynamic Island for Windows — нативная панель на C++ для Windows 10 и 11. Она объединяет свёрнутые приложения, управление музыкой, уведомления и заряд беспроводных устройств у края экрана.

### Загрузка и запуск

Скачайте `Dynamic-Island-for-Windows-x64.zip` на странице [GitHub Releases](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases), распакуйте архив в папку и запустите `Dynamic-Island-for-Windows.exe`. Для каждого тега релиза GitHub также предоставляет архивы исходного кода.

Наведите курсор на компактный остров или нажмите **Ctrl+Alt+Space**, чтобы раскрыть панель. Шестерёнка открывает настройки. В разделе **Размер и положение** есть ручки для перетаскивания острова к краю или углу экрана и изменения его размера. Меню значка в области уведомлений позволяет открыть панель и выйти из приложения.

### Возможности

- Компактная и раскрытая панель с горизонтальным и вертикальным расположением, прилеганием к углам и закреплением.
- Восстановление свёрнутых приложений из списка или из режима «Только иконка». Автосворачивание окон можно включить в настройках.
- Отображение текущего трека и управление воспроизведением. Перемотка зависит от плеера и трека. Остров позволяет отмечать избранное в поддерживаемых сеансах Spotify и Яндекс Музыки. В микшере можно менять громкость отдельных аудиосеансов.
- Просмотр и удаление отдельных уведомлений Windows и счётчик заглушенных уведомлений. Двойной щелчок по колокольчику переключает режим «Не беспокоить».
- Процент заряда поддерживаемых беспроводных устройств. Остров предупреждает о низком заряде. Индикатор становится жёлтым при заряде ниже 30% и красным при заряде ниже 20%.
- Настройка фона, прозрачности, шрифта и цвета текста. Доступны варианты Gruvbox, а также английский и русский языки интерфейса.

### Уведомления и ответы

Включите доступ в разделе **Уведомления** острова и подтвердите разрешение Windows. Настройка «Баннеры только в острове» управляет всплывающими баннерами Windows.

**Telegram Desktop.** Нажмите **Ответить** в уведомлении, чтобы ввести текст прямо в карточке. Быстрый ответ использует действие исходного уведомления Windows и требует запущенного Telegram Desktop.

**WhatsApp Web в Zen.** Используйте сборку, в которой есть `island-whatsapp-host.exe` и папка `zen-whatsapp`. Если ваш архив релиза выпущен до появления интеграции, соберите текущий код по командам ниже.

1. Откройте PowerShell в распакованной папке приложения или в папке с готовой сборкой. Выполните `powershell -NoProfile -ExecutionPolicy Bypass -File .\zen-whatsapp\register.ps1`, чтобы зарегистрировать локальный мост для своей учётной записи Windows. После переноса сборки в другую папку запустите скрипт повторно.
2. Скачайте [подписанное Mozilla расширение WhatsApp](https://addons.mozilla.org/firefox/downloads/file/5361996/4cfed661345440ff96a3-0.2.0.xpi). В Zen откройте `about:addons`, нажмите шестерёнку и выберите **Установить дополнение из файла**. Подписанное расширение сохраняется после перезапуска браузера. [Настройки расширений Zen](https://docs.zen-browser.app/user-manual/extensions)
3. Войдите в WhatsApp Web, разрешите уведомления сайта и используйте кнопку **Ответить** в острове. Если открыта одна вкладка WhatsApp Web и расширению удалось сопоставить активный чат с уведомлением, оно может отправить ответ в фоне. Если подтвердить чат не удалось, расширение покажет черновик для ручной отправки в WhatsApp Web.

### Сборка из исходного кода

Понадобятся CMake 3.21 или новее с генератором Visual Studio 2022, компонент **Разработка классических приложений на C++** и Windows SDK. Выполните команды в PowerShell из корня репозитория. [Документация генератора Visual Studio 2022](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html)

```powershell
cmake -S . -B build/release -G "Visual Studio 17 2022" -A x64
cmake --build build/release --config Release
cpack --config build/release/CPackConfig.cmake -C Release -B dist -D "CPACK_PACKAGE_FILE_NAME=Dynamic-Island-for-Windows-x64"
```

Исполняемый файл находится в `build/release/Release/`, ZIP — в `dist/`. В CLion откройте репозиторий как CMake-проект и загрузите профиль CMake.

[Процесс Windows release](.github/workflows/windows-release.yml) собирает x64 ZIP и публикует его в GitHub Releases при отправке тега `v*`. Ручной запуск создаёт скачиваемый артефакт в GitHub Actions.

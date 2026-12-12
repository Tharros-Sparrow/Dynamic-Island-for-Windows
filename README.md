# Dynamic Island for Windows

[English](#english) · [Русский](#русский)

## English

Dynamic Island for Windows is a native C++ desktop panel for Windows 10 and 11. It brings minimized apps, media controls, notifications, and wireless battery levels together at the edge of the screen.

### Download and run

Download `Dynamic-Island-for-Windows-x64.zip` from [GitHub Releases](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases), extract the archive to a folder, and run `Dynamic-Island-for-Windows.exe`. GitHub also provides source archives for each release tag.

If the published ZIP predates a feature described below, follow [Build from source](#build-from-source) to package the current code.

Move the pointer to the compact island or press **Ctrl+Alt+Space** to open the panel. Use the gear icon to open settings. **Appearance → Size and position** has handles for dragging the island to an edge or corner and resizing it. The tray icon gives you access to the panel and the exit command.

Under **Size and position → Show island**, choose **On this monitor** or **On all monitors**. To set separate positions, show the island on all monitors and drag it using the handle in each monitor's own panel.

### Features

- Compact and expanded layouts with horizontal or vertical docking, corner snapping, and panel pinning.
- Restore minimized apps from a list or an icon-only view. Automatic minimizing is optional.
- View the current track and control playback. Seeking depends on the player and track. The island can mark favorites in supported Spotify and Yandex Music sessions. The volume mixer adjusts individual audio sessions.
- View Windows notifications, dismiss them individually, and track notifications muted by Do Not Disturb. Double-click the bell to toggle Do Not Disturb.
- See the battery percentage for supported wireless devices and Sony DualSense or DualSense Edge controllers. Sony reports charge in ranges, so the island marks estimated percentages with **≈**. The island warns at low charge and colors battery indicators yellow below 30% and red below 20%.
- Customize the background, opacity, font, and text color. Gruvbox presets and English and Russian interfaces are available.

### Notifications and replies

Enable access in the island’s **Notifications** section and confirm the Windows permission prompt. Select a notification to open its app, or use **×** to dismiss it. While the island handles notifications, it shows its own banners and hides Windows notification pop-ups.

When a notification offers **Reply**, select it, type in the card, and press **Send** or **Enter**.

#### Telegram Desktop

Keep Telegram Desktop running and allow its Windows notifications. The island uses the quick-reply action attached to the original notification.

#### WhatsApp Desktop

Sign in to the Microsoft Store version of WhatsApp Desktop, allow its Windows notifications, and leave the app running. Use **Reply** on a fresh WhatsApp Desktop notification in the island. The button appears when WhatsApp includes a native reply field and a background action.

The island passes the text to WhatsApp Desktop using the original notification action, which identifies the conversation. The activation interface was checked with WhatsApp Desktop 2.2647.101.0. End-to-end delivery still needs verification with a live incoming message.

### Build from source

Use CMake 3.21 or later with the Visual Studio 2022 generator, the **Desktop development with C++** workload, and a Windows SDK. Run these commands from the repository root in PowerShell. [Visual Studio 2022 generator documentation](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html)

```powershell
cmake -S . -B build/release -G "Visual Studio 17 2022" -A x64
cmake --build build/release --config Release
ctest --test-dir build/release -C Release --output-on-failure
cpack --config build/release/CPackConfig.cmake -C Release -B dist -D "CPACK_PACKAGE_FILE_NAME=Dynamic-Island-for-Windows-x64"
```

The executable is in `build/release/Release/` and the ZIP is in `dist/`. In CLion, open the repository as a CMake project and load its CMake profile.

The [Windows release workflow](.github/workflows/windows-release.yml) builds the x64 ZIP and publishes it to GitHub Releases on a `v*` tag push. A manual workflow run produces a downloadable Actions artifact.

## Русский

Dynamic Island for Windows — нативная панель на C++ для Windows 10 и 11. Она объединяет свёрнутые приложения, управление музыкой, уведомления и заряд беспроводных устройств у края экрана.

### Загрузка и запуск

Скачайте `Dynamic-Island-for-Windows-x64.zip` на странице [GitHub Releases](https://github.com/Tharros-Sparrow/Dynamic-Island-for-Windows/releases), распакуйте архив в папку и запустите `Dynamic-Island-for-Windows.exe`. Для каждого тега релиза GitHub также предоставляет архивы исходного кода.

Если опубликованный ZIP вышел раньше нужной функции, соберите текущий код по инструкции [ниже](#сборка-из-исходного-кода).

Наведите курсор на компактный остров или нажмите **Ctrl+Alt+Space**, чтобы раскрыть панель. Шестерёнка открывает настройки. В разделе **Оформление → Размер и положение** есть ручки для перетаскивания острова к краю или углу экрана и изменения его размера. Меню значка в области уведомлений позволяет открыть панель и выйти из приложения.

В разделе **Размер и положение → Показывать остров** выберите **На этом мониторе** или **На всех мониторах**. Чтобы задать разные положения, включите отображение на всех мониторах и перетащите остров за ручку в настройках панели на каждом экране.

### Возможности

- Компактная и раскрытая панель с горизонтальным и вертикальным расположением, прилеганием к углам и закреплением.
- Восстановление свёрнутых приложений из списка или из режима «Только иконка». Автосворачивание окон можно включить в настройках.
- Отображение текущего трека и управление воспроизведением. Перемотка зависит от плеера и трека. Остров позволяет отмечать избранное в поддерживаемых сеансах Spotify и Яндекс Музыки. В микшере можно менять громкость отдельных аудиосеансов.
- Просмотр и удаление отдельных уведомлений Windows и счётчик заглушенных уведомлений. Двойной щелчок по колокольчику переключает режим «Не беспокоить».
- Процент заряда поддерживаемых беспроводных устройств и геймпадов Sony DualSense и DualSense Edge. Контроллеры Sony передают заряд диапазонами, поэтому оценка отмечается символом **≈**. Остров предупреждает о низком заряде. Индикатор становится жёлтым при заряде ниже 30% и красным при заряде ниже 20%.
- Настройка фона, прозрачности, шрифта и цвета текста. Доступны варианты Gruvbox, а также английский и русский языки интерфейса.

### Уведомления и ответы

Включите доступ в разделе **Уведомления** острова и подтвердите разрешение Windows. Нажатие на уведомление открывает приложение, а кнопка **×** закрывает отдельное уведомление. Пока остров обрабатывает уведомления, он показывает свои баннеры и скрывает всплывающие баннеры Windows.

Если в карточке есть кнопка **Ответить**, нажмите её, введите текст и выберите **Отправить** или нажмите **Enter**.

#### Telegram Desktop

Оставьте Telegram Desktop запущенным и разрешите его уведомления в Windows. Остров использует действие быстрого ответа из исходного уведомления.

#### WhatsApp Desktop

Войдите в WhatsApp Desktop из Microsoft Store, разрешите его уведомления в Windows и оставьте приложение запущенным. Нажмите **Ответить** на свежем уведомлении WhatsApp Desktop в острове. Кнопка появляется, если WhatsApp добавил в уведомление штатное поле ввода и действие фонового ответа.

Остров передаёт текст WhatsApp Desktop через исходное действие уведомления, которое определяет нужный чат. Подключение к обработчику проверено на WhatsApp Desktop 2.2647.101.0. Доставку реального ответа ещё предстоит проверить на свежем сообщении.

### Сборка из исходного кода

Понадобятся CMake 3.21 или новее с генератором Visual Studio 2022, компонент **Разработка классических приложений на C++** и Windows SDK. Выполните команды в PowerShell из корня репозитория. [Документация генератора Visual Studio 2022](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html)

```powershell
cmake -S . -B build/release -G "Visual Studio 17 2022" -A x64
cmake --build build/release --config Release
ctest --test-dir build/release -C Release --output-on-failure
cpack --config build/release/CPackConfig.cmake -C Release -B dist -D "CPACK_PACKAGE_FILE_NAME=Dynamic-Island-for-Windows-x64"
```

Исполняемый файл находится в `build/release/Release/`, ZIP — в `dist/`. В CLion откройте репозиторий как CMake-проект и загрузите профиль CMake.

[Процесс Windows release](.github/workflows/windows-release.yml) собирает x64 ZIP и публикует его в GitHub Releases при отправке тега `v*`. Ручной запуск создаёт скачиваемый артефакт в GitHub Actions.

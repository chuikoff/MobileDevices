# Mobile Devices

[Русский](#русский) · [English](#english)

[![Release](https://img.shields.io/github/v/release/chuikoff/MobileDevices)](https://github.com/chuikoff/MobileDevices/releases)
[![License: BSD-3-Clause](https://img.shields.io/badge/License-BSD--3--Clause-blue.svg)](LICENSE.txt)
[![Total Commander](https://img.shields.io/badge/Total%20Commander-WFX-green.svg)](https://www.ghisler.com/)
[![Windows](https://img.shields.io/badge/Windows-x86%20%7C%20x64-lightgrey.svg)](#)

Плагин файловой системы Total Commander для Android (MTP) и iPhone: каталоги читаются намного быстрее стандартного MTP Windows, драйверы iTunes не нужны.

---

## Русский

**Mobile Devices** — плагин файловой системы (WFX) для [Total Commander](https://www.ghisler.com/) для **Android** и **iPhone**. В Сетевом окружении TC он называется **Mobile Devices**.

Каталоги читаются **намного быстрее**, чем через стандартный MTP Windows или Проводник: пакетное чтение свойств, без повторного подключения на каждый переход. Копирование идёт в фоне (F5/F6), без типичных зависаний MTP.

На **iPhone** плагин умеет работать с файлами напрямую: фото, документы приложений с File Sharing, копирование и удаление. Драйверы **не из iTunes** — нужен **Apple Devices из Microsoft Store**.

### Возможности

1. Чтение каталогов **намного быстрее стандартного MTP** (пакетные свойства WPD, без паузы около 20 секунд).
2. Копирование файлов **быстрее обычного MTP** в Проводнике: фон, отмена (Esc), сессия не рвётся на каждый каталог.
3. Полный доступ к **Android** по MTP: просмотр, копирование, перенос, удаление, переименование, создание папок.
4. Управление файлами на **iPhone / iPad**.
5. **Фото на iPhone** по альбомам (Все фото, Избранное, Селфи и др., с эскизами). Удаление навсегда стирает файл (минуя «Недавно удалённые»).
6. **Applications** на iPhone — только приложения с доступом File Sharing / Файлы.
7. Копирование и удаление файлов документов этих приложений.
8. Папка **Logs** на iPhone (crash-логи). Старый путь Panic Logs тоже открывается.
9. Карточка устройства и диагностика соединения (Alt+Enter, `quote info`, `quote diagnose`):
   - статус `MobileDevice.dll` (путь, версия, подсказка об установке из Microsoft Store при отсутствии);
   - состояние доверия / сопряжения (paired / не сопряжён с подсказкой «Доверять»);
   - сессия lockdown и разблокировка экрана (разблокирован / «доверен, но файловый доступ не открылся, разблокируйте экран»);
   - статус сервисов iPhone: AFC, документы приложений (house_arrest), логи (активно / не пробовали / фоновое чтение / пауза после ошибки);
   - для Android: режим доступа (чтение-запись RW или откат в RO), расшифровка HRESULT (занято Проводником/Phone Link, блокировка экрана, «только зарядка»);
   - блок «Последняя ошибка» с операцией, временем и понятной причиной.
10. В корне только телефоны: без принтеров, сканеров, WIA, заглушек Apple MTP.
11. Миниатюры файлов в режиме эскизов Total Commander.

### Требования

- Total Commander **32- или 64-бит**: в архиве `mobiledevices.wfx` (32-bit) и `mobiledevices.wfx64` (64-bit). Для iPhone нужен 64-битный Total Commander.
- Windows 11 (протестировано). Windows Vista и новее с WPD.
- Для iPhone: **Apple Devices из Microsoft Store**, не iTunes.

### Установка

1. Скачайте zip со страницы [Releases](https://github.com/chuikoff/MobileDevices/releases).
2. Откройте архив в Total Commander (Enter). Он подхватит `pluginst.inf` и предложит поставить плагин.
3. Подтвердите установку и после обновления полностью перезапустите Total Commander.

### Настройки

Файл `mobiledevices.ini` рядом с плагином (не `fsplugin.ini`):

```ini
[MobileDevices]
LogLevel=0
```

`LogLevel=0` — только ошибки (по умолчанию). `1` — ещё одна итоговая строка. `2` — каждая попытка house_arrest. Журнал: `%TEMP%\mobiledevices.log`. Штатные фолбэки при `0` в журнал не пишутся.

### Ограничения

- Первое удаление на Honor/MagicOS может быть долгим (холодный MTP).
- Первое открытие фото на iPhone читает библиотеку Photos и запоминает её.

### Сборка

Откройте `wpdplug.sln` в Visual Studio 2022. Release | Win32 → `.wfx`, Release | x64 → `.wfx64`. Упаковка: `pack-plugin.ps1` собирает `dist\MobileDevices-<версия>.zip` (версия берётся из `pluginst.inf`).

### Лицензия

[BSD-3-Clause](LICENSE.txt).

Это изменённая версия плагина Christian Ghisler *Windows Media Audio 2* (`wpdplug`). Это **не** оригинальный плагин Windows Media Audio 2. Оригинал © 2011–2018 Christian Ghisler, Ghisler Software GmbH. Изменения © 2026 Mobile Devices contributors.

---

## English

**Mobile Devices** is a **Total Commander file system (WFX)** plugin for **Android** and **iPhone**. In TC's Network Neighborhood it appears as **Mobile Devices**.

Folders load **much faster** than through standard Windows MTP or Explorer: bulk property reads, no reconnect on every folder change. Copying runs in the background (F5/F6), without the usual MTP freezes.

On **iPhone** the plugin works with files directly: photos, documents of apps with File Sharing, copy and delete. Drivers are **not from iTunes** — install **Apple Devices from the Microsoft Store**.

### Features

1. **Directory listing much faster than standard MTP** (bulk WPD properties, no ~20-second stalls).
2. **File copy faster than typical Explorer MTP**: background transfers, cancel (Esc), session kept across folders.
3. Full **Android** MTP access: browse, copy, move, delete, rename, create folders.
4. **Manage files on iPhone / iPad**.
5. **iPhone Photos** by albums (All Photos, Favorites, Selfies, etc., with thumbnails). Deletion permanently removes the file (bypasses "Recently Deleted").
6. **Applications** — only apps with iOS File Sharing / Files access.
7. Copy and delete those apps' document files.
8. **Logs** folder on iPhone (crash logs). The legacy Panic Logs path remains supported.
9. Device card and connection diagnostics (Alt+Enter, `quote info`, `quote diagnose`):
   - `MobileDevice.dll` status (path, version, store install hint);
   - pairing / trust state and screen unlock fact;
   - iPhone services: AFC, house_arrest, crash reports (alive / not tried / reading / cooldown);
   - Android: access mode (RW / RO fallback), failure decoded (Explorer/Phone Link busy, screen locked, charging only);
   - last error block with operation, timestamp, code and human reason.
10. Plugin root shows phones only (no printers, scanners, WIA, Apple MTP stubs).
11. File thumbnails in Total Commander thumbnail mode.

### Requirements

- **32- or 64-bit** Total Commander: the archive contains `mobiledevices.wfx` (32-bit) and `mobiledevices.wfx64` (64-bit). iPhone needs 64-bit Total Commander.
- Windows 11 (tested). Windows Vista or later with WPD.
- iPhone: **Apple Devices from the Microsoft Store**, not iTunes.

### Install

1. Download the zip from [Releases](https://github.com/chuikoff/MobileDevices/releases).
2. Open it in Total Commander (Enter). It picks up `pluginst.inf` and offers to install the plugin.
3. Confirm the installation and restart Total Commander completely after an update.

### Settings

`mobiledevices.ini` next to the plugin (not `fsplugin.ini`):

```ini
[MobileDevices]
LogLevel=0
```

`LogLevel=0` writes errors only (default). `1` also writes one outcome line. `2` writes every house_arrest probe. Log: `%TEMP%\mobiledevices.log`. Normal fallbacks are not logged at `0`.

### Limitations

- The first delete on Honor/MagicOS may still be slow (cold MTP).
- The first iPhone Photos open reads the Photos library and keeps it.

### Build

Open `wpdplug.sln` in Visual Studio 2022. Release | Win32 → `.wfx`, Release | x64 → `.wfx64`. Packaging: `pack-plugin.ps1` builds `dist\MobileDevices-<version>.zip` (the version comes from `pluginst.inf`).

### License

[BSD-3-Clause](LICENSE.txt).

This is a modified version of Christian Ghisler's *Windows Media Audio 2* (`wpdplug`) plugin. It is **not** the original Windows Media Audio 2 plugin. Original © 2011–2018 Christian Ghisler, Ghisler Software GmbH. Modifications © 2026 Mobile Devices contributors.

---

## Support / Поддержка

Если модуль помог — можно поддержать автора на Boosty.  
If this module helped you, you can support the author on Boosty:

**[Поддержать на Boosty / Support on Boosty](https://boosty.to/chuikoff)**

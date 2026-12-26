# Комплект драйверов SND2LPT для Windows 3.1 / 3.11 / 95 / 98

[English](README.md) · Русский

Комплект перенаправляет мультимедиа-вывод Windows и обращения DOS-программ к портам звуковых чипов в SND2LPT (PY32, CH32 или RP2040) на параллельном порте.

## Состав

| Файл | Система | Назначение |
| --- | --- | --- |
| `SND2LPT.VXD` | Windows 95, 98 | Динамический VxD кольца 0 (SDK `0x0400`): перехватывает порты, переключает режимы PCVX, выводит Wave DAC (RTC IRQ8 или DSS 7 кГц) |
| `SND2LPT.386` | Windows 3.1, 3.11 | Статический VxD кольца 0 (SDK `0x030A`): тот же драйвер для расширенного режима Windows 3.x |
| `SND2LPT.DRV` | Windows 3.1, 3.11, 95, 98 | 16-битный драйвер MMSYSTEM: General MIDI Out (`modMessage`) и Wave Out (`wodMessage`) |
| `SND2TRAY.EXE` | Windows 95, 98 | 32-битный переключатель в трее с подменю выбора вывода MIDI/Wave и окном настроек |
| `SND2WIN.EXE` | Windows 3.1, 3.11 | 16-битный переключатель с меню и окном настроек |
| `OEMSETUP.INF` | Windows 3.1, 3.11 | Установка через Панель управления -> Драйверы |
| `SND2LPT.INF` | Windows 95, 98 | Установка через контекстное меню или Мастер установки оборудования |

Для воспроизведения AdLib/OPL2 в Windows используйте встроенный драйвер `MSADLIB.DRV`. Он пишет в порты `0x388–0x389`, а `SND2LPT.VXD` перехватывает эти порты в режиме OPL2.

## Установка в Windows 95 / 98

1. Скопируйте содержимое `build/win/` в одну папку или на образ дискеты.
2. Нажмите правой кнопкой на `SND2LPT.INF` и выберите **Установить** (или используйте Панель управления -> Установка оборудования -> Установить с диска).
3. Перезагрузите Windows. Драйвер `SND2LPT.VXD` загрузится из `WINDOWS\SYSTEM`, а `SND2TRAY.EXE` появится в трее. Если `SND2LPT.VXD` не загрузился при старте, `SND2TRAY.EXE` загрузит его динамически из `WINDOWS\SYSTEM` или своей папки.
4. Нажмите значок в трее, чтобы выбрать режим, открыть настройки или сменить устройство вывода MIDI/Wave.

## Установка в Windows 3.1 / 3.11

1. Скопируйте `SND2LPT.DRV`, `SND2LPT.386`, `SND2WIN.EXE` и `OEMSETUP.INF` в одну папку.
2. Откройте Панель управления -> Драйверы -> Добавить -> Нестандартный или обновлённый драйвер и выберите `OEMSETUP.INF`.
3. Если нужно, добавьте `device=snd2lpt.386` в секцию `[386Enh]` файла `SYSTEM.INI`.
4. Добавьте `SND2WIN.EXE` в группу «Автозагрузка» в Диспетчере программ.
5. Перезагрузите Windows.

## Совместная работа с реальной звуковой картой

- **Игры DOS.** Выберите `Off (Real Hardware)` или другой режим, чтобы освободить порт MIDI (`0x330`). Выберите `MIDI`, чтобы снова перехватить порт. В Windows 95/98 неактивные порты удаляются через `Remove_IO_Handler`. В Windows 3.1 они отключаются через `Disable_Global_Trapping`.
- **Конфликты портов.** Если порт занят другим VxD, `SND2LPT.VXD` откатывает перехват и показывает конфликтующий порт в подсказке трея, окне Status и окне настроек. Измените базовый адрес (например, перенесите MIDI на `0x300`) или выберите `Off (Real Hardware)`.
- **Вывод MIDI и Wave в Windows.** В Windows 95/98 используйте подменю `Windows MIDI Output` и `Windows Wave Output` в `SND2TRAY.EXE`, чтобы переключить стандартное устройство между SND2LPT и реальной картой. В Windows 3.1 открывайте Панель управления -> MIDI Mapper из `SND2WIN.EXE`.
- **Автопереключение.** По умолчанию режимы переключаются вручную, чтобы звуки Windows не мешали игре в DOS. При желании включите `Auto-switch to MIDI on playback` или `Auto-switch to Wave DAC on playback` в меню или настройках.

## Настройка (`SYSTEM.INI`, секция `[SND2LPT]`)

| Ключ | По умолчанию | Назначение |
| --- | --- | --- |
| `LptPort` | `378` | Базовый адрес LPT (hex) |
| `Mode` | `7` | Активный режим (`0`–`9` или `255` для Off) |
| `EnabledMask` | `3FF` | Битовая маска включённых устройств (`0`–`9`) |
| `Opl2Port` | `388` | Базовый порт OPL2 (2 порта) |
| `TndPort` | `C0` | Базовый порт Tandy (1 порт) |
| `CmsPort` | `220` | Базовый порт CMS (16 портов) |
| `MidiPort` | `330` | Базовый порт MPU-401 UART (2 порта) |
| `SidPort` | `280` | Базовый порт SID (32 порта) |
| `AyPort` | `220` | Базовый порт Sound Master / AY8930 (16 портов) |
| `SidEnt` | `0` | Перехватывать `0x200` (возвращает `0xA5`) в режиме SID |
| `WaveDac` | `1` | Режим Wave DAC (`0` — Covox, `1` — Stereo-On-1, `3` — DSS) |
| `WaveRate` | `8192` | Частота RTC IRQ8 (`8192` или `16384`) |
| `AutoMidi` | `0` | Автопереключение в MIDI при выводе MIDI из Windows |
| `AutoWave` | `0` | Автопереключение в Wave DAC при выводе Wave из Windows |

## Сборка и проверка

Нужны Open Watcom 2.0 (по умолчанию `E:\WATCOM`), Python 3 и 32-битный MinGW GCC для тестов на хосте.

```powershell
pwsh -File win\build.ps1
python win\tests\check_binaries.py build\win
gcc -O2 -Wall -Wextra -Werror -o build\test_win_core.exe win\tests\test_win_core.c win\common\snd2lpt_core.c
gcc -O2 -Wall -Wextra -Werror -o build\test_win_vxd.exe win\tests\test_win_vxd.c win\common\snd2lpt_core.c
build\test_win_core.exe
build\test_win_vxd.exe
```

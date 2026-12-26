# Тесты SND2LPT

[English](README.md) · Русский

Сначала соберите [прошивку и утилиту DOS](../README.ru.md#сборка-и-тесты). Выполняйте эти команды из корня репозитория в Linux или WSL. Тесты на Python используют Unicorn 2.1.4 и Arm GNU Toolchain.

```sh
cc -O2 -std=c11 tests/ay_synth_test.c -o build/aytest
./build/aytest
cc -O2 -std=c11 -Ipy32 tests/midi_parser_test.c -o build/miditest
./build/miditest
python3 tests/arm_kernels.py
python3 tests/lpt_diag.py
python3 tests/lpt_flash.py
```

Тесты на C проверяют таймеры и огибающие AY, разбор MIDI и сопоставление программ MT-32. Тест Arm сравнивает миллион кадров каждого движка с эталонами на C для AY, CMS, MIDI и OPL2.

Тест DIAG запускает утилиту DOS и прошивку PY32 с симулятором кабеля. Он проверяет 66 перепутываний входов, 24 фиксированных уровня, пропуски ответов, линии состояния и ручной вход. Тест не измеряет электрические уровни и реальные тайминги порта.

Тест FLASH запускает `SND2LPT.COM` с симулятором загрузчика. Он проверяет четыре образа приложений, тестовый образ RP2040, контрольные суммы страниц, отклонение неверных образов и ответ после перезапуска. Тест не записывает данные в реальный МК.

Тесты RP2040 запускают образ прошивки I2S (`rp2040`) в [rp2040js](https://github.com/wokwi/rp2040js) и требуют Node.js. Остальные инструменты и загрузки указаны в заголовках файлов.

```sh
npm install --no-save rp2040js@1.4.4
node tests/rp2040/bus.mjs b2.bin
node tests/rp2040/dosbox.mjs b2.bin dosbox-x.exe jemm
```

Тест шины повторяет записи драйверов DOS в порт и проверяет принятые записи, линии состояния, высоту звука, эхо DIAG и обновление прошивки. Тест DOSBox запускает `SND2LPT.COM` в DOSBox-X под Windows, где LPT1 соединён с эмулятором RP2040. Он проверяет DIAG, все команды режимов, `FLASH` и шесть резидентных драйверов. Эти тесты не измеряют электрические уровни.

Собирайте все пресеты CH32 отдельно. Тесты Arm не выполняют инструкции RISC-V. Измеренные нагрузки приведены в разделах [Производительность](../README.ru.md#производительность) и [измерения нагрузки LPT](../docs/LPT_STRESS.ru.md).

## Проверки комплекта драйверов Windows

Сначала соберите [комплект драйверов Windows](../win/README.ru.md#сборка-и-проверка) с помощью Open Watcom 2.0. Затем запустите проверку заголовков и модульные тесты с Python 3 и 32-битным MinGW GCC.

```powershell
python win\tests\check_binaries.py build\win
gcc -O2 -Wall -Wextra -Werror -o build\test_win_core.exe win\tests\test_win_core.c win\common\snd2lpt_core.c
gcc -O2 -Wall -Wextra -Werror -o build\test_win_vxd.exe win\tests\test_win_vxd.c win\common\snd2lpt_core.c
build\test_win_core.exe
build\test_win_vxd.exe
```

Скрипт `check_binaries.py` проверяет заголовки LE, флаги объектов, поля DDB, экспорты и релокации для `SND2LPT.VXD` и `SND2LPT.386`, заголовки NE для `SND2LPT.DRV` и `SND2WIN.EXE`, а также заголовок PE и импорты для `SND2TRAY.EXE`. Тесты на C проверяют кодирование PCVX, все шесть диспетчеров синтезаторов, перехват портов Windows 3.1/9x, очередь авто-MIDI, ресэмплинг Wave, переход на DSS при отсутствии IRQ8 и разбор протокола RP2040.

Для аппаратных проверок следуйте [инструкциям по плате](../pcb/README.ru.md). Отдельная диагностическая сборка PY32 находится в [ветке bench](https://github.com/xrip/SND2LPT/tree/bench). Отключите DB25 перед запуском стендового теста.

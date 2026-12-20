# SpeechTimer

Таймер выступлений с управлением по UART. Нужны C++17, CMake, Qt 6 (Widgets, SerialPort, Test) и Python 3.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

[Подключение STM32](docs/STM32F103RB_UART.md) · [Протокол](docs/STM32_PROTOCOL.txt). Драйверы устанавливаются отдельно.

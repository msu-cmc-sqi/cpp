# Сборка проекта
Используется стандарт C++17.
Для настройки сборки выполните cmake -S . -B build.
Сборка Debug: cmake --build build --config Debug.
Тесты запускаются командой ctest --test-dir build -C Debug.
Перед сборкой установите Visual Studio с компонентами C++.

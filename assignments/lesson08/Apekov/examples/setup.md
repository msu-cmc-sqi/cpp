# Сборка проекта

Проект написан на C++17 и использует систему сборки CMake.
Для сборки в режиме Release выполните:
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
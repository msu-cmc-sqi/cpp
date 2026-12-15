# Минимальная версия CMake и язык исходников проекта.
cmake_minimum_required(VERSION 3.24)
# CXX включает поддержку компиляции C++. blackbox — название проекта.
project(blackbox VERSION 1.0 LANGUAGES CXX)

# При первой сборке CMake скачивает закреплённые версии JSON- и HTTP-библиотек.
include(FetchContent)
# Declare описывает, откуда взять архив. Скачивание и подключение произойдут в MakeAvailable.
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
# Обращаемся к локальному HTTP-серверу. Дополнительные TLS и сжатие здесь не нужны.
# CACHE BOOL хранит настройку как переключатель CMake. FORCE закрепляет OFF для этой сборки.
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(httplib
    URL https://codeload.github.com/yhirose/cpp-httplib/tar.gz/refs/tags/v0.28.0
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
# После этой команды цели обеих библиотек становятся доступны через target_link_libraries.
FetchContent_MakeAvailable(nlohmann_json httplib)

# Библиотека отделяет прикладную логику от main. Её используют CLI и модульные тесты.
add_library(blackbox_core src/log.cpp src/model.cpp src/files.cpp)
# PUBLIC делает папку заголовков видимой для библиотеки, исполняемого файла и тестов.
target_include_directories(blackbox_core PUBLIC include)
# Тип JSON есть в публичном заголовке. HTTP-библиотека нужна только внутри реализации.
target_link_libraries(blackbox_core PUBLIC nlohmann_json::nlohmann_json PRIVATE httplib::httplib)
# C++17 нужен для optional, string_view и filesystem.
target_compile_features(blackbox_core PUBLIC cxx_std_17)
# Выбираем стандартный режим C++ для blackbox_core без расширений конкретного компилятора.
set_target_properties(blackbox_core PROPERTIES CXX_EXTENSIONS OFF)
# Условие ограничивает следующие флаги сборкой компилятором MSVC.
if(MSVC)
    # В MSVC включаем стандартную обработку исключений C++ и чтение исходников в UTF-8.
    target_compile_options(blackbox_core PUBLIC /EHsc /utf-8)
endif()

# Исполняемый файл CLI добавляет точку входа к общей библиотеке.
add_executable(blackbox src/main.cpp)
# Сборка CLI использует реализацию из blackbox_core. Другим целям эту связь передавать не нужно.
target_link_libraries(blackbox PRIVATE blackbox_core)

# Модуль CTest добавляет параметр BUILD_TESTING, который включает тестовые цели по умолчанию.
include(CTest)
if(BUILD_TESTING)
    # CTest отдельно запускает проверки логики и вызов справки через настоящую CLI.
    add_executable(blackbox_tests tests/blackbox_tests.cpp)
    target_link_libraries(blackbox_tests PRIVATE blackbox_core)
    # NAME — имя в отчёте CTest. После COMMAND идут исполняемая цель и её аргументы.
    add_test(NAME unit COMMAND blackbox_tests)
    add_test(NAME help COMMAND blackbox --help)
endif()

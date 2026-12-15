# Запускаем выбранную модель на локальном порту с настройками по умолчанию для демонстрации.
param(
    [ValidateSet('1.5', '0.5')][string]$Size = '1.5',
    # Принимаем целочисленный TCP-порт. Если его не задать, используется 8088.
    [ValidateRange(1, 65535)][int]$Port = 8088,
    [string]$Runtime
)
$ErrorActionPreference = 'Stop'
# Если -Runtime не передали, ищем модель и сервер рядом с проектом.
if (-not $Runtime) { $Runtime = Join-Path $PSScriptRoot '..\runtime' }
# Join-Path собирает путь из каталога runtime и имени файла внутри него.
$server = Join-Path $Runtime 'llama\llama-server.exe'
$model = Join-Path $Runtime "qwen2.5-${Size}b-instruct-q4_k_m.gguf"
# При отсутствии файлов сразу подсказываем, какой скрипт нужно запустить первым.
# -or означает «или». Достаточно отсутствия одного файла, чтобы остановить запуск.
if (-not (Test-Path -LiteralPath $server) -or -not (Test-Path -LiteralPath $model)) {
    throw 'Run scripts/download_model.ps1 first with the same -Size and -Runtime.'
}
# Доступ только через 127.0.0.1. Контекст 4096 токенов, CPU без GPU, 4 потока, один слот.
# & запускает программу по пути из переменной. -m задаёт GGUF, --alias — имя в запросах CLI.
# Эта команда работает в текущем окне до остановки сервера. Только затем выполняется exit.
& $server -m $model --alias blackbox-local --host 127.0.0.1 --port $Port -c 4096 -ngl 0 -t 4 -np 1
# Возвращаем оболочке код завершения сервера.
exit $LASTEXITCODE

# Этот скрипт поднимает сервер на время контрольного прогона и измеряет его пиковую память.
param(
    [ValidateSet('1.5', '0.5')][string]$Size = '1.5',
    [string]$Runtime,
    [string]$Exe,
    # Mandatory делает путь результатов обязательным. Без него скрипт не знает, куда писать отчёты.
    [Parameter(Mandatory=$true)][string]$Results,
    [ValidateRange(1, 65535)][int]$Port = 8088,
    # switch включается одним флагом -ModelOnly, без отдельного значения.
    [switch]$ModelOnly
)
$ErrorActionPreference = 'Stop'
if (-not $Runtime) { $Runtime = Join-Path $PSScriptRoot '..\runtime' }
if (-not $Exe) { $Exe = Join-Path $PSScriptRoot '..\build\Release\blackbox.exe' }
# Сначала соединяем части пути, потом проверяем, что файл существует, и получаем полный путь.
$server = (Resolve-Path -LiteralPath (Join-Path $Runtime 'llama\llama-server.exe')).Path
$model = (Resolve-Path -LiteralPath (Join-Path $Runtime "qwen2.5-${Size}b-instruct-q4_k_m.gguf")).Path
$Exe = (Resolve-Path -LiteralPath $Exe).Path
# Каждый прогон получает свой каталог, чтобы отчёты разных моделей не смешивались.
if (Test-Path -LiteralPath $Results) { throw 'Use a new results directory.' }
New-Item -ItemType Directory -Path $Results | Out-Null
$Results = (Resolve-Path -LiteralPath $Results).Path
# Тестовому клиенту нужен тот же порт и псевдоним, что у запущенного сервера.
$config = Join-Path $Results 'measure-config.json'
# Таблица @{...} становится JSON. Конвейер | передаёт этот JSON команде записи файла.
@{port = $Port; model = 'blackbox-local'; timeout_seconds = 30} |
    ConvertTo-Json | Set-Content -Encoding Ascii -LiteralPath $config

# @() формирует массив аргументов. -f подставляет путь в кавычки, иначе пробелы разбили бы путь.
$serverArgs = @('-m', ('"{0}"' -f $model), '--alias', 'blackbox-local', '--host', '127.0.0.1',
                '--port', $Port, '-c', '4096', '-ngl', '0', '-t', '4', '-np', '1')
# Логи сервера пишем в отдельные файлы. Сохраняем объект процесса для замера и остановки.
# PassThru возвращает объект запущенного процесса. Обратная кавычка в конце продолжает строку.
$process = Start-Process -FilePath $server -ArgumentList $serverArgs -PassThru -WindowStyle Hidden `
    -RedirectStandardOutput (Join-Path $Results 'server-out.log') `
    -RedirectStandardError (Join-Path $Results 'server-err.log')
try {
    # До запуска CLI ждём, пока сервер загрузит веса и /health вернёт ok.
    $health = "http://127.0.0.1:$Port/health"
    $ready = $false
    # Пытаемся дождаться готовности до 80 раз. -lt означает «меньше».
    for ($i = 0; $i -lt 80; $i++) {
        # Refresh обновляет состояние процесса перед проверкой HasExited.
        $process.Refresh()
        if ($process.HasExited) { throw 'llama-server exited; see server-err.log.' }
        $reply = & curl.exe --noproxy '*' --silent --max-time 1 $health
        # -match ищет status: ok с любым количеством пробелов. break завершает цикл ожидания.
        if ($reply -match '"status"\s*:\s*"ok"') { $ready = $true; break }
        Start-Sleep -Milliseconds 250
    }
    if (-not $ready) { throw 'llama-server did not become ready; see server-err.log.' }

    # По умолчанию список дополнительных аргументов пуст. При необходимости добавляем один флаг.
    $options = @()
    if ($ModelOnly) { $options += '--model-only' }
    # Python запускает собранную программу на размеченных логах и сохраняет результаты.
    # @options раскрывает массив как отдельные аргументы команды Python.
    & python (Join-Path $PSScriptRoot 'check_examples.py') --exe $Exe --config $config --results $Results @options
    # Запоминаем код Python сразу, чтобы позже вернуть его из скрипта.
    $testExit = $LASTEXITCODE
    $process.Refresh()
    if ($process.HasExited) { throw 'llama-server exited during the checks.' }
    # PeakWorkingSet64 — максимум физической памяти данного процесса в байтах. Переводим в МиБ.
    $peakMiB = [math]::Round($process.PeakWorkingSet64 / 1MB, 1)
    Write-Output "llama-server peak working set: $peakMiB MiB"
    @{model_size = $Size; peak_working_set_mib = $peakMiB; cpu_threads = 4; context = 4096} |
        ConvertTo-Json | Set-Content -Encoding Ascii -LiteralPath (Join-Path $Results 'memory.json')
    # Дальше всё равно выполнится finally. Код завершения будет результатом серии проверок.
    exit $testExit
} finally {
    # Останавливаем именно тот экземпляр сервера, который запустил этот скрипт.
    $process.Refresh()
    if (-not $process.HasExited) {
        # Kill завершает процесс, а WaitForExit ждёт фактического завершения.
        $process.Kill()
        $process.WaitForExit()
    }
    # Dispose освобождает ресурсы объекта процесса после остановки.
    $process.Dispose()
}

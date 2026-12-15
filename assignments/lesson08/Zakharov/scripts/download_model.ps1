# Выбираем размер модели. По умолчанию файлы лежат в runtime рядом с исходниками.
param(
    # [string] задаёт тип. ValidateSet принимает только размеры моделей, для которых есть ссылки.
    [ValidateSet('1.5', '0.5')][string]$Size = '1.5',
    [string]$Runtime
)
# Ошибки команд PowerShell прерывают скрипт. Код возврата curl.exe проверяем отдельно.
$ErrorActionPreference = 'Stop'
# -not проверяет отсутствие пути. PSScriptRoot — каталог самого скрипта, даже при запуске из другой папки.
if (-not $Runtime) { $Runtime = Join-Path $PSScriptRoot '..\runtime' }
# Ревизии в URL и суммы SHA-256 закрепляют точные версии файлов.
# @{ ... } создаёт таблицу ключ → значение. Ключом служит строка размера модели.
$revisions = @{
    '0.5' = '9217f5db79a29953eb74d5343926648285ec7e67'
    '1.5' = '91cad51170dc346986eccefdc2dd33a9da36ead9'
}
$hashes = @{
    '0.5' = '74A4DA8C9FDBCD15BD1F6D01D621410D31C6FC00986F5EB687824E7B93D7A9DB'
    '1.5' = '6A1A2EB6D15622BF3C96857206351BA97E1AF16C30D7A74EE38970E434E9407E'
}

# Url — адрес загрузки, Path — итоговый путь, Hash — ожидаемый SHA-256.
# После успеха по Path лежит проверенный файл. При сбое функция бросает ошибку.
function Get-VerifiedFile($Url, $Path, $Hash) {
    # Test-Path проверяет наличие пути. LiteralPath воспринимает символы пути буквально.
    if (-not (Test-Path -LiteralPath $Path)) {
        # Незаконченная загрузка имеет временное имя. Переименовываем только после проверки.
        $partial = $Path + '.partial'
        # & запускает внешнюю команду. curl следует перенаправлениям и записывает тело в partial.
        & curl.exe --fail --location --retry 2 --silent --show-error --output $partial $Url
        # LASTEXITCODE — код внешней программы. -ne означает «не равно».
        if ($LASTEXITCODE -ne 0) { throw "Download failed: $Url" }
        # Получаем свойство Hash объекта команды и сравниваем с ожидаемой контрольной суммой.
        if ((Get-FileHash -LiteralPath $partial).Hash -ne $Hash) {
            throw "SHA-256 mismatch: $partial"
        }
        Move-Item -LiteralPath $partial -Destination $Path
    }
    # Уже скачанный файл тоже проверяем, чтобы случайно не запустить повреждённую копию.
    if ((Get-FileHash -LiteralPath $Path).Hash -ne $Hash) {
        throw "SHA-256 mismatch: $Path"
    }
}

# Готовим runtime. Через | Out-Null скрываем обычный вывод о созданной папке.
New-Item -ItemType Directory -Force -Path $Runtime | Out-Null
# Resolve-Path возвращает объект пути. .Path берёт из него абсолютный путь строкой.
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
$archive = Join-Path $Runtime 'llama-b11755.zip'
$serverUrl = 'https://github.com/ggml-org/llama.cpp/releases/download/b11755/llama-b11755-bin-win-cpu-x64.zip'
Get-VerifiedFile $serverUrl $archive '450B11D263C34E521EF0800BCE69E3262D6657546FDEDBD6F3005769F21A2568'
# Бинарник извлекаем из архива, если он ещё не подготовлен.
if (-not (Test-Path -LiteralPath (Join-Path $Runtime 'llama\llama-server.exe'))) {
    Expand-Archive -LiteralPath $archive -DestinationPath (Join-Path $Runtime 'llama') -Force
}

# Двойные кавычки подставляют переменные. Фигурные скобки отделяют Size от буквы b.
$name = "qwen2.5-${Size}b-instruct-q4_k_m.gguf"
$url = "https://huggingface.co/Qwen/Qwen2.5-${Size}B-Instruct-GGUF/resolve/$($revisions[$Size])/$name"
# Передаём URL, путь назначения и контрольную сумму для выбранного размера.
Get-VerifiedFile $url (Join-Path $Runtime $name) $hashes[$Size]
Write-Output "Ready: $Runtime"

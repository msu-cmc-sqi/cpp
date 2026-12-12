$ErrorActionPreference = 'Stop'
$directory = Join-Path (Split-Path -Parent $PSScriptRoot) 'models'
$name = 'qwen2.5-1.5b-instruct-q4_k_m.gguf'
$url = 'https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/91cad51170dc346986eccefdc2dd33a9da36ead9/' + $name
$sha = '6A1A2EB6D15622BF3C96857206351BA97E1AF16C30D7A74EE38970E434E9407E'

New-Item -ItemType Directory -Force $directory | Out-Null
$model = Join-Path $directory $name
if (!(Test-Path -LiteralPath $model)) {
    curl.exe --fail --location --output "$model.part" $url
    if ($LASTEXITCODE -ne 0) { throw 'Download failed' }
    if ((Get-FileHash "$model.part").Hash -ne $sha) { throw 'Wrong SHA256' }
    Move-Item -LiteralPath "$model.part" -Destination $model
}
if ((Get-FileHash $model).Hash -ne $sha) { throw 'Wrong SHA256' }
Write-Output $model

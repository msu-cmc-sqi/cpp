param([string]$ToolDirectory = (Join-Path $env:LOCALAPPDATA 'FolderQA'), [int]$Port = 8088)
$ErrorActionPreference = 'Stop'
if ($Port -lt 1 -or $Port -gt 65535) { throw 'Port must be 1..65535' }
$server = Join-Path $ToolDirectory 'server/llama-server.exe'
$model = Join-Path $ToolDirectory 'models/qwen2.5-0.5b-instruct-q4_k_m.gguf'
if (-not (Test-Path -LiteralPath $server) -or -not (Test-Path -LiteralPath $model)) { throw 'Run setup-model.ps1 first' }
& $server -m $model --alias folder-model -c 4096 -ngl 0 -t 4 -np 1 --host 127.0.0.1 --port $Port
exit $LASTEXITCODE

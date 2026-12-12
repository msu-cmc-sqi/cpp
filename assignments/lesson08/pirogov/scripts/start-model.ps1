param(
    [Parameter(Mandatory = $true)][string]$Server,
    [int]$Port = 8098
)

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$model = Join-Path $project 'models/qwen2.5-1.5b-instruct-q4_k_m.gguf'
if (!(Test-Path -LiteralPath $model -PathType Leaf)) {
    throw 'Run scripts/download-model.ps1 first'
}

$exe = (Resolve-Path -LiteralPath $Server).Path
& $exe -m $model --alias note-cards -c 8192 -ngl 0 -t 4 -np 1 --host 127.0.0.1 --port $Port --no-webui
exit $LASTEXITCODE

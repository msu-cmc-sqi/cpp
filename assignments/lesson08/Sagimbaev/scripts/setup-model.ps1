param([string]$ToolDirectory = (Join-Path $env:LOCALAPPDATA 'FolderQA'))
$ErrorActionPreference = 'Stop'
$ToolDirectory = [IO.Path]::GetFullPath($ToolDirectory)
New-Item -ItemType Directory -Force (Join-Path $ToolDirectory 'models') | Out-Null
function Get-VerifiedFile([string]$Url, [string]$Path, [string]$Sha256) {
    if (-not (Test-Path -LiteralPath $Path)) {
        $partial = "$Path.part"
        & curl.exe -L --fail --retry 3 --max-time 1800 -C - $Url -o $partial
        if ($LASTEXITCODE -ne 0) { throw "Download failed; rerun to resume: $Path" }
        if ((Get-FileHash -LiteralPath $partial -Algorithm SHA256).Hash -ne $Sha256) { throw "SHA-256 mismatch: $partial" }
        Move-Item -LiteralPath $partial -Destination $Path
    }
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Sha256) { throw "Existing file has wrong SHA-256: $Path" }
}
$archive = Join-Path $ToolDirectory 'server.zip'
Get-VerifiedFile 'https://github.com/ggml-org/llama.cpp/releases/download/b11788/llama-b11788-bin-win-cpu-x64.zip' $archive 'EC59FDC23D1AD5A8223DFCC9B1EF61148F136FF690F380D17A06A28F47852DE8'
$installedServer = Join-Path $ToolDirectory 'server/llama-server.exe'
if (-not (Test-Path -LiteralPath $installedServer)) {
    Expand-Archive -LiteralPath $archive -DestinationPath (Join-Path $ToolDirectory 'server') -Force
}
$serverVersion = (& $installedServer --version 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0 -or $serverVersion -notmatch 'build 11788') { throw 'Expected llama-server build 11788; use a new ToolDirectory for a clean installation' }
Get-VerifiedFile 'https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/9217f5db79a29953eb74d5343926648285ec7e67/qwen2.5-0.5b-instruct-q4_k_m.gguf' (Join-Path $ToolDirectory 'models/qwen2.5-0.5b-instruct-q4_k_m.gguf') '74A4DA8C9FDBCD15BD1F6D01D621410D31C6FC00986F5EB687824E7B93D7A9DB'
Write-Output "Verified CPU server and model: $ToolDirectory"

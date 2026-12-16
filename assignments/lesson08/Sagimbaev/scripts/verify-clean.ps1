param(
    [string]$SourceRepository = (git rev-parse --show-toplevel),
    [string]$CloneDirectory = (Join-Path $env:TEMP ('FolderQA-' + [guid]::NewGuid().ToString('N').Substring(0,8))),
    [string]$CMake = 'cmake'
)
$ErrorActionPreference = 'Stop'
$SourceRepository = [IO.Path]::GetFullPath($SourceRepository)
$CloneDirectory = [IO.Path]::GetFullPath($CloneDirectory)
if (Test-Path -LiteralPath $CloneDirectory) { throw 'CloneDirectory must not already exist' }
function Check-Native { if ($LASTEXITCODE -ne 0) { throw "Command failed: $LASTEXITCODE" } }
& git clone --no-local --branch project/Sagimbaev $SourceRepository $CloneDirectory
Check-Native
$project = Join-Path $CloneDirectory 'assignments/lesson08/Sagimbaev'
$original = Get-Location
$started = (Get-Date).ToString('o')
try {
    Set-Location -LiteralPath $project
    $sha = & git rev-parse HEAD
    & $CMake -S . -B build -A x64
    Check-Native
    & $CMake --build build --config Release -j 4
    Check-Native
    $ctest = if ($CMake -eq 'cmake') { 'ctest' } else { Join-Path (Split-Path $CMake) 'ctest.exe' }
    & $ctest --test-dir build -C Release --output-on-failure
    Check-Native
    # Invalid proxies prove that runtime does not rely on configured external proxy/API.
    # This is NOT a claim that the machine's network adapters have been disabled.
    $savedProxy = @{}
    foreach ($name in @('HTTP_PROXY','HTTPS_PROXY','ALL_PROXY')) {
        $savedProxy[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
        [Environment]::SetEnvironmentVariable($name, 'http://127.0.0.1:1', 'Process')
    }
    try {
        & ./build/Release/folderqa.exe index
        Check-Native
        & ./build/Release/folderqa.exe ask 'Как запустить тесты?' --out data/answer.json
        Check-Native
        & ./build/Release/folderqa.exe export data/answer.json --out data/answer.md
        Check-Native
        & ./build/Release/folderqa.exe ask 'What is the tuition price?' --out data/absent.json
        Check-Native
    } finally {
        foreach ($name in $savedProxy.Keys) { [Environment]::SetEnvironmentVariable($name, $savedProxy[$name], 'Process') }
    }
    $answer = Get-Content data/answer.json -Raw -Encoding UTF8 | ConvertFrom-Json
    $absent = Get-Content data/absent.json -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($answer.status -ne 'answered' -or $absent.status -ne 'not_found') { throw 'Unexpected demo result' }
    $summary = [ordered]@{
        started = $started; finished = (Get-Date).ToString('o'); commit = $sha
        clone = $CloneDirectory; os = [Environment]::OSVersion.ToString()
        dependencies = 'Fresh CMake downloads, pinned SHA-256; no source overrides or old build directories'
        configure = 'PASS'; build = 'PASS'; ctest = 'PASS'; index = 'PASS'; ask = 'PASS'; export = 'PASS'; refusal = 'PASS'
        runtime_network_check = 'Only loopback HTTP. Invalid external proxies set during runtime. Machine network was not globally disabled.'
        executable_sha256 = (Get-FileHash build/Release/folderqa.exe -Algorithm SHA256).Hash
    }
    $destination = Join-Path $SourceRepository 'assignments/lesson08/Sagimbaev/examples/results/clean-clone.json'
    $summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $destination -Encoding utf8
    Write-Output "Verified clean clone retained at $CloneDirectory"
} finally { Set-Location $original }

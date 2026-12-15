param([switch]$Dates,[switch]$Multi,$Server=".\tools\llama.cpp\build\bin\Release\llama-server.exe",
      $Model=".\models\qwen2.5-1.5b-instruct-q4_k_m.gguf")
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/..").Path
$exe=(Resolve-Path "$root/out/Release/studycheck.exe").Path
$Server=(Resolve-Path $Server).Path
$Model=(Resolve-Path $Model).Path
$dir=New-Item -ItemType Directory "$root/build/demo-$([guid]::NewGuid())" -Force
$service=Start-Process $Server -ArgumentList "-m ""$Model"" --alias study -t 4 -np 1 -ngl 0 -c 4096 --host 127.0.0.1 --port 18152" -WindowStyle Hidden -PassThru -RedirectStandardError "$dir/server.log"
Push-Location $dir
try{
  Copy-Item "$root/config.example.json" config.json
  $ready=$false
  foreach($i in 1..60){
    Start-Sleep -Milliseconds 500
    if($service.HasExited){throw "Проверьте порт и $dir/server.log"}
    try{$ready=(Invoke-RestMethod http://127.0.0.1:18152/health -TimeoutSec 2 -NoProxy).status -eq 'ok'}catch{}
    if($ready){break}
  }
  if(!$ready){throw "Нет ответа сервера"}
  function Invoke-StudyStep {
    Write-Host "`n> studycheck $args" -ForegroundColor Cyan
    & $exe @args
    if($LASTEXITCODE){throw "Ошибка команды $args"}
  }
  if($Multi){
    Invoke-StudyStep analyze "$root/examples/multi.md"
    Invoke-StudyStep base 10.12.2026
    Invoke-StudyStep asof 15.12.2026
    Invoke-StudyStep done 2
    Invoke-StudyStep export report.md
    $state=Get-Content state.json -Raw | ConvertFrom-Json
    $report=Get-Content report.md
    $source=Get-Content "$root/examples/multi.md"
    $expectedDates='18.12.2026','20.12.2026','18.12.2026','24.12.2026','срок не распознан','17.12.2026','16.12.2026'
    $actions='сдать отчёт','загрузить код','отправить список','оформить протокол','подготовить презентацию','записать видео','принести анкету'
    $numbers=2,2,3,3,4,4,4
    if($state.tasks.Count -ne $expectedDates.Count){throw 'Ожидалось семь задач'}
    for($i=0;$i -lt $expectedDates.Count;$i++){
      $t=$state.tasks[$i]
      $entry=$report | Where-Object { $_ -match "^- \[.\] $($i+1)\. " }
      if($t.line -ne $numbers[$i] -or $t.quote -cne $source[$t.line-1] -or
         !$t.fragment.Contains($actions[$i]) -or $t.done -ne ($i -eq 1) -or
         !$entry -or !$entry.Contains(" · "+$expectedDates[$i])){throw "Ошибка привязки у задачи $($i+1)"}
    }
    "Проверено семь задач из трёх строк. Отчёт: $dir/report.md"
    return
  }
  if($Dates){
    Invoke-StudyStep analyze "$root/examples/dates.md"
    $before=(& $exe deadlines | Out-String)
    if($before -notmatch 'asof' -or $before -notmatch 'base'){throw 'Не запрошены обе опорные даты'}
    Invoke-StudyStep base 10.12.2026
    Invoke-StudyStep asof 15.12.2026
    Invoke-StudyStep export report.md
    $state=Get-Content state.json -Raw | ConvertFrom-Json
    $expected='24.12.2026','18.12.2026','22.12.2026','27.12.2026','20.12.2026','05.03.2027'
    if($state.tasks.Count -ne $expected.Count){throw 'Не все задания извлечены'}
    for($i=0;$i -lt $expected.Count;$i++){
      $task=$state.tasks[$i]
      $line=(Get-Content report.md | Where-Object { $_.StartsWith("- [ ] $($i+1). ") })
      if($task.line -ne $i+2 -or !$line -or !$line.Contains(" · "+$expected[$i])){throw "Ошибка срока в строке $($i+2)"}
    }
    Invoke-StudyStep explain 1
    "Проверено 6 сроков. Отчёт: $dir/report.md"
    return
  }
  Invoke-StudyStep analyze "$root/examples/05.md"
  Invoke-StudyStep explain 1
  Invoke-StudyStep base 10.12.2026
  Invoke-StudyStep conflicts
  Invoke-StudyStep done 3
  Invoke-StudyStep progress
  Invoke-StudyStep export report.md
  $report=Get-Content report.md -Raw
  if($report -notmatch '17.12.2026' -or $report -notmatch 'КОНФЛИКТ' -or $report -notmatch '1/3'){throw "Результат отличается от ожидаемого"}
  Write-Host "Ожидаемая ошибка при вводе 31 февраля"
  & $exe base 31.02.2026
  if($LASTEXITCODE -eq 0){throw 'Принята неверная дата'}
  Invoke-StudyStep deadlines
  "Отчёт: $dir/report.md"
}finally{
  Pop-Location
  if(!$service.HasExited){$service.Kill();$service.WaitForExit()}
}

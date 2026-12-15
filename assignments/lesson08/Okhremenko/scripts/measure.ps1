param([Parameter(Mandatory)]$Server,[Parameter(Mandatory)]$Model,$Exe='.\out\Release\studycheck.exe')
$ErrorActionPreference='Stop'
$root=(Get-Location).Path
$Exe=(Resolve-Path $Exe).Path
$Model=(Resolve-Path $Model).Path
$ref=Get-Content examples/reference.json -Raw | ConvertFrom-Json -AsHashtable
$dir=New-Item -ItemType Directory -Force "build/run-$([guid]::NewGuid())"
$serverProcess=Start-Process -FilePath $Server -ArgumentList "-m ""$Model"" --alias study -t 4 -np 1 -ngl 0 -c 4096 --host 127.0.0.1 --port 18159" -PassThru -WindowStyle Hidden -RedirectStandardError "$dir/server.log"
Push-Location $dir
try{
  $ready=$false
  foreach($i in 1..60){
    Start-Sleep -Milliseconds 500
    if($serverProcess.HasExited){throw "Проверьте $dir/server.log и порт 18159"}
    try{ $ready=(Invoke-RestMethod http://127.0.0.1:18159/health -TimeoutSec 2 -NoProxy).status -eq 'ok' }catch{}
    if($ready){break}
  }
  if(!$ready){throw 'Сервер не готов'}
  $cfg=Get-Content "$root/config.example.json" -Raw | ConvertFrom-Json
  $cfg.port=18159
  $cfg | ConvertTo-Json | Set-Content config.json
  $results=foreach($name in ($ref.Keys | Sort-Object)){
    $file="$root/examples/$name"
    $inputLines=Get-Content $file
    $proc=Start-Process $Exe -ArgumentList "analyze ""$file"" --replace" -PassThru -WindowStyle Hidden -Wait -RedirectStandardOutput "$name.out" -RedirectStandardError "$name.err"
    if($proc.ExitCode -ne 0){
      [pscustomobject]@{File=$name;Expected=$ref[$name];Actual='ERROR';Pass=$false;Ms=[int]($proc.ExitTime-$proc.StartTime).TotalMilliseconds;Citations=0;PeakClientMiB=$null}
      continue
    }
    Copy-Item state.json "$name.json"
    $tasks=(Get-Content state.json -Raw | ConvertFrom-Json).tasks
    $lines=Get-Content "$name.out"
    $ms=[int]($lines[0] -replace '^.*: ','')
    $items=@($lines | Where-Object { $_.StartsWith('- [') })
    $correct=0
    $actual=for($k=0;$k -lt $tasks.Count;$k++){
      $t=$tasks[$k]
      if($t.quote -ceq @($inputLines)[$t.line-1]){$correct++}
      $date=[regex]::Match($items[$k],' · (\d{2}\.\d{2}\.\d{4})').Groups[1].Value
      "$($t.line)$($t.kind.Substring(0,1).ToUpper())$date"
    }
    [pscustomobject]@{File=$name;Expected=$ref[$name];Actual=$actual -join ' ';Pass=($actual -join ' ') -ceq $ref[$name];Ms=$ms;Citations=$correct;PeakClientMiB=[math]::Round([int]($lines[-1] -replace '^.*: ','')/1024,1)}
  }
  $results | Export-Csv results.csv
  $results | Format-Table -AutoSize
  $serverProcess.Refresh()
  "$Model, server peak MiB = $([math]::Round($serverProcess.PeakWorkingSet64/1MB,1)), total ms = $(($results|Measure-Object Ms -Sum).Sum), $dir" | Tee-Object summary.txt
}finally{
  Pop-Location
  if(!$serverProcess.HasExited){$serverProcess.Kill();$serverProcess.WaitForExit()}
}

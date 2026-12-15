param([ValidateSet("1.5","0.5")]$Size="1.5")
$ErrorActionPreference="Stop"
$revision='91cad51170dc346986eccefdc2dd33a9da36ead9'
$hash='6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e'
if($Size -eq '0.5'){
  $revision='9217f5db79a29953eb74d5343926648285ec7e67'
  $hash='74a4da8c9fdbcd15bd1f6d01d621410d31c6fc00986f5eb687824e7b93d7a9db'
}
$file="qwen2.5-$($Size)b-instruct-q4_k_m.gguf"
New-Item -ItemType Directory -Force models | Out-Null
if(!(Test-Path "models/$file")){
  curl.exe -fL --retry 2 -o "models/$file.part" "https://huggingface.co/Qwen/Qwen2.5-$($Size)B-Instruct-GGUF/resolve/$revision/$file"
  if($LASTEXITCODE -ne 0 -or (Get-FileHash "models/$file.part").Hash -ne $hash){throw 'Ошибка скачивания или SHA-256'}
  Rename-Item "models/$file.part" $file
}
if((Get-FileHash "models/$file").Hash -ne $hash){throw 'SHA-256 не совпадает'}
"OK models/$file"

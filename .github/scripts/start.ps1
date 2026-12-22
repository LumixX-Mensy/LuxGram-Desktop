# start.ps1 PROGRAM_FOLDER : opens the finished program like a new person does, in an empty folder, and looks whether it stays open.
param([string]$folder)
$ErrorActionPreference = 'Stop'
$place = Join-Path ([IO.Path]::GetTempPath()) 'luxgram-first-start'
if (Test-Path $place) { Remove-Item $place -Recurse -Force }
New-Item -ItemType Directory "$place\TelegramForcePortable" | Out-Null
Copy-Item "$folder\LuxGram.exe" $place
Copy-Item "$folder\modules" $place -Recurse
$program = Start-Process "$place\LuxGram.exe" -WorkingDirectory $place -PassThru
Start-Sleep 25
$program.Refresh()
if ($program.HasExited) { Write-Host "::error::LuxGram closed by itself, code $($program.ExitCode)"; exit 1 }
Write-Host "LuxGram is open, window: $($program.MainWindowHandle -ne 0), memory: $([int]($program.WorkingSet64 / 1MB)) MB"
Stop-Process -Id $program.Id -Force

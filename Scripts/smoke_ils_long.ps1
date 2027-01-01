# Long Path A ILS on remaining gap losers (Piemonte already cleared at 2700s).
$ErrorActionPreference = "Stop"
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" +
            [System.Environment]::GetEnvironmentVariable("Path","User")
$gpp = Get-Command g++ -ErrorAction SilentlyContinue
if ($gpp) { $env:Path = (Split-Path $gpp.Source) + ";" + $env:Path }
$env:OMP_NUM_THREADS = "32"
$env:BPMDS_ILS_P1_PCT = "25"

Set-Location (Split-Path $PSScriptRoot -Parent)

$queue = @(
  @{ name = "Umbria";         time = 2700 },
  @{ name = "Liguria";        time = 2700 },
  @{ name = "Lazio";          time = 3600 },
  @{ name = "Emilia-Romagna"; time = 5400 }
)

foreach ($q in $queue) {
  $env:BPMDS_ILS_TIME_OVERRIDE = [string]$q.time
  Write-Host ("#### LONG {0} ILS_TIME={1}s ####" -f $q.name, $q.time)
  & powershell -NoProfile -ExecutionPolicy Bypass -File "Scripts\smoke_ils.ps1" $q.name
  if ($LASTEXITCODE -ne 0) { throw "smoke_ils failed for $($q.name): $LASTEXITCODE" }
}

Write-Host "==== LONG QUEUE DONE ===="

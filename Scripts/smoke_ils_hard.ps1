# Extra-long ILS for Lazio + Emilia (still behind Modal FILO2x after 3600/5400s).
$ErrorActionPreference = "Stop"
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" +
            [System.Environment]::GetEnvironmentVariable("Path","User")
$gpp = Get-Command g++ -ErrorAction SilentlyContinue
if ($gpp) { $env:Path = (Split-Path $gpp.Source) + ";" + $env:Path }
$env:OMP_NUM_THREADS = "32"
$env:BPMDS_ILS_P1_PCT = "20"

Set-Location (Split-Path $PSScriptRoot -Parent)
New-Item -ItemType Directory -Force -Path "Output\nest_ils" | Out-Null

$log = "Output\nest_ils\hard_queue.log"
function Log($msg) {
  $line = "[{0}] {1}" -f (Get-Date -Format "s"), $msg
  Add-Content -Path $log -Value $line
  Write-Host $line
}

Log "hard queue start"
$queue = @(
  @{ name = "Lazio";          time = 7200 },
  @{ name = "Emilia-Romagna"; time = 10800 }
)
foreach ($q in $queue) {
  $env:BPMDS_ILS_TIME_OVERRIDE = [string]$q.time
  Log ("BEGIN {0} ILS_TIME={1}s" -f $q.name, $q.time)
  & powershell -NoProfile -ExecutionPolicy Bypass -File "Scripts\smoke_ils.ps1" $q.name
  $rc = $LASTEXITCODE
  Log ("END {0} rc={1}" -f $q.name, $rc)
  if ($rc -ne 0) { throw "smoke_ils failed for $($q.name): $rc" }
}
Log "hard queue done"

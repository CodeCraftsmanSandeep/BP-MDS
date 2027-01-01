# Path A multi-start: N constructions → champion → one full ILS (Lazio / Emilia).
# Usage:
#   powershell -File Scripts\smoke_ils_ms.ps1
#   powershell -File Scripts\smoke_ils_ms.ps1 Lazio
# Env: BPMDS_MULTISTART (default 5), BPMDS_ILS_MS_PROBE (default 120), BPMDS_ILS_TIME_OVERRIDE

$ErrorActionPreference = "Stop"
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" +
            [System.Environment]::GetEnvironmentVariable("Path","User")
$gpp = Get-Command g++ -ErrorAction SilentlyContinue
if ($gpp) { $env:Path = (Split-Path $gpp.Source) + ";" + $env:Path }
$env:OMP_NUM_THREADS = "32"
if (-not $env:BPMDS_MULTISTART) { $env:BPMDS_MULTISTART = "5" }
if (-not $env:BPMDS_ILS_MS_PROBE) { $env:BPMDS_ILS_MS_PROBE = "120" }
if (-not $env:BPMDS_ILS_P1_PCT) { $env:BPMDS_ILS_P1_PCT = "25" }
if (-not $env:BPMDS_ILS_GROUP_MAX) { $env:BPMDS_ILS_GROUP_MAX = "6" }

Set-Location (Split-Path $PSScriptRoot -Parent)
. (Join-Path $PSScriptRoot "smoke_logged.ps1")
$exe = "Bin\bucket-partitioned-MDS.exe"
if (-not (Test-Path $exe)) { throw "missing $exe - run Scripts\build_win.ps1 first" }

New-Item -ItemType Directory -Force -Path "Output\nest_ils_ms" | Out-Null

# Full ILS on champion only (not split across starts).
$jobs = @(
  @{ name="Lazio";          alpha=5.5; rho=40000; topk=2; bks=3145381332.00; sheet_gap=1.378702; f2x_gap=1.029722; ils_time=7200 },
  @{ name="Emilia-Romagna"; alpha=3.0; rho=60000; topk=2; bks=5405446715.00; sheet_gap=1.351022; f2x_gap=0.766140; ils_time=10800 }
)

$only = $args
if ($only.Count -gt 0) {
  $jobs = @($jobs | Where-Object { $only -contains $_.name })
}

$summary = @()
foreach ($j in $jobs) {
  $vrp = "Inputs\FILO2\I\$($j.name).vrp"
  if (-not (Test-Path $vrp)) { throw "missing $vrp" }
  $out = "Output\nest_ils_ms\$($j.name)_ms.sol"
  $errPath = "Output\nest_ils_ms\$($j.name)_ms.err"
  $ilsTime = $j.ils_time
  if ($env:BPMDS_ILS_TIME_OVERRIDE) { $ilsTime = [int]$env:BPMDS_ILS_TIME_OVERRIDE }
  $env:BPMDS_ILS_TIME = [string]$ilsTime
  Write-Host ("==== {0} ls=4 MULTISTART={1} PROBE={2}s ILS={3}s topk={4} ====" -f `
    $j.name, $env:BPMDS_MULTISTART, $env:BPMDS_ILS_MS_PROBE, $ilsTime, $j.topk)
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $p = Invoke-BpmdsLoggedRun -Exe $exe -ArgumentList @(
    ("--alpha={0}" -f $j.alpha),
    ("--rho={0}" -f $j.rho),
    ("--topk={0}" -f $j.topk),
    "--ls=4",
    ("--input={0}" -f $vrp),
    ("--output={0}" -f $out)
  ) -ErrPath $errPath -OutPath "Output\nest_ils_ms\$($j.name)_ms.out" `
    -Bks $j.bks -F2xGap $j.f2x_gap -HeartbeatSec 30 `
    -LivePath "Output\nest_ils_ms\$($j.name)_live.json"
  $sw.Stop()
  $err = ""
  if (Test-Path $errPath) { $err = Get-Content $errPath -Raw }
  $cost = $null
  $time = $null
  $champ = $null
  $nstarts = $null
  if ($err -match 'solve finished in ([0-9.]+)s cost=([0-9.eE+-]+)') {
    $time = [double]$Matches[1]
    $cost = [double]$Matches[2]
  }
  if ($err -match 'champ_start=(-?\d+)') { $champ = [int]$Matches[1] }
  if ($err -match 'multistart=(\d+)') { $nstarts = [int]$Matches[1] }
  $gap = $null
  if ($null -ne $cost -and $j.bks -gt 0) {
    $gap = 100.0 * ($cost - $j.bks) / $j.bks
  }
  $vsSheet = $null
  if ($null -ne $gap) { $vsSheet = $gap - $j.sheet_gap }
  $vsF2x = $null
  if ($null -ne $gap) { $vsF2x = $gap - $j.f2x_gap }
  $rc = $p.ExitCode
  if ($null -eq $rc -and $null -ne $cost -and (Test-Path $out) -and ((Get-Item $out).Length -gt 0)) { $rc = 0 }
  $row = [pscustomobject]@{
    instance = $j.name
    ok = ($rc -eq 0 -and $null -ne $cost)
    rc = $rc
    cost = $cost
    gap_pct = $gap
    time_s = $time
    wall_s = [math]::Round($sw.Elapsed.TotalSeconds, 2)
    vs_sheet_pp = $vsSheet
    vs_f2x_pp = $vsF2x
    cleared = if ($null -ne $vsF2x) { $vsF2x -le 0 } else { $false }
    multistart = $nstarts
    champ_start = $champ
  }
  $summary += $row
  Write-Host ($row | ConvertTo-Json -Compress)
}

$summary | ConvertTo-Json | Set-Content "Output\nest_ils_ms\summary.json"
Write-Host "==== SUMMARY ===="
$summary | Format-Table -AutoSize

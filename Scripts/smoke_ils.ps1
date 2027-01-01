# Path A smoke: --ls=4 subset ruin-recreate ILS on the 5 FILO2x gap losers (Nest/WOLF).
# Usage:
#   powershell -File Scripts\smoke_ils.ps1
#   powershell -File Scripts\smoke_ils.ps1 Umbria
# Env (optional): BPMDS_ILS_TIME, BPMDS_ILS_GROUP_MIN, BPMDS_ILS_GROUP_MAX

$ErrorActionPreference = "Stop"
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" +
            [System.Environment]::GetEnvironmentVariable("Path","User")
$gpp = Get-Command g++ -ErrorAction SilentlyContinue
if ($gpp) { $env:Path = (Split-Path $gpp.Source) + ";" + $env:Path }
$env:OMP_NUM_THREADS = "32"

Set-Location (Split-Path $PSScriptRoot -Parent)
. (Join-Path $PSScriptRoot "smoke_logged.ps1")
$exe = "Bin\bucket-partitioned-MDS.exe"
if (-not (Test-Path $exe)) { throw "missing $exe - run Scripts\build_win.ps1 first" }

New-Item -ItemType Directory -Force -Path "Output\nest_ils" | Out-Null

# Quality-first ILS wall budgets (extra after construction). Decoupled from BP-MDS clock.
$jobs = @(
  @{ name="Umbria";         alpha=11.0; rho=10000; topk=2; bks=545507981.00;  sheet_gap=1.671324; f2x_gap=1.467626; ils_time=900 },
  @{ name="Piemonte";       alpha=7.0;  rho=40000; topk=2; bks=2627446164.00; sheet_gap=1.452535; f2x_gap=1.315872; ils_time=1200 },
  @{ name="Liguria";        alpha=5.5;  rho=40000; topk=2; bks=1426389867.00; sheet_gap=1.394333; f2x_gap=1.182715; ils_time=1200 },
  @{ name="Lazio";          alpha=5.5;  rho=40000; topk=2; bks=3145381332.00; sheet_gap=1.378702; f2x_gap=1.029722; ils_time=1800 },
  @{ name="Emilia-Romagna"; alpha=3.0;  rho=60000; topk=2; bks=5405446715.00; sheet_gap=1.351022; f2x_gap=0.766140; ils_time=2400 }
)

$only = $args
if ($only.Count -gt 0) {
  $jobs = @($jobs | Where-Object { $only -contains $_.name })
}

$summary = @()
foreach ($j in $jobs) {
  $vrp = "Inputs\FILO2\I\$($j.name).vrp"
  if (-not (Test-Path $vrp)) { throw "missing $vrp" }
  $out = "Output\nest_ils\$($j.name)_ls4.sol"
  $errPath = "Output\nest_ils\$($j.name)_ls4.err"
  $ilsTime = $j.ils_time
  if ($env:BPMDS_ILS_TIME_OVERRIDE) { $ilsTime = [int]$env:BPMDS_ILS_TIME_OVERRIDE }
  $env:BPMDS_ILS_TIME = [string]$ilsTime
  if (-not $env:BPMDS_ILS_GROUP_MAX) { $env:BPMDS_ILS_GROUP_MAX = "6" }
  Write-Host ("==== {0} ls=4 ILS_TIME={1}s ====" -f $j.name, $ilsTime)
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $p = Invoke-BpmdsLoggedRun -Exe $exe -ArgumentList @(
    ("--alpha={0}" -f $j.alpha),
    ("--rho={0}" -f $j.rho),
    ("--topk={0}" -f $j.topk),
    "--ls=4",
    ("--input={0}" -f $vrp),
    ("--output={0}" -f $out)
  ) -ErrPath $errPath -OutPath "Output\nest_ils\$($j.name)_ls4.out" `
    -Bks $j.bks -F2xGap $j.f2x_gap -HeartbeatSec 30 `
    -LivePath "Output\nest_ils\$($j.name)_live.json"
  $sw.Stop()
  $err = ""
  if (Test-Path $errPath) { $err = Get-Content $errPath -Raw }
  $cost = $null
  $time = $null
  $accepted = $null
  # Prefer final solve line — earlier "ILS accept#… cost=" also matches bare cost=
  if ($err -match 'solve finished in ([0-9.]+)s cost=([0-9.eE+-]+)') {
    $time = [double]$Matches[1]
    $cost = [double]$Matches[2]
  } elseif ($err -match 'cost=([0-9.eE+-]+)') {
    $cost = [double]$Matches[1]
  }
  if ($err -match 'ILS done iters=[0-9]+ accepted=([0-9]+)') {
    $accepted = [int]$Matches[1]
  }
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
    ils_accepted = $accepted
    ils = if ($err -match 'ils=1') { 1 } else { 0 }
  }
  $summary += $row
  Write-Host ($row | ConvertTo-Json -Compress)
}

$summary | ConvertTo-Json | Set-Content "Output\nest_ils\summary.json"
Write-Host "==== SUMMARY ===="
$summary | Format-Table -AutoSize

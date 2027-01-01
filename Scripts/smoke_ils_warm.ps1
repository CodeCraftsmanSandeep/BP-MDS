# Warm-start deep ILS from an existing .sol (quality-first).
# Usage:
#   powershell -File Scripts\smoke_ils_warm.ps1 Lazio
# Env: BPMDS_WARM_SOL, BPMDS_ILS_TIME, BPMDS_ILS_DEEP

$ErrorActionPreference = "Stop"
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" +
            [System.Environment]::GetEnvironmentVariable("Path","User")
$gpp = Get-Command g++ -ErrorAction SilentlyContinue
if ($gpp) { $env:Path = (Split-Path $gpp.Source) + ";" + $env:Path }
$env:OMP_NUM_THREADS = "32"
if (-not $env:BPMDS_ILS_DEEP) { $env:BPMDS_ILS_DEEP = "1" }
if (-not $env:BPMDS_ILS_P1_PCT) { $env:BPMDS_ILS_P1_PCT = "15" }
if (-not $env:BPMDS_ILS_P2_PCT) { $env:BPMDS_ILS_P2_PCT = "25" }

Set-Location (Split-Path $PSScriptRoot -Parent)
. (Join-Path $PSScriptRoot "smoke_logged.ps1")
$exe = "Bin\bucket-partitioned-MDS.exe"
if (-not (Test-Path $exe)) { throw "missing $exe - run Scripts\build_win.ps1 first" }

$name = "Lazio"
if ($args.Count -gt 0) { $name = $args[0] }

$jobs = @{
  "Umbria" = @{ alpha=11.0; rho=10000; topk=2; bks=545507981.00; sheet_gap=1.671324; f2x_gap=1.467626; warm="Output\nest_ils\Umbria_ls4.sol"; ils_time=120 }
  "Lazio"  = @{ alpha=5.5;  rho=40000; topk=2; bks=3145381332.00; sheet_gap=1.378702; f2x_gap=1.029722; warm="Output\nest_ils_ms\Lazio_ms.sol"; ils_time=7200 }
}
if (-not $jobs.ContainsKey($name)) { throw "unknown instance $name" }
$j = $jobs[$name]
if ($env:BPMDS_WARM_SOL) { $j.warm = $env:BPMDS_WARM_SOL }
if ($env:BPMDS_ILS_TIME) { $j.ils_time = [int]$env:BPMDS_ILS_TIME }
if (-not (Test-Path $j.warm)) { throw "missing warm sol $($j.warm)" }

New-Item -ItemType Directory -Force -Path "Output\nest_ils_warm" | Out-Null
$env:BPMDS_WARM_SOL = (Resolve-Path $j.warm).Path
$env:BPMDS_ILS_TIME = [string]$j.ils_time

$vrp = "Inputs\FILO2\I\$name.vrp"
$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$out = "Output\nest_ils_warm\${name}_warm_$stamp.sol"
$errPath = "Output\nest_ils_warm\${name}_warm_$stamp.err"
Write-Host ("==== {0} WARM deep ILS_TIME={1}s sol={2} ====" -f $name, $j.ils_time, $env:BPMDS_WARM_SOL)
Write-Host ("out={0}" -f $out)

$sw = [Diagnostics.Stopwatch]::StartNew()
$p = Invoke-BpmdsLoggedRun -Exe $exe -ArgumentList @(
  ("--alpha={0}" -f $j.alpha),
  ("--rho={0}" -f $j.rho),
  ("--topk={0}" -f $j.topk),
  "--ls=4",
  ("--input={0}" -f $vrp),
  ("--output={0}" -f $out)
) -ErrPath $errPath -OutPath "Output\nest_ils_warm\${name}_warm_$stamp.out" `
  -Bks $j.bks -F2xGap $j.f2x_gap -HeartbeatSec 30 `
  -LivePath "Output\nest_ils_warm\${name}_live.json"
$sw.Stop()

$err = ""
if (Test-Path $errPath) { $err = Get-Content $errPath -Raw }
$cost = $null
$time = $null
if ($err -match 'solve finished in ([0-9.]+)s cost=([0-9.eE+-]+)') {
  $time = [double]$Matches[1]
  $cost = [double]$Matches[2]
}
$gap = $null
if ($null -ne $cost) { $gap = 100.0 * ($cost - $j.bks) / $j.bks }
$vsF2x = $null
if ($null -ne $gap) { $vsF2x = $gap - $j.f2x_gap }
$rc = $p.ExitCode
if ($null -eq $rc -and $null -ne $cost -and (Test-Path $out) -and ((Get-Item $out).Length -gt 0)) { $rc = 0 }
$row = [pscustomobject]@{
  instance = $name
  ok = ($rc -eq 0 -and $null -ne $cost)
  rc = $rc
  cost = $cost
  gap_pct = $gap
  time_s = $time
  wall_s = [math]::Round($sw.Elapsed.TotalSeconds, 2)
  vs_f2x_pp = $vsF2x
  cleared = if ($null -ne $vsF2x) { $vsF2x -le 0 } else { $false }
}
$row | ConvertTo-Json -Compress
$row | ConvertTo-Json | Set-Content "Output\nest_ils_warm\${name}_summary.json"
if ($row.ok) {
  Copy-Item $out "Output\nest_ils_warm\${name}_best.sol" -Force
}

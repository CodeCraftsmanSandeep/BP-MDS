# Shared Nest smoke runner: stream solver progress instead of waiting silently.
# Dot-source from smoke_*.ps1, then call Invoke-BpmdsLoggedRun.

function Read-BpmdsErrLines {
  param([string]$ErrPath)
  if (-not (Test-Path $ErrPath)) { return @() }
  try {
    return @(Get-Content -Path $ErrPath -ErrorAction Stop)
  } catch {
    return @()
  }
}

function Write-BpmdsHeartbeat {
  param(
    [Diagnostics.Stopwatch]$Sw,
    [int]$ProcessId,
    $LastCost,
    [double]$Bks,
    [double]$F2xGap,
    [string]$LastLine,
    [string]$LivePath
  )
  $costTxt = "?"
  $gapTxt = "?"
  $vsTxt = "?"
  $gap = $null
  $vs = $null
  if ($null -ne $LastCost) {
    $costTxt = "{0:F4}" -f $LastCost
    if ($Bks -gt 0) {
      $gap = 100.0 * ($LastCost - $Bks) / $Bks
      $vs = $gap - $F2xGap
      $gapTxt = "{0:F4}" -f $gap
      $vsTxt = "{0:+0.000;-0.000}" -f $vs
    }
  }
  $wall = [int][math]::Round($Sw.Elapsed.TotalSeconds, 0)
  Write-Host ("[smoke] heartbeat wall={0}s pid={1} cost={2} gap={3} vs_f2x={4} last={5}" -f `
    $wall, $ProcessId, $costTxt, $gapTxt, $vsTxt, $LastLine)
  if ($LivePath) {
    $live = [pscustomobject]@{
      wall_s = $wall
      pid = $ProcessId
      cost = $LastCost
      gap_pct = $gap
      vs_f2x_pp = $vs
      last = $LastLine
      updated = (Get-Date -Format "s")
    }
    $live | ConvertTo-Json | Set-Content -Path $LivePath
  }
}

function Invoke-BpmdsLoggedRun {
  param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string[]]$ArgumentList,
    [Parameter(Mandatory = $true)][string]$ErrPath,
    [Parameter(Mandatory = $true)][string]$OutPath,
    [double]$Bks = 0,
    [double]$F2xGap = 0,
    [int]$HeartbeatSec = 30,
    [string]$LivePath = ""
  )

  $p = Start-Process -FilePath $Exe -ArgumentList $ArgumentList -NoNewWindow -PassThru `
    -RedirectStandardError $ErrPath -RedirectStandardOutput $OutPath
  $null = $p.Handle
  Write-Host ("[smoke] started pid={0} err={1}" -f $p.Id, $ErrPath)

  $seen = 0
  $lastCost = $null
  $lastLine = ""
  $lastBeat = [datetime]::MinValue
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $interesting = '\[bpmds\] (loading|loaded|solving|warm start|warm sol failed|ILS subset|ILS-p2 done|ILS-p3 done|ILS done|solve finished|champ|multistart|construct|failed)'

  while ($true) {
    $p.Refresh()
    $lines = Read-BpmdsErrLines -ErrPath $ErrPath
    if ($lines.Count -gt $seen) {
      for ($i = $seen; $i -lt $lines.Count; $i++) {
        $line = [string]$lines[$i]
        $lastLine = $line
        if ($line -match 'cost=([0-9.eE+-]+)') { $lastCost = [double]$Matches[1] }
        if ($line -match $interesting) { Write-Host $line }
      }
      $seen = $lines.Count
    }

    $now = Get-Date
    if (($now - $lastBeat).TotalSeconds -ge $HeartbeatSec) {
      Write-BpmdsHeartbeat -Sw $sw -ProcessId $p.Id -LastCost $lastCost -Bks $Bks `
        -F2xGap $F2xGap -LastLine $lastLine -LivePath $LivePath
      $lastBeat = $now
    }

    if ($p.HasExited) { break }
    Start-Sleep -Seconds 2
  }

  $p.WaitForExit()
  $p.Refresh()
  $lines = Read-BpmdsErrLines -ErrPath $ErrPath
  if ($lines.Count -gt $seen) {
    for ($i = $seen; $i -lt $lines.Count; $i++) {
      $line = [string]$lines[$i]
      $lastLine = $line
      if ($line -match 'cost=([0-9.eE+-]+)') { $lastCost = [double]$Matches[1] }
      if ($line -match $interesting -or $line -match 'solve finished') { Write-Host $line }
    }
  }
  Write-BpmdsHeartbeat -Sw $sw -ProcessId $p.Id -LastCost $lastCost -Bks $Bks `
    -F2xGap $F2xGap -LastLine $lastLine -LivePath $LivePath
  Write-Host ("[smoke] exited rc={0} wall={1:N1}s" -f $p.ExitCode, $sw.Elapsed.TotalSeconds)
  return $p
}

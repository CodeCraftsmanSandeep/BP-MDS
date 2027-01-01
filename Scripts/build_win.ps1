$ErrorActionPreference = "Stop"
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" +
            [System.Environment]::GetEnvironmentVariable("Path","User")

Set-Location (Split-Path $PSScriptRoot -Parent)
New-Item -ItemType Directory -Force -Path Bin | Out-Null

Write-Host "g++:" (Get-Command g++).Source
g++ --version | Select-Object -First 1

$utils = Get-ChildItem -Path Lib\Utils -Filter *.cpp -Recurse | ForEach-Object { $_.FullName }
$srcs = @(
  "Src\Main.cpp",
  "Lib\Bucket_Partitioned_MDS\CVRP.cpp",
  "Lib\Bucket_Partitioned_MDS\Solution.cpp",
  "Lib\Command_Line_Args.cpp",
  "Lib\Initializer.cpp",
  "Lib\Bucket_Partitioned_MDS\Solver.cpp"
) + $utils

Write-Host "sources=$($srcs.Count)"
# -lpsapi for Windows RSS helpers in Lib/Utils/Memory.cpp
$argList = @("-O3", "-std=c++17", "-fopenmp", "-IInclude") + $srcs + @("-lpsapi", "-o", "Bin\bucket-partitioned-MDS.exe")
Write-Host "compiling..."
& g++ @argList
if ($LASTEXITCODE -ne 0) { throw "g++ failed: $LASTEXITCODE" }
Write-Host "BUILD OK"
Get-Item Bin\bucket-partitioned-MDS.exe | Format-List FullName, Length, LastWriteTime

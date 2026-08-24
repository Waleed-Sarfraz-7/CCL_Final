# ============================================================================
# Runs the performance benchmark: generates inputs (small/medium/large) and
# measures single-buffer vs double-buffer lexing on each.
#   powershell -ExecutionPolicy Bypass -File tests/run_benchmark.ps1 [runs]
# ============================================================================

$ErrorActionPreference = "Stop"
$runs = 7
if ($args.Count -ge 1) { $runs = [int]$args[0] }

& (Join-Path $PSScriptRoot "generate_perf_inputs.ps1")

$exe = Join-Path $PSScriptRoot "..\mini_compiler.exe"
if (-not (Test-Path $exe)) { Write-Host "mini_compiler.exe not found - build first."; exit 1 }
$exe = (Resolve-Path $exe).Path

foreach ($size in @("small.txt", "medium.txt", "large.txt")) {
    $path = Join-Path $PSScriptRoot "..\build\perf\$size"
    Write-Host ""
    & $exe $path --bench $runs
}

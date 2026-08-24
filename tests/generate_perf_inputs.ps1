# ============================================================================
# Generates deterministic input files of different sizes for the performance
# benchmark under build/perf/.
#   powershell -ExecutionPolicy Bypass -File tests/generate_perf_inputs.ps1
#
# The content is a valid expression program so the SAME file can also be used
# for correctness runs; the benchmark itself only measures lexing.
# ============================================================================

$ErrorActionPreference = "Stop"
$dir = Join-Path $PSScriptRoot "..\build\perf"
New-Item -ItemType Directory -Force -Path $dir | Out-Null

function New-Input([string]$name, [int]$targetBytes) {
    $sb = New-Object System.Text.StringBuilder
    $i = 0
    while ($sb.Length -lt $targetBytes) {
        $i++
        [void]$sb.Append("v$i = ($i * 2 + (($i / 7) - 3.5))`r`n")
        [void]$sb.Append("s$i = v$i + $i.25 * (v$i - $i)`r`n")
    }
    $path = Join-Path $dir $name
    [System.IO.File]::WriteAllText($path, $sb.ToString())
    Write-Host ("{0}: {1} bytes" -f $name, (Get-Item $path).Length)
}

New-Input "small.txt"  50000     # ~50 KB   (~12 buffers)
New-Input "medium.txt" 1000000   # ~1 MB    (~244 buffers)
New-Input "large.txt"  10000000  # ~10 MB   (~2442 buffers)

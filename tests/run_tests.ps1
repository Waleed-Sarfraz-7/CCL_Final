# ============================================================================
# Test runner for the Mini Compiler.
# Run from the repository root after building:
#   powershell -ExecutionPolicy Bypass -File tests/run_tests.ps1
#
#  * tests/valid/     : output must equal the .expected file (default mode)
#  * tests/invalid/   : error-recovery output must equal the .expected file
#  * tests/buffering/ : SINGLE- and DOUBLE-buffer runs must both equal the
#                       .expected file (proves strategy equivalence and
#                       correct handling of buffer boundaries)
#
# Line 1 of the compiler output names the buffering strategy, so it is
# excluded from the comparison.
# ============================================================================

$ErrorActionPreference = "Stop"
$exe = Join-Path $PSScriptRoot "..\mini_compiler.exe"
if (-not (Test-Path $exe)) { Write-Host "mini_compiler.exe not found - build first."; exit 1 }
$exe = (Resolve-Path $exe).Path

$script:pass = 0
$script:fail = 0

function Get-Norm([string[]]$lines) {
    # Drop the strategy status line (names single vs double buffering);
    # everything else must be identical across strategies.
    $kept = $lines | Where-Object { $_ -notmatch '^Lexical analysis complete' }
    return ($kept -join "`n").TrimEnd()
}

function Check-Case([string]$txtPath, [string]$mode) {
    $expectedPath = $txtPath -replace '\.txt$', '.expected'
    if (-not (Test-Path $expectedPath)) {
        Write-Host ("SKIP (no .expected): " + (Split-Path $txtPath -Leaf))
        return
    }
    $want = Get-Norm (Get-Content $expectedPath)

    if ($mode -eq "buffering") {
        $outSingle = & $exe $txtPath --buffer=single
        $outDouble = & $exe $txtPath --buffer=double
        $okS = ((Get-Norm $outSingle) -eq $want)
        $okD = ((Get-Norm $outDouble) -eq $want)
        if ($okS -and $okD) {
            $script:pass++
            Write-Host ("PASS  " + (Split-Path $txtPath -Leaf) + "  [single + double]")
        } else {
            $script:fail++
            Write-Host ("FAIL  " + (Split-Path $txtPath -Leaf) +
                $(if (-not $okS) { " [single]" }) + $(if (-not $okD) { " [double]" }))
        }
    } else {
        $out = & $exe $txtPath
        if ((Get-Norm $out) -eq $want) {
            $script:pass++
            Write-Host ("PASS  " + (Split-Path $txtPath -Leaf))
        } else {
            $script:fail++
            Write-Host ("FAIL  " + (Split-Path $txtPath -Leaf))
            Write-Host "--- expected ---"; Write-Host $want
            Write-Host "--- actual -----"; Write-Host (Get-Norm $out)
        }
    }
}

foreach ($dir in @("valid", "invalid", "buffering")) {
    Write-Host ("=== " + $dir + " ===")
    $files = Get-ChildItem (Join-Path $PSScriptRoot $dir) -Filter "*.txt" | Sort-Object Name
    foreach ($f in $files) {
        Check-Case $f.FullName $dir
    }
}

Write-Host ""
Write-Host ("RESULT: " + $script:pass + " passed, " + $script:fail + " failed")
exit $(if ($script:fail -gt 0) { 1 } else { 0 })

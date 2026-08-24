# ============================================================================
# Generates the buffer-boundary test inputs in tests/buffering/ together with
# their .expected outputs. Run from the repository root:
#   powershell -ExecutionPolicy Bypass -File tests/generate_buffering_tests.ps1
#
# The double-buffer capacity is 4096 bytes per buffer, so the interesting
# sizes are: far below one buffer, exactly one buffer, and just above one
# buffer with a token straddling the boundary.
# ============================================================================

$ErrorActionPreference = "Stop"
$dir = Join-Path $PSScriptRoot "buffering"
New-Item -ItemType Directory -Force -Path $dir | Out-Null

function Write-Lines([System.Collections.Generic.List[string]]$lines, [string]$path) {
    [System.IO.File]::WriteAllLines($path, $lines)
}

# --- b01: much smaller than one buffer -------------------------------------
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("# tiny input: far below one 4096-byte buffer")
1..5 | ForEach-Object { $lines.Add("v$_ = $_ * 10") }
$lines.Add("sum = v1 + v2 + v3 + v4 + v5")
Write-Lines $lines (Join-Path $dir "b01_smaller_than_buffer.txt")

# --- b02: EXACTLY one buffer (4096 bytes incl. CRLF line breaks) ------------
$bytes = New-Object System.Text.StringBuilder
while ($bytes.Length + 12 -le 4080) { [void]$bytes.Append("ab = 1 + 2`r`n") }
# fill the remainder with a comment line so the file ends exactly at 4096
$rest = 4096 - $bytes.Length                    # >= 3 (#, z..., CR, LF)
[void]$bytes.Append("# "); [void]$bytes.Append("z" * ($rest - 4)); [void]$bytes.Append("`r`n")
if ($bytes.Length -ne 4096) { throw "b02 size is $($bytes.Length), expected 4096" }
[System.IO.File]::WriteAllText((Join-Path $dir "b02_exactly_one_buffer.txt"), $bytes.ToString())

# --- b03: identifier spanning the 4096-byte boundary ------------------------
$bytes = New-Object System.Text.StringBuilder
while ($bytes.Length + 12 -le 4056) { [void]$bytes.Append("cd = 3 * 4`r`n") }
# comment padding so that the next line starts exactly at byte 4092
$padLen = 4092 - $bytes.Length                  # "# ", x's, CRLF
[void]$bytes.Append("# "); [void]$bytes.Append("x" * ($padLen - 4)); [void]$bytes.Append("`r`n")
# "boundary_identifier" starts at byte 4092 and crosses the 4096 boundary
[void]$bytes.Append("boundary_identifier = 77`r`n")
[void]$bytes.Append("after = boundary_identifier + 1`r`n")
[System.IO.File]::WriteAllText((Join-Path $dir "b03_token_spans_boundary.txt"), $bytes.ToString())
Write-Host ("b03: bytes around boundary: [" +
    ($bytes.ToString().Substring(4088, 20).Replace("`r", "\r").Replace("`n", "\n")) + "]")

# --- b04: several buffers (about 24 KB) --------------------------------------
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("# multi-buffer input: about six 4096-byte buffers")
for ($i = 1; $i -le 600; $i++) {
    $lines.Add("w$i = $i * 2 + ((42 / 7) - 3.5)")
}
$lines.Add("last = w600 + w1 * 2")
Write-Lines $lines (Join-Path $dir "b04_multi_buffer.txt")

Write-Host "Buffering inputs written to $dir"

# --- regenerate .expected outputs using the SINGLE-buffer strategy -----------
$exe = Join-Path $PSScriptRoot "..\mini_compiler.exe"
if (-not (Test-Path $exe)) { throw "Build first: mini_compiler.exe not found." }
Get-ChildItem $dir -Filter "*.txt" | ForEach-Object {
    $expected = $_.FullName -replace '\.txt$', '.expected'
    & $exe $_.FullName --buffer=single | Out-File -FilePath $expected -Encoding ascii
    Write-Host ("  expected: " + (Split-Path $expected -Leaf))
}

# sanity check: double-buffer strategy must produce identical output
# (the status line naming the strategy is excluded from comparison)
Get-ChildItem $dir -Filter "*.txt" | ForEach-Object {
    $expected = $_.FullName -replace '\.txt$', '.expected'
    $actual = (& $exe $_.FullName --buffer=double) |
        Where-Object { $_ -notmatch '^Lexical analysis complete' }
    $want = (Get-Content $expected) |
        Where-Object { $_ -notmatch '^Lexical analysis complete' }
    if (($actual -join "`n").TrimEnd() -ne ($want -join "`n").TrimEnd()) {
        throw ("DOUBLE-BUFFER MISMATCH for " + $_.Name)
    }
}
Write-Host "Double-buffer strategy matches all .expected files."

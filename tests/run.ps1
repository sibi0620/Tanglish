# Tanglish regression runner (PowerShell).
# Usage: pwsh -File tests/run.ps1
# Requires a built compiler at the repo root (tanglishc.exe).
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$compiler = Join-Path $root "tanglishc.exe"
if (-not (Test-Path $compiler)) {
    Write-Error "compiler not found: $compiler`nBuild it first (see README)."
    exit 1
}

$caseDir = Join-Path $PSScriptRoot "cases"
$pass = 0
$fail = 0

Get-ChildItem (Join-Path $caseDir "*.tl") | ForEach-Object {
    $tl = $_.FullName
    $name = $_.BaseName
    $exe = Join-Path ([System.IO.Path]::GetTempPath()) "tl_test_$name.exe"

    & $compiler $tl -o $exe --emit=exe 2>$null
    if ($LASTEXITCODE -ne 0) {
        Write-Host ("FAIL {0} (compile)" -f $name)
        $script:fail++
        return
    }

    $actual = (& $exe 2>&1 | Out-String)
    $expectedPath = Join-Path $caseDir "$name.out"
    $expected = if (Test-Path $expectedPath) { Get-Content -Raw $expectedPath } else { "" }

    $a = ($actual -replace "`r`n", "`n").TrimEnd("`n")
    $e = ([string]$expected -replace "`r`n", "`n").TrimEnd("`n")

    if ($a -eq $e) {
        Write-Host ("ok   {0}" -f $name)
        $script:pass++
    } else {
        Write-Host ("FAIL {0}" -f $name)
        Write-Host ("  expected: [{0}]" -f $e)
        Write-Host ("  actual:   [{0}]" -f $a)
        $script:fail++
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $exe
}

Write-Host ("{0} passed, {1} failed" -f $pass, $fail)
if ($fail -gt 0) { exit 1 }

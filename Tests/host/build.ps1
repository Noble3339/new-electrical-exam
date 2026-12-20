# Build and run host-side (PC) unit tests.
# Usage: powershell -ExecutionPolicy Bypass -File .\build.ps1
$ErrorActionPreference = "Stop"

$here  = Split-Path -Parent $MyInvocation.MyCommand.Path
$inc   = Join-Path $here "..\..\BSP\Interface"
$mod   = Join-Path $here "..\..\Modules"
$cc    = "gcc"
$flags = @("-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic", "-I", $inc, "-I", $mod)

$tests = @(
    @{ name = "test_bsp_err"; srcs = @("test_bsp_err.c", (Join-Path $inc "bsp_err.c")) }
    @{ name = "test_bsp_check"; srcs = @("test_bsp_check.c", (Join-Path $inc "bsp_check.c")) }
    @{ name = "test_bsp_log"; srcs = @("test_bsp_log.c", (Join-Path $inc "bsp_log.c")) }
    @{ name = "test_bsp_log_trunc"; srcs = @("test_bsp_log_trunc.c") }
    @{ name = "test_mod_gm6020_proto"; srcs = @("test_mod_gm6020_proto.c", (Join-Path $mod "mod_gm6020_proto.c")) }
    @{ name = "test_mod_gm6020"; srcs = @("test_mod_gm6020.c", (Join-Path $mod "mod_gm6020.c"), (Join-Path $mod "mod_gm6020_proto.c")) }
    @{ name = "test_mod_oled"; srcs = @("test_mod_oled.c", (Join-Path $mod "mod_oled.c")) }
)

$failed = 0
Push-Location $here
try {
    foreach ($t in $tests) {
        $exe = "$($t.name).exe"
        $args = $flags + $t.srcs + @("-o", $exe)
        & $cc @args
        if ($LASTEXITCODE -ne 0) {
            Write-Host "COMPILE FAILED: $($t.name)"
            $failed++
            continue
        }
        & (Join-Path $here $exe)
        if ($LASTEXITCODE -ne 0) {
            Write-Host "TEST FAILED: $($t.name)"
            $failed++
        }
    }
}
finally {
    Pop-Location
}

if ($failed -ne 0) {
    Write-Host "=== $failed failure(s) ==="
    exit 1
}

Write-Host "=== all host tests passed ==="
exit 0

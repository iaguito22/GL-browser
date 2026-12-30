$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
. ..\env.ps1

$common = @('--target=x86_64-pc-windows-msvc', '-std=c++17', '-fms-runtime-lib=dll', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-DUNICODE', '-D_UNICODE', '-DNOMINMAX', '-D_WIN32_WINNT=0x0A00')

& $env:BLOOD_CC @common -c d2d_bench.cpp -o d2d_bench.obj
if ($LASTEXITCODE) { throw "d2d_bench compile failed" }
lld-link /OUT:d2d_bench.exe /SUBSYSTEM:CONSOLE d2d_bench.obj d3d11.lib dxgi.lib d2d1.lib dwrite.lib dcomp.lib dwmapi.lib user32.lib gdi32.lib ole32.lib
if ($LASTEXITCODE) { throw "d2d_bench link failed" }

& $env:BLOOD_CC @common -c gdi_bench.cpp -o gdi_bench.obj
if ($LASTEXITCODE) { throw "gdi_bench compile failed" }
lld-link /OUT:gdi_bench.exe /SUBSYSTEM:CONSOLE gdi_bench.obj gdiplus.lib dwmapi.lib user32.lib gdi32.lib ole32.lib
if ($LASTEXITCODE) { throw "gdi_bench link failed" }

Get-Item d2d_bench.exe, gdi_bench.exe | Select-Object Name, Length

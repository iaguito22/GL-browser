$ErrorActionPreference='Stop'
$bloodBin="$env:LOCALAPPDATA\Programs\Blood\bin"
if ($env:Path -notlike "*$bloodBin*") { $env:Path="$bloodBin;$env:Path" }
$candidates=@(
    (Join-Path $PSScriptRoot '..\.tools'),
    'C:\Users\iago\.t3\scratch\2026-12-30-goal-configura-blood-desde-https-f6c1cf02\.tools'
)
$t=$candidates | Where-Object { Test-Path "$_\Contents" } | Select-Object -First 1
if ($t) {
    $t=(Resolve-Path $t).Path
    $bin="$t\llvm-mingw-20261215-ucrt-x86_64\bin"
    $vc="$t\Contents\VC\Tools\MSVC\14.44.35207"
    $inc="$t\microsoft.windows.sdk.cpp\c\Include\10.0.26100.0"
    $wv="$t\microsoft.web.webview2\build\native"
    if ($env:Path -notlike "*$bin*") { $env:Path="$bin;$env:Path" }
    $env:BLOOD_CC="$bin\clang-23.exe"
    $env:INCLUDE="$vc\include;$inc\ucrt;$inc\shared;$inc\um;$inc\winrt;$wv\include"
    $env:LIB="$vc\lib\x64;$t\sdkLib\c\ucrt\x64;$t\sdkLib\c\um\x64;$wv\x64"
}
if (!$env:BLOOD_CC) { $env:BLOOD_CC='clang.exe' }
if ($env:LIB -notlike "$PSScriptRoot;*") { $env:LIB="$PSScriptRoot;$env:LIB" }

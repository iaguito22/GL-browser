$ErrorActionPreference='Stop'
$env:Path="$env:LOCALAPPDATA\Programs\Blood\bin;$env:Path"
$t=Join-Path $PSScriptRoot '..\.tools'
if (Test-Path "$t\Contents") {
    $t=(Resolve-Path $t).Path
    $bin="$t\llvm-mingw-20261215-ucrt-x86_64\bin"
    $vc="$t\Contents\VC\Tools\MSVC\14.44.35207"
    $inc="$t\microsoft.windows.sdk.cpp\c\Include\10.0.26100.0"
    $wv="$t\microsoft.web.webview2\build\native"
    $env:Path="$bin;$env:Path"
    $env:BLOOD_CC="$bin\clang-23.exe"
    $env:INCLUDE="$vc\include;$inc\ucrt;$inc\shared;$inc\um;$inc\winrt;$wv\include"
    $env:LIB="$vc\lib\x64;$t\sdkLib\c\ucrt\x64;$t\sdkLib\c\um\x64;$wv\x64"
}
if (!$env:BLOOD_CC) { $env:BLOOD_CC='clang.exe' }
$env:LIB="$PSScriptRoot;$env:LIB"

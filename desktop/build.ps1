$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
. .\env.ps1
$youtube = Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot '..\shared\youtube.js')
Set-Content -Encoding UTF8 -Path youtube.generated.hpp -Value ('static constexpr auto youtubeScript = LR"GLJS(' + $youtube + ')GLJS";')
$ads = Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot 'youtube_ads.js')
Add-Content -Encoding UTF8 -Path youtube.generated.hpp -Value ('static constexpr auto youtubeAdsScript = LR"GLJS(' + $ads + ')GLJS";')
$ads = Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot 'twitch_ads.js')
Add-Content -Encoding UTF8 -Path youtube.generated.hpp -Value ('static constexpr auto twitchAdsScript = LR"GLJS(' + $ads + ')GLJS";')
$light = Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot 'youtube_light.js')
Add-Content -Encoding UTF8 -Path youtube.generated.hpp -Value ('static constexpr auto youtubeLightScript = LR"GLJS(' + $light + ')GLJS";')
$float = Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot 'float_video.js')
Add-Content -Encoding UTF8 -Path youtube.generated.hpp -Value ('static constexpr auto floatScript = LR"GLJS(' + $float + ')GLJS";')
& $env:BLOOD_CC --target=x86_64-pc-windows-msvc -std=c++17 -fms-runtime-lib=dll -Os -ffunction-sections -fdata-sections -Wall -Wextra -Werror -Wno-unused-parameter -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -c windows.cpp -o glhost.obj
if ($LASTEXITCODE) {throw "Windows adapter compilation failed"}
llvm-lib /out:glhost.lib glhost.obj
if ($LASTEXITCODE) {throw "Library creation failed"}
blood check
if ($LASTEXITCODE) {throw 'Check failed'}
blood test
if ($LASTEXITCODE) {throw 'Tests failed'}
blood test --release --seeds 128
if ($LASTEXITCODE) {throw 'Seeded release tests failed'}
blood lint --dead
if ($LASTEXITCODE) {throw 'Lint failed'}
blood build --release --opt s -o GL-browser.exe
if ($LASTEXITCODE) {throw 'Build failed'}
& .\scripts\set_icon.ps1 GL-browser.exe icon.ico

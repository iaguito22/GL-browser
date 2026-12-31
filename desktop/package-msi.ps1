param([string]$WixBin = $env:WIX_BIN)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if (!(Test-Path .\GL-browser.exe)) { throw 'Run build.ps1 first.' }
    if (!$WixBin) { $WixBin = Split-Path (Get-Command candle.exe).Source }
    $version = [regex]::Match((Get-Content .\host.hpp -Raw), 'GL_VERSION = L"([\d.]+)"').Groups[1].Value
    if (!$version) { throw 'Missing GL_VERSION' }
    $out = New-Item -ItemType Directory -Force -Path .\dist
    & "$WixBin\candle.exe" -nologo -arch x64 "-dVersion=$version" -out "$out\installer.wixobj" installer.wxs
    if ($LASTEXITCODE) { throw 'MSI compilation failed' }
    & "$WixBin\light.exe" -nologo -ext WixUIExtension -cultures:es-es -spdb -out "$out\GL-browser-Setup.msi" "$out\installer.wixobj"
    if ($LASTEXITCODE) { throw 'MSI linking failed' }
    Get-Item "$out\GL-browser-Setup.msi"
} finally {
    Pop-Location
}

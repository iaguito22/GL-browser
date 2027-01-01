param([string]$WixBin = $env:WIX_BIN)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if (!(Test-Path .\GL-browser.exe)) { throw 'Run build.ps1 first.' }
    if (!$WixBin) {
        $cmd = Get-Command candle.exe -ErrorAction SilentlyContinue
        if ($cmd) {
            $WixBin = Split-Path $cmd.Source
        } elseif ($env:WIX -and (Test-Path "$env:WIX\bin\candle.exe")) {
            $WixBin = "$env:WIX\bin"
        } else {
            $found = Get-ChildItem 'C:\Program Files (x86)\WiX Toolset*\bin\candle.exe', 'C:\Program Files\WiX Toolset*\bin\candle.exe' -ErrorAction SilentlyContinue |
                Sort-Object FullName -Descending | Select-Object -First 1
            if ($found) { $WixBin = Split-Path $found.FullName }
        }
    }
    if (!$WixBin -or !(Test-Path "$WixBin\candle.exe")) {
        throw 'WiX Toolset 3 not found. Install WiX 3, add it to PATH, or pass -WixBin <path>.'
    }
    $version = [regex]::Match((Get-Content .\host.hpp -Raw), 'GL_VERSION = L"([\d.]+)"').Groups[1].Value
    if (!$version) { throw 'Missing GL_VERSION in host.hpp' }
    $pkgVersion = [regex]::Match((Get-Content .\package.blood -Raw), 'version:\s*"([\d.]+)"').Groups[1].Value
    if ($pkgVersion -and $pkgVersion -ne $version) {
        throw "Version mismatch: host.hpp has GL_VERSION=$version but package.blood has version=$pkgVersion"
    }
    $out = New-Item -ItemType Directory -Force -Path .\dist
    & "$WixBin\candle.exe" -nologo -arch x64 "-dVersion=$version" -out "$out\installer.wixobj" installer.wxs
    if ($LASTEXITCODE) { throw 'MSI compilation failed' }
    & "$WixBin\light.exe" -nologo -ext WixUIExtension -cultures:es-es -spdb -out "$out\GL-browser-Setup.msi" "$out\installer.wixobj"
    if ($LASTEXITCODE) { throw 'MSI linking failed' }
    Get-Item "$out\GL-browser-Setup.msi"
} finally {
    Pop-Location
}

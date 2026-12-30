# Dot-source this file to configure Android SDK, NDK r28c, JDK 21, and Blood 0.0.26 paths.
# Usage: . "$PSScriptRoot\android-env.ps1"

$ErrorActionPreference = 'Stop'

# Core roots
$env:JAVA_HOME = 'C:\Users\iago\Documents\Codex\2026-11-02\files-pasted-by-the-user-encargo\work\tools\jdk21\jdk-21.0.13+9'
$env:ANDROID_HOME = 'C:\Users\iago\Documents\Codex\2026-11-02\files-pasted-by-the-user-encargo\work\tools\android-sdk'
$env:ANDROID_SDK_ROOT = $env:ANDROID_HOME
$env:ANDROID_NDK_HOME = Join-Path $env:ANDROID_HOME 'ndk\28.2.13676358'
$env:ANDROID_NDK_ROOT = $env:ANDROID_NDK_HOME
$env:BLOOD_HOME = Join-Path $env:LOCALAPPDATA 'Programs\Blood'

# SDK / Build-Tools / Platform (prefer 37.0.0 if present, fallback to 36.0.0)
$bt37 = Join-Path $env:ANDROID_HOME 'build-tools\37.0.0'
$bt36 = Join-Path $env:ANDROID_HOME 'build-tools\36.0.0'
$env:BUILD_TOOLS_DIR = if (Test-Path $bt37) { $bt37 } else { $bt36 }
$env:PLATFORM_DIR = Join-Path $env:ANDROID_HOME 'platforms\android-37.0'
$env:ANDROID_JAR = Join-Path $env:PLATFORM_DIR 'android.jar'
$env:PLATFORM_TOOLS_DIR = Join-Path $env:ANDROID_HOME 'platform-tools'
$env:EMULATOR_DIR = Join-Path $env:ANDROID_HOME 'emulator'
$env:CMDLINE_TOOLS_BIN = Join-Path $env:ANDROID_HOME 'cmdline-tools\latest\bin'

# Helper executables
$env:AAPT2 = Join-Path $env:BUILD_TOOLS_DIR 'aapt2.exe'
$env:D8 = Join-Path $env:BUILD_TOOLS_DIR 'd8.bat'
$env:ZIPALIGN = Join-Path $env:BUILD_TOOLS_DIR 'zipalign.exe'
$env:APKSIGNER = Join-Path $env:BUILD_TOOLS_DIR 'apksigner.bat'
$env:ADB = Join-Path $env:PLATFORM_TOOLS_DIR 'adb.exe'
$env:EMULATOR = Join-Path $env:EMULATOR_DIR 'emulator.exe'
$env:ANDROID_CLI = Join-Path $env:CMDLINE_TOOLS_BIN 'android.exe'
$env:JAVAC = Join-Path $env:JAVA_HOME 'bin\javac.exe'
$env:KEYTOOL = Join-Path $env:JAVA_HOME 'bin\keytool.exe'
$env:BLOOD = Join-Path $env:BLOOD_HOME 'bin\blood.exe'

# NDK LLVM toolchain (r28c, API 28+, Clang 19.0.1)
$env:NDK_LLVM_BIN = Join-Path $env:ANDROID_NDK_HOME 'toolchains\llvm\prebuilt\windows-x86_64\bin'
$env:NDK_CLANG = Join-Path $env:NDK_LLVM_BIN 'clang.exe'
$env:NDK_SYSROOT = Join-Path $env:ANDROID_NDK_HOME 'toolchains\llvm\prebuilt\windows-x86_64\sysroot'
$env:CLANG_ARM64 = Join-Path $env:NDK_LLVM_BIN 'aarch64-linux-android28-clang.cmd'
$env:CLANG_X86_64 = Join-Path $env:NDK_LLVM_BIN 'x86_64-linux-android28-clang.cmd'
$env:LLVM_NM = Join-Path $env:NDK_LLVM_BIN 'llvm-nm.exe'
$env:LLVM_READOBJ = Join-Path $env:NDK_LLVM_BIN 'llvm-readobj.exe'
$env:LLVM_STRIP = Join-Path $env:NDK_LLVM_BIN 'llvm-strip.exe'

# Debug signing keystore (fresh local keystore for this project)
$env:DEBUG_KEYSTORE = Join-Path $PSScriptRoot 'debug.keystore'

# Important Windows Blood note:
# - Do NOT set BLOOD_CC to .cmd wrappers (Blood cannot spawn them).
# - `blood build --target android-arm64 --emit cdylib` auto-discovers ANDROID_NDK_HOME
#   (and also accepts BLOOD_CC=$env:NDK_CLANG). We intentionally do NOT overwrite
#   BLOOD_CC here so host Windows `blood test` / `blood build` keep working.

# Prepend tools to PATH idempotently
$addPaths = @(
    (Join-Path $env:BLOOD_HOME 'bin'),
    (Join-Path $env:JAVA_HOME 'bin'),
    $env:BUILD_TOOLS_DIR,
    $env:PLATFORM_TOOLS_DIR,
    $env:EMULATOR_DIR,
    $env:CMDLINE_TOOLS_BIN,
    $env:NDK_LLVM_BIN
)
$current = $env:Path -split ';' | Where-Object { $_ -ne '' }
$newPaths = @()
foreach ($p in $addPaths) {
    if ((Test-Path $p) -and ($current -notcontains $p) -and ($newPaths -notcontains $p)) {
        $newPaths += $p
    }
}
if ($newPaths.Count -gt 0) {
    $env:Path = ($newPaths + $current) -join ';'
}

# Convenience PowerShell variables mirroring env vars
$JAVA_HOME = $env:JAVA_HOME
$ANDROID_HOME = $env:ANDROID_HOME
$ANDROID_NDK_HOME = $env:ANDROID_NDK_HOME
$BLOOD_HOME = $env:BLOOD_HOME
$AAPT2 = $env:AAPT2
$D8 = $env:D8
$ZIPALIGN = $env:ZIPALIGN
$APKSIGNER = $env:APKSIGNER
$CLANG_ARM64 = $env:CLANG_ARM64
$CLANG_X86_64 = $env:CLANG_X86_64
$ADB = $env:ADB
$EMULATOR = $env:EMULATOR
$ANDROID_JAR = $env:ANDROID_JAR
$NDK_CLANG = $env:NDK_CLANG
$DEBUG_KEYSTORE = $env:DEBUG_KEYSTORE

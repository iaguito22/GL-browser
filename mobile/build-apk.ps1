param(
    [switch]$SkipArm64Blood,
    [switch]$SkipX86Shim,
    [string]$KeystorePath = ""
)

$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$AndroidDir = Join-Path $Root 'android'
$JniDir = Join-Path $Root 'jni'
$CoreDir = Join-Path $Root 'core'
$ScriptsDir = Join-Path $Root 'scripts'
$BuildDir = Join-Path $Root 'build'
$DistDir = Join-Path $Root 'dist'

# Source toolchain environment created by @toolchain
$EnvScript = Join-Path $ScriptsDir 'android-env.ps1'
if (-not (Test-Path $EnvScript)) {
    throw "Missing $EnvScript"
}
. $EnvScript

$Keystore = if ($KeystorePath) { $KeystorePath } elseif ($env:DEBUG_KEYSTORE -and (Test-Path $env:DEBUG_KEYSTORE)) { $env:DEBUG_KEYSTORE } else { Join-Path $Root '..\..\lumen-mobile\scripts\debug.keystore' }
$AndroidJar = $env:ANDROID_JAR
$Aapt2 = $env:AAPT2
$D8 = $env:D8
$Zipalign = $env:ZIPALIGN
$Apksigner = $env:APKSIGNER
$Javac = $env:JAVAC
$JarExe = Join-Path $env:JAVA_HOME 'bin\jar.exe'
$BloodExe = $env:BLOOD
$ClangArm64 = $env:CLANG_ARM64
$ClangX86 = $env:CLANG_X86_64

Write-Host "=== Lumen Mobile APK Build ===" -ForegroundColor Cyan
Write-Host "Build-Tools: $env:BUILD_TOOLS_DIR"
Write-Host "Platform:    $AndroidJar"
Write-Host "NDK:         $env:ANDROID_NDK_HOME"
Write-Host "Blood:       $BloodExe"

# Clean build dir
if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
New-Item -ItemType Directory -Force -Path $BuildDir, $DistDir, `
    (Join-Path $BuildDir 'gen'), `
    (Join-Path $BuildDir 'classes'), `
    (Join-Path $BuildDir 'dex'), `
    (Join-Path $BuildDir 'lib\arm64-v8a'), `
    (Join-Path $BuildDir 'lib\x86_64') | Out-Null

# 1. Compile Android resources with aapt2
Write-Host "[1/6] Compiling resources with aapt2..." -ForegroundColor Yellow
$ResZip = Join-Path $BuildDir 'res.zip'
& $Aapt2 compile --dir (Join-Path $AndroidDir 'res') -o $ResZip
if ($LASTEXITCODE -ne 0) { throw "aapt2 compile failed" }

$UnalignedApk = Join-Path $BuildDir 'lumen-unaligned.apk'
& $Aapt2 link -o $UnalignedApk `
    -I $AndroidJar `
    --manifest (Join-Path $AndroidDir 'AndroidManifest.xml') `
    --java (Join-Path $BuildDir 'gen') `
    --auto-add-overlay `
    $ResZip
if ($LASTEXITCODE -ne 0) { throw "aapt2 link failed" }

# 2. Compile Java sources with javac (Java 11 target for d8 speed & API 28+ compatibility)
Write-Host "[2/6] Compiling Java sources..." -ForegroundColor Yellow
$JavaFiles = @()
$JavaFiles += Get-ChildItem -Recurse -Filter '*.java' (Join-Path $AndroidDir 'src') | Select-Object -ExpandProperty FullName
$JavaFiles += Get-ChildItem -Recurse -Filter '*.java' (Join-Path $BuildDir 'gen') | Select-Object -ExpandProperty FullName
$ArgFile = Join-Path $BuildDir 'sources.txt'
$JavaFiles | ForEach-Object { '"' + ($_ -replace '\\','/') + '"' } | Set-Content -Encoding ASCII $ArgFile

& $Javac -encoding UTF-8 -source 11 -target 11 -cp $AndroidJar -d (Join-Path $BuildDir 'classes') "@$ArgFile"
if ($LASTEXITCODE -ne 0) { throw "javac failed" }

# 3. Dex bytecode with d8
Write-Host "[3/6] Dexing with d8..." -ForegroundColor Yellow
$DexJar = Join-Path $BuildDir 'classes.jar'
& $JarExe cf $DexJar -C (Join-Path $BuildDir 'classes') .
if ($LASTEXITCODE -ne 0) { throw "jar packaging failed" }

& $D8 --min-api 28 --lib $AndroidJar --output (Join-Path $BuildDir 'dex') $DexJar
if ($LASTEXITCODE -ne 0) { throw "d8 failed" }

# 4. Build native libraries:
#    - arm64-v8a: real Blood 0.0.26 `liblumen_core.so` + `liblumen_jni.so` linked against it
#    - x86_64:    ABI-identical `lumen_core_x86_shim.c` + `lumen_jni.c` -> `liblumen_jni.so` (emulator `oto10wh`)
Write-Host "[4/6] Building native libraries..." -ForegroundColor Yellow
$ArmOut = Join-Path $BuildDir 'lib\arm64-v8a'
$X86Out = Join-Path $BuildDir 'lib\x86_64'
$BuiltArm64Real = $false
$BuiltArm64 = $false
$BuiltX86 = $false

$BloodArmSo = Join-Path $ArmOut 'liblumen_core.so'
$PrebuiltBloodArmSo = Join-Path $CoreDir 'target\arm64-v8a\liblumen_core.so'
if (-not $SkipArm64Blood -and (Test-Path $PrebuiltBloodArmSo)) {
    Copy-Item -Force $PrebuiltBloodArmSo $BloodArmSo
    $BuiltArm64Real = $true
    Write-Host "  -> Using prebuilt Blood arm64 liblumen_core.so: $((Get-Item $BloodArmSo).Length) bytes" -ForegroundColor Green
} elseif (-not $SkipArm64Blood -and (Test-Path $BloodExe) -and (Test-Path (Join-Path $CoreDir 'package.blood'))) {
    Write-Host "  -> Cross-compiling Blood 0.0.26 core for android-arm64 (cdylib, --release)..."
    # IMPORTANT (from @toolchain): do NOT set BLOOD_CC to .cmd wrappers; Blood auto-discovers ANDROID_NDK_HOME.
    $SavedBloodCc = $env:BLOOD_CC
    Remove-Item Env:BLOOD_CC -ErrorAction SilentlyContinue
    Push-Location $CoreDir
    try {
        & $BloodExe build --target android-arm64 --emit cdylib --release -o $BloodArmSo
        if ($LASTEXITCODE -eq 0 -and (Test-Path $BloodArmSo)) {
            $BuiltArm64Real = $true
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $PrebuiltBloodArmSo) | Out-Null
            Copy-Item -Force $BloodArmSo $PrebuiltBloodArmSo
            Write-Host "     Real Blood arm64 liblumen_core.so: $((Get-Item $BloodArmSo).Length) bytes" -ForegroundColor Green
        } else {
            Write-Warning "Blood android-arm64 cdylib build failed (exit $LASTEXITCODE)"
        }
    } finally {
        Pop-Location
        if ($null -ne $SavedBloodCc) { $env:BLOOD_CC = $SavedBloodCc }
    }
}

if ($BuiltArm64Real) {
    Write-Host "  -> Compiling arm64-v8a liblumen_jni.so linked to real Blood liblumen_core.so..."
    & $ClangArm64 -O2 -shared -fPIC -DLUMEN_REAL_BLOOD `
        -I $CoreDir `
        (Join-Path $JniDir 'lumen_jni.c') `
        -L $ArmOut -llumen_core -llog "-Wl,-rpath,`$ORIGIN" "-Wl,-z,max-page-size=16384" `
        -o (Join-Path $ArmOut 'liblumen_jni.so')
    if ($LASTEXITCODE -ne 0) { throw "arm64-v8a JNI link failed" }
    $BuiltArm64 = $true
} else {
    Write-Host "  -> Compiling arm64-v8a liblumen_jni.so (ABI shim fallback)..."
    Remove-Item -Force -ErrorAction SilentlyContinue $BloodArmSo
    & $ClangArm64 -O2 -shared -fPIC `
        -I $CoreDir `
        (Join-Path $JniDir 'lumen_jni.c') `
        (Join-Path $JniDir 'lumen_core_x86_shim.c') `
        -lm -llog "-Wl,-z,max-page-size=16384" `
        -o (Join-Path $ArmOut 'liblumen_jni.so')
    if ($LASTEXITCODE -ne 0) { throw "arm64-v8a shim compile failed" }
    $BuiltArm64 = $true
}

if (-not $SkipX86Shim) {
    Write-Host "  -> Compiling x86_64 liblumen_jni.so (ABI shim for emulator oto10wh)..."
    & $ClangX86 -O2 -shared -fPIC `
        -I $CoreDir `
        (Join-Path $JniDir 'lumen_jni.c') `
        (Join-Path $JniDir 'lumen_core_x86_shim.c') `
        -lm -llog "-Wl,-z,max-page-size=16384" `
        -o (Join-Path $X86Out 'liblumen_jni.so')
    if ($LASTEXITCODE -ne 0) { throw "x86_64 JNI compile failed" }
    $BuiltX86 = $true
}

# 5. Package classes.dex + lib/<abi>/*.so into APK (aligned uncompressed .so for extractNativeLibs=false compatibility)
Write-Host "[5/6] Packaging classes.dex and native libs into APK..." -ForegroundColor Yellow
$DexFile = Join-Path $BuildDir 'dex\classes.dex'
$PyScript = @"
import os, zipfile
apk = r'$UnalignedApk'
dex = r'$DexFile'
lib_root = r'$(Join-Path $BuildDir 'lib')'
with zipfile.ZipFile(apk, 'a') as z:
    z.write(dex, 'classes.dex', compress_type=zipfile.ZIP_DEFLATED)
    for abi in sorted(os.listdir(lib_root)):
        abi_dir = os.path.join(lib_root, abi)
        if not os.path.isdir(abi_dir):
            continue
        for fn in sorted(os.listdir(abi_dir)):
            if fn.endswith('.so'):
                full = os.path.join(abi_dir, fn)
                arc = f'lib/{abi}/{fn}'
                z.write(full, arc, compress_type=zipfile.ZIP_STORED)
                print(f'  + {arc} ({os.path.getsize(full):,} bytes)')
"@
$PyFile = Join-Path $BuildDir 'pack_apk.py'
Set-Content -Encoding UTF8 $PyFile $PyScript
python $PyFile
if ($LASTEXITCODE -ne 0) { throw "APK packaging failed" }

# 6. Align (4-byte + page-align uncompressed .so) and sign with debug keystore
Write-Host "[6/6] Running zipalign and apksigner..." -ForegroundColor Yellow
$AlignedApk = Join-Path $BuildDir 'lumen-aligned.apk'
$FinalApk = Join-Path $DistDir 'lumen-mobile.apk'
& $Zipalign -f -p 4 $UnalignedApk $AlignedApk
if ($LASTEXITCODE -ne 0) { throw "zipalign failed" }

if (-not (Test-Path $Keystore)) {
    throw "Debug keystore not found at $Keystore"
}

& $Apksigner sign --ks $Keystore --ks-pass pass:android --key-pass pass:android --ks-key-alias androiddebugkey --out $FinalApk $AlignedApk
if ($LASTEXITCODE -ne 0) { throw "apksigner failed" }

& $Apksigner verify $FinalApk
if ($LASTEXITCODE -ne 0) { throw "apksigner verify failed" }

$SizeBytes = (Get-Item $FinalApk).Length
$SizeKB = [math]::Round($SizeBytes / 1KB, 1)
$SizeMB = [math]::Round($SizeBytes / 1MB, 2)
Write-Host "=== SUCCESS ===" -ForegroundColor Green
Write-Host "APK: $FinalApk ($SizeMB MB / $SizeKB KB / $SizeBytes bytes)"
Write-Host "arm64-v8a: built=$BuiltArm64 (real Blood core=$BuiltArm64Real)"
Write-Host "x86_64:    built=$BuiltX86 (ABI shim for emulator)"

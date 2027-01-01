# Baut publish\Hushlid.exe. Mit -Test zuerst die Tests (build\).
# Braucht LLVM-MinGW: winget install MartinStorsjo.LLVM-MinGW.UCRT
param([switch]$Test)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$clang = (Get-Command x86_64-w64-mingw32-clang++ -ErrorAction SilentlyContinue).Source
if (-not $clang) {
    $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
    $clang = (Get-Command x86_64-w64-mingw32-clang++ -ErrorAction Stop).Source
}
$windres = Join-Path (Split-Path $clang) 'x86_64-w64-mingw32-windres.exe'

New-Item -ItemType Directory -Force build, publish | Out-Null

$flags = '-std=c++20', '-Os', '-flto', '-fno-exceptions', '-fno-rtti', '-DUNICODE', '-D_UNICODE',
         '-D_WIN32_WINNT=0x0A00', '-Wall', '-Wextra', '-Wno-missing-field-initializers', '-static', '-s'
$libs = '-lole32', '-luuid', '-luser32', '-lgdi32', '-lgdiplus', '-lshell32', '-ladvapi32', '-lcomctl32', '-ldwmapi', '-luxtheme'
$core = 'src/core/core.cpp', 'src/core/languages.cpp'
$app = $core + @('src/win/app.cpp', 'src/win/window.cpp', 'src/win/audio.cpp')

& $windres --include-dir src/res src/res/app.rc -O coff -o build/app.res.o
if ($LASTEXITCODE) { exit $LASTEXITCODE }

if ($Test) {
    & $clang @flags -municode -mconsole tests/tests.cpp @core -o build/tests.exe
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    & ./build/tests.exe
    if ($LASTEXITCODE) { exit $LASTEXITCODE }

    & $clang @flags -municode -mconsole tests/uitest.cpp @app build/app.res.o @libs -o build/uitest.exe
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    & ./build/uitest.exe
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}

& $clang @flags -municode -mwindows src/win/main.cpp @app build/app.res.o @libs -o publish/Hushlid.exe
if ($LASTEXITCODE) { exit $LASTEXITCODE }
"publish\Hushlid.exe: {0:N0} KB" -f ((Get-Item publish\Hushlid.exe).Length / 1KB)

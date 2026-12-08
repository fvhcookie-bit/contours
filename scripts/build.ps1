[CmdletBinding()]
param(
    [switch]$Configure,
    [switch]$Build,
    [switch]$Test,
    [string]$VsRoot
)

# Сборка и проверка ядра одной командой.
# Вызов: pwsh -NoProfile -File .\scripts\build.ps1 -Configure -Build -Test
#
# Активирует окружение MSVC, конфигурирует CMake и запускает тесты.
# Повторяемый способ сборки (требование H6/H9: проверка выполняется реально).
# Путь к VS: параметр -VsRoot, затем CONTOURS_VS_ROOT, затем vswhere.
# Для установки в нестандартном месте задайте CONTOURS_VS_ROOT, если vswhere её не находит.

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$vsWhere = if (${env:ProgramFiles(x86)}) {
    Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
} else {
    'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
}
$vs = if ($VsRoot) { $VsRoot } elseif ($env:CONTOURS_VS_ROOT) { $env:CONTOURS_VS_ROOT } else {
    if (-not (Test-Path $vsWhere)) {
        throw "Не найден vswhere.exe: $vsWhere. Укажите -VsRoot или CONTOURS_VS_ROOT."
    }
    & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath |
        Select-Object -First 1
}
if (-not $vs) { throw 'Visual Studio не найдено через vswhere. Укажите -VsRoot или CONTOURS_VS_ROOT.' }
$vcvars = "$vs\VC\Auxiliary\Build\vcvarsall.bat"
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$ninja = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
$buildDir = Join-Path $root "build"

if (-not (Test-Path $vcvars)) { throw "Не найден vcvarsall.bat: $vcvars" }
if (-not (Test-Path $cmake)) { throw "Не найден cmake: $cmake" }
if (-not (Test-Path $ninja)) { throw "Не найден ninja: $ninja" }

# Активируем окружение MSVC и выполняем команду в нём.
# Используем cmd, так как vcvarsall.bat задаёт переменные окружения для текущего процесса.
$vcvarsCmd = "`"$vcvars`" x64 >nul && "

if ($Configure -or -not (Test-Path (Join-Path $buildDir "build.ninja")) -or
    -not (Test-Path (Join-Path $buildDir "compile_commands.json"))) {
    Write-Host '== Конфигурация CMake =='
    $cmd = "$vcvarsCmd `"$cmake`" -S `"$root`" -B `"$buildDir`" -G Ninja -DCMAKE_MAKE_PROGRAM=`"$ninja`" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON"
    & cmd.exe /c $cmd
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if ($Build -or $Configure) {
    Write-Host '== Сборка =='
    $cmd = "$vcvarsCmd `"$cmake`" --build `"$buildDir`""
    & cmd.exe /c $cmd
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if ($Test -or $Configure) {
    Write-Host '== Тесты =='
    $cmd = "$vcvarsCmd `"$cmake`" --build `"$buildDir`" --target test"
    & cmd.exe /c $cmd
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host 'Готово.'
exit 0

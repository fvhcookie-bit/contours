[CmdletBinding()]
param(
    [switch]$Configure,
    [switch]$Build,
    [switch]$Test
)

# Сборка и проверка ядра одной командой.
# Вызов: pwsh -NoProfile -File .\scripts\build.ps1 -Configure -Build -Test
#
# Активирует окружение MSVC, конфигурирует CMake и запускает тесты.
# Повторяемый способ сборки (требование H6/H9: проверка выполняется реально).

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$vs = "D:\Program Files\Microsoft Visual Studio\18\Community"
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

# Гейты инженерного стандарта для ядра contours.
# Одна команда выполняет все доступные проверки качества (H6/H9):
#   pwsh -NoProfile -File .\scripts\lint.ps1
# Покрывает гейты стандарта:
#   Q-01 форматирование (clang-format, диф должен быть пуст)
#   Q-02 статический анализ (clang-tidy, профиль стандарта)
# Сборка и юнит-тесты (Q-04) — отдельный scripts\build.ps1 -Build -Test.
# Секреты (Q-07) — scripts\security-check.ps1 (и Git hook pre-commit).
# Аудит CVE (Q-08) — scripts\cve-audit.ps1.
# Путь к VS: параметр -VsRoot, затем CONTOURS_VS_ROOT, затем vswhere.
# Для установки в нестандартном месте задайте CONTOURS_VS_ROOT, если vswhere её не находит.

[CmdletBinding()]
param(
    [switch]$Fix,  # применить clang-format к файлам (иначе — только проверка)
    [string]$VsRoot
)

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
$llvm = "$vs\VC\Tools\Llvm\x64\bin"
$clangFormat = "$llvm\clang-format.exe"
$clangTidy = "$llvm\clang-tidy.exe"

if (-not (Test-Path $clangFormat)) { throw "Не найден clang-format: $clangFormat" }
if (-not (Test-Path $clangTidy)) { throw "Не найден clang-tidy: $clangTidy" }

$sources = @(Get-ChildItem core\*.h, core\*.cpp, tests\*.cpp | ForEach-Object { $_.FullName })
if ($sources.Count -eq 0) { throw 'Не найдены исходники core/ и tests/.' }

# --- Q-01: форматирование ---
Write-Host '== Q-01: clang-format =='

if ($Fix) {
    foreach ($file in $sources) {
        $formatted = & $clangFormat $file | Out-String
        # clang-format выводит в системной кодировке; пишем как есть,
        # сохраняя финальный перевод строки исходника.
        $original = [System.IO.File]::ReadAllText($file)
        $formattedNorm = ($formatted -replace "`r`n", "`n").TrimEnd("`n")
        $originalNorm = ($original -replace "`r`n", "`n").TrimEnd("`n")
        if ($formattedNorm -ne $originalNorm) {
            $nl = if ($original.Contains("`r`n")) { "`r`n" } else { "`n" }
            [System.IO.File]::WriteAllText($file, $formattedNorm + $nl)
            Write-Host "исправлен: $(Split-Path -Leaf $file)"
        }
    }
    Write-Host 'Форматирование применено.'
    exit 0
}

$diffs = @()
foreach ($file in $sources) {
    $formatted = (& $clangFormat $file) -join "`n"
    $original = [System.IO.File]::ReadAllText($file)
    $formattedNorm = $formatted.TrimEnd("`n")
    $originalNorm = ($original -replace "`r`n", "`n").TrimEnd("`n")
    if ($formattedNorm -ne $originalNorm) {
        $diffs += Split-Path -Leaf $file
    }
}

if ($diffs.Count -gt 0) {
    Write-Error ("Q-01 провален: файлы не соответствуют .clang-format: " + ($diffs -join ', ') +
        ". Исправить: pwsh -NoProfile -File .\scripts\lint.ps1 -Fix")
}
Write-Host "Q-01 пройден: $($sources.Count) файлов соответствуют формату."

# --- Q-02: статический анализ ---
Write-Host '== Q-02: clang-tidy =='

if (-not (Test-Path build\compile_commands.json)) {
    throw "Не найден build\compile_commands.json. Выполните конфигурацию: " +
        "scripts\build.ps1 (с -DCMAKE_EXPORT_COMPILE_COMMANDS=ON) или пересоздайте build."
}

$cppFiles = @(Get-ChildItem core\*.cpp | ForEach-Object { $_.FullName.Replace($root + '\', '').Replace('\', '/') })
$findings = @()
foreach ($file in $cppFiles) {
    $output = & $clangTidy $file --p=build --header-filter='core/.*' 2>&1 |
        Where-Object { $_ -match 'warning:|error:' }
    if ($output) { $findings += $output }
}

if ($findings.Count -gt 0) {
    $findings | ForEach-Object { Write-Host $_ }
    Write-Error ("Q-02 провален: находок clang-tidy: $($findings.Count). " +
        "Код исправлять, а не предупреждение (F2); исключение — только с записью причины в .clang-tidy.")
}
Write-Host "Q-02 пройден: находок в $($cppFiles.Count) файлах ядра — 0."

Write-Host 'lint.ps1: все проверки пройдены.'
exit 0

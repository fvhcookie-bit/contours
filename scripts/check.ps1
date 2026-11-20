[CmdletBinding()]
param(
    [switch]$All
)

# Единая точка запуска проверок проекта.
# Вызов: pwsh -NoProfile -File .\scripts\check.ps1
#
# Проверяет: безопасность, оформление изменений, сборку, тесты ядра,
# формат и статический анализ (Q-01, Q-02).

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

Write-Host '== Проверка безопасности (секреты, запрещённые файлы) =='
& pwsh -NoProfile -File "$root\scripts\security-check.ps1"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== Проверка оформления изменений (git diff --check) =='
git diff --check
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== Сборка и тесты ядра =='
& pwsh -NoProfile -File "$root\scripts\build.ps1" -Build -Test
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== Формат и статический анализ (Q-01, Q-02) =='
& pwsh -NoProfile -File "$root\scripts\lint.ps1"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host 'Все проверки пройдены.'
exit 0

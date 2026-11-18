[CmdletBinding()]
param(
    [switch]$Staged
)

$ErrorActionPreference = 'Stop'

function Fail([string]$Message) {
    Write-Error $Message
    $script:Failed = $true
}

$script:Failed = $false
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$tracked = @(git ls-files)
if ($LASTEXITCODE -ne 0) { Fail 'Не удалось получить список файлов Git.' }

$forbidden = @(
    '(^|/|\\)\.env($|\.)',
    '(^|/|\\)(id_rsa|id_ed25519|\.pem|\.pfx|\.key)$',
    '(^|/|\\)(secrets?|credentials?)(/|\\)',
    '(^|/|\\)vendor/engineering-standard(/|\\|$)'
)
foreach ($file in $tracked) {
    foreach ($pattern in $forbidden) {
        if ($file -match $pattern) { Fail "Запрещённый файл отслеживается Git: $file" }
    }
}

$diffArgs = @('--no-ext-diff', '--unified=0')
if ($Staged) { $diffArgs += '--cached' }
$diff = @(git diff @diffArgs)
if ($LASTEXITCODE -ne 0) { Fail 'Не удалось прочитать Git diff.' }

$secretPatterns = @(
    '(?i)api[_-]?key\s*[:=]\s*["'']?[A-Za-z0-9_\-]{16,}',
    '(?i)(password|passwd|secret|token)\s*[:=]\s*["''][^"'']{8,}',
    'gh[pousr]_[A-Za-z0-9_]{20,}',
    '-----BEGIN (RSA|EC|OPENSSH|PRIVATE) KEY-----'
)
foreach ($line in $diff) {
    if ($line.StartsWith('+') -and -not $line.StartsWith('+++')) {
        foreach ($pattern in $secretPatterns) {
            if ($line -match $pattern) { Fail 'Похожее на секрет значение найдено в изменениях. Удали его и используй переменную окружения.' }
        }
    }
}

if ($Failed) { exit 1 }
Write-Host 'Проверка безопасности пройдена.'
exit 0

# Как работать с проектом

Проект разрабатывается на Windows 10 с PowerShell 7, Python и Visual Studio.

## Перед началом

```powershell
git status --short --branch
pwsh -NoProfile -File .\scripts\security-check.ps1
```

Если есть незнакомые изменения, сначала остановись и уточни их происхождение.

## Проверки качества (гейты стандарта)

```powershell
pwsh -NoProfile -File .\scripts\build.ps1 -Build -Test   # сборка + юнит-тесты (Q-04)
pwsh -NoProfile -File .\scripts\lint.ps1                 # формат + статический анализ (Q-01, Q-02)
pwsh -NoProfile -File .\scripts\cve-audit.ps1            # аудит зависимостей (Q-08, еженедельно)
```

Единая точка быстрой проверки (секреты + диф + сборка/тесты + формат/анализ):
`pwsh -NoProfile -File .\scripts\check.ps1`. CVE-аудит в неё не входит —
еженедельный запуск отдельно.


`lint.ps1` проверяет формат по `.clang-format` и выполняет clang-tidy по
`.clang-tidy` (профиль стандарта). Штатная проверка создаёт или использует
compilation database (`compile_commands.json`) перед запуском clang-tidy.
Автоисправление формата: `lint.ps1 -Fix`.

## Перед коммитом

```powershell
pwsh -NoProfile -File .\scripts\security-check.ps1
git diff --check
git status --short
```

Проверка безопасности автоматически запускается через Git hook. Её нельзя считать заменой тестам.

## Инженерный стандарт

Проект ведётся по [инженерному стандарту](https://github.com/fvhcookie-bit/engineering-standard); локальная копия лежит в `vendor/engineering-standard/` и намеренно не включается в Git. Репозиторий отнесён к классу К3 (прототип) по разделу 0.6 стандарта. Основные документы:

- `standards/ENGINEERING_PRINCIPLES.md` — полная версия принципов;
- `standards/QUALITY_GATES.md` — проверки качества;
- `standards/TRACEABILITY.md` — связь целей и правил.

При изменении кода соблюдаем принцип: сначала простое и проверяемое решение, затем расширение.

## Хуки Git

После клонирования один раз выполни:

```powershell
git config core.hooksPath .githooks
```

Настройка хранится локально в `.git/config`, а сами хуки находятся в репозитории.

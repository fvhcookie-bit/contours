# Как работать с проектом

Проект разрабатывается в OpenCode на Windows 10 с PowerShell 7, Python и Visual Studio.

## Перед началом

```powershell
git status --short --branch
pwsh -NoProfile -File .\scripts\security-check.ps1
```

Если есть незнакомые изменения, сначала остановись и уточни их происхождение.

## Перед коммитом

```powershell
pwsh -NoProfile -File .\scripts\security-check.ps1
git diff --check
git status --short
```

Проверка безопасности автоматически запускается через Git hook. Её нельзя считать заменой тестам.

## Инженерный стандарт

Локальная копия стандарта находится в `vendor/engineering-standard/` и намеренно не включается в Git. Основные документы:

- `standards/AI_AGENT_RULES.md` — правила для агента;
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

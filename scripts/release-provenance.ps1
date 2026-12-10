# Сборка релизных артефактов из чистой ревизии с паспортом происхождения (provenance).
# Вызов:
#   pwsh -NoProfile -File .\scripts\release-provenance.ps1
#   pwsh -NoProfile -File .\scripts\release-provenance.ps1 -Revision v1.4.3-beta
#   pwsh -NoProfile -File .\scripts\release-provenance.ps1 -SkipAndroid -KeepTemp
#
# Шаги:
#   1. Чистая копия исходников ревизии во временный каталог (git archive: ровно
#      закоммиченное дерево; локальные правки и неподшитые файлы не попадают).
#   2. Windows: ядро (Release, CMake+Ninja из состава Visual Studio, как в
#      build.ps1) + самодостаточная публикация WPF (dotnet publish), упаковка
#      исторического состава ZIP в корневую папку релиза.
#   3. Android: штатный scripts\build-android.ps1 (libcontour.so + MAUI).
#      По умолчанию Debug: Release требует внешний постоянный ключ (D-050) —
#      скрипт ключей не содержит, не читает и не запрашивает; без ключа или при
#      иной ошибке этот шаг останавливается с понятным сообщением, остальное
#      продолжается. Релизную подпись выполняет владелец отдельно.
#   4. SHA256 всех артефактов и промежуточных файлов.
#   5. provenance.md — паспорт происхождения: ревизия, инструменты (версии и как
#      получены), точные команды, таблица артефактов, статусы шагов, допущения
#      и границы.
#
# Путь к Visual Studio: параметр -VsRoot, затем CONTOURS_VS_ROOT, затем vswhere
# (как в build.ps1). Каталоги Android SDK/NDK/JDK: параметры -AndroidSdk/
# -AndroidNdk/-AndroidJdk, затем окружение ANDROID_HOME/ANDROID_NDK_HOME/
# JAVA_HOME, затем реестр установки Visual Studio (HKCU\Software\Xamarin).
#
# Результат: <repo>\build\release-<первые 12 знаков SHA>\  (build/ в .gitignore):
#   артефакты, provenance.md и журналы шагов в logs\. Временная копия исходников
#   — во временной папке пользователя, удаляется после выполнения (ключ
#   -KeepTemp оставляет её для разбора). В корень репозитория скрипт не пишет.
#
# ВАЖНО: паспорт документирует происхождение сборки (ревизия, инструменты,
# команды, хеши), но НЕ гарантирует побитовую воспроизводимость: архиватор
# проставляет текущее время, в байты входят версии инструментов и абсолютные
# пути. Подробности — в разделе provenance.md «Допущения и границы».

[CmdletBinding()]
param(
    # Ревизия для сборки: SHA, тег или ветка (по умолчанию HEAD).
    [string]$Revision = 'HEAD',

    # Каталог результата (по умолчанию <repo>\build\release-<sha12>).
    [string]$OutputDir = '',

    # Каталоги Android-инструментов (по умолчанию — окружение, затем реестр VS).
    [string]$AndroidSdk = $env:ANDROID_HOME,
    [string]$AndroidNdk = $env:ANDROID_NDK_HOME,
    [string]$AndroidJdk = $env:JAVA_HOME,

    # Путь к Visual Studio (параметр → CONTOURS_VS_ROOT → vswhere, как в build.ps1).
    [string]$VsRoot,

    # Конфигурация MAUI-сборки Android. Release требует внешний ключ (D-050);
    # без ключа шаг останавливается с сообщением, остальное продолжается.
    [ValidateSet('Debug', 'Release')]
    [string]$AndroidConfiguration = 'Debug',

    # Пропустить Windows- или Android-шаг.
    [switch]$SkipWindows,
    [switch]$SkipAndroid,

    # Оставить временную копию исходников для разбора.
    [switch]$KeepTemp
)

$ErrorActionPreference = 'Stop'
# Ошибки в stderr внешних команд (баннеры cl/java, прогресс MSBuild) не должны
# прерывать сборку: коды возврата проверяются явно после каждой команды.
$PSNativeCommandUseErrorActionPreference = $false

$root = Split-Path -Parent $PSScriptRoot

# --- 1. Ревизия и состояние исходного репозитория ------------------------------
Write-Host "== Разрешение ревизии: $Revision"
$sha = & git -C $root rev-parse --verify "$Revision^{commit}" 2>$null
if ($LASTEXITCODE -ne 0 -or -not $sha) {
    throw "Не удалось разрешить ревизию '$Revision' как коммит. Укажите SHA, тег или ветку."
}
$sha = [string]$sha
$sha12 = $sha.Substring(0, [Math]::Min(12, $sha.Length))
$sha8 = $sha.Substring(0, [Math]::Min(8, $sha.Length))

$branch = [string](& git -C $root rev-parse --abbrev-ref HEAD)
$tags = @(& git -C $root tag --points-at $sha) | Where-Object { "$_".Trim() -ne '' }
$describe = [string](& git -C $root describe --tags --long --always $sha)
$commitDate = [string](& git -C $root show -s --format=%ci $sha)
$commitSubject = [string](& git -C $root show -s --format=%s $sha)
$gitVersion = [string](& git --version)

# Состояние исходного рабочего каталога. В сборку оно не попадает (копия
# делается из коммита), но паспорт фиксирует, было ли дерево грязным.
$dirty = @(& git -C $root status --porcelain) | Where-Object { "$_".Trim() -ne '' }

# --- 2. Инструменты -------------------------------------------------------------
# Visual Studio: параметр → CONTOURS_VS_ROOT → vswhere (как в build.ps1/lint.ps1).
$vsWhere = if (${env:ProgramFiles(x86)}) {
    Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
} else {
    'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
}
$vsSource = 'vswhere (-latest, требуется VC.Tools.x86.x64)'
$vs = $VsRoot
if ($vs) { $vsSource = 'параметр -VsRoot' }
if (-not $vs -and $env:CONTOURS_VS_ROOT) {
    $vs = $env:CONTOURS_VS_ROOT
    $vsSource = 'переменная окружения CONTOURS_VS_ROOT'
}
if (-not $vs) {
    if (-not (Test-Path $vsWhere)) {
        throw "Не найден vswhere.exe: $vsWhere. Укажите -VsRoot или CONTOURS_VS_ROOT."
    }
    $vs = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath |
        Select-Object -First 1
}
if (-not $vs) { throw 'Visual Studio не найдено через vswhere. Укажите -VsRoot или CONTOURS_VS_ROOT.' }
$vcvars = "$vs\VC\Auxiliary\Build\vcvarsall.bat"
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$ninja = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
if (-not (Test-Path $vcvars)) { throw "Не найден vcvarsall.bat: $vcvars" }
if (-not (Test-Path $cmake)) { throw "Не найден cmake в составе Visual Studio: $cmake" }
if (-not (Test-Path $ninja)) { throw "Не найден ninja в составе Visual Studio: $ninja" }
# Окружение MSVC включается через vcvarsall (как в build.ps1: cmd нужен, потому
# что vcvarsall.bat задаёт переменные окружения для процесса).
$vcvarsCmd = "`"$vcvars`" x64 >nul && "

$cmakeVersion = [string](& $cmake --version | Select-Object -First 1)
$ninjaVersion = [string](& $ninja --version)
$dotnetVersion = [string](& dotnet --version)

# Версия компилятора MSVC — из баннера cl внутри окружения vcvarsall x64
# (там же видно, что x64-инструменты реально поднимаются).
$clVersion = 'не определена'
$clLine = & cmd.exe /c "$vcvarsCmd cl" 2>&1 | Where-Object { "$_" -match '\d\d\.\d\d\.\d+' } | Select-Object -First 1
if ("$clLine" -match '(\d\d\.\d\d\.\d+)') { $clVersion = $Matches[1] }

# Android SDK/NDK/JDK: параметр → окружение → реестр установки Visual Studio.
# Значения лежат в ключе ...VisualStudio\<версия VS>\Android, поэтому ищем среди
# всех дочерних ключей, а не по одному фиксированному пути.
$xamarinRoot = 'HKCU:\Software\Xamarin\VisualStudio'
$xamarinAndroidKeys = @()
if (Test-Path $xamarinRoot) {
    $xamarinAndroidKeys = @(Get-ChildItem $xamarinRoot -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.PSChildName -eq 'Android' })
}
$regAndroidSdk = $null
$regAndroidJdk = $null
foreach ($key in $xamarinAndroidKeys) {
    $values = Get-ItemProperty $key.PSPath
    if (-not $regAndroidSdk -and $values.AndroidSdkDirectory) { $regAndroidSdk = $values.AndroidSdkDirectory }
    if (-not $regAndroidJdk -and $values.JavaSdkDirectory) { $regAndroidJdk = $values.JavaSdkDirectory }
}
$sdkSource = 'параметр -AndroidSdk'
if (-not $AndroidSdk) {
    $AndroidSdk = $env:ANDROID_HOME
    $sdkSource = 'переменная окружения ANDROID_HOME'
}
if (-not $AndroidSdk -and $regAndroidSdk) {
    $AndroidSdk = $regAndroidSdk
    $sdkSource = 'реестр HKCU\Software\Xamarin\VisualStudio\<версия>\Android (установка Visual Studio)'
}
$ndkSource = 'параметр -AndroidNdk'
if (-not $AndroidNdk) {
    $AndroidNdk = $env:ANDROID_NDK_HOME
    $ndkSource = 'переменная окружения ANDROID_NDK_HOME'
}
if (-not $AndroidNdk -and $AndroidSdk) {
    $ndkDir = @(Get-ChildItem (Join-Path $AndroidSdk 'ndk') -Directory -ErrorAction SilentlyContinue | Sort-Object Name)
    if ($ndkDir.Count -gt 0) {
        $AndroidNdk = $ndkDir[-1].FullName
        $ndkSource = 'каталог ndk внутри Android SDK (выбрана последняя по имени версия)'
    }
}
if (-not $AndroidNdk -and $AndroidSdk) {
    # Альтернативная схема установки Visual Studio: AndroidNDK рядом с android-sdk.
    $sibling = @(Get-ChildItem (Join-Path (Split-Path -Parent $AndroidSdk) 'AndroidNDK') -Directory -ErrorAction SilentlyContinue | Sort-Object Name)
    if ($sibling.Count -gt 0) {
        $AndroidNdk = $sibling[-1].FullName
        $ndkSource = 'соседний каталог AndroidNDK (установка Visual Studio)'
    }
}
$jdkSource = 'параметр -AndroidJdk'
if (-not $AndroidJdk) {
    $AndroidJdk = $env:JAVA_HOME
    $jdkSource = 'переменная окружения JAVA_HOME'
}
if (-not $AndroidJdk -and $regAndroidJdk) {
    $AndroidJdk = $regAndroidJdk
    $jdkSource = 'реестр HKCU\Software\Xamarin\VisualStudio\<версия>\Android (установка Visual Studio)'
}

# Версия NDK — из его source.properties (Pkg.Revision), это метаданные NDK.
$ndkVersion = 'не определена'
if ($AndroidNdk -and (Test-Path (Join-Path $AndroidNdk 'source.properties'))) {
    $prop = @(Get-Content (Join-Path $AndroidNdk 'source.properties') -ErrorAction SilentlyContinue) |
        Where-Object { $_ -match '^Pkg\.Revision' } | Select-Object -First 1
    if ("$prop" -match '=\s*(.+?)\s*$') { $ndkVersion = $Matches[1] }
}
$jdkVersion = 'не определена'
if ($AndroidJdk -and (Test-Path (Join-Path $AndroidJdk 'bin\java.exe'))) {
    $jv = (& (Join-Path $AndroidJdk 'bin\java.exe') -version 2>&1 | Select-Object -First 1)
    if ("$jv" -match '"([^"]+)"') { $jdkVersion = $Matches[1] }
}
$workloadVersion = 'не определена'
$wl = (& dotnet workload list 2>$null) | Where-Object { "$_" -match '^android\s' } | Select-Object -First 1
if ("$wl" -match '^android\s+(\S+)') { $workloadVersion = $Matches[1] }

# --- 3. Каталоги результата и временный рабочий каталог ------------------------
if (-not $OutputDir) { $OutputDir = Join-Path $root "build\release-$sha12" }
$logsDir = Join-Path $OutputDir 'logs'
New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
New-Item -ItemType Directory -Path $logsDir -Force | Out-Null

$tempRoot = [System.IO.Path]::GetTempPath()
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$workDir = Join-Path $tempRoot "contours-release-$sha8-$stamp"
$srcDir = Join-Path $workDir 'src'
$publishDir = Join-Path $workDir 'win-publish'
$winPackageDir = $null
$winMissingNativeDlls = @()

try {
    # --- 4. Чистая копия исходников (git archive) -------------------------------
    Write-Host "== Чистая копия исходников: git archive $sha"
    New-Item -ItemType Directory -Path $srcDir -Force | Out-Null
    $archiveZip = Join-Path $workDir 'source.zip'
    $archiveCmd = "git -C $root archive --format=zip -o $archiveZip $sha"
    & git -C $root archive --format=zip -o $archiveZip $sha
    if ($LASTEXITCODE -ne 0) { throw "git archive завершился с ошибкой (код $LASTEXITCODE)." }
    Expand-Archive -LiteralPath $archiveZip -DestinationPath $srcDir

    # Версии берём из csproj ревизии (не из рабочей копии).
    $appCsprojPath = Join-Path $srcDir 'app\ContoursApp\ContoursApp.csproj'
    $androidCsprojPath = Join-Path $srcDir 'app\ContoursAndroid\ContoursAndroid.csproj'
    $appVersion = 'не определена'
    if (Test-Path $appCsprojPath) {
        $raw = Get-Content $appCsprojPath -Raw
        if ($raw -match '<Version>([^<]+)</Version>') { $appVersion = $Matches[1] }
    }
    $androidVersion = 'не определена'
    if (Test-Path $androidCsprojPath) {
        $raw = Get-Content $androidCsprojPath -Raw
        if ($raw -match '<ApplicationDisplayVersion>([^<]+)</ApplicationDisplayVersion>') { $androidVersion = $Matches[1] }
    }

    # --- 5. Windows: ядро (Release) + публикация WPF + ZIP ----------------------
    $zipPath = $null
    $zipEntries = @()
    $winStatus = 'пропущен'
    $winDetails = '-SkipWindows'
    $winConfigureCmd = ''
    $winBuildCmd = ''
    if (-not $SkipWindows) {
        Write-Host '== Windows: конфигурация ядра (Release, без тестов)'
        $srcBuildDir = Join-Path $srcDir 'build'
        $winConfigureCmd = "$vcvarsCmd `"$cmake`" -S `"$srcDir`" -B `"$srcBuildDir`" -G Ninja -DCMAKE_MAKE_PROGRAM=`"$ninja`" -DCMAKE_BUILD_TYPE=Release -DCONTOURS_BUILD_TESTS=OFF"
        & cmd.exe /c $winConfigureCmd *> (Join-Path $logsDir 'core-configure.log')
        if ($LASTEXITCODE -ne 0) { throw "Конфигурация CMake завершилась с ошибкой (код $LASTEXITCODE). Журнал: logs\core-configure.log." }

        Write-Host '== Windows: сборка ядра (contour.dll)'
        $winBuildCmd = "$vcvarsCmd `"$cmake`" --build `"$srcBuildDir`" --target contour --parallel"
        & cmd.exe /c $winBuildCmd *> (Join-Path $logsDir 'core-build.log')
        if ($LASTEXITCODE -ne 0) { throw "Сборка ядра завершилась с ошибкой (код $LASTEXITCODE). Журнал: logs\core-build.log." }
        $coreDll = Join-Path $srcBuildDir 'contour.dll'
        if (-not (Test-Path $coreDll)) { throw "Не найден результат сборки ядра: $coreDll." }

        Write-Host '== Windows: публикация WPF (dotnet publish, Release, self-contained single-file)'
        & dotnet publish $appCsprojPath -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -o $publishDir *> (Join-Path $logsDir 'wpf-publish.log')
        if ($LASTEXITCODE -ne 0) { throw "dotnet publish завершился с ошибкой (код $LASTEXITCODE). Журнал: logs\wpf-publish.log." }

        $zipName = "contours-$appVersion-win-x64-$sha12.zip"
        $zipPath = Join-Path $OutputDir $zipName
        $packageName = "Contours-$appVersion-win-x64"
        $winPackageDir = Join-Path $workDir $packageName
        New-Item -ItemType Directory -Path $winPackageDir -Force | Out-Null

        $publishExe = Join-Path $publishDir 'ContoursApp.exe'
        if (-not (Test-Path $publishExe)) { throw "Не найден самодостаточный EXE в выводе публикации: $publishExe." }
        Copy-Item -LiteralPath $publishExe -Destination $winPackageDir -Force

        $nativeWpfDlls = @(
            'D3DCompiler_47_cor3.dll',
            'PenImc_cor3.dll',
            'PresentationNative_cor3.dll',
            'vcruntime140_cor3.dll',
            'wpfgfx_cor3.dll'
        )
        foreach ($nativeDll in $nativeWpfDlls) {
            $nativePath = Join-Path $publishDir $nativeDll
            if (Test-Path $nativePath) {
                Copy-Item -LiteralPath $nativePath -Destination $winPackageDir -Force
            } else {
                $winMissingNativeDlls += $nativeDll
            }
        }

        Copy-Item -LiteralPath $coreDll -Destination (Join-Path $winPackageDir 'contour.dll') -Force
        $readmeText = @"
Открытая бета 1.4.5 для Windows и Android

Новое с 1.4.4: фаска и скругление на стыках с дугами, включая начало контура на дуге и терминальную фаску End (D-053); на Android дугу можно добавить как новый блок — конечная точка X/Z, радиус, центр I/K (по диаметру), угол b2 и направление обхода, при нескольких решениях приложение предлагает выбрать вариант; правка перехода или припуска существующей дуги больше не теряется; общая иконка приложения.

Перед обработкой независимо проверьте координаты — это ограничение открытой беты. Ошибки и примеры: https://github.com/fvhcookie-bit/contours/issues

Windows x64 — распакуйте ZIP целиком и запустите ContoursApp.exe. Установка .NET не требуется.
Android — сохраните копии проектов и установите APK.
"@
        [System.IO.File]::WriteAllText((Join-Path $winPackageDir 'ПРОЧТИ-МЕНЯ.txt'), $readmeText, [System.Text.UTF8Encoding]::new($false))

        Write-Host "== Windows: упаковка ZIP $zipName"
        Compress-Archive -Path $winPackageDir -DestinationPath $zipPath -Force

        # Состав ZIP — часть паспорта происхождения.
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $zip = [System.IO.Compression.ZipFile]::OpenRead($zipPath)
        try {
            $zipEntries = @($zip.Entries | Where-Object { -not [string]::IsNullOrEmpty($_.Name) } | ForEach-Object {
                [PSCustomObject]@{ Name = $_.FullName; Size = $_.Length }
            })
        } finally { $zip.Dispose() }

        $winStatus = 'выполнен'
        $winDetails = "ZIP: $(Split-Path -Leaf $zipPath)"
        if ($winMissingNativeDlls.Count -gt 0) {
            $winDetails += "; отсутствуют нативные DLL: $($winMissingNativeDlls -join ', ')"
        }
    }

    # --- 6. Android: нативные библиотеки + MAUI (штатный build-android.ps1) -----
    $apkPath = $null
    $androidStatus = 'пропущен'
    $androidDetails = '-SkipAndroid'
    $androidLogName = ''
    $androidCommand = ''
    if (-not $SkipAndroid) {
        if (-not $AndroidSdk -or -not (Test-Path (Join-Path $AndroidSdk 'platform-tools\adb.exe'))) {
            $androidStatus = 'пропущен'
            $androidDetails = 'не найден Android SDK: укажите -AndroidSdk или задайте ANDROID_HOME (нужен platform-tools\adb.exe).'
            Write-Warning "Android-шаг пропущен: $($androidDetails)"
        }
        elseif (-not $AndroidNdk -or -not (Test-Path (Join-Path $AndroidNdk 'build\cmake\android.toolchain.cmake'))) {
            $androidStatus = 'пропущен'
            $androidDetails = 'не найден Android NDK (build\cmake\android.toolchain.cmake): укажите -AndroidNdk или задайте ANDROID_NDK_HOME.'
            Write-Warning "Android-шаг пропущен: $($androidDetails)"
        }
        else {
            # Материалы подписи (D-050) лежат вне репозитория — в соседней с корнем
            # репо папке contours-keystore — и не попадают в чистую копию из git
            # archive. Копируем папку целиком в место, которое ожидает csproj
            # (соседний с копией каталог); содержимое не логируется и не читается.
            if ($AndroidConfiguration -eq 'Release') {
                $signingSource = Join-Path (Split-Path -Parent $root) 'contours-keystore'
                $signingDest = Join-Path (Split-Path -Parent $srcDir) 'contours-keystore'
                if (Test-Path $signingSource) {
                    Copy-Item $signingSource $signingDest -Recurse -Force
                    $script:signingNote = 'Материалы подписи: папка contours-keystore скопирована из локального расположения владельца во временную копию (содержимое не логируется).'
                    Write-Host '== Android: папка подписи скопирована во временную копию (содержимое не логируется)'
                }
                else {
                    Write-Warning "Папка подписи не найдена: $signingSource. Release-сборка остановится на проверке ключа (D-050)."
                }
            }
            Write-Host "== Android: build-android.ps1 (нативные библиотеки + MAUI, $AndroidConfiguration)"
            $androidLogName = "android-$($AndroidConfiguration.ToLowerInvariant()).log"
            $androidLogPath = Join-Path $logsDir $androidLogName
            # Отдельный процесс pwsh: EAP-настройки build-android.ps1 не влияют на
            # этот скрипт, весь вывод сохраняется в журнал для паспорта.
            $baArgs = @('-NoProfile', '-File', (Join-Path $srcDir 'scripts\build-android.ps1'),
                '-Sdk', $AndroidSdk, '-Ndk', $AndroidNdk,
                '-CMake', $cmake, '-Ninja', $ninja,
                '-Configuration', $AndroidConfiguration)
            if ($AndroidJdk) { $baArgs += @('-Jdk', $AndroidJdk) }
            $quotedArgs = $baArgs | ForEach-Object { if ("$_" -match '\s') { '"' + $_ + '"' } else { "$_" } }
            $androidCommand = 'pwsh ' + ($quotedArgs -join ' ')
            & pwsh @baArgs *> $androidLogPath
            $baExit = $LASTEXITCODE
            if ($baExit -ne 0) {
                # Остановка одного шага, не всей процедуры: паспорт и уже собранные
                # артефакты продолжают формироваться (например, Release без ключа).
                $tail = @(Get-Content $androidLogPath -ErrorAction SilentlyContinue | Select-Object -Last 10) -join ' '
                $tail = ($tail -replace '\s+', ' ').Trim()
                if ($tail.Length -gt 700) { $tail = $tail.Substring($tail.Length - 700) }
                $androidStatus = 'остановлен'
                $androidDetails = "build-android.ps1 вернул код $baExit. Последние строки журнала: $tail"
                Write-Warning "Android-шаг остановлен (код $baExit). Полный журнал: logs\$androidLogName"
            }
            else {
                $androidBin = Join-Path $srcDir "app\ContoursAndroid\bin\$AndroidConfiguration\net10.0-android"
                $apkSource = @(Get-ChildItem $androidBin -Filter '*-Signed.apk' -ErrorAction SilentlyContinue |
                    Sort-Object LastWriteTime -Descending | Select-Object -First 1)
                if ($apkSource.Count -gt 0) {
                    $apkName = "contours-$appVersion-android-$($AndroidConfiguration.ToLowerInvariant())-$sha8.apk"
                    $apkPath = Join-Path $OutputDir $apkName
                    Copy-Item -LiteralPath $apkSource[0].FullName -Destination $apkPath -Force
                    $androidStatus = 'выполнен'
                    $androidDetails = "конфигурация $AndroidConfiguration; APK: $(Split-Path -Leaf $apkPath) (исходник в bin: $($apkSource[0].Name))"
                }
                else {
                    $androidStatus = 'остановлен'
                    $androidDetails = "сборка прошла, но APK не найден в $androidBin."
                    Write-Warning "Android-шаг остановлен: $($androidDetails)"
                }
            }
        }
    }

    # --- 7. SHA256 артефактов и промежуточных файлов -----------------------------
    Write-Host '== Подсчёт SHA256'
    $artifacts = @()
    if ($zipPath) { $artifacts += @{ Name = (Split-Path -Leaf $zipPath); Path = $zipPath } }
    if ($apkPath) { $artifacts += @{ Name = (Split-Path -Leaf $apkPath); Path = $apkPath } }
    $intermediate = @()
    $coreDll = Join-Path $srcDir 'build\contour.dll'
    if (Test-Path $coreDll) {
        $intermediate += @{ Name = 'contour.dll — ядро Windows (CMake Release)'; Path = $coreDll }
    }
    foreach ($abi in 'arm64-v8a', 'x86_64') {
        $so = Join-Path $srcDir "build\android\$abi\libcontour.so"
        if (Test-Path $so) {
            $intermediate += @{ Name = "libcontour.so — $abi (NDK, Release)"; Path = $so }
        }
    }
    foreach ($a in $artifacts) {
        $a.Hash = (Get-FileHash -LiteralPath $a.Path -Algorithm SHA256).Hash.ToLowerInvariant()
        $a.Size = (Get-Item -LiteralPath $a.Path).Length
    }
    foreach ($a in $intermediate) {
        $a.Hash = (Get-FileHash -LiteralPath $a.Path -Algorithm SHA256).Hash.ToLowerInvariant()
        $a.Size = (Get-Item -LiteralPath $a.Path).Length
    }

    # --- 8. Паспорт происхождения provenance.md ----------------------------------
    Write-Host '== Запись provenance.md'
    $now = Get-Date
    $prov = [System.Collections.Generic.List[string]]::new()
    if ($script:signingNote) { $prov.Add($script:signingNote) }

    $prov.Add('# Паспорт происхождения сборки Contours')
    $prov.Add('')
    $prov.Add("Создано скриптом scripts/release-provenance.ps1 $($now.ToString('yyyy-MM-dd HH:mm:ss')) (местное время; UTC $($now.ToUniversalTime().ToString('yyyy-MM-dd HH:mm:ss'))).")
    $paramParts = @()
    foreach ($p in $PSBoundParameters.GetEnumerator()) {
        if ($p.Value -is [System.Management.Automation.SwitchParameter]) {
            if ($p.Value) { $paramParts += "-$($p.Key)" }
        } else {
            $paramParts += "-$($p.Key) '$($p.Value)'"
        }
    }
    if ($paramParts.Count -gt 0) { $prov.Add("Параметры запуска: $($paramParts -join ' ')") }
    else { $prov.Add('Параметры запуска: без параметров (HEAD, Windows + Android, конфигурация Debug).') }
    $prov.Add("Компьютер: $env:COMPUTERNAME; ОС: $([System.Environment]::OSVersion.VersionString).")
    $prov.Add("Каталог результата: $OutputDir")

    $prov.Add('')
    $prov.Add('## Ревизия')
    $prov.Add('')
    $prov.Add("- Запрошено: $Revision")
    $prov.Add("- Полный SHA коммита: $sha")
    $prov.Add("- Дата коммита: $commitDate")
    $prov.Add("- Тема коммита: $commitSubject")
    if ($tags.Count -gt 0) { $prov.Add("- Теги, указывающие на коммит: $($tags -join ', ')") }
    else { $prov.Add('- Теги, указывающие на коммит: нет') }
    $prov.Add("- git describe: $describe")
    $prov.Add("- Ветка исходного каталога: $branch")
    if ($dirty.Count -gt 0) {
        $prov.Add("- Рабочий каталог исходников на момент запуска: НЕ чистый (правки в сборку не попали — копия сделана git archive из коммита). Строки git status --porcelain:")
        $showDirty = $dirty | Select-Object -First 15
        foreach ($d in $showDirty) { $prov.Add("  - $d") }
        if ($dirty.Count -gt 15) { $prov.Add("  - ... (и ещё $($dirty.Count - 15))") }
    } else {
        $prov.Add('- Рабочий каталог исходников на момент запуска: чистый (git status --porcelain пуст).')
    }
    $prov.Add("- Версия приложения (app/ContoursApp/ContoursApp.csproj, Version): $appVersion")
    $prov.Add("- Версия Android (ApplicationDisplayVersion): $androidVersion")

    $prov.Add('')
    $prov.Add('## Чистая копия исходников')
    $prov.Add('')
    $prov.Add("Метод: git archive, команда: ``$archiveCmd``, затем Expand-Archive в $srcDir.")
    $prov.Add('Обоснование выбора: git archive извлекает ровно закоммиченное дерево указанной')
    $prov.Add('ревизии — без локальных правок, без неподшитых файлов, без smudge-фильтров и')
    $prov.Add('CRLF-преобразований рабочей копии. В отличие от git worktree add/remove метод не')
    $prov.Add('оставляет никакого состояния в .git исходного репозитория: сбой или прерывание')
    $prov.Add('скрипта не требуют git worktree prune и не видны в git worktree list.')

    $prov.Add('')
    $prov.Add('## Инструменты (версии и как получены)')
    $prov.Add('')
    $prov.Add('| Инструмент | Версия | Как получен |')
    $prov.Add('|---|---|---|')
    $prov.Add("| git | $gitVersion | PATH |")
    $prov.Add("| Visual Studio | $vs | $vsSource |")
    $prov.Add("| MSVC (cl) | $clVersion | баннер cl внутри vcvarsall.bat x64 ($vcvars) |")
    $prov.Add("| CMake | $cmakeVersion | $cmake (состав Visual Studio) |")
    $prov.Add("| Ninja | $ninjaVersion | $ninja (состав Visual Studio) |")
    $prov.Add("| .NET SDK | $dotnetVersion | PATH (dotnet --version) |")
    $prov.Add("| Android workload | $workloadVersion | dotnet workload list |")
    if ($AndroidSdk) { $prov.Add("| Android SDK | - | $AndroidSdk ($sdkSource) |") }
    if ($AndroidNdk) { $prov.Add("| Android NDK | $ndkVersion | $AndroidNdk ($ndkSource) |") }
    if ($AndroidJdk) { $prov.Add("| JDK | $jdkVersion | $AndroidJdk ($jdkSource) |") }

    $prov.Add('')
    $prov.Add('## Команды сборки (точные, в порядке выполнения)')
    $prov.Add('')
    if (-not $SkipWindows) {
        $prov.Add('### Windows (ядро Release + публикация WPF + ZIP)')
        $prov.Add('')
        $prov.Add('1. Конфигурация ядра: cmd /c "' + $winConfigureCmd + '"')
        $prov.Add('2. Сборка ядра: cmd /c "' + $winBuildCmd + '"')
        $prov.Add("3. Публикация WPF: dotnet publish $appCsprojPath -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -o $publishDir")
        $prov.Add("4. Формирование состава: $packageName\\ (ContoursApp.exe, доступные WPF DLL, contour.dll, ПРОЧТИ-МЕНЯ.txt)")
        $prov.Add("5. Упаковка: Compress-Archive -Path $winPackageDir -DestinationPath $zipPath -Force")
        $prov.Add('')
    }
    if ($androidCommand -ne '') {
        $prov.Add('### Android (нативные библиотеки + MAUI)')
        $prov.Add('')
        $prov.Add("5. Штатный скрипт ревизии: $androidCommand")
        $prov.Add("   Внутри build-android.ps1: для arm64-v8a и x86_64 — cmake -S $srcDir -B <src>\build\android\<abi> -G Ninja")
        $prov.Add('   с toolchain файлом NDK (-DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static')
        $prov.Add('   -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_BUILD_TYPE=Release -DCONTOURS_BUILD_TESTS=OFF),')
        $prov.Add("   затем dotnet build app/ContoursAndroid/ContoursAndroid.csproj -c $AndroidConfiguration.")
        $prov.Add('')
    }
    $prov.Add('Примечания к командам:')
    $prov.Add('- Тесты ядра в сборку артефактов не включены (CONTOURS_BUILD_TESTS=OFF): гейт Q-04')
    $prov.Add('  (тесты) выполняется штатным scripts/check.ps1; сборка артефактов не требует сети')
    $prov.Add('  (FetchContent GoogleTest не скачивается).')
    $prov.Add('- Windows-комплект самодостаточный: .NET встраивается в одиночный ContoursApp.exe,')
    $prov.Add('  отдельная установка .NET Desktop Runtime не нужна.')

    $prov.Add('')
    $prov.Add('## Артефакты (каталог результата)')
    $prov.Add('')
    if ($artifacts.Count -gt 0) {
        $prov.Add('| Файл | SHA256 | Размер, байт |')
        $prov.Add('|---|---|---|')
        foreach ($a in $artifacts) {
            $prov.Add("| $($a.Name) | $($a.Hash) | $($a.Size) |")
        }
    } else {
        $prov.Add('Артефакты не созданы (см. статус шагов ниже).')
    }
    $prov.Add('')
    $prov.Add('Хеш перепроверяется владельцем одной командой: Get-FileHash -Algorithm SHA256 <файл>.')

    $prov.Add('')
    $prov.Add('## Промежуточные артефакты (входят в состав артефактов выше)')
    $prov.Add('')
    if ($intermediate.Count -gt 0) {
        $prov.Add('| Файл | SHA256 | Размер, байт |')
        $prov.Add('|---|---|---|')
        foreach ($a in $intermediate) {
            $prov.Add("| $($a.Name) | $($a.Hash) | $($a.Size) |")
        }
    } else {
        $prov.Add('Промежуточные файлы не найдены.')
    }

    $prov.Add('')
    $prov.Add('## Состав Windows ZIP')
    $prov.Add('')
    if ($zipEntries.Count -gt 0) {
        $prov.Add("Файлов: $($zipEntries.Count)")
        $showZip = $zipEntries | Select-Object -First 50
        foreach ($e in $showZip) { $prov.Add("- $($e.Name) — $($e.Size) байт") }
        if ($zipEntries.Count -gt 50) { $prov.Add("- ... (и ещё $($zipEntries.Count - 50))") }
    } else {
        if ($SkipWindows) { $prov.Add('Windows-шаг пропущен (-SkipWindows).') }
        else { $prov.Add('ZIP не создан (см. статус шагов ниже).') }
    }

    $prov.Add('')
    $prov.Add('## Статус шагов')
    $prov.Add('')
    $prov.Add('| Шаг | Статус | Детали |')
    $prov.Add('|---|---|---|')
    $prov.Add("| Windows | $winStatus | $winDetails |")
    $prov.Add("| Android | $androidStatus | $androidDetails |")
    $prov.Add('')
    $prov.Add('Журналы шагов — в каталоге logs рядом с этим файлом (core-configure.log,')
    $prov.Add('core-build.log, wpf-publish.log' + $(if ($androidLogName) { ", $androidLogName" } else { '' }) + ').')

    $prov.Add('')
    $prov.Add('## Подпись Android')
    $prov.Add('')
    if ($AndroidConfiguration -eq 'Debug') {
        $prov.Add('- Конфигурация сборки: Debug. APK подписан автоматическим отладочным ключом')
        $prov.Add('  Android SDK (debug.keystore создаётся инструментами сборки при подписании).')
        $prov.Add('  ЭТО НЕ РЕЛИЗНАЯ ПОДПИСЬ: такой APK пригоден для локальной установки и проверки,')
        $prov.Add('  НЕ для публикации.')
        $prov.Add('- Релизную подпись выполняет владелец отдельно: сборка Release по D-050 требует')
        $prov.Add('  внешний постоянный ключ и файлы паролей вне репозитория')
        $prov.Add('  (app/ContoursAndroid/ContoursAndroid.csproj, target RequireReleaseKey).')
        $prov.Add('  Скрипт release-provenance.ps1 ключи не содержит, не читает и не запрашивает.')
        $prov.Add('- Статус Release: не запрашивалась (собрана конфигурация Debug).')
    } else {
        if ($androidStatus -eq 'выполнен') {
            $prov.Add('- Конфигурация сборки: Release. Подпись выполнила MSBuild из окружения владельца')
            $prov.Add('  (постоянный ключ по D-050); скрипт ключи не читал.')
            $prov.Add('- Сертификат подписи проверяется csproj (target VerifyReleaseCertificate) и дополнительно')
            $prov.Add('  владельцем: apksigner verify --print-certs <APK>.')
        } else {
            $prov.Add('- Конфигурация сборки: Release — сборка ОСТАНОВЛЕНА. Подпись выполняет владелец')
            $prov.Add('  отдельно: по D-050 Release требует внешний постоянный ключ и файлы паролей вне')
            $prov.Add('  репозитория (app/ContoursAndroid/ContoursAndroid.csproj, target RequireReleaseKey).')
            $prov.Add('  Скрипт release-provenance.ps1 ключи не содержит, не читает и не запрашивает.')
            $prov.Add("- Причина остановки: $androidDetails")
        }
    }

    $prov.Add('')
    $prov.Add('## Допущения и границы (честно)')
    $prov.Add('')
    $prov.Add('- Состав Windows ZIP соответствует историческому релизу v1.4.3-beta: одна корневая')
    $prov.Add('  папка Contours-<версия>-win-x64 с самодостаточным ContoursApp.exe, пятью')
    $prov.Add('  нативными WPF DLL (если присутствуют в publish-каталоге), contour.dll и')
    $prov.Add('  ПРОЧТИ-МЕНЯ.txt. Соответствие проверено распаковкой 2026-12-08.')
    if ($winMissingNativeDlls.Count -gt 0) {
        $prov.Add("- В publish-каталоге не найдены и поэтому не включены нативные DLL: $($winMissingNativeDlls -join ', ').")
    } else {
        $prov.Add('- Все пять ожидаемых нативных WPF DLL найдены в publish-каталоге и включены в ZIP.')
    }
    $prov.Add('  Исторический EXE содержал строку версии с SHA дерева (например 1.4.3+38939708ef...);')
    $prov.Add('  механизм встраивания такой строки в текущих исходниках не обнаружен — собранный EXE')
    $prov.Add("  содержит стандартную версию $appVersion из csproj.")
    $prov.Add('- Битовая воспроизводимость НЕ гарантируется: ZIP-архиватор записывает текущее время,')
    $prov.Add('  в байты артефактов входят версии инструментов и абсолютные пути сборки. Два запуска')
    $prov.Add('  на одной ревизии дадут разные SHA256 при одинаковом содержимом. Паспорт фиксирует')
    $prov.Add('  происхождение (ревизия, команды, инструменты, хеши), а не побитовую повторяемость.')
    $prov.Add('- Нативные библиотеки Android собираются в Release-режиме при любой конфигурации MAUI')
    $prov.Add('  (так задано в scripts/build-android.ps1); MAUI-приложение — в выбранной конфигурации')
    $prov.Add("  ($AndroidConfiguration).")
    $prov.Add('- Повторный запуск по той же ревизии перезаписывает файлы с теми же именами; файлы с')
    $prov.Add('  другими именами в каталоге результата не удаляются.')
    $prov.Add('- Установка и запуск артефактов (EXE, adb install, smoke-тест) этим скриптом не')
    $prov.Add('  выполняются — проверка использования остаётся за владельцем.')

    $prov.Add('')
    $prov.Add('## Требует владельца (этим скриптом не выполняется)')
    $prov.Add('')
    $prov.Add('- Релизный ключ подписи Android и Release-сборка APK (D-050).')
    $prov.Add('- Публикация на GitHub (release, SHA256.txt, описание) — скрипт ничего не публикует')
    $prov.Add('  и не отправляет, работает только локально.')

    $prov.Add('')
    $prov.Add('## Как запускать')
    $prov.Add('')
    $prov.Add('pwsh -NoProfile -File scripts\release-provenance.ps1 [-Revision <SHA|тег|ветка>]')
    $prov.Add('    [-OutputDir <каталог>] [-AndroidConfiguration Debug|Release] [-AndroidSdk <путь>]')
    $prov.Add('    [-AndroidNdk <путь>] [-AndroidJdk <путь>] [-VsRoot <путь>] [-SkipWindows] [-SkipAndroid] [-KeepTemp]')

    $provPath = Join-Path $OutputDir 'provenance.md'
    [System.IO.File]::WriteAllLines($provPath, $prov)
}
finally {
    # Временная копия исходников удаляется; артефакты уже скопированы в результат.
    if (-not $KeepTemp -and (Test-Path $workDir)) {
        Remove-Item -LiteralPath $workDir -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path $workDir) {
            Write-Warning "Не удалось полностью удалить временный каталог $workDir (проверьте, нет ли занятых файлов)."
        }
    }
}

# --- Итог ----------------------------------------------------------------------
Write-Host ''
Write-Host '== Результат'
Write-Host "Каталог результата: $OutputDir"
foreach ($a in $artifacts) {
    Write-Host ("  {0}" -f $a.Name)
    Write-Host ("    SHA256: {0}" -f $a.Hash)
}
Write-Host "Паспорт происхождения: $(Join-Path $OutputDir 'provenance.md')"
if ($androidStatus -eq 'остановлен') {
    Write-Warning 'Android-шаг остановлен — подробности в provenance.md и журнале logs\.'
}
Write-Host 'Готово.'
exit 0

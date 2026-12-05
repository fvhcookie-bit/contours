param(
    [string]$Sdk = $env:ANDROID_HOME,
    [string]$Ndk = $env:ANDROID_NDK_HOME,
    [string]$Jdk = $env:JAVA_HOME,
    [string]$CMake = 'cmake',
    [string]$Ninja = 'ninja',
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug'
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = Split-Path $PSScriptRoot
if (!(Test-Path "$Sdk/platform-tools/adb.exe") -or !(Test-Path "$Ndk/build/cmake/android.toolchain.cmake")) {
    throw 'Укажите каталоги Android SDK и NDK через -Sdk и -Ndk.'
}
foreach ($abi in 'arm64-v8a', 'x86_64') {
    $build = Join-Path $root "build/android/$abi"
    & $CMake -S $root -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$Ninja" "-DCMAKE_TOOLCHAIN_FILE=$Ndk/build/cmake/android.toolchain.cmake" "-DANDROID_ABI=$abi" -DANDROID_PLATFORM=android-24 -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DANDROID_STL=c++_static -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_BUILD_TYPE=Release -DCONTOURS_BUILD_TESTS=OFF
    & $CMake --build $build --target contour
}
$properties = @("-p:AndroidSdkDirectory=$Sdk")
if ($Jdk) { $properties += "-p:JavaSdkDirectory=$Jdk" }
dotnet build "$root/app/ContoursAndroid/ContoursAndroid.csproj" -c $Configuration @properties

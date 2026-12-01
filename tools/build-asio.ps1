param(
    [Parameter(Mandatory = $true)][string]$PortAudioSource,
    [Parameter(Mandatory = $true)][string]$ASIOSDKRoot,
    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path $PSScriptRoot -Parent
$portAudioDirectory = (Resolve-Path -LiteralPath $PortAudioSource).Path
$sdkDirectory = (Resolve-Path -LiteralPath $ASIOSDKRoot).Path
if (!(Test-Path -LiteralPath (Join-Path $portAudioDirectory 'CMakeLists.txt')) -or
    !(Test-Path -LiteralPath (Join-Path $sdkDirectory 'common\asio.h'))) {
    throw 'Provide the PortAudio source directory and the ASIO SDK directory containing common/asio.h.'
}
if (!$OutputDirectory) {
    $OutputDirectory = Join-Path $repositoryRoot 'build-latency-runtime'
}
$outputPath = [IO.Path]::GetFullPath($OutputDirectory)
$buildPath = Join-Path $outputPath 'portaudio-build'
$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmakeCommand) {
    $cmakePath = $cmakeCommand.Source
} else {
    $locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $installation = & $locator -latest -products '*' -property installationPath
    $cmakePath = Join-Path $installation 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
if (!(Test-Path -LiteralPath $cmakePath)) {
    throw 'Install CMake or the Visual Studio C++ CMake tools.'
}
& $cmakePath -S $portAudioDirectory -B $buildPath -G 'Visual Studio 17 2022' -A x64 `
    '-DPA_USE_ASIO=ON' "-DASIOSDK_ROOT_DIR=$sdkDirectory" `
    '-DPA_USE_DS=OFF' '-DPA_USE_WMME=OFF' '-DPA_USE_WASAPI=OFF' '-DPA_USE_WDMKS=OFF' `
    '-DPA_BUILD_SHARED=ON' '-DPA_BUILD_STATIC=OFF'
if ($LASTEXITCODE -ne 0) { throw 'PortAudio configuration failed.' }
& $cmakePath --build $buildPath --config Release --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'PortAudio build failed.' }
$builtLibrary = Join-Path $buildPath 'Release\portaudio_x64.dll'
if (!(Test-Path -LiteralPath $builtLibrary)) { throw 'The expected x64 PortAudio library was not produced.' }
Copy-Item -LiteralPath $builtLibrary -Destination (Join-Path $outputPath 'portaudio.dll') -Force
Write-Output (Join-Path $outputPath 'portaudio.dll')

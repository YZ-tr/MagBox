param([switch]$Test)
$ErrorActionPreference='Stop'
$pf = [Environment]::GetFolderPath('ProgramFilesX86')
$vswhere = Join-Path $pf 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) {throw 'Install Visual C++ x64 tools and Windows SDK.'}
$vc = (Get-ChildItem "$vs\VC\Tools\MSVC" -Directory | Sort-Object {[version]$_.Name} -Descending | Select-Object -First 1).FullName
$kits = Join-Path $pf 'Windows Kits\10'
$v = (Get-ChildItem "$kits\Include" -Directory | Where-Object {Test-Path "$($_.FullName)\cppwinrt\winrt\Windows.UI.Composition.h"} | Sort-Object {[version]$_.Name} -Descending | Select-Object -First 1).Name
if (!$v) { throw 'Windows SDK with C++/WinRT required.' }
$oldPath=$env:PATH; $oldInc=$env:INCLUDE; $oldLib=$env:LIB
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force .build,dist\MagBox-2.2-x64 | Out-Null
    $env:PATH = "$vc\bin\Hostx64\x64;$kits\bin\$v\x64;$oldPath"
    $env:INCLUDE = "$vc\include;" + ((@('ucrt','shared','um','winrt','cppwinrt') | ForEach-Object {"$kits\Include\$v\$_"}) -join ';')
    $env:LIB = "$vc\lib\x64;$kits\Lib\$v\um\x64;$kits\Lib\$v\ucrt\x64"
    & rc.exe /nologo /c65001 /fo .build\MagBox.res MagBox.rc
    if ($LASTEXITCODE) {throw 'rc failed'}
    $flags = @('/nologo','/std:c++20','/utf-8','/EHsc','/permissive-','/MT','/O1','/Gy','/Gw','/W4','/DUNICODE','/D_UNICODE','/DNOMINMAX','/D_WIN32_WINNT=0x0A00','/Zc:__cplusplus','/DNDEBUG')
    & cl.exe @flags main.cpp /Fo.build\MagBox.obj /Fe:dist\MagBox-2.2-x64\MagBox.exe .build\MagBox.res /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA
    if ($LASTEXITCODE) {throw 'cl failed'}
    Get-Item dist\MagBox-2.2-x64\MagBox.exe | Select-Object Name,Length,LastWriteTime
    if ($Test) {
        & cl.exe @flags tests\core.cpp /Fo.build\core.obj /Fe:.build\core.exe /link /OPT:REF /OPT:ICF
        if ($LASTEXITCODE) {throw 'test compilation failed'}
        & .build\core.exe
        if ($LASTEXITCODE) {throw 'tests failed'}
    }
} finally {
    Pop-Location
    $env:PATH=$oldPath; $env:INCLUDE=$oldInc; $env:LIB=$oldLib
}

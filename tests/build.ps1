# Builds the test programs into tests\bin. They do not need EuroScope to be running.
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$bin = Join-Path $PSScriptRoot 'bin'
$obj = Join-Path $bin 'obj'
New-Item -ItemType Directory -Force $obj | Out-Null
$source = Join-Path (Split-Path $PSScriptRoot) 'ESWebView'
$core = 'Address', 'Apartment', 'Bookmarks', 'Browser', 'Files', 'MiniWindow', 'PickerList', 'Profiles', 'Text', 'TextField', 'Updates', 'WindowCommands' |
	ForEach-Object { "`"$source\$_.cpp`"" }
$libraries = 'user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib comdlg32.lib comctl32.lib shlwapi.lib version.lib WebView2LoaderStatic.lib'
$setup = "call `"$vs\VC\Auxiliary\Build\vcvarsamd64_x86.bat`" >nul"
$options = "/nologo /MP /O2 /MD /EHsc /W3 /utf-8 /std:c++17 /DWIN32 /DNOMINMAX /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /I`"$source\sdk\webview2`""
$commands = @($setup)
foreach ($program in Get-ChildItem $PSScriptRoot -Filter *.cpp) {
	$commands += "cl $options /Fo`"$obj\\`" /Fe`"$bin\$($program.BaseName).exe`" `"$($program.FullName)`" $($core -join ' ') /link /LIBPATH:`"$source\sdk\webview2`" $libraries"
}
$script = Join-Path $obj 'build.cmd'
Set-Content -Path $script -Encoding ascii -Value (@('@echo off') + ($commands | ForEach-Object { "$_`r`nif errorlevel 1 exit /b 1" }))
& cmd /c $script
exit $LASTEXITCODE

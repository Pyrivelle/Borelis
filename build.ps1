param(
    [string]$Gdal=$env:GDAL_ROOT,
    [string]$Qt="$PSScriptRoot/.deps/Qt",
    [switch]$Fresh
)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
if (!(Test-Path "$Gdal/include/gdal.h")) {throw 'Set -Gdal to GDAL SDK directory'}
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -prerelease -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
cmd.exe /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" -vcvars_ver=14.44 >nul && set" | ForEach-Object {if($_ -match '^([^=]+)=(.*)$'){[Environment]::SetEnvironmentVariable($matches[1],$matches[2])}}
if($LASTEXITCODE){throw 'MSVC environment setup failed'}
$cl=(Get-Command cl.exe).Source
$link=Join-Path (Split-Path -Parent $cl) link.exe
$configureOptions=@()
$buildOptions=@()
if($Fresh) {
    $configureOptions+='--fresh'
    $buildOptions+='--clean-first'
}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_COMPILER=$cl" "-DCMAKE_LINKER=$link" "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$PSScriptRoot/out" "-DCMAKE_PREFIX_PATH=$Qt" "-DGDAL_INCLUDE_DIR=$Gdal/include" "-DGDAL_LIBRARY=$Gdal/lib/gdal.lib" @configureOptions
if($LASTEXITCODE){throw 'configure failed'}
cmake --build build @buildOptions
if($LASTEXITCODE){throw 'build failed'}
New-Item -ItemType Directory -Force out/platforms,out/share,out/tls,out/sqldrivers | Out-Null

foreach($name in 'Core','Gui','Widgets','OpenGL','OpenGLWidgets','Concurrent','Network','Sql'){Copy-Item "$Qt/bin/Qt6$name.dll" out}
Copy-Item "$Qt/plugins/sqldrivers/qsqlite.dll" out/sqldrivers
Copy-Item "$Qt/plugins/tls/qschannelbackend.dll" out/tls
Copy-Item "$Qt/plugins/platforms/qwindows.dll" out/platforms
Copy-Item "$Gdal/bin/*.dll" out
foreach($name in 'proj','gdal'){Copy-Item "$Gdal/share/$name" out/share -Recurse -Force}
ctest --test-dir build --output-on-failure
if($LASTEXITCODE){throw 'tests failed'}

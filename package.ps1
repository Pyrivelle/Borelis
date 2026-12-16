# Build a local Windows test archive from the verified runtime.
param(
    [string]$Gdal=$env:GDAL_ROOT,
    [string]$Qt="$PSScriptRoot/.deps/Qt"
)
$ErrorActionPreference='Stop'
if(!$Gdal){$Gdal='D:\SDK\gdal'}
if(!$PSBoundParameters.ContainsKey('Qt') -and $env:QTDIR){$Qt=$env:QTDIR}
Push-Location $PSScriptRoot
try {
    if(!(Test-Path -LiteralPath "$Gdal/share/gdal") -or !(Test-Path -LiteralPath "$Qt/sbom")) {
        throw "Specify -Gdal and -Qt for the SDK notices before packaging"
    }
    foreach($file in @('out/BorelisMap.exe','out/sqldrivers/qsqlite.dll','out/tls/qschannelbackend.dll',
                       'out/platforms/qwindows.dll','out/share/proj/proj.db','examples/targets.json',
                       'examples/update.json','docs/targets.schema.json','10m_physical/ne_10m_land.shp',
                       '10m_physical/ne_10m_coastline.shp')) {
        if(!(Test-Path -LiteralPath $file -PathType Leaf)){throw "Missing runtime file $file"}
    }
    $version=(Get-Item -LiteralPath 'out/BorelisMap.exe').VersionInfo.ProductVersion
    if($version -notmatch '^\d+\.\d+\.\d+$'){throw 'Build a versioned Release executable first'}
    $name="Borelis-v$version"
    $destination=New-Item -ItemType Directory -Force -Path "outputs/v$version"
    $zipPath=Join-Path $destination.FullName "$name-win64.zip"
    $stream=[IO.File]::Open($zipPath,[IO.FileMode]::Create,[IO.FileAccess]::Write,[IO.FileShare]::None)
    $archive=[IO.Compression.ZipArchive]::new($stream,[IO.Compression.ZipArchiveMode]::Create)
    function Add-BorelisEntry([string]$file,[string]$key){
        $source=(Get-Item -LiteralPath $file).FullName
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive,$source,"$name/$key",[IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
    function Add-BorelisText([string]$key,[string]$text){
        $entry=$archive.CreateEntry("$name/$key")
        $writer=[IO.StreamWriter]::new($entry.Open(),[Text.UTF8Encoding]::new($false))
        try {$writer.Write($text)} finally {$writer.Dispose()}
    }
    try {
        Add-BorelisEntry 'out/BorelisMap.exe' 'BorelisMap.exe'
        $base=(Resolve-Path -LiteralPath 'out').Path
        foreach($item in Get-ChildItem -LiteralPath 'out' -Recurse -File){
            $key=[IO.Path]::GetRelativePath($base,$item.FullName).Replace('\','/')
            if($item.Extension -eq '.dll' -or ($key.StartsWith('share/') -and $item.Extension -notin '.cmake','.pc')){
                Add-BorelisEntry $item.FullName $key
            }
        }
        foreach($layer in 'ne_10m_land','ne_10m_coastline'){
            foreach($ext in 'shp','dbf','shx','prj','cpg','VERSION.txt','README.html'){
                $file="10m_physical/$layer.$ext"
                if($ext -eq 'cpg' -or $ext -eq 'VERSION.txt' -or $ext -eq 'README.html'){
                    if(!(Test-Path -LiteralPath $file)){continue}
                }
                Add-BorelisEntry $file $file
            }
        }
        foreach($file in 'examples/targets.json','examples/ship-drill.json','examples/update.json','docs/usage.md','docs/targets-json.md',
                         'docs/targets.schema.json','targets/schema.sql','third_party/LICENSE-earcut'){
            Add-BorelisEntry $file $file
        }
        Add-BorelisText 'README.md' @"
# Borelis v$version · Windows x64

完整解压后双击 [BorelisMap.exe](BorelisMap.exe)。请保留程序旁的 DLL、插件、share 和 10m_physical 目录。运行环境需要 x64 MSVC 运行库与 OpenGL 3.3 Core。

拖动外环旋转海图，双击空白处进入或退出专注视图。按 Ctrl+F 搜索，按 1 / 2 切换投影。右侧工具列向下翻到底可打开「地图数据」和「更多工具」。

按 D 载入独立演练样例，按 K 或 J 模拟求援，按 M 查看通信记录。右上角报警只在本机模拟。

首次启动会载入 17 个演练目标，并尝试获取 USNIC 北极冰图。目标与事件均为模拟数据，仅供开发和演示，不能用于实船导航或救援调度。

[操作指南](docs/usage.md) · [JSON 接口](docs/targets-json.md) · [全量快照](examples/targets.json) · [增量示例](examples/update.json)
"@
        if(Test-Path -LiteralPath 'examples/Borelis-Targets.xlsx'){
            Add-BorelisEntry 'examples/Borelis-Targets.xlsx' 'examples/Borelis-Targets.xlsx'
        }
        foreach($image in Get-ChildItem -LiteralPath 'docs/images' -File -Filter '*.png'){
            Add-BorelisEntry $image.FullName "docs/images/$($image.Name)"
        }
        foreach($notice in Get-ChildItem -LiteralPath "$Gdal/share" -File -Recurse -Filter 'copyright'){
            Add-BorelisEntry $notice.FullName "third_party/$($notice.Directory.Name)/copyright"
        }
        foreach($spdx in Get-ChildItem -LiteralPath "$Qt/sbom" -File -Filter 'qtbase-*.spdx'){
            if($spdx.Name -notlike '*.source.spdx'){Add-BorelisEntry $spdx.FullName "third_party/$($spdx.Name)"}
        }
    } finally {
        $archive.Dispose()
        $stream.Dispose()
    }
    Get-FileHash -LiteralPath $zipPath -Algorithm SHA256
} finally {
    Pop-Location
}

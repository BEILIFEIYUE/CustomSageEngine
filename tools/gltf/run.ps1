param(
    [string]$GamePath,
    [string]$BasePath,
    [string]$Model,
    [string]$Animation,
    [string]$Language = 'chinese_t',
    [switch]$Viewer,
    [string]$Scenario
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$bin = Join-Path $repo 'build\xmake\GeneralsMD'
$localConfig = Join-Path $repo 'CustomSageEngine.local.json'
if (Test-Path -LiteralPath $localConfig) {
    $config = Get-Content -LiteralPath $localConfig -Raw | ConvertFrom-Json
    if (-not $GamePath) { $GamePath = $config.gamePath }
}
$env:CSE_USER_DATA_DIR = Join-Path $repo 'build\userdata'
$env:TEMP = Join-Path $repo 'build\tmp'
$env:TMP = $env:TEMP
$null = New-Item -ItemType Directory -Force -Path $env:CSE_USER_DATA_DIR, $env:TEMP
if ($Viewer) {
    if (-not $Model) { throw 'Pass -Model <file.gltf or file.glb>.' }
    $modelPath = (Resolve-Path -LiteralPath $Model).Path
    $viewerArgs = @($modelPath)
    if ($Animation) { $viewerArgs += @('--clip', $Animation) }
    & (Join-Path $bin 'gltf_viewer.exe') @viewerArgs
    exit $LASTEXITCODE
}
if (-not $GamePath -or -not (Test-Path -LiteralPath $GamePath -PathType Container)) {
    throw 'Pass -GamePath <installed Red Alert 3 directory>, or set gamePath in CustomSageEngine.local.json.'
}
if (-not $BasePath) { $BasePath = Join-Path $repo 'GeneralsMD\RA3Base' }
$launch = @('-setCwd', $BasePath, '-ra3game', $GamePath, '-ra3lang', $Language,
    '-win', '-xres', '1280', '-yres', '720', '-quickstart', '-nologo', '-noshellmap',
    '-ra3skirmish', 'map_mp_2_feasel1')
if ($Model) { $launch += @('-ra3view', (Resolve-Path -LiteralPath $Model).Path) }
if ($Animation) { $launch += @('-ra3anim', $Animation) }
if ($Scenario) { $launch += @('-ra3scenario', (Resolve-Path -LiteralPath $Scenario).Path) }
# A GUI executable otherwise detaches in Windows PowerShell. Piping its output
# keeps the launcher alive and gives callers the actual engine exit code.
& (Join-Path $bin 'customsageengine.exe') @launch | Out-Host
exit $LASTEXITCODE

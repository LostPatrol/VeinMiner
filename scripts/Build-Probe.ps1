# Cook and validate the selected Vein Miner Blueprint Pak.
#Requires -Version 7.4
[CmdletBinding()]
param(
    [string]$EngineRoot = (Join-Path $env:ProgramFiles 'Epic Games/UE_4.27'),
    [string]$BuildRoot = 'D:/DRGModBuild/VeinMiner',
    [switch]$Gameplay,
    [switch]$HostOnly,
    [switch]$Coop
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = Split-Path $PSScriptRoot -Parent
$source = Join-Path $root 'engine/FSD'
$engine = Join-Path $EngineRoot 'Engine'
$project = Join-Path $BuildRoot 'FSD.uproject'
$editor = Join-Path $engine 'Binaries/Win64/UE4Editor-Cmd.exe'
$unrealPak = Join-Path $engine 'Binaries/Win64/UnrealPak.exe'
$evidence = Join-Path (Split-Path $root -Parent) ('agent/codex/VeinMiner/probe-build-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$null = New-Item -ItemType Directory -Path $BuildRoot,$evidence -Force
Get-CimInstance Win32_Process | Where-Object Name -Match '^(FSD|Unreal|UE4|CrashReportClient|ShaderCompileWorker)' |
    Select-Object Name,ProcessId,ParentProcessId,ExecutablePath | Export-Csv -LiteralPath "$evidence/process-before.csv" -NoTypeInformation
Copy-Item -LiteralPath (Join-Path $source 'FSD.uproject'),(Join-Path $source 'Source') -Destination $BuildRoot -Recurse -Force
Write-Host "Probe build evidence $evidence"

# Run one Unreal tool and keep its console log even if the command fails.
function Invoke-Stage([string]$Tool, [string]$Stage, [string[]]$Arguments) {
    $log = Join-Path $evidence "$Stage.log"
    & $Tool @Arguments *> $log
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log -Tail 45 | Write-Host
        throw "$Stage failed. See $log."
    }
}

$common = @($project,'-unattended','-nullrhi','-nosplash','-nosound','-nocrashreports','-culture=en')
$variant = if ($Coop) { @('-Coop') } elseif ($HostOnly) { @('-HostOnly') } elseif ($Gameplay) { @('-Gameplay') } else { @() }
$modName = if ($Gameplay -or $HostOnly -or $Coop) { 'VeinMiner' } else { 'VeinMinerProbe' }
Invoke-Stage (Join-Path $engine 'Build/BatchFiles/Build.bat') 'compile' @(
    'FSDEditor','Win64','Development',"-Project=$project",'-WaitMutex','-NoHotReloadFromIDE')
Invoke-Stage $editor 'author' ($common + $variant + @('-run=VeinProbeAuthor',"-abslog=$evidence/author-editor.log"))
if (!(Select-String -LiteralPath "$evidence/author-editor.log" -SimpleMatch 'VEIN_MINER_PROBE_GENERATED' -Quiet)) {
    throw 'Blueprint generation did not complete.'
}
$cooked = Join-Path $evidence 'Cooked'
Invoke-Stage $editor 'cook' ($common + @('-run=Cook','-TargetPlatform=WindowsNoEditor','-NoDefaultMaps',
    '-NoGameAlwaysCook','-unversioned',"-CookDir=$BuildRoot/Content/$modName",
    "-OutputDir=$cooked","-abslog=$evidence/cook-editor.log"))
$registry = Join-Path $evidence 'AssetRegistry.bin'
Invoke-Stage $editor 'registry' ($common + $variant + @('-run=VeinProbeAuthor',"-RegistryInput=$cooked/FSD/AssetRegistry.bin",
    "-RegistryOutput=$registry","-abslog=$evidence/registry-editor.log"))

# Only these probe assets and the filtered registry may enter the Pak.
$files = [ordered]@{ 'AssetRegistry.bin' = $registry }
$packages = if ($Coop) { @('InitCave','BP_VeinGuestSeat') } elseif ($HostOnly) { @('InitCave') } elseif ($Gameplay) {
    @('InitCave','BP_Mask_Gold','BP_Mask_Nitra','BP_Mask_Generic_Morkite','BP_Mask_Hollomite',
        'BP_Mask_Bismor','BP_Mask_Croppa','BP_Mask_Magnite','BP_Mask_Dystrum')
} else { @('InitCave','SG_VeinProbe','BP_GoldMask') }
foreach ($name in $packages) {
    foreach ($extension in 'uasset','uexp') {
        $relative = "Content/$modName/$name.$extension"
        $files[$relative] = Join-Path $cooked "FSD/$relative"
    }
}
$response = Join-Path $evidence 'pak-response.txt'
$files.GetEnumerator() | ForEach-Object {
    if (!(Test-Path -LiteralPath $_.Value -PathType Leaf)) { throw "Missing $($_.Value)" }
    '"{0}" "../../../FSD/{1}"' -f $_.Value, $_.Key
} | Set-Content -LiteralPath $response -Encoding utf8NoBOM
$pakName = if ($Coop) { 'VeinMinerCoop' } elseif ($HostOnly) { 'VeinMinerHostOnly' } else { $modName }
$pak = Join-Path $evidence "${pakName}_P.pak"
Invoke-Stage $unrealPak 'pack' @($pak,"-Create=$response",'-abslog=NUL')
Invoke-Stage $unrealPak 'verify' @($pak,'-Verify','-abslog=NUL')
Invoke-Stage $unrealPak 'list' @($pak,'-List','-abslog=NUL')
$index = Get-Content -LiteralPath "$evidence/list.log" -Raw
$entries = @([regex]::Matches($index, '"([^"\r\n]+)" offset: \d+, size: \d+ bytes') | ForEach-Object { $_.Groups[1].Value })
if ((Compare-Object @($files.Keys) $entries -CaseSensitive) -or
    !(Select-String -LiteralPath "$evidence/verify.log" -SimpleMatch "healthy, $($files.Count) files checked." -Quiet)) {
    throw "Pak verification failed. See $evidence."
}
Get-FileHash -LiteralPath $pak -Algorithm SHA256 | Format-List

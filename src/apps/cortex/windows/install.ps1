# Cortex pour Windows : installer, ou désinstaller (docs/etude/SECOND-CERVEAU.md §10.6, étape 9). Lancé par
# Installer.cmd (du zip) ou par « Applications installées » de Windows (-Uninstall). Sans droits d'administrateur :
# tout est dans le compte.
#
#   Cortex.exe, bin\cortex.exe        dans %LOCALAPPDATA%\Programs\Cortex
#   le menu Démarrer                  un raccourci « Cortex »
#   le PATH du compte                 ...\Programs\Cortex\bin : la commande cortex au terminal (et pour les agents)
#   Applications installées           Cortex, avec sa désinstallation
#   Claude Code (s'il est là)         cortex setup claude-code : le briefing et le serveur MCP de la mémoire
#
# Jamais touchés : la mémoire (Documents\Memory), les réglages (%APPDATA%\Cortex), l'index et les séances
# (%LOCALAPPDATA%\Cortex). -Quiet : sans questions (Claude Code branché s'il est là, Cortex pas ouvert à la fin).
param([switch]$Uninstall, [switch]$Quiet, [string]$Dest = (Join-Path $env:LOCALAPPDATA "Programs\Cortex"))

$ErrorActionPreference = "Stop"
$Key = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Cortex"
$Link = Join-Path ([Environment]::GetFolderPath("Programs")) "Cortex.lnk"
$Bin = Join-Path $Dest "bin"

function Ask($q, $yes = $true) {
    if ($Quiet) { return $yes }
    $a = Read-Host "$q [$(if ($yes) { 'O/n' } else { 'o/N' })]"
    if ($a -eq "") { return $yes }
    return $a -match "^[oOyY]"
}

function Stop-Cortex {
    $p = Get-Process -Name "Cortex" -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($Dest, "OrdinalIgnoreCase") }
    if ($p) {
        Write-Host "Cortex est ouvert : il se ferme."
        $p | ForEach-Object { $_.CloseMainWindow() | Out-Null }
        Start-Sleep -Seconds 2
        $p | Where-Object { -not $_.HasExited } | Stop-Process -Force
    }
}

function Set-UserPath([bool]$add) {
    $path = [Environment]::GetEnvironmentVariable("Path", "User")
    $parts = @($path -split ";" | Where-Object { $_ -and ($_.TrimEnd("\") -ne $Bin.TrimEnd("\")) })
    if ($add) { $parts += $Bin }
    $new = $parts -join ";"
    if ($new -ne $path) { [Environment]::SetEnvironmentVariable("Path", $new, "User") }
}

function Claude-Code([bool]$remove) {
    if (-not (Get-Command claude -ErrorAction SilentlyContinue)) { return }
    $exe = Join-Path $Bin "cortex.exe"
    if (-not (Test-Path $exe)) { return }
    if ($remove) {
        & $exe setup claude-code --remove
    } elseif (Ask "Claude Code est installé : lui donner la mémoire (le briefing au début de chaque séance, et les outils memory_*) ?") {
        & $exe setup claude-code
    }
}

if ($Uninstall) {
    Write-Host "Cortex : désinstallation de $Dest"
    Set-Location $env:TEMP
    Stop-Cortex
    try { Claude-Code $true } catch { Write-Host "Claude Code : $_" }
    Set-UserPath $false
    if (Test-Path $Link) { Remove-Item $Link -Force }
    if (Test-Path $Key) { Remove-Item $Key -Recurse -Force }
    if (Test-Path $Dest) { Remove-Item $Dest -Recurse -Force }
    Write-Host "Cortex est désinstallé. Gardés : la mémoire (Documents\Memory), les réglages ($env:APPDATA\Cortex), l'index et les séances ($env:LOCALAPPDATA\Cortex)."
    if (-not $Quiet) { Read-Host "Entrée pour fermer" | Out-Null }
    exit 0
}

$Src = $PSScriptRoot
foreach ($f in @("Cortex.exe", "bin\cortex.exe")) {
    if (-not (Test-Path (Join-Path $Src $f))) { throw "$f manque à côté de install.ps1 (le zip a-t-il été extrait en entier ?)" }
}
$version = (Get-Item (Join-Path $Src "Cortex.exe")).VersionInfo.ProductVersion
Write-Host "Cortex $version : installation dans $Dest"
Stop-Cortex
New-Item -ItemType Directory -Force -Path $Bin | Out-Null
if ((Resolve-Path $Src).Path.TrimEnd("\") -ne (Resolve-Path $Dest).Path.TrimEnd("\")) {
    foreach ($f in @("Cortex.exe", "bin\cortex.exe", "install.ps1", "LISEZMOI.txt")) {
        $from = Join-Path $Src $f
        if (Test-Path $from) { Copy-Item $from (Join-Path $Dest $f) -Force }
    }
}
# (téléchargés, les fichiers portent la marque du web : SmartScreen les bloquerait à chaque lancement)
Get-ChildItem $Dest -Recurse -File | Unblock-File

# le menu Démarrer
$sh = New-Object -ComObject WScript.Shell
$l = $sh.CreateShortcut($Link)
$l.TargetPath = Join-Path $Dest "Cortex.exe"
$l.WorkingDirectory = $Dest
$l.Description = "Cortex : la mémoire partagée entre vous et vos agents"
$l.IconLocation = (Join-Path $Dest "Cortex.exe") + ",0"
$l.Save()

# la commande cortex dans le PATH du compte (les nouveaux terminaux la voient)
Set-UserPath $true

# Applications installées
$size = [int]((Get-ChildItem $Dest -Recurse -File | Measure-Object Length -Sum).Sum / 1KB)
New-Item -Path $Key -Force | Out-Null
$uninst = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$Dest\install.ps1`" -Uninstall"
@{
    DisplayName = "Cortex"; DisplayVersion = "$version"; Publisher = "Korin OS"; DisplayIcon = "$Dest\Cortex.exe"
    InstallLocation = "$Dest"; UninstallString = $uninst; QuietUninstallString = "$uninst -Quiet"
}.GetEnumerator() | ForEach-Object { New-ItemProperty -Path $Key -Name $_.Key -Value $_.Value -PropertyType String -Force | Out-Null }
foreach ($n in @("NoModify", "NoRepair")) { New-ItemProperty -Path $Key -Name $n -Value 1 -PropertyType DWord -Force | Out-Null }
New-ItemProperty -Path $Key -Name "EstimatedSize" -Value $size -PropertyType DWord -Force | Out-Null

try { Claude-Code $false } catch { Write-Host "Claude Code : $_ (plus tard : cortex setup claude-code)" }

Write-Host ""
Write-Host "Cortex est installé : menu Démarrer › Cortex. La commande cortex est dans le PATH des nouveaux terminaux."
Write-Host "La mémoire sera dans Documents\Memory (Cortex la crée au premier lancement)."
if (-not $Quiet -and (Ask "Ouvrir Cortex maintenant ?")) { Start-Process (Join-Path $Dest "Cortex.exe") }

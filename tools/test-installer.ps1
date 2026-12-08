# Offline tests of the installer and uninstaller, on made-up game folders created under <work dir> (never the real
# game): v0.N-1 installed then updated to v0.N, reinstall, uninstall back to the start, another UE4SS mod present, an
# install copied by hand, a newer version installed, and the clip guards (a changed clip, a write into the clips
# folder). Every clip file must stay byte for byte the same. Run after tools\make-release.ps1:
#   powershell -ExecutionPolicy Bypass -File tools\test-installer.ps1 <work dir> <previous package zip> release\out\SessionStudio-v0.N.zip
# The version strings checked below (v0.31 -> v0.32) follow the two packages given: change them for the next release.
param([string]$W, [string]$Zip31, [string]$Zip32)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.IO.Compression.FileSystem
if (-not $W -or -not $Zip31 -or -not $Zip32) { throw "usage: test-installer.ps1 <work dir> <previous zip> <new zip>" }
# the work dir is emptied: only one this script made (it holds its marker), or a new or empty one
if ((Test-Path $W) -and -not (Test-Path "$W\.installer-test") -and @(Get-ChildItem -LiteralPath $W -Force).Count -gt 0) {
    throw "$W is not empty and was not made by this script: give a new folder"
}
if (Test-Path $W) { Remove-Item $W -Recurse -Force }
New-Item -ItemType Directory $W | Out-Null
Set-Content "$W\.installer-test" "made by tools\test-installer.ps1; emptied at each run"
$fail = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "  OK   $what" } else { Write-Host "  FAIL $what" -ForegroundColor Red; $script:fail++ } }
function Snap([string]$dir) {   # relative path -> sha, every file and folder
    $t = @{}
    if (-not (Test-Path $dir)) { return $t }
    foreach ($i in Get-ChildItem -LiteralPath $dir -Recurse -Force) {
        $rel = $i.FullName.Substring($dir.Length + 1)
        $t[$rel] = if ($i.PSIsContainer) { "<dir>" } else { (Get-FileHash -LiteralPath $i.FullName).Hash }
    }
    return $t
}
function Same($a, $b) {
    if ($a.Count -ne $b.Count) { return $false }
    foreach ($k in $a.Keys) { if ($b[$k] -ne $a[$k]) { return $false } }
    return $true
}
function Get-SnapDiff($a, $b) {   # the paths that differ, for the failure message
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($k in $a.Keys) { if ($b[$k] -ne $a[$k]) { $out.Add("$k") } }
    foreach ($k in $b.Keys) { if (-not $a.ContainsKey($k)) { $out.Add("+$k") } }
    return ($out -join ", ")
}
function New-Game([string]$name, [switch]$Other) {
    $g = "$W\$name"
    New-Item -ItemType Directory -Force "$g\SessionGame\Binaries\Win64" | Out-Null
    Set-Content "$g\SessionGame\Binaries\Win64\SessionGame-Win64-Shipping.exe" "" -NoNewline
    if ($Other) {
        New-Item -ItemType Directory -Force "$g\SessionGame\Binaries\Win64\Mods\OtherMod" | Out-Null
        Set-Content "$g\SessionGame\Binaries\Win64\Mods\OtherMod\keep.txt" "another mod"
    }
    return $g
}
function Seed-Clips([string]$clips) {   # every kind of file a player has in the clips folder
    foreach ($d in "others", "_figures", "_diagnostics", "captures") { New-Item -ItemType Directory -Force "$clips\$d" | Out-Null }
    $files = @{
        "KickFlip_RGS_regular.sanim" = '{"format":"sanim","version":1,"name":"k"}'
        "Grind-BS_Tail_RGS_regular.sanim" = '{"format":"sanim","version":1,"name":"g","boardFeet":{"snap":false}}'
        "others\README.txt" = "my own notes, not the package's"
        "others\friend.sanim" = '{"format":"sanim","version":1,"name":"f"}'
        "_figures\Grind-BS_Tail_RGS_regular.json" = '{"frames":[1,2,3]}'
        "_diagnostics\trick_dump.bin" = "binary-ish"
        "captures\pose1.json" = "{}"
        "_studio.json" = '{"legPostPass":true}'
        "_trick_names.json" = '{"a":"b"}'
        "_random.json" = '{}'
        "_skeleton.json" = '{"bones":70}'
        "_skeleton.json.bak" = '{"bones":69}'
        "Manual_RGS_regular.refaire" = ""
    }
    foreach ($k in $files.Keys) { [System.IO.File]::WriteAllText("$clips\$k", $files[$k]) }
}
function Run([string]$script, [string[]]$a) {
    $out = & powershell -NoProfile -ExecutionPolicy Bypass -File $script @a 2>&1 | Out-String
    return @{ code = $LASTEXITCODE; out = $out }
}

Check ((Get-SnapDiff @{ a = "1"; c = "3" } @{ a = "2"; b = "2"; c = "3" }) -eq "a, +b") "the test's own diff helper"
$p31 = "$W\pkg31"; $p32 = "$W\pkg32"
[System.IO.Compression.ZipFile]::ExtractToDirectory($Zip31, $p31); $p31 = (Get-ChildItem $p31)[0].FullName
[System.IO.Compression.ZipFile]::ExtractToDirectory($Zip32, $p32); $p32 = (Get-ChildItem $p32)[0].FullName

# ------------------------------------------------------------------ A: v0.31 installed by its installer, then v0.32
Write-Host "A. v0.31 installer, then update to v0.32, reinstall, uninstall"
$g = New-Game "gameA"; $win = "$g\SessionGame\Binaries\Win64"; $ed = "$W\editorA"; $keep = "$W\keepA"
$before = Snap $g
$r = Run "$p31\files\install.ps1" @("-GameDir", $g, "-EditorDir", $ed, "-Yes"); Check ($r.code -eq 0) "v0.31 install"
$clips = "$win\Mods\SessionAnimLoader\clips"
Seed-Clips $clips
$c0 = Snap $clips
$r = Run "$p32\files\install.ps1" @("-GameDir", $g, "-Yes")
Check ($r.code -eq 0) "v0.32 update exit 0"
Check ($r.out -match "update v0\.31 -> v0\.32") "says 'update v0.31 -> v0.32'"
Check ($r.out -match "all 13 files are the same") "says the 13 clip files were checked"
Check (Same $c0 (Snap $clips)) "clips byte-identical after the update ($(Get-SnapDiff $c0 (Snap $clips)))"
$rec = Get-Content "$win\SessionAnimLoader_install.json" -Raw | ConvertFrom-Json
Check ($rec.version -eq "v0.32") "record says v0.32"
$bk = @(Get-ChildItem "$win\SessionAnimLoader_backups" -Recurse -File | ForEach-Object { $_.Name })
Check (($bk -contains "main.dll") -and ($bk -contains "main.lua") -and ($bk -contains "SessionStudio.exe")) "old DLL, Lua and editor backed up"
Check ((Get-Item "$ed\SessionStudio\SessionStudio.exe").VersionInfo.FileVersion -eq "0.32.0.0") "editor updated in place to 0.32"
$nb = @(Get-ChildItem "$win\SessionAnimLoader_backups" -Directory).Count
$r = Run "$p32\files\install.ps1" @("-GameDir", $g, "-Yes")
Check ($r.code -eq 0 -and $r.out -match "reinstall v0\.32") "second run says 'reinstall v0.32'"
Check (@(Get-ChildItem "$win\SessionAnimLoader_backups" -Directory).Count -eq $nb) "second run makes no new backup"
Check (Same $c0 (Snap $clips)) "clips still byte-identical"
$r = Run "$p32\files\uninstall.ps1" @("-GameDir", $g, "-KeepDir", $keep, "-Yes")
Check ($r.code -eq 0) "uninstall exit 0"
$moved = @(Get-ChildItem $keep -Directory)[0].FullName
Check (Same $c0 (Snap $moved)) "clips moved out byte-identical"
Check (Same $before (Snap $g)) "game folder back to its state before the first install ($(Get-SnapDiff $before (Snap $g)))"

# ------------------------------------------------------------------ A2: another mod in Mods: it and UE4SS stay
Write-Host "A2. another UE4SS mod present"
$g = New-Game "gameA2" -Other; $win = "$g\SessionGame\Binaries\Win64"; $keep = "$W\keepA2"
$r = Run "$p32\files\install.ps1" @("-GameDir", $g, "-SkipEditor", "-Yes"); Check ($r.code -eq 0) "v0.32 install"
Seed-Clips "$win\Mods\SessionAnimLoader\clips"
$c0 = Snap "$win\Mods\SessionAnimLoader\clips"
$r = Run "$p32\files\uninstall.ps1" @("-GameDir", $g, "-KeepDir", $keep, "-Yes")
Check ($r.code -eq 0 -and $r.out -match "UE4SS is KEPT") "uninstall keeps UE4SS for the other mod"
Check ((Test-Path "$win\UE4SS.dll") -and (Get-Content "$win\Mods\OtherMod\keep.txt" -Raw).Trim() -eq "another mod") "UE4SS and the other mod still there"
Check (-not (Test-Path "$win\Mods\SessionAnimLoaderNative")) "our mod removed"
Check (Same $c0 (Snap (@(Get-ChildItem $keep -Directory)[0].FullName))) "clips moved out byte-identical"

# ------------------------------------------------------------------ B: v0.31 copied by hand (no record), then v0.32
Write-Host "B. v0.31 copied by hand, then v0.32"
$g = New-Game "gameB"; $win = "$g\SessionGame\Binaries\Win64"
New-Item -ItemType Directory -Force "$win\Mods" | Out-Null
Copy-Item "$p31\files\Game\Mods\*" "$win\Mods" -Recurse -Force
foreach ($f in "UE4SS.dll", "dwmapi.dll", "UE4SS-settings.ini") { Copy-Item "$p31\files\UE4SS\$f" $win }
$clips = "$win\Mods\SessionAnimLoader\clips"
Seed-Clips $clips
$c0 = Snap $clips
$r = Run "$p32\files\install.ps1" @("-GameDir", $g, "-SkipEditor", "-Yes")
Check ($r.code -eq 0 -and $r.out -match "update v0\.31 -> v0\.32") "says 'update v0.31 -> v0.32' without a record"
Check (Same $c0 (Snap $clips)) "clips byte-identical ($(Get-SnapDiff $c0 (Snap $clips)))"

# ------------------------------------------------------------------ C: a newer version installed: refused by default
Write-Host "C. newer version installed"
$luaPath = "$win\Mods\SessionAnimLoader\Scripts\main.lua"
$lua = [System.IO.File]::ReadAllText($luaPath) -replace 'local VERSION = "v0\.32"', 'local VERSION = "v0.40"'
[System.IO.File]::WriteAllText($luaPath, $lua)
$s0 = Snap $g
$r = Run "$p32\files\install.ps1" @("-GameDir", $g, "-SkipEditor", "-Yes")
Check ($r.code -ne 0 -and $r.out -match "NEWER") "a newer version is not replaced"
Check (Same $s0 (Snap $g)) "nothing changed ($(Get-SnapDiff $s0 (Snap $g)))"

# ------------------------------------------------------------------ D: the clip check stops loudly (an installer made to touch a clip)
Write-Host "D. the clip check"
$bad = "$W\pkgbad"; Copy-Item $p32 $bad -Recurse
$ip = "$bad\files\install.ps1"
$t = [System.IO.File]::ReadAllText($ip)
$mark = "    # ---------------------------------------------------------------- your clips, checked again"
if (-not $t.Contains($mark)) { throw "marker missing" }
$t = $t.Replace($mark, "    Add-Content -LiteralPath `"`$clips\KickFlip_RGS_regular.sanim`" `"x`"`r`n" + $mark)
[System.IO.File]::WriteAllText($ip, $t)
$g = New-Game "gameD"; $win = "$g\SessionGame\Binaries\Win64"
Seed-Clips "$win\Mods\SessionAnimLoader\clips"
$r = Run $ip @("-GameDir", $g, "-SkipEditor", "-Yes")
Check ($r.code -ne 0 -and $r.out -match "CHANGED OR MISSING: .*KickFlip_RGS_regular\.sanim") "a changed clip stops the installer and is named"
$t = [System.IO.File]::ReadAllText($ip).Replace("    Add-Content -LiteralPath `"`$clips\KickFlip_RGS_regular.sanim`" `"x`"`r`n", "")
$t = $t.Replace('Install-File "$Files\..\UNINSTALL.cmd"', 'Install-File "$Files\..\UNINSTALL.cmd" "$clips\evil.txt" "x"; Install-File "$Files\..\UNINSTALL.cmd"')
[System.IO.File]::WriteAllText($ip, $t)
$g = New-Game "gameD2"; $win = "$g\SessionGame\Binaries\Win64"
$r = Run $ip @("-GameDir", $g, "-SkipEditor", "-Yes")
Check ($r.code -ne 0 -and $r.out -match "tried to write into your clips folder" -and -not (Test-Path "$win\Mods\SessionAnimLoader\clips\evil.txt")) "a write into the clips folder is refused"

# ------------------------------------------------------------------ E: Session Studio open: nothing is changed
Write-Host "E. Session Studio open"
$g = New-Game "gameE"; $win = "$g\SessionGame\Binaries\Win64"
Seed-Clips "$win\Mods\SessionAnimLoader\clips"
$s0 = Snap $g
Copy-Item "$env:SystemRoot\System32\PING.EXE" "$W\SessionStudio.exe"   # any program named SessionStudio
$fake = Start-Process "$W\SessionStudio.exe" -ArgumentList "-n", "60", "127.0.0.1" -WindowStyle Hidden -PassThru
try {
    $r = Run "$p32\files\install.ps1" @("-GameDir", $g, "-SkipEditor", "-Yes")
    Check ($r.code -ne 0 -and $r.out -match "Session Studio is open") "refused while Session Studio is open"
    Check (Same $s0 (Snap $g)) "nothing changed ($(Get-SnapDiff $s0 (Snap $g)))"
} finally { Stop-Process -Id $fake.Id -Force -ErrorAction SilentlyContinue }

Write-Host ""
if ($fail) { Write-Host "$fail FAILED" -ForegroundColor Red; exit 1 } else { Write-Host "ALL INSTALLER TESTS PASS" -ForegroundColor Green }

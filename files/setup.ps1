# Setup for the Red Faction Guerrilla Re-Mars-tered mods in this folder. Start it with SETUP.bat.
# It changes nothing until you choose "Install" or "Remove", and it keeps the original data of every file it edits.
param([string]$Game = '')
$ErrorActionPreference = 'Stop'
$Here = $PSScriptRoot

# ---- the mods ----
# Kind 'data': a few pieces of the game's own files are replaced, same size, in place.
#   Orig = the game's own data, Mod = this mod, Old = an earlier version of it
# Kind 'dll': files are put next to rfg.exe
$Mods = @(
    @{ Kind='data'; Id='ar15_rifle'; Name='AR15 sound for the assault rifle'; Info=@('Your assault rifle sounds like an AR15.'); Data='patches\ar15_rifle.bin'; Kept='original_rifle_sounds.bin'; State=''; Blocked=$false; Marked=$false; Parts=@(
        @{ File='sounds_r.vpp_pc'; Length=3501279838; Pos=3478066674; Size=776980; At=0; Orig='a162089559b2cf7f81ef6441b876fe4291e2ef112d992ee2ace19613747de024'; Mod='92aeff9bdf9152fa8e2e44f014204d3795e2183d005cf10ab11258e3481cb814'; Old='' }
    ) },
    @{ Kind='data'; Id='peacekeeper'; Name='New Peacekeeper sound'; Info=@('Your Peacekeeper gets a pump shotgun sound.'); Data='patches\peacekeeper.bin'; Kept='original_peacekeeper_sounds.bin'; State=''; Blocked=$false; Marked=$false; Parts=@(
        @{ File='sounds_r.vpp_pc'; Length=3501279838; Pos=3496867726; Size=253156; At=0; Orig='5ab53c0943c7a02c255c5a8f0c944850f1732ce40cc60544bbe0349547281ffb'; Mod='58023744c464f04b3ae8a8d6bf8ad93db5e55af35ea6f4c3d9521761894bf67a'; Old='577f11e137c97b10d88d5a8d875d08cc3b451a3fdb2077896920a580cc0c58ae' },
        @{ File='sounds_r.vpp_pc'; Length=3501279838; Pos=3497267182; Size=254308; At=253156; Orig='a7ed5d032e29eb5250b53b8b57ef65114ad042c3a489f1afaa99e5fce0f64b63'; Mod='ac4f2176cbb634d77a70ae5b08de579b2525bc9296333d38d2d999cac00bd774'; Old='27e15484e2a348b07f917a4792ba669e3408bd978b0a4d26b58c0714c7fdce5a' }
    ) },
    @{ Kind='data'; Id='npc_guns'; Name='New gun sounds for everyone else'; Info=@('Other people''s assault rifles sound like an AR15,', 'and their Peacekeepers like a pump shotgun.'); Data='patches\npc_guns.bin'; Kept='original_npc_gun_sounds.bin'; State=''; Blocked=$false; Marked=$false; Parts=@(
        @{ File='sounds_r.vpp_pc'; Length=3501279838; Pos=3477844064; Size=9290; At=0; Orig='601e9a2db860fd82b2e7200dc2fc03b96dcfe8cb28d01bdaceff416b12bea995'; Mod='00ade662f7e63967773d33faa9b73962cdf7b4a62cccd3a57a08702ce8d840b3'; Old='' },
        @{ File='sounds_r.vpp_pc'; Length=3501279838; Pos=3477854594; Size=185870; At=9290; Orig='ba943af492853a68e03da01cdb41b1c95cc92e1cbbdd095befdfc596623506a8'; Mod='90f4082d15a492c508e4a9c2616415ee049a46dfb75d4feb7cc99ca1fc35d793'; Old='' },
        @{ File='sounds_r.vpp_pc'; Length=3501279838; Pos=3497120882; Size=146300; At=195160; Orig='82dcd74a6f07363766b159074b6b1ee32282a65851d52c5f47368ba96a9c15cc'; Mod='af524ae111b41c777db406e2b9eb8a5bd85b8021020a067f0f2122956a1b7919'; Old='a883b7789b378e24a3506daa25407ceba01cd27b01cd8288b4d5ffe9f666b77f' }
    ) },
    @{ Kind='data'; Id='blood_hits'; Name='Blood when you shoot people'; Info=@('Bullets that hit a person make blood.'); Data='patches\blood_hits.bin'; Kept='original_hit_effect.bin'; State=''; Blocked=$false; Marked=$false; Parts=@(
        @{ File='effects.vpp_pc'; Length=13205754; Pos=11173888; Size=1140; At=0; Orig='d4d460640be01ed10448afecc23d64c0f54ee06b69cde25ac24de41c8422ed55'; Mod='9f767d21dc393eb0d1178a8711eff30523bacc446d7b65aa427634a645ee3323'; Old='' }
    ) },
    @{ Kind='data'; Id='melee_wall_blood'; Name='Blood from melee hits and on walls'; Info=@('Melee hits make blood too, and more blood lands on walls.'); Data='patches\melee_wall_blood.bin'; Kept='original_melee_wall_blood.bin'; State=''; Blocked=$false; Marked=$false; Parts=@(
        @{ File='effects.vpp_pc'; Length=13205754; Pos=10950656; Size=989; At=0; Orig='2d0fe85858ac0bc5fce4b35ddac592838527093598f9959e8cd6d2e24bff8c75'; Mod='093bf51de10800ed7a452ee37875bb349ffb95a4bf0a9c0a0a2f0beea8f46193'; Old='' },
        @{ File='misc.vpp_pc'; Length=21066540; Pos=16592896; Size=1065; At=989; Orig='1d4e728d4ced15a6b414088383aa4213eb5c0eb4804977112d62b3cf29bbcf2b'; Mod='d54b7517f0fcb12ad1d440963713180af999d7911d56ed9db4c72a112064fff4'; Old='' },
        @{ File='misc.vpp_pc'; Length=21066540; Pos=17385472; Size=26063; At=2054; Orig='e8a09ae5b4cf1c478d2024d0585eea5770777f7ee81ee5410e31c48c3fd92a0b'; Mod='f51cf686881258779e1fb38016fdf18063db285e32bf54668ce9f19299c1e801'; Old='' },
        @{ File='table.vpp_pc'; Length=1625096; Pos=237391; Size=27846; At=28117; Orig='4934d239e365bc90c8b1561578a36cf14833f4143aec96c7fb131f7b726baae9'; Mod='9f79788701b74f502731d4a79d06e361cfac1d58399ab94d7a5ca77d9c9aaad3'; Old='' },
        @{ File='table.vpp_pc'; Length=1625096; Pos=806933; Size=26046; At=55963; Orig='cf6bc1fed7d6090687332a17666742d4ca270c4988e3ec087542c0476a695687'; Mod='d91b8e8e1d5fd631e2c98fc109c1977f6ef931e79b70bb4bd27bdbfac20544d9'; Old='' }
    ) },
    @{ Kind='dll'; Id='dismemberment'; Name='Dismemberment'; Dll='dinput8.dll'; Info=@('Limbs come off, with blood splashes, hit and kill sounds, bullet casings,', 'and slow motion on the X key. Settings: dismemberment.ini'); State=''; Blocked=$false; Marked=$false },
    @{ Kind='dll'; Id='impact_sounds'; Name='Bullet impact sounds'; Dll='impact_sounds.dll'; Info=@('New sounds for bullets hitting dirt, glass, metal and vehicles.', 'Settings: impact_sounds.ini'); State=''; Blocked=$false; Marked=$false },
    @{ Kind='dll'; Id='first_person'; Name='First person view'; Dll='first_person.dll'; Info=@('Mouse4 (side button) switches between first and third person.', 'Settings: first_person.ini'); State=''; Blocked=$false; Marked=$false },
    @{ Kind='dll'; Id='shootdodge'; Name='Shootdodge'; Dll='shootdodge.dll'; Info=@('Mouse5 (side button) dives in the direction you are moving, like Max Payne.', 'Settings: shootdodge.ini'); State=''; Blocked=$false; Marked=$false },
    @{ Kind='dll'; Id='dual_pistols'; Name='Dual pistols'; Dll='dual_pistols.dll'; Info=@('One pistol in each hand: in every weapon locker, or with the F7 key.', 'Settings: dual_pistols.ini'); State=''; Blocked=$false; Marked=$false },
    @{ Kind='dll'; Id='ragdoll'; Name='Ragdoll key'; Dll='ragdoll.dll'; Info=@('K makes you go limp. You get up by yourself after a moment.', 'Settings: ragdoll.ini'); State=''; Blocked=$false; Marked=$false },
    @{ Kind='dll'; Id='mod_options'; Name='Mod Options menu in the game'; Dll='mod_options.dll'; Info=@('Adds Mod Options to the Options menu of the game, for the settings of the mods', 'from Dismemberment to Ragdoll key. It needs at least one of them.'); State=''; Blocked=$false; Marked=$false }
)
$WayOrder = 'dismemberment', 'ragdoll', 'dual_pistols', 'shootdodge', 'first_person', 'impact_sounds'      # which of them is the way in (dinput8.dll); it loads the others
$Marks = 'Dismemberment 0.', 'Ragdoll key 1.', 'Dual pistols 1.', 'Shootdodge 1.', 'First person 1.', 'Impact sounds 1.'
$ExeSize = 25174528

# ---- small helpers ----
function Get-Hash([byte[]]$b) { $s = [Security.Cryptography.SHA256]::Create(); return ([BitConverter]::ToString($s.ComputeHash($b)) -replace '-', '').ToLower() }
function Get-FileSha([string]$p) { return Get-Hash ([IO.File]::ReadAllBytes($p)) }
function Get-Slice([byte[]]$b, [int]$at, [int]$size) { $r = New-Object byte[] $size; [Array]::Copy($b, $at, $r, 0, $size); return ,$r }
function Read-Block($fs, [long]$pos, [int]$size) {
    $buf = New-Object byte[] $size; $fs.Position = $pos; $got = 0
    while ($got -lt $size) { $n = $fs.Read($buf, $got, $size - $got); if ($n -le 0) { throw 'Unexpected end of file.' }; $got += $n }
    return ,$buf
}
function Write-Block($fs, [long]$pos, [byte[]]$b) { $fs.Position = $pos; $fs.Write($b, 0, $b.Length); $fs.Flush($true) }
function Has-Mark([string]$p, [string]$t) { return [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($p)).Contains($t) }
function Is-Running { return [bool](Get-Process -Name 'rfg' -ErrorAction SilentlyContinue) }

# ---- where the game is ----
function Is-Game([string]$p) { return ($p -and (Test-Path -LiteralPath (Join-Path $p 'rfg.exe')) -and (Test-Path -LiteralPath (Join-Path $p 'data'))) }
function Find-Game {
    if (Is-Game $Game) { return (Get-Item -LiteralPath $Game).FullName }
    $d = $Here
    for ($i = 0; $i -lt 4 -and $d; $i++) { if (Is-Game $d) { return $d }; $d = Split-Path -Parent $d }
    $roots = @()
    foreach ($k in @(@('HKCU:\Software\Valve\Steam', 'SteamPath'), @('HKLM:\SOFTWARE\WOW6432Node\Valve\Steam', 'InstallPath'), @('HKLM:\SOFTWARE\Valve\Steam', 'InstallPath'))) {
        try { $v = (Get-ItemProperty -Path $k[0] -ErrorAction Stop).($k[1]); if ($v) { $roots += $v.Replace('/', '\') } } catch { }
    }
    foreach ($r in @($roots)) {
        $lib = Join-Path $r 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $lib) { foreach ($m in [regex]::Matches([IO.File]::ReadAllText($lib), '"path"\s+"([^"]+)"')) { $roots += $m.Groups[1].Value.Replace('\\', '\') } }
    }
    foreach ($r in $roots) { $p = "$r\steamapps\common\Red Faction Guerrilla Re-MARS-tered"; if (Is-Game $p) { return $p } }
    return ''
}
function Ask-Game {
    Write-Host ''
    Write-Host '  Red Faction Guerrilla Re-Mars-tered was not found by itself.' -ForegroundColor Yellow
    Write-Host '  Type or paste the folder that has rfg.exe in it, then press Enter. Leave it empty to quit.'
    while ($true) {
        $t = Read-Host '  Folder'; if (-not $t) { return '' }
        $t = $t.Trim().Trim('"').TrimEnd('\'); if ($t -like '*rfg.exe') { $t = Split-Path -Parent $t }
        if (Is-Game $t) { return $t }
        Write-Host '  There is no rfg.exe with a data folder in there. Try again.' -ForegroundColor Yellow
    }
}

# ---- mods that replace data ----
function Get-DataState($mod) {           # 'off', 'on', 'old' or a reason why it cannot be used
    $o = 0; $n = 0; $e = 0
    foreach ($p in $mod.Parts) {
        $path = Join-Path $GameDir ('data\' + $p.File)
        if (-not (Test-Path -LiteralPath $path)) { return "$($p.File) is missing" }
        if ((Get-Item -LiteralPath $path).Length -ne $p.Length) { return "$($p.File) is another version" }
        $fs = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
        try { $h = Get-Hash (Read-Block $fs $p.Pos $p.Size) } finally { $fs.Dispose() }
        if ($h -eq $p.Orig) { $o++ } elseif ($h -eq $p.Mod) { $n++ } elseif ($p.Old -and $h -eq $p.Old) { $e++ } else { return 'changed by another mod' }
    }
    if ($n -eq $mod.Parts.Count) { return 'on' }
    if ($o -eq $mod.Parts.Count) { return 'off' }
    return 'old'
}
function Set-Data($mod, [bool]$on) {
    $total = 0; foreach ($p in $mod.Parts) { $total += $p.Size }
    $new = $null
    if ($on) {
        $new = [IO.File]::ReadAllBytes((Join-Path $Here $mod.Data))
        if ($new.Length -ne $total) { throw "$($mod.Data) is damaged. Unpack the mods again." }
        foreach ($p in $mod.Parts) { if ((Get-Hash (Get-Slice $new $p.At $p.Size)) -ne $p.Mod) { throw "$($mod.Data) is damaged. Unpack the mods again." } }
    }
    $open = @{}
    try {
        $current = New-Object byte[] $total; $orig = New-Object byte[] $total; $need = @()
        foreach ($p in $mod.Parts) {
            if (-not $open.ContainsKey($p.File)) {
                $path = Join-Path $GameDir ('data\' + $p.File)
                if ((Get-Item -LiteralPath $path).Length -ne $p.Length) { throw "$($p.File) is another version." }
                $open[$p.File] = [IO.File]::Open($path, 'Open', 'ReadWrite', 'None')
            }
            $b = Read-Block $open[$p.File] $p.Pos $p.Size; [Array]::Copy($b, 0, $current, $p.At, $p.Size)
            $h = Get-Hash $b
            if ($h -eq $p.Orig) { [Array]::Copy($b, 0, $orig, $p.At, $p.Size) }
            elseif ($h -eq $p.Mod -or ($p.Old -and $h -eq $p.Old)) { $need += $p }
            else { throw "$($p.File) was changed by another mod." }
        }
        # the originals of pieces that are already replaced come from the backup, each one checked
        $keep = Join-Path $BackDir ($mod.Id + '.bin')
        foreach ($p in $need) {
            $found = $false
            foreach ($f in $keep, (Join-Path $GameDir ('mod_work\backup\' + $mod.Kept))) {
                if ($found -or -not (Test-Path -LiteralPath $f)) { continue }
                $b = [IO.File]::ReadAllBytes($f); if ($b.Length -ne $total) { continue }
                $s = Get-Slice $b $p.At $p.Size
                if ((Get-Hash $s) -eq $p.Orig) { [Array]::Copy($s, 0, $orig, $p.At, $p.Size); $found = $true }
            }
            if (-not $found) { throw 'The backup of the original data is missing. In Steam: Properties, Installed Files, Verify integrity of game files.' }
        }
        if ($on) {
            [void](New-Item -ItemType Directory -Force -Path $BackDir)
            [IO.File]::WriteAllBytes($keep, $orig)
            if ((Get-FileSha $keep) -ne (Get-Hash $orig)) { throw 'The backup could not be written.' }
        }
        $put = if ($on) { $new } else { $orig }
        try {
            foreach ($p in $mod.Parts) {
                $s = Get-Slice $put $p.At $p.Size; Write-Block $open[$p.File] $p.Pos $s
                if ((Get-Hash (Read-Block $open[$p.File] $p.Pos $p.Size)) -ne (Get-Hash $s)) { throw 'The check after writing failed.' }
            }
        } catch {
            $why = $_.Exception.Message
            foreach ($p in $mod.Parts) { Write-Block $open[$p.File] $p.Pos (Get-Slice $current $p.At $p.Size) }
            throw "Nothing was changed. $why"
        }
    } finally { foreach ($f in $open.Values) { $f.Dispose() } }
    if (-not $on -and (Test-Path -LiteralPath $keep)) { Remove-Item -LiteralPath $keep -Force }
}

# ---- mods that are files next to rfg.exe ----
function Get-WayState {                  # who dinput8.dll belongs to: '' none, a mark of ours, or 'other'
    $w = Join-Path $GameDir 'dinput8.dll'; if (-not (Test-Path -LiteralPath $w)) { return '' }
    $t = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($w))
    foreach ($m in $Marks) { if ($t.Contains($m)) { return $m } }
    return 'other'
}
function Get-DllState($mod) {
    if ((Get-Item -LiteralPath (Join-Path $GameDir 'rfg.exe')).Length -ne $ExeSize) { return 'rfg.exe is another version' }
    $way = Get-WayState; if ($way -eq 'other') { return 'another mod uses dinput8.dll' }
    $ours = Join-Path $Here ($mod.Id + '\' + $mod.Dll); $there = Join-Path $GameDir $mod.Dll
    if ($mod.Dll -eq 'dinput8.dll') { if ($way -ne 'Dismemberment 0.') { return 'off' } }
    elseif (-not (Test-Path -LiteralPath $there)) { return 'off' }
    if ((Get-FileSha $ours) -eq (Get-FileSha $there)) { return 'on' } else { return 'old' }
}
# a list of the files this setup has put there itself: only those are ever taken away again
function Read-List {
    $r = @{}; $f = Join-Path $BackDir 'files.txt'
    if (Test-Path -LiteralPath $f) { foreach ($l in [IO.File]::ReadAllLines($f)) { $x = $l.Split('|'); if ($x.Count -eq 3) { $r[$x[1]] = @{ Mod = $x[0]; Sha = $x[2] } } } }
    return $r
}
function Write-List($r) {
    $f = Join-Path $BackDir 'files.txt'
    if ($r.Count -eq 0) { if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force }; return }
    [void](New-Item -ItemType Directory -Force -Path $BackDir)
    [IO.File]::WriteAllLines($f, [string[]]@($r.Keys | Sort-Object | ForEach-Object { $r[$_].Mod + '|' + $_ + '|' + $r[$_].Sha }))
}
function Add-Settings([string]$from, [string]$to) {      # keeps an existing settings file and adds only what it lacks, section by section
    if (-not (Test-Path -LiteralPath $to)) { Copy-Item -LiteralPath $from -Destination $to; return }
    $lines = New-Object Collections.Generic.List[string]; foreach ($l in [IO.File]::ReadAllLines($to)) { $lines.Add($l) }
    $sec = ''; $note = @(); $changed = $false
    foreach ($l in [IO.File]::ReadAllLines($from)) {
        if ($l -match '^\s*\[(.+)\]') { $sec = $Matches[1]; $note = @(); continue }
        if ($l.StartsWith(';')) { $note += $l; continue }
        if ($l -notmatch '^(\w+)=') { $note = @(); continue }
        $key = $Matches[1]; $start = -1; $end = $lines.Count; $have = $false
        for ($i = 0; $i -lt $lines.Count; $i++) {
            if ($lines[$i] -match '^\s*\[(.+)\]') { if ($start -ge 0) { $end = $i; break }; if ($Matches[1] -eq $sec) { $start = $i } }
            elseif ($start -ge 0 -and $lines[$i] -match ('^\s*' + $key + '\s*=')) { $have = $true }
        }
        if (-not $have) {
            if ($start -lt 0) { $lines.Add(''); $lines.Add("[$sec]"); $end = $lines.Count }
            while ($end -gt 0 -and $lines[$end - 1].Trim() -eq '') { $end-- }
            foreach ($x in @($note) + $l) { $lines.Insert($end, $x); $end++ }
            $changed = $true
        }
        $note = @()
    }
    if ($changed) { [IO.File]::WriteAllLines($to, [string[]]$lines.ToArray()) }
}
function Install-Dll($mod) {
    $src = Join-Path $Here $mod.Id; $list = Read-List
    foreach ($f in Get-ChildItem -LiteralPath $src -Recurse -File) {
        $rel = $f.FullName.Substring($src.Length + 1).Replace('/', '\'); $to = Join-Path $GameDir $rel
        if ($rel -eq 'dinput8.dll') { continue }                                         # Set-Way does that one
        if ($rel -like '*.ini') { Add-Settings $f.FullName $to; continue }
        $sha = Get-FileSha $f.FullName
        if (Test-Path -LiteralPath $to) {
            $was = Get-FileSha $to; if ($was -eq $sha) { continue }
            # a sound of your own under the same name stays; the mod's own files are brought up to date
            if (-not ($rel -like '*.dll' -or $rel -like 'blood\*' -or ($list.ContainsKey($rel) -and $list[$rel].Sha -eq $was))) { continue }
        }
        [void](New-Item -ItemType Directory -Force -Path (Split-Path -Parent $to))
        Copy-Item -LiteralPath $f.FullName -Destination $to -Force
        if ((Get-FileSha $to) -ne $sha) { throw "$rel could not be copied." }
        $list[$rel] = @{ Mod = $mod.Id; Sha = $sha }
        Write-List $list
    }
}
function Remove-Dll($mod) {
    $list = Read-List
    if ($mod.Dll -ne 'dinput8.dll') { $p = Join-Path $GameDir $mod.Dll; if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force }; [void]$list.Remove($mod.Dll) }
    foreach ($rel in @($list.Keys)) {
        if ($list[$rel].Mod -ne $mod.Id) { continue }
        $p = Join-Path $GameDir $rel
        if ((Test-Path -LiteralPath $p) -and (Get-FileSha $p) -eq $list[$rel].Sha) {
            Remove-Item -LiteralPath $p -Force
            $d = Split-Path -Parent $p
            if ($d -ne $GameDir -and @(Get-ChildItem -LiteralPath $d -Force).Count -eq 0) { Remove-Item -LiteralPath $d -Force }
        }
        [void]$list.Remove($rel)
    }
    # the mod's own pictures may also have come from an earlier installer
    if ($mod.Id -eq 'dismemberment') {
        $d = Join-Path $GameDir 'blood'
        foreach ($f in Get-ChildItem -LiteralPath (Join-Path $Here 'dismemberment\blood') -File) { $p = Join-Path $d $f.Name; if ((Test-Path -LiteralPath $p) -and (Get-FileSha $p) -eq (Get-FileSha $f.FullName)) { Remove-Item -LiteralPath $p -Force } }
        if ((Test-Path -LiteralPath $d) -and @(Get-ChildItem -LiteralPath $d -Force).Count -eq 0) { Remove-Item -LiteralPath $d -Force }
    }
    Write-List $list
}
function Set-Way([string[]]$on) {        # the one dinput8.dll that loads whatever is installed
    $w = Join-Path $GameDir 'dinput8.dll'; $state = Get-WayState
    if ($state -eq 'other') { return }
    foreach ($id in $WayOrder) {
        if ($on -notcontains $id) { continue }
        $m = $Mods | Where-Object { $_.Id -eq $id }; $from = Join-Path $Here ($id + '\' + $m.Dll)
        if ($state -eq '' -or (Get-FileSha $from) -ne (Get-FileSha $w)) { Copy-Item -LiteralPath $from -Destination $w -Force; if ((Get-FileSha $from) -ne (Get-FileSha $w)) { throw 'dinput8.dll could not be copied.' } }
        return
    }
    if ($state -ne '') { Remove-Item -LiteralPath $w -Force }
}

# ---- state of everything ----
function Update-States {
    foreach ($m in $Mods) {
        try { $s = if ($m.Kind -eq 'data') { Get-DataState $m } else { Get-DllState $m } } catch { $s = $_.Exception.Message }
        $m.State = $s; $m.Blocked = ('on', 'off', 'old') -notcontains $s
    }
}
function Invoke-Changes {                # makes the game match the marks
    $script:Ran = $false
    Clear-Host
    Write-Host ''
    Write-Host '  Working...' -ForegroundColor White
    Write-Host ''
    if (Is-Running) { Write-Host '  The game is running. Close it first, then try again. Nothing was changed.' -ForegroundColor Yellow; return }
    $script:Ran = $true
    $bad = 0; $did = 0
    foreach ($m in $Mods) {
        if ($m.Blocked) { if ($m.Marked) { Write-Host "  NOT DONE   $($m.Name): $($m.State)" -ForegroundColor Yellow; $bad++ }; continue }
        $word = ''
        try {
            if ($m.Marked) {
                $word = if ($m.State -eq 'off') { 'INSTALLED ' } elseif ($m.State -eq 'old') { 'UPDATED   ' } else { '' }
                if ($m.Kind -eq 'data') { if ($m.State -ne 'on') { Set-Data $m $true } } else { Install-Dll $m }
            } elseif ($m.State -ne 'off') {
                $word = 'REMOVED   '
                if ($m.Kind -eq 'data') { Set-Data $m $false } else { Remove-Dll $m }
            }
            if ($word) { $did++; Write-Host "  $word " -NoNewline -ForegroundColor DarkGreen; Write-Host $m.Name }
        } catch {
            $bad++; Write-Host "  NOT DONE   $($m.Name): $($_.Exception.Message)" -ForegroundColor Red
        }
    }
    try {
        # by what is really there now, so that a mod that failed to go in or out is still loaded or left out correctly
        $on = @(foreach ($m in $Mods) { if ($m.Kind -eq 'dll') { if ($m.Dll -eq 'dinput8.dll') { if ($m.Marked -or ($m.Blocked -and (Get-WayState) -eq 'Dismemberment 0.')) { $m.Id } } elseif (Test-Path -LiteralPath (Join-Path $GameDir $m.Dll)) { $m.Id } } })
        if ((Get-Item -LiteralPath (Join-Path $GameDir 'rfg.exe')).Length -eq $ExeSize) { Set-Way $on }
        if ((Test-Path -LiteralPath $BackDir) -and @(Get-ChildItem -LiteralPath $BackDir -Force).Count -eq 0) { Remove-Item -LiteralPath $BackDir -Force }
    } catch { $bad++; Write-Host "  NOT DONE   dinput8.dll: $($_.Exception.Message)" -ForegroundColor Red }
    if ($did -eq 0 -and $bad -eq 0) { Write-Host '  Nothing to change: the game already matches your choice.' }
    Write-Host ''
    if ($bad) { Write-Host '  Some mods could not be changed. The reasons are above; the others are fine.' -ForegroundColor Yellow }
    else { Write-Host '  Done. Start the game normally.' -ForegroundColor Green }
}

# ---- the menu ----
function Write-Line([object[]]$parts) {   # text, color, text, color ...; fills the rest of the line so nothing old stays on it
    $room = [Math]::Max(20, [Console]::WindowWidth - 1); $used = 0
    for ($i = 0; $i -lt $parts.Count; $i += 2) {
        $t = [string]$parts[$i]; if ($t.Length -gt $room - $used) { $t = $t.Substring(0, $room - $used) }
        Write-Host $t -NoNewline -ForegroundColor $parts[$i + 1]; $used += $t.Length
    }
    Write-Host (' ' * ($room - $used))
}
function Show-Menu([int]$at) {
    $tall = [Console]::WindowHeight -ge ($Mods.Count + $Actions.Count + 12)
    if ($tall) { [Console]::SetCursorPosition(0, 0) } else { Clear-Host }
    if ($tall) { Write-Line @('', 'Gray') }
    Write-Line @('  RED FACTION GUERRILLA RE-MARS-TERED MODS', 'White')
    Write-Line @("  Game: $GameDir", 'DarkGray')
    if ($tall) { Write-Line @('', 'Gray') }
    Write-Line @('  Up/Down: move    Enter: select or deselect    A: all or none    Esc: quit', 'Gray')
    if ($tall) { Write-Line @('', 'Gray') }
    for ($i = 0; $i -lt $Mods.Count; $i++) {
        $m = $Mods[$i]; $sel = $i -eq $at
        $note = ''; $nc = 'DarkGray'
        if ($m.Blocked) { $note = 'not possible: ' + $m.State; $nc = 'DarkYellow' }
        elseif ($m.Marked) { if ($m.State -eq 'on') { $note = 'installed' } elseif ($m.State -eq 'old') { $note = 'will be updated'; $nc = 'Cyan' } else { $note = 'will be installed'; $nc = 'Cyan' } }
        elseif ($m.State -ne 'off') { $note = 'will be removed'; $nc = 'Yellow' }
        $star = if ($m.Marked) { '*' } else { ' ' }
        $tc = if ($sel) { 'White' } elseif ($m.Blocked) { 'DarkGray' } else { 'Gray' }
        $arrow = if ($sel) { '  > ' } else { '    ' }
        Write-Line @($arrow, 'White', '[', $tc, $star, 'DarkGreen', '] ', $tc, $m.Name.PadRight(38), $tc, $note, $nc)
    }
    if ($tall) { Write-Line @('', 'Gray') }
    for ($i = 0; $i -lt $Actions.Count; $i++) {
        $sel = ($i + $Mods.Count) -eq $at
        $arrow = if ($sel) { '  > ' } else { '    ' }; $tc = if ($sel) { 'White' } else { 'Gray' }
        Write-Line @($arrow, 'White', $Actions[$i].Name, $tc)
    }
    if ($tall) { Write-Line @('', 'Gray') }
    $info = @(if ($at -lt $Mods.Count) { $Mods[$at].Info } else { $Actions[$at - $Mods.Count].Info })
    for ($i = 0; $i -lt 2; $i++) { $t = if ($i -lt $info.Count) { $info[$i] } else { '' }; Write-Line @("  $t", 'DarkCyan') }
}
$Actions = @(
    @{ Id = 'go'; Name = 'Install the selected mods'; Info = @('Installs everything marked [*] and removes installed mods that are not marked.', 'Your settings files are kept.') },
    @{ Id = 'none'; Name = 'Remove all mods'; Info = @('Puts the game back as it was. Do this before playing online.', 'Your settings files stay, for the next time.') },
    @{ Id = 'quit'; Name = 'Quit'; Info = @('Closes this window without changing anything.') }
)
function Wait-Key { Write-Host ''; Write-Host '  Press a key to go back to the list.' -ForegroundColor Gray; [void][Console]::ReadKey($true) }

function Start-Menu {
    Update-States
    foreach ($m in $Mods) { $m.Marked = -not $m.Blocked -and $m.State -ne 'off' }        # starts with what is installed now
    $at = 0; $count = $Mods.Count + $Actions.Count
    Clear-Host
    while ($true) {
        Show-Menu $at
        $k = [Console]::ReadKey($true).Key
        if ($k -eq 'UpArrow') { $at = ($at + $count - 1) % $count }
        elseif ($k -eq 'DownArrow') { $at = ($at + 1) % $count }
        elseif ($k -eq 'Home') { $at = 0 }
        elseif ($k -eq 'End') { $at = $count - 1 }
        elseif ($k -eq 'Escape') { return }
        elseif ($k -eq 'A') {
            $free = @($Mods | Where-Object { -not $_.Blocked }); $all = @($free | Where-Object { -not $_.Marked }).Count -eq 0
            foreach ($m in $free) { $m.Marked = -not $all }
        }
        elseif ($k -eq 'Enter' -or $k -eq 'Spacebar') {
            if ($at -lt $Mods.Count) { if (-not $Mods[$at].Blocked) { $Mods[$at].Marked = -not $Mods[$at].Marked }; continue }
            $a = $Actions[$at - $Mods.Count].Id
            if ($k -ne 'Enter') { continue }
            if ($a -eq 'quit') { return }
            if ($a -eq 'none') { foreach ($m in $Mods) { $m.Marked = $false } }
            Invoke-Changes; Wait-Key
            if ($script:Ran) { Update-States }                                          # otherwise the selection stays as it was
            if ($script:Ran) { foreach ($m in $Mods) { $m.Marked = -not $m.Blocked -and $m.State -ne 'off' } }
            Clear-Host
        }
    }
}

# ---- start ----
$code = 0
try {
    $Mods = @($Mods | Where-Object { Test-Path -LiteralPath (Join-Path $Here $(if ($_.Kind -eq 'data') { $_.Data } else { $_.Id + '\' + $_.Dll })) })      # a mod whose files were left out is not offered
    if ($Mods.Count -eq 0) { throw 'The files of the mods are missing. Unpack the whole folder first.' }
    $GameDir = Find-Game; if (-not $GameDir) { $GameDir = Ask-Game }
    if ($GameDir) {
        $BackDir = Join-Path $GameDir 'mod_backup'
        try { $t = Join-Path $GameDir 'mod_setup_test.tmp'; [IO.File]::WriteAllText($t, 'x'); [IO.File]::Delete($t) } catch { throw 'Windows does not let this setup write to the game folder. Right-click SETUP.bat and choose "Run as administrator".' }
        try { [Console]::Title = 'Red Faction Guerrilla mods'; [Console]::CursorVisible = $false } catch { }
        Start-Menu
        Clear-Host
    }
} catch {
    $code = 1
    Write-Host ''
    Write-Host "  STOPPED: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host ''
    Write-Host '  Press Enter to close.'
    [void](Read-Host)
} finally { try { [Console]::CursorVisible = $true } catch { } }
exit $code

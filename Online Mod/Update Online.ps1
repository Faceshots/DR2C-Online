param([Parameter(Mandatory)][string]$Url,[Parameter(Mandatory)][ValidatePattern('^[0-9a-f]{64}$')][string]$Sha256,
      [string]$Version='',[int]$WaitPid=0,[switch]$NoRestart)
# Started by the title screen's UPDATE button (dr_online.dll). Waits for the game to close, downloads the
# release's Online-Mod.zip, checks its SHA-256 (GitHub's digest), installs the new Online Mod files over
# this folder (keeping settings, profiles and caches), reruns setup, and starts the game again.
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath($PSScriptRoot)
$log=Join-Path $root 'update.log'
function Say($text){Add-Content -LiteralPath $log -Value ("{0:u} {1}" -f (Get-Date),$text)}
$allowed=@('Cloud Profile.ps1','Content Catalog.ps1','Feature Settings.ps1','Installed Online.ps1','LICENSE-DR2C-Online.md','LICENSE-Death-Road-Together.md','Launch Online Vanilla.cmd','Launch Online.ps1','Play Online Prototype.cmd','Remove Online.cmd','Setup Online.cmd','Setup Online.ps1','Sync Online.ps1','Update Online.ps1','config/access.example.ini','overlay-manifest.json','overlay/dr_online.dll','overlay/online-probe.exe','overlay/online.df','overlay/party.df','overlay/r5-bridge.dll','overlay/script-edits.json','overlay/steam-entry.exe','overlay/stock-runtime.json','overlay/vanilla-files.json','tests/smoke.df','tests/title.df')
function Assert-Idle {
    $base=(Split-Path -Parent $root).TrimEnd('\')+'\'
    foreach($p in Get-Process -Name prog,drtc-game -ErrorAction SilentlyContinue){
        if(!$p.Path -or $p.Path.StartsWith($base,[StringComparison]::OrdinalIgnoreCase)){throw 'Close the game before updating.'}
    }
}
function Test-Archive([string]$file){
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive=[IO.Compression.ZipFile]::OpenRead($file)
    try{
        $seen=@{};$size=0
        foreach($e in $archive.Entries){
            $key=$e.FullName
            if(!$key.StartsWith('Online Mod/',[StringComparison]::Ordinal) -or $key.Substring(11) -cnotin $allowed -or
               $seen.ContainsKey($key) -or ($e.ExternalAttributes -band 0xf0000000) -eq 0xa0000000 -or
               $e.Length -lt 1 -or $e.Length -gt 32MB){throw 'Unexpected update entry.'}
            $seen[$key]=$true;$size+=$e.Length
        }
        if($seen.Count -ne $allowed.Count -or $size -gt 64MB){throw 'Invalid update contents.'}
    }finally{$archive.Dispose()}
}
function Install-Checked([string]$new,[scriptblock]$setup){
    $handle=[IO.File]::Open((Join-Path $root 'cache.lock'),'OpenOrCreate','ReadWrite','None')
    try{
        Assert-Idle
        $pending=Join-Path $root 'update.pending'
        if(Test-Path -LiteralPath $pending){throw 'Recover the previous update first.'}
        $id=[guid]::NewGuid().ToString('N')
        $backup=Join-Path $root ('rollback-'+$id)
        [void][IO.Directory]::CreateDirectory($backup)
        foreach($key in $allowed){
            $dest=Join-Path $root $key
            foreach($node in @($dest,(Split-Path -Parent $dest))){
                if((Test-Path -LiteralPath $node) -and ((Get-Item -Force -LiteralPath $node).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Update target link refused.'}
            }
            if([IO.File]::Exists($dest)){
                if((Get-Item -LiteralPath $dest).IsReadOnly){throw 'Read-only update target.'}
                $copy=Join-Path $backup $key
                [void][IO.Directory]::CreateDirectory((Split-Path -Parent $copy))
                [IO.File]::Copy($dest,$copy)
            }
        }
        $done=@()
        [IO.File]::WriteAllText($pending,$id)
        try{
            foreach($key in $allowed){
                $dest=Join-Path $root $key
                [void][IO.Directory]::CreateDirectory((Split-Path -Parent $dest))
                $temp=$dest+'.'+$id
                [IO.File]::Copy((Join-Path $new $key),$temp)
                if([IO.File]::Exists($dest)){[IO.File]::Replace($temp,$dest,[System.Management.Automation.Language.NullString]::Value)}
                else{[IO.File]::Move($temp,$dest)}
                $done+=$key
            }
            & $setup $handle
            [IO.File]::Delete($pending)
        }catch{
            $failure=$_
            foreach($key in $done){
                $dest=Join-Path $root $key
                $copy=Join-Path $backup $key
                if([IO.File]::Exists($copy)){[IO.File]::Copy($copy,$dest,$true)}
                else{[IO.File]::Delete($dest)}
            }
            if($done.Count -eq $allowed.Count){& $setup $handle}
            [IO.File]::Delete($pending)
            throw $failure
        }
    }finally{$handle.Dispose()}
}
try{
    if($Version -cnotmatch '\Av?[0-9]{1,7}\.[0-9]{1,7}\.[0-9]{1,7}\z' -or
       $Url -cne "https://github.com/SicksSens3/death-road-together/releases/download/$Version/Online-Mod.zip" -or
       $Sha256 -cnotmatch '\A[0-9a-f]{64}\z'){throw 'Unexpected update source.'}
    Say "update to $Version"
    if($WaitPid){
        $p=Get-Process -Id $WaitPid -ErrorAction SilentlyContinue
        if($p -and -not $p.WaitForExit(600000)){throw 'The game did not close within 10 minutes.'}
    }
    # also wait for any other game process of this install
    $deadline=(Get-Date).AddMinutes(2)
    while((Get-Process -Name prog,drtc-game -ErrorAction SilentlyContinue | Where-Object {$_.Path -and $_.Path.StartsWith((Split-Path -Parent $root),[StringComparison]::OrdinalIgnoreCase)}) -and (Get-Date) -lt $deadline){Start-Sleep -Milliseconds 500}
    Assert-Idle
    $work=Join-Path ([IO.Path]::GetTempPath()) ('drtc-online-update-'+[guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory($work)
    $zip=Join-Path $work 'Online-Mod.zip'
    [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $zip -Headers @{'User-Agent'='DeathRoadOnline-Updater'}
    if((Get-Item -LiteralPath $zip).Length -gt 64MB){throw 'Download too large.'}
    $got=(Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
    if($got -ne $Sha256){throw "Download check failed (SHA-256 $got, expected $Sha256)."}
    Say 'download verified'
    $unpacked=Join-Path $work 'unpacked'
    Test-Archive $zip
    Expand-Archive -LiteralPath $zip -DestinationPath $unpacked
    $new=Join-Path $unpacked 'Online Mod'
    $manifest=Get-Content -LiteralPath (Join-Path $new 'overlay-manifest.json') -Raw | ConvertFrom-Json
    if($manifest.version -cne $Version.TrimStart('v')){throw 'Version mismatch.'}
    foreach($path in $allowed){
        if($path.StartsWith('overlay/')){$hash=$manifest.files.($path.Substring(8))}
        elseif($path.EndsWith('.ps1') -and $path -notin @('Update Online.ps1','Setup Online.ps1')){$hash=$manifest.startup_helpers.$path}
        else{continue}
        if(!$hash -or (Get-FileHash -LiteralPath (Join-Path $new $path) -Algorithm SHA256).Hash -ne $hash){throw 'Manifest validation failed.'}
    }
    Install-Checked $new {
        param($handle)
        & (Join-Path $root 'Setup Online.ps1') -UpdateLock $handle | Out-Null
    }
    Say 'setup done'
    if(-not $NoRestart){Start-Process 'steam://rungameid/252610';Say 'restarted through Steam'}
}catch{
    Say 'Update failed. Verify the previous installation and recovery marker.'
    Add-Type -AssemblyName PresentationFramework -ErrorAction SilentlyContinue
    [void][Windows.MessageBox]::Show("Death Road Online could not update: $($_.Exception.Message)`n`nDetails: $log",'Death Road Online')
    exit 1
}

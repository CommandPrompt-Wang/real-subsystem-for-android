# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

<#
.SYNOPSIS
Verifies encrypted SMB file operations on Android.

.DESCRIPTION
Builds the Android probe and the Windows TCP proxy from the adjacent source.
Requires Go, ADB, and a Windows SMB client with New-SmbMapping -TcpPort.
Creates and verifies synthetic fixtures over Windows SMB and ADB.
By default, fixtures live under /data/local/tmp and include permission and sharing checks.
With -SharedStorage, the fixture lives in a temporary Download directory and exercises
timestamp updates, renaming without replacement, and deletion.
Use -ReadOnly to verify browsing and reject changes to synthetic fixtures.
Use -DownloadExport with -DefaultWrite or -ReadOnly to export Download itself and use only a new synthetic subdirectory.
Use -DefaultWrite to verify default write access, encryption, and blocked namespace changes.
Use -DriveSwitch to reuse one Windows drive letter across two isolated SMB instances.
With -DriveSwitch -DisconnectWireless, disconnect the selected wireless ADB transport
and reconnect it, or switch to -UsbSerial on the same device. This interrupts other
sessions on that wireless transport. The original connection is restored on exit.
Use -Recovery to interrupt the test SMB proxy with an open write handle and exercise reconnect.
Timings start immediately before the reader is disposed. The default writer-open limit is 2000 ms.

.EXAMPLE
.\rs4a-share-e2e.ps1

.EXAMPLE
.\rs4a-share-e2e.ps1 -Serial 192.0.2.10:43285 -SharedStorage
#>
[CmdletBinding()]
param(
    [string]$Serial,
    [switch]$SharedStorage,
    [switch]$DownloadExport,
    [switch]$ReadOnly,
    [switch]$DefaultWrite,
    [switch]$Recovery,
    [switch]$DriveSwitch,
    [switch]$DisconnectWireless,
    [string]$UsbSerial,
    [ValidateRange(1024, 65535)][int]$DevicePort = 4452,
    [ValidateRange(1024, 65535)][int]$ProxyPort = 14647,
    [ValidateRange(100, 60000)][int]$MaxOpenMilliseconds = 2000
)

$ErrorActionPreference = 'Stop'
if ($DisconnectWireless -and (-not $DriveSwitch -or $Serial -notmatch '^[^: ]+:\d+$')) {
    throw '-DisconnectWireless requires -DriveSwitch and an explicit wireless -Serial host:port'
}
if ($UsbSerial -and (-not $DisconnectWireless -or $UsbSerial -match ':|_adb-tls-connect')) {
    throw '-UsbSerial requires -DisconnectWireless and a USB serial'
}
$restoreWireless = $null
$restoreFailed = $false
if (@($ReadOnly, $DefaultWrite, $Recovery, $DriveSwitch | Where-Object { $_ }).Count -gt 1) {
    throw 'Select at most one of -ReadOnly, -DefaultWrite, -Recovery, and -DriveSwitch'
}
if ($DownloadExport) {
    if (-not ($DefaultWrite -or $ReadOnly)) { throw '-DownloadExport requires -DefaultWrite or -ReadOnly' }
    $SharedStorage = $true
}
$base = $PSScriptRoot
if (-not $Serial) {
    $devices = @(adb devices | Select-String '^(\S+)\s+device$')
    if ($LASTEXITCODE -ne 0 -or $devices.Count -ne 1) {
        throw 'Connect one ADB device or select it with -Serial.'
    }
    $Serial = $devices[0].Matches[0].Groups[1].Value
}
$testName = 'rs4a-e2e-' + [guid]::NewGuid().ToString('N')
$remote = "/data/local/tmp/$testName"
$shareRoot = if ($SharedStorage) { "/storage/emulated/0/Download/$testName" } else { "$remote/share" }
$exportRoot = if ($DownloadExport) { '/storage/emulated/0/Download' } else { $shareRoot }
$password = [guid]::NewGuid().ToString('N') + [guid]::NewGuid().ToString('N')
$share = '\\localhost.\probe'
$fixtureShare = if ($DownloadExport) { "$share\$testName" } else { $share }
$forwardPort = $null
$buildDir = $null
$createdDir = $false
$createdShare = $false
$secondRoot = "$remote/second"
$createdSecondShare = $false
$driveLetter = $null
$createdForward = $false
$createdMapping = $false
$serverPid = $null
$proxy = $null
$reader = $null
$cleanupFailed = $false

function Invoke-Adb {
    param([string[]]$Arguments)
    $result = & adb -s $Serial @Arguments
    if ($LASTEXITCODE -ne 0) { throw "ADB operation failed: $($Arguments[0])" }
    return $result
}

function New-TestForward {
    $allocatedPort = (Invoke-Adb @('forward', 'tcp:0', "tcp:$DevicePort")).Trim()
    if ($allocatedPort -notmatch '^\d+$') { throw 'ADB did not return a forwarded port' }
    return [int]$allocatedPort
}

function Connect-Wireless([string]$endpoint) {
    adb connect $endpoint | Out-Null
    if ($LASTEXITCODE -ne 0 -or (adb -s $endpoint get-state) -ne 'device') {
        throw "Could not restore $endpoint"
    }
}

function Assert-AccessDenied {
    param([string]$Path, [System.IO.FileAccess]$Access)

    try {
        $handle = [System.IO.File]::Open($Path, [System.IO.FileMode]::Open, $Access, [System.IO.FileShare]::ReadWrite)
        $handle.Dispose()
    } catch {
        if ($_.Exception.GetBaseException() -is [UnauthorizedAccessException]) { return }
        throw
    }
    throw "Unexpectedly opened $Path with $Access access"
}

function Assert-ModificationRejected {
    param([string]$Name, [scriptblock]$Operation)
    try {
        & $Operation | Out-Null
    } catch {
        $code = $_.Exception.GetBaseException().HResult -band 0xffff
        if ($code -in 5, 19, 50) { return }
        throw
    }
    throw "SMB unexpectedly accepted $Name"
}

function Start-TestProxy {
    $process = Start-Process -FilePath "$buildDir/proxy.exe" -ArgumentList "-listen 127.0.0.1:$ProxyPort -upstream 127.0.0.1:$forwardPort -quiet" -PassThru -WindowStyle Hidden
    try {
        for ($i = 0; $i -lt 30; $i++) {
            Start-Sleep -Milliseconds 200
            if ($process.HasExited) { throw 'Proxy exited before becoming ready' }
            $bound = Get-NetTCPConnection -LocalPort $ProxyPort -State Listen -ErrorAction SilentlyContinue |
                Where-Object { $_.OwningProcess -eq $process.Id }
            if ($bound) { return $process }
        }
        throw 'Proxy did not become ready'
    } catch {
        if (-not $process.HasExited) { Stop-Process -Id $process.Id -ErrorAction SilentlyContinue }
        throw
    }
}

function Build-Probe {
    $previousEnv = @{ GOOS = $env:GOOS; GOARCH = $env:GOARCH; CGO_ENABLED = $env:CGO_ENABLED; GOARM = $env:GOARM; GOAMD64 = $env:GOAMD64; GOARM64 = $env:GOARM64 }
    Push-Location -LiteralPath $base
    try {
        $env:GOOS = 'linux'
        $env:GOARCH = $deviceGoArch
        $env:GOARM = '7'
        $env:GOAMD64 = 'v1'
        $env:GOARM64 = 'v8.0'
        $env:CGO_ENABLED = '0'
        go build -trimpath -o "$buildDir/server" .
        if ($LASTEXITCODE -ne 0) { throw 'Android SMB probe build failed' }

        $env:GOOS = 'windows'
        $env:GOARCH = 'amd64'
        go build -trimpath -o "$buildDir/proxy.exe" ./proxy
        if ($LASTEXITCODE -ne 0) { throw 'Windows SMB proxy build failed' }
    } finally {
        foreach ($name in $previousEnv.Keys) {
            [Environment]::SetEnvironmentVariable($name, $previousEnv[$name], 'Process')
        }
        Pop-Location
    }
}

try {
    if ($remote -notmatch '^/data/local/tmp/rs4a-e2e-[0-9a-f]{32}$') { throw 'Invalid temporary directory' }
    if (@(Get-SmbMapping | Where-Object { $_.RemotePath -ieq $share }).Count) { throw 'Test share already mapped' }
    if (Get-NetTCPConnection -LocalPort $ProxyPort -State Listen -ErrorAction SilentlyContinue) { throw 'Test proxy port already in use' }
    $deviceAbi = ((Invoke-Adb @('shell', 'getprop ro.product.cpu.abi')) -join '').Trim()
    $deviceGoArch = switch ($deviceAbi) {
        'arm64-v8a' { 'arm64' }
        'armeabi-v7a' { 'arm' }
        'x86' { '386' }
        'x86_64' { 'amd64' }
        default { throw "Unsupported Android ABI: $deviceAbi" }
    }
    $buildDir = (New-Item -Path (Join-Path ([IO.Path]::GetTempPath()) "rs4a-smb-e2e-$([guid]::NewGuid().ToString('N'))") -ItemType Directory).FullName
    Build-Probe

    Invoke-Adb @('shell', "mkdir -m 700 '$remote'") | Out-Null
    $createdDir = $true
    Invoke-Adb @('shell', "mkdir -m 700 '$shareRoot'") | Out-Null
    $createdShare = $true
    Invoke-Adb @('shell', "printf rs4a-original > '$shareRoot/fixture.bin'") | Out-Null
    if (-not $SharedStorage) {
        Invoke-Adb @('shell', "ln -s fixture.bin '$shareRoot/alias.bin'") | Out-Null
    }
    Invoke-Adb @('push', "$buildDir/server", "$remote/server") | Out-Null
    Invoke-Adb @('shell', "chmod 700 '$remote/server'") | Out-Null
    $serverMode = if ($ReadOnly) { '-read-only' } elseif ($DefaultWrite -or $DriveSwitch) { '' } else { '-confined-write -namespace-write' }
    $start = "RS4A_PROBE_PASSWORD='$password' '$remote/server' -addr 127.0.0.1:$DevicePort -root '$exportRoot' $serverMode -debug > '$remote/server.log' 2>&1 & echo " + '$!'
    $pidText = @(Invoke-Adb @('shell', $start))[-1].Trim()
    if ($pidText -notmatch '^\d+$') { throw 'Unable to identify Android server process' }
    $serverPid = [int]$pidText
    $ready = $false
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Milliseconds 200
        $logs = @(Invoke-Adb @('shell', "cat '$remote/server.log'")) -join "`n"
        if ($logs -match 'smb server listening') { $ready = $true; break }
    }
    if (-not $ready) { throw 'Android server did not become ready' }

    $forwardPort = New-TestForward
    $createdForward = $true
    $proxy = Start-TestProxy

    $mapping = @{
        RemotePath = $share; UserName = 'WORKGROUP\rs4aprobe'; Password = $password
        TcpPort = $ProxyPort; RequirePrivacy = $true; Persistent = $false
    }
    if ($DriveSwitch) {
        $used = @([IO.DriveInfo]::GetDrives() | ForEach-Object { $_.Name.Substring(0, 2) })
        $used += @(Get-SmbMapping | ForEach-Object LocalPath)
        $driveLetter = 90..68 | ForEach-Object { "$([char]$_):" } |
            Where-Object { $_ -notin $used } | Select-Object -First 1
        if (-not $driveLetter) { throw 'No unused Windows drive letter is available' }
        $mapping.LocalPath = $driveLetter
    }
    New-SmbMapping @mapping -ErrorAction Stop | Out-Null
    $createdMapping = $true
    $fixturePath = "$fixtureShare\fixture.bin"
    $expectedContent = 'rs4a-original'
    if ($DriveSwitch) {
        $driveFixture = "$driveLetter\fixture.bin"
        if ([IO.File]::ReadAllText($driveFixture) -cne $expectedContent) { throw 'First mapping did not reach instance A' }
        $reader = [IO.File]::Open($driveFixture, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite, [IO.FileShare]::ReadWrite)

        if ($DisconnectWireless) {
            if ($UsbSerial -and (adb -s $UsbSerial shell "cat '$shareRoot/fixture.bin'") -cne $expectedContent) {
                throw 'The USB transport does not see this test directory'
            }
            $restoreWireless = $Serial
            adb disconnect $Serial | Out-Null
            if ($LASTEXITCODE -ne 0) { throw 'Wireless disconnect failed' }
            $forwards = @(adb forward --list)
            if ($LASTEXITCODE -ne 0 -or $forwards -match "\s+tcp:$forwardPort\s+") {
                throw 'Could not verify removal of the old ADB forward'
            }
            $createdForward = $false
            Stop-Process -Id $proxy.Id
            if (-not $proxy.WaitForExit(5000)) { throw 'Test proxy did not exit' }
            if ($UsbSerial) {
                $Serial = $UsbSerial
            } else {
                Connect-Wireless $Serial
                $restoreWireless = $null
            }
            if ((Invoke-Adb @('shell', "readlink /proc/$serverPid/exe")) -cne "$remote/server") {
                throw 'Android server identity changed after transport switch'
            }
            $forwardPort = New-TestForward
            $createdForward = $true
            $proxy = Start-TestProxy
            Write-Output "PASS: old forward removed, fresh tunnel via $Serial"
        }
        Invoke-Adb @('shell', "kill -TERM $serverPid") | Out-Null
        for ($i = 0; $i -lt 30; $i++) {
            $alive = Invoke-Adb @('shell', "if [ -d /proc/$serverPid ]; then echo alive; else echo gone; fi")
            if ($alive -eq 'gone') { break }
            Start-Sleep -Milliseconds 100
        }
        if ($alive -ne 'gone') { throw 'First Android SMB instance did not exit' }
        $serverPid = $null
        Remove-SmbMapping -LocalPath $driveLetter -Force -UpdateProfile:$false
        $createdMapping = $false

        Invoke-Adb @('shell', "mkdir -m 700 '$secondRoot'") | Out-Null
        $createdSecondShare = $true
        Invoke-Adb @('shell', "printf rs4a-instance-b > '$secondRoot/fixture.bin'") | Out-Null
        $mapping.RemotePath = '\\127.0.0.1\probe'
        $mapping.Password = [guid]::NewGuid().ToString('N') + [guid]::NewGuid().ToString('N')
        $start = "RS4A_PROBE_PASSWORD='$($mapping.Password)' '$remote/server' -addr 127.0.0.1:$DevicePort -root '$secondRoot' -debug > '$remote/server.log' 2>&1 & echo " + '$!'
        $pidText = @(Invoke-Adb @('shell', $start))[-1].Trim()
        if ($pidText -notmatch '^\d+$') { throw 'Unable to identify second Android SMB instance' }
        $serverPid = [int]$pidText
        $ready = $false
        for ($i = 0; $i -lt 30; $i++) {
            Start-Sleep -Milliseconds 200
            $logs = @(Invoke-Adb @('shell', "cat '$remote/server.log'"))
            if ($logs -match 'smb server listening') { $ready = $true; break }
        }
        if (-not $ready) { throw 'Second Android SMB instance did not become ready' }

        New-SmbMapping @mapping -ErrorAction Stop | Out-Null
        $createdMapping = $true
        if ([IO.File]::ReadAllText($driveFixture) -cne 'rs4a-instance-b') { throw 'Reused drive letter did not reach instance B' }
        $oldHandleRejected = $false
        try {
            $reader.WriteByte(120)
            $reader.Flush($true)
        } catch {
            if ($_.Exception.GetBaseException() -isnot [IO.IOException]) { throw }
            $oldHandleRejected = $true
        }
        if (-not $oldHandleRejected) { throw 'A handle from instance A could write after drive reassignment' }
        try { $reader.Dispose() } catch {
            if ($_.Exception.GetBaseException() -isnot [IO.IOException]) { throw }
        }
        $reader = $null
        $a = @(Invoke-Adb @('shell', "cat '$shareRoot/fixture.bin'")) -join ""
        $b = @(Invoke-Adb @('shell', "cat '$secondRoot/fixture.bin'")) -join ""
        if ($a -cne $expectedContent -or $b -cne 'rs4a-instance-b') { throw 'An old handle changed a fixture' }
        [IO.File]::WriteAllText($driveFixture, 'rs4a-new-drive-write')
        $a = @(Invoke-Adb @('shell', "cat '$shareRoot/fixture.bin'")) -join ""
        $b = @(Invoke-Adb @('shell', "cat '$secondRoot/fixture.bin'")) -join ""
        if ($b -cne 'rs4a-new-drive-write' -or $a -cne $expectedContent) {
            throw 'A new handle did not write only to instance B'
        }
        Write-Output "PASS: $driveLetter remaps from instance A to B; stale handles fail and new writes go only to B"
        return
    }
    if ($ReadOnly) {
        if ([IO.File]::ReadAllText($fixturePath) -cne $expectedContent -or
            -not ([IO.Directory]::GetFiles($fixtureShare) | Where-Object { $_ -like '*\fixture.bin' })) {
            throw 'Read-only SMB could not browse and read the fixture'
        }
        $originalTime = (Invoke-Adb @('shell', "stat -c %Y '$shareRoot/fixture.bin'")).Trim()
        Assert-ModificationRejected 'file creation' {
            $h = [IO.File]::Open("$fixtureShare\renamed.bin", [IO.FileMode]::CreateNew)
            $h.Dispose()
        }
        Assert-ModificationRejected 'truncation' {
            $h = [IO.File]::Open($fixturePath, [IO.FileMode]::Truncate, [IO.FileAccess]::Write)
            $h.Dispose()
        }
        Assert-ModificationRejected 'timestamp update' {
            [IO.File]::SetLastWriteTimeUtc($fixturePath, [DateTimeOffset]::FromUnixTimeSeconds(1714564800).UtcDateTime)
        }
        Assert-ModificationRejected 'rename' { [IO.File]::Move($fixturePath, "$fixtureShare\renamed.bin") }
        Assert-ModificationRejected 'delete' { [IO.File]::Delete($fixturePath) }
        Assert-ModificationRejected 'directory creation' { [IO.Directory]::CreateDirectory("$fixtureShare\destination") }
        $content = @(Invoke-Adb @('shell', "test ! -e '$shareRoot/renamed.bin' && test ! -e '$shareRoot/destination' && cat '$shareRoot/fixture.bin'")) -join ""
        $actualTime = (Invoke-Adb @('shell', "stat -c %Y '$shareRoot/fixture.bin'")).Trim()
        if ($content -cne $expectedContent -or $actualTime -ne $originalTime) {
            throw 'Read-only SMB did not preserve fixture content and timestamp'
        }
        Write-Output 'PASS: read-only SMB permits listing and reading; rejects file creation, truncation, timestamp changes, rename, delete, and directory creation'
        return
    }
    if ($DefaultWrite) {
        $handle = [IO.File]::Open($fixturePath, [IO.FileMode]::Truncate, [IO.FileAccess]::Write, [IO.FileShare]::None)
        try {
            $bytes = [Text.Encoding]::ASCII.GetBytes('rs4a-default-write')
            $handle.Write($bytes, 0, $bytes.Length)
            $handle.Flush($true)
        } finally { $handle.Dispose() }
        $newFile = [IO.File]::Open("$fixtureShare\created.bin", [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        try {
            $bytes = [Text.Encoding]::ASCII.GetBytes('rs4a-created')
            $newFile.Write($bytes, 0, $bytes.Length)
            $newFile.Flush($true)
        } finally { $newFile.Dispose() }
        if ((Invoke-Adb @('shell', "cat '$shareRoot/created.bin'")) -cne 'rs4a-created') {
            throw 'The new file was not created in the exported directory'
        }
        Assert-ModificationRejected 'default-mode rename' { [IO.File]::Move($fixturePath, "$fixtureShare\renamed.bin") }
        Assert-ModificationRejected 'default-mode delete' { [IO.File]::Delete($fixturePath) }
        $content = @(Invoke-Adb @('shell', "test ! -e '$shareRoot/renamed.bin' && cat '$shareRoot/fixture.bin'")) -join ""
        if ($content -cne 'rs4a-default-write') { throw 'Default-mode tests did not preserve the flushed content' }
        Write-Output 'PASS: default SMB allows encrypted data writes; rename and delete require debug opt-in'
        return
    }
    if (-not $SharedStorage) {
        $reader = [System.IO.File]::Open("$share\fixture.bin", [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::Read)
        $caughtConflict = $false
        try {
            $unexpected = [System.IO.File]::Open("$share\alias.bin", [System.IO.FileMode]::Truncate, [System.IO.FileAccess]::Write, [System.IO.FileShare]::ReadWrite)
            $unexpected.Dispose()
        } catch [System.IO.IOException] {
            if (($_.Exception.HResult -band 0xffff) -ne 32) { throw }
            $caughtConflict = $true
        }
        if (-not $caughtConflict) { throw 'Expected sharing violation was not returned' }
        $content = @(Invoke-Adb @('shell', "cat '$shareRoot/fixture.bin'")) -join "`n"
        if ($content -cne 'rs4a-original') { throw 'Conflicting open altered the synthetic file' }
        $logs = @(Invoke-Adb @('shell', "cat '$remote/server.log'")) -join "`n"
        if ($logs -notmatch 'command=5 status=c0000043') { throw 'Windows reported a conflict, but the server did not log an SMB sharing violation' }
        Write-Output 'PASS: encrypted SMB server returned STATUS_SHARING_VIOLATION; fixture unchanged'

        $elapsed = [System.Diagnostics.Stopwatch]::StartNew()
        $reader.Dispose()
        $reader = $null
        $disposeMs = $elapsed.ElapsedMilliseconds
        $writer = $null
        $retries = 0
        do {
            try {
                $writer = [System.IO.File]::Open("$share\alias.bin", [System.IO.FileMode]::Truncate, [System.IO.FileAccess]::Write, [System.IO.FileShare]::ReadWrite)
                break
            } catch [System.IO.IOException] {
                if (($_.Exception.HResult -band 0xffff) -ne 32) { throw }
                $retries++
                if ($elapsed.ElapsedMilliseconds -lt $MaxOpenMilliseconds) {
                    Start-Sleep -Milliseconds 50
                }
            }
        } while ($elapsed.ElapsedMilliseconds -lt $MaxOpenMilliseconds)
        if (-not $writer) {
            $logs = @(Invoke-Adb @('shell', "cat '$remote/server.log'"))
            $logs | Where-Object { $_ -match 'command=(5|6) status=' } | Select-Object -Last 12 | Write-Output
            throw "Sharing violation persisted for $MaxOpenMilliseconds ms after starting reader close"
        }
        try {
            $openMs = $elapsed.ElapsedMilliseconds
            if ($openMs -gt $MaxOpenMilliseconds) {
                throw "Writer opened after $openMs ms (limit $MaxOpenMilliseconds ms)"
            }
            $bytes = [System.Text.Encoding]::ASCII.GetBytes('rs4a-replaced')
            $writer.Write($bytes, 0, $bytes.Length)
            $writer.Flush($true)
            $flushMs = $elapsed.ElapsedMilliseconds
        } finally { $writer.Dispose() }
        $content = @(Invoke-Adb @('shell', "cat '$shareRoot/fixture.bin'")) -join "`n"
        if ($content -cne 'rs4a-replaced') { throw 'Overwrite after close did not persist the expected content' }
        Write-Output "PASS: reader dispose=$disposeMs ms; writer open=$openMs ms; flush=$flushMs ms; retries=$retries"

        Invoke-Adb @('shell', "chmod 400 '$shareRoot/fixture.bin'") | Out-Null
        if ([System.IO.File]::ReadAllText($fixturePath) -cne 'rs4a-replaced') {
            throw 'A 0400 fixture was not readable through SMB'
        }
        Assert-AccessDenied $fixturePath ([System.IO.FileAccess]::Write)

        Invoke-Adb @('shell', "chmod 200 '$shareRoot/fixture.bin'") | Out-Null
        Assert-AccessDenied $fixturePath ([System.IO.FileAccess]::Read)
        $writer = [System.IO.File]::Open($fixturePath, [System.IO.FileMode]::Truncate, [System.IO.FileAccess]::Write, [System.IO.FileShare]::ReadWrite)
        try {
            $bytes = [System.Text.Encoding]::ASCII.GetBytes('rs4a-write-only')
            $writer.Write($bytes, 0, $bytes.Length)
            $writer.Flush($true)
        } finally { $writer.Dispose() }

        Invoke-Adb @('shell', "chmod 600 '$shareRoot/fixture.bin'") | Out-Null
        $content = @(Invoke-Adb @('shell', "cat '$shareRoot/fixture.bin'")) -join ""
        if ($content -cne 'rs4a-write-only') { throw 'Write to the 0200 fixture did not persist' }
        Write-Output 'PASS: 0400 permits read only; 0200 permits write only'
        $expectedContent = 'rs4a-write-only'
    }

    $stamp = [DateTimeOffset]::FromUnixTimeSeconds(1714564800)
    [System.IO.File]::SetLastWriteTimeUtc($fixturePath, $stamp.UtcDateTime)
    $actualStamp = (Invoke-Adb @('shell', "stat -c %Y '$shareRoot/fixture.bin'")).Trim()
    if ($actualStamp -ne [string]$stamp.ToUnixTimeSeconds()) {
        throw "Expected Android modification time $($stamp.ToUnixTimeSeconds()), got $actualStamp"
    }
    Write-Output 'PASS: Windows modification time persisted on Android'

    $renamedPath = "$share\renamed.bin"
    [System.IO.File]::Move($fixturePath, $renamedPath)
    $content = @(Invoke-Adb @('shell', "test ! -e '$shareRoot/fixture.bin' && cat '$shareRoot/renamed.bin'")) -join ""
    if ($content -cne $expectedContent) {
        throw 'The renamed Android file did not retain its expected content'
    }
    Write-Output 'PASS: Windows renamed the synthetic Android file without replacement'

    $destDir = "$share\destination"
    [System.IO.Directory]::CreateDirectory($destDir) | Out-Null
    $movedPath = "$destDir\moved.bin"
    [System.IO.File]::Move($renamedPath, $movedPath)
    $content = @(Invoke-Adb @('shell', "test ! -e '$shareRoot/renamed.bin' && cat '$shareRoot/destination/moved.bin'")) -join ""
    if ($content -cne $expectedContent) { throw 'Cross-directory move lost the synthetic content' }
    Write-Output 'PASS: Windows moved the synthetic file across directories'

    Invoke-Adb @('shell', "printf rs4a-target > '$shareRoot/renamed.bin'") | Out-Null
    $target = [System.IO.File]::Open($renamedPath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read,
        ([System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete))
    try {
        $denied = $false
        try { [System.IO.File]::Move($movedPath, $renamedPath, $true) }
        catch {
            $code = $_.Exception.GetBaseException().HResult -band 0xffff
            if ($code -notin 5, 32) { throw }
            $denied = $true
        }
        if (-not $denied) { throw 'An open destination was replaced' }
        $existing = @(Invoke-Adb @('shell', "cat '$shareRoot/renamed.bin'")) -join ""
        $source = @(Invoke-Adb @('shell', "cat '$shareRoot/destination/moved.bin'")) -join ""
        if ($existing -cne 'rs4a-target' -or $source -cne $expectedContent) {
            throw 'Blocked replacement changed the source or destination'
        }
    } finally { $target.Dispose() }
    [System.IO.File]::Move($movedPath, $renamedPath, $true)
    $content = @(Invoke-Adb @('shell', "test ! -e '$shareRoot/destination/moved.bin' && cat '$shareRoot/renamed.bin'")) -join ""
    if ($content -cne $expectedContent) { throw 'Replacement did not persist the source content' }
    Write-Output 'PASS: open target blocks replacement; closed target can be replaced'

    Invoke-Adb @('shell', "printf rs4a-child > '$shareRoot/destination/moved.bin'") | Out-Null
    $denied = $false
    try { [System.IO.Directory]::Delete($destDir, $false) }
    catch {
        $code = $_.Exception.GetBaseException().HResult -band 0xffff
        if ($code -ne 145) { throw }
        $denied = $true
    }
    if (-not $denied) { throw 'A non-empty directory was deleted' }
    [System.IO.File]::Delete($movedPath)
    [System.IO.Directory]::Delete($destDir, $false)
    [System.IO.File]::Delete($renamedPath)
    Invoke-Adb @('shell', "test ! -e '$shareRoot/fixture.bin' && test ! -e '$shareRoot/renamed.bin' && test ! -e '$shareRoot/destination'") | Out-Null
    Write-Output 'PASS: Windows deleted files and an empty directory; non-empty deletion was rejected'

    if ($Recovery) {
        $path = "$share\recovery.bin"
        $committed = 'rs4a-committed'
        $bytes = [Text.Encoding]::ASCII.GetBytes($committed)
        $reportedFailure = $false
        $writer = [IO.FileStream]::new($path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::Read,
            4096, [IO.FileOptions]::WriteThrough)
        try {
            $writer.Write($bytes, 0, $bytes.Length)
            $writer.Flush($true)
            if ((Invoke-Adb @('shell', "cat '$shareRoot/recovery.bin'")) -cne $committed) {
                throw 'Flushed contents missing before transport interruption'
            }
            Stop-Process -Id $proxy.Id -ErrorAction Stop
            if (-not $proxy.WaitForExit(5000)) { throw 'Could not stop the test proxy' }

            try {
                $writer.WriteByte(120)
                $writer.Flush($true)
            } catch {
                if ($_.Exception.GetBaseException() -isnot [IO.IOException]) { throw }
                $reportedFailure = $true
            }
            if (-not $reportedFailure) { throw 'Write through the disconnected SMB handle incorrectly succeeded' }
        } finally {
            try { $writer.Dispose() } catch {
                if (-not $reportedFailure -or $_.Exception.GetBaseException() -isnot [IO.IOException]) { throw }
            }
        }
        if ((Invoke-Adb @('shell', "cat '$shareRoot/recovery.bin'")) -cne $committed) {
            throw 'Transport interruption changed the flushed data'
        }

        Remove-SmbMapping -RemotePath $share -Force -UpdateProfile:$false
        $createdMapping = $false
        $proxy = Start-TestProxy
        New-SmbMapping -RemotePath $share -UserName 'WORKGROUP\rs4aprobe' -Password $password -TcpPort $ProxyPort -RequirePrivacy $true -Persistent $false | Out-Null
        $createdMapping = $true
        if ([IO.File]::ReadAllText($path) -cne $committed) { throw 'Reopened SMB file lost committed data' }
        $writer = [IO.File]::Open($path, [IO.FileMode]::Truncate, [IO.FileAccess]::Write, [IO.FileShare]::ReadWrite)
        try {
            $bytes = [Text.Encoding]::ASCII.GetBytes('rs4a-recovered')
            $writer.Write($bytes, 0, $bytes.Length)
            $writer.Flush($true)
        } finally { $writer.Dispose() }
        if ((Invoke-Adb @('shell', "cat '$shareRoot/recovery.bin'")) -cne 'rs4a-recovered') {
            throw 'Reconnected write did not persist'
        }
        Write-Output 'PASS: transport interruption reports write failure; reconnect preserves flushed data and allows fresh writes'

        $writer = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Write, [IO.FileShare]::ReadWrite)
        try {
            Invoke-Adb @('shell', "mv '$shareRoot/recovery.bin' '$shareRoot/recovery-moved.bin' && printf rs4a-replacement > '$shareRoot/recovery.bin'") | Out-Null
            $bytes = [Text.Encoding]::ASCII.GetBytes('rs4a-pinned-fd')
            $writer.SetLength(0)
            $writer.Write($bytes, 0, $bytes.Length)
            $writer.Flush($true)
        } finally { $writer.Dispose() }
        $original = (Invoke-Adb @('shell', "cat '$shareRoot/recovery-moved.bin'")).Trim()
        $replacement = (Invoke-Adb @('shell', "cat '$shareRoot/recovery.bin'")).Trim()
        if ($original -cne 'rs4a-pinned-fd' -or $replacement -cne 'rs4a-replacement') {
            throw 'An existing SMB handle wrote to the replacement path'
        }
        Write-Output 'PASS: an already-open SMB handle writes the same file after a local rename; replacement is unchanged'
    }
} catch {
    if ($createdDir) {
        try {
            $logs = @(Invoke-Adb @('shell', "cat '$remote/server.log'"))
            $logs | Where-Object { $_ -match 'request handled|msg="set info"' } | Select-Object -Last 25 | Write-Output
            $size = @(Invoke-Adb @('shell', "wc -c < '$shareRoot/fixture.bin'")) -join ''
            Write-Output "Synthetic fixture size after failure: $size"
        } catch { Write-Warning 'Could not retrieve test server request statuses' }
    }
    throw
} finally {
    if ($reader) { try { $reader.Dispose() } catch [IO.IOException] { Write-Warning $_ } }
    if ($restoreWireless) {
        try { Connect-Wireless $restoreWireless } catch { Write-Warning $_; $restoreFailed = $true }
    }
    if ($createdMapping) {
        try {
            if ($driveLetter) {
                if (Get-SmbMapping -LocalPath $driveLetter -ErrorAction SilentlyContinue | Where-Object RemotePath -eq $mapping.RemotePath) {
                    Remove-SmbMapping -LocalPath $driveLetter -Force -UpdateProfile:$false -ErrorAction Stop | Out-Null
                }
            } else {
                Remove-SmbMapping -RemotePath $share -Force -UpdateProfile:$false -ErrorAction Stop | Out-Null
            }
        } catch { $cleanupFailed = $true; Write-Warning 'Failed to remove test SMB mapping' }
    }
    if ($proxy -and -not $proxy.HasExited) {
        try { Stop-Process -Id $proxy.Id -ErrorAction Stop } catch { $cleanupFailed = $true; Write-Warning 'Failed to stop test proxy' }
    }
    if ($createdForward) {
        try {
            $current = @(Invoke-Adb @('forward', '--list'))
            if ($current -match "^$([regex]::Escape($Serial))\s+tcp:$forwardPort\s+tcp:$DevicePort\s*$") {
                Invoke-Adb @('forward', '--remove', "tcp:$forwardPort") | Out-Null
            } else { throw 'Forward no longer matches' }
        } catch { $cleanupFailed = $true; Write-Warning 'Failed to remove test ADB forward safely' }
    }
    if ($serverPid) {
        try {
            $check = @(Invoke-Adb @('shell', "tr '\000' ' ' < /proc/$serverPid/cmdline")) -join ''
            if ($check -notlike "*$remote/server*") { throw 'Server process identity changed' }
            Invoke-Adb @('shell', "kill -TERM $serverPid") | Out-Null
            for ($i = 0; $i -lt 20; $i++) {
                Start-Sleep -Milliseconds 100
                $alive = @(Invoke-Adb @('shell', "if [ -d /proc/$serverPid ]; then echo alive; else echo gone; fi")) -join ''
                if ($alive -eq 'gone') { break }
            }
            if ($alive -ne 'gone') { throw 'Server process did not exit' }
        } catch { $cleanupFailed = $true; Write-Warning 'Failed to stop test Android server safely' }
    }
    if ($createdShare -and -not $cleanupFailed) {
        try {
            Invoke-Adb @('shell', "rm -f '$shareRoot/alias.bin' '$shareRoot/created.bin' '$shareRoot/fixture.bin' '$shareRoot/renamed.bin' '$shareRoot/destination/moved.bin' '$shareRoot/recovery.bin' '$shareRoot/recovery-moved.bin' && if [ -d '$shareRoot/destination' ]; then rmdir '$shareRoot/destination'; fi && rmdir '$shareRoot'") | Out-Null
        } catch {
            $cleanupFailed = $true
            Write-Warning "Failed to remove the synthetic share directory: $shareRoot"
        }
    }
    if ($createdSecondShare -and -not $cleanupFailed) {
        try {
            Invoke-Adb @('shell', "rm -f '$secondRoot/fixture.bin' && rmdir '$secondRoot'") | Out-Null
        } catch {
            $cleanupFailed = $true
            Write-Warning 'Failed to remove the second test share'
        }
    }
    if ($createdDir -and -not $cleanupFailed) {
        try {
            Invoke-Adb @('shell', "rm -f '$remote/server' '$remote/server.log' && rmdir '$remote'") | Out-Null
        } catch {
            $cleanupFailed = $true
            Write-Warning 'Failed to remove test Android directory'
        }
    }
    if ($buildDir) {
        try {
            foreach ($name in 'server', 'proxy.exe') {
                [IO.File]::Delete((Join-Path $buildDir $name))
            }
            [IO.Directory]::Delete($buildDir)
        } catch {
            $cleanupFailed = $true
            Write-Warning "Failed to remove local build directory: $buildDir"
        }
    }
    if ($cleanupFailed) { throw "Test cleanup incomplete; Android temporary directories: $remote, $shareRoot" }
    if ($restoreFailed) { throw "Could not restore $restoreWireless" }
    Write-Output 'PASS: temporary mapping, proxy, forward, server, and synthetic directory cleaned'
}

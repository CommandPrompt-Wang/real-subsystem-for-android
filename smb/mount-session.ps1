# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

param(
    [Parameter(Mandatory=$true)][string]$Adb,
    [Parameter(Mandatory=$true)][string]$Serial,
    [Parameter(Mandatory=$true)][int]$OwnerPid,
    [Parameter(Mandatory=$true)][string]$ControlDir,
    [string]$ShareNameBase64,
    [string]$ExportRootBase64,
    [switch]$Root,
    [switch]$ReadOnly,
    [switch]$NamespaceWrite,
    [switch]$NumericAlias
)

$ErrorActionPreference = 'Stop'
$owner = Get-Process -Id $OwnerPid -ErrorAction SilentlyContinue
$remote = '/data/local/tmp/rs4a-mount-' + [guid]::NewGuid().ToString('N')
$stopFile = Join-Path $ControlDir 'stop'
$stateFile = Join-Path $ControlDir 'state'
$trafficFile = Join-Path $ControlDir 'traffic'
$net = Join-Path ([Environment]::SystemDirectory) 'net.exe'
$networkPreferences = 'HKCU:\Software\Microsoft\Windows NT\CurrentVersion\Network\Persistent Connections'
$remoteCreated = $false
$mapped = $false
$result = ''
$step = 'device probe'

function Write-State([string]$State) {
    [IO.File]::WriteAllText($stateFile, $State, [Text.UTF8Encoding]::new($false))
}
function Stop-Requested {
    return (-not $owner -or $owner.HasExited -or [IO.File]::Exists($stopFile))
}
function Invoke-Phone([string[]]$Arguments) {
    # Windows PowerShell wraps redirected native stderr in ErrorRecords.
    $ErrorActionPreference = 'Continue'
    $output = @(& $Adb -s $Serial @Arguments 2>&1)
    $exitCode = $LASTEXITCODE
    if ($exitCode -ne 0) {
        $details = ($output | Select-Object -Last 4) -join ' '
        if ($password) { $details = $details.Replace($password, '[redacted]') }
        throw "ADB $($Arguments[0]) failed (exit $exitCode). $details"
    }
    return $output | Where-Object { $_ -is [string] }
}

function Invoke-NetUse([string[]]$Arguments) {
    $ErrorActionPreference = 'Continue'
    $output = @(& $net use @Arguments 2>&1)
    $exitCode = $LASTEXITCODE
    $messages = $output | ForEach-Object {
        if ($_ -is [Management.Automation.ErrorRecord]) { $_.Exception.Message }
        else { $_ }
    } | Where-Object { $_.Trim() }
    return @{ ExitCode = $exitCode; Output = $messages -join ' ' }
}

function Restore-MappingPreference($previous) {
    $current = (Get-ItemProperty -LiteralPath $networkPreferences -ErrorAction SilentlyContinue).SaveConnections
    if ($previous -eq 'no' -or $current -ne 'no') { return }
    if ($null -eq $previous) {
        Remove-ItemProperty -LiteralPath $networkPreferences -Name SaveConnections
    } else {
        Set-ItemProperty -LiteralPath $networkPreferences -Name SaveConnections -Value $previous
    }
}

try {
    if (Stop-Requested) { return }
    $shareName = 'probe'
    $shareArgument = ''
    if ($ShareNameBase64) {
        $shareBytes = [Convert]::FromBase64String($ShareNameBase64)
        $shareName = [Text.Encoding]::UTF8.GetString($shareBytes)
        $shareArgument = '-share-name-base64=' + [Convert]::ToBase64String($shareBytes)
    }
    $exportRoot = '/sdcard'
    if ($ExportRootBase64) {
        $exportRoot = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($ExportRootBase64))
    }
    if (-not $exportRoot.StartsWith('/') -or $exportRoot -match '[\x00-\x1f]') {
        throw 'Mount path must be an absolute Android directory path'
    }
    $rootArgument = '-root-base64=' + [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($exportRoot))
    $deviceAbi = ((Invoke-Phone @('shell','getprop ro.product.cpu.abi')) -join '').Trim()
    $payloadSuffix = switch ($deviceAbi) {
        'arm64-v8a' { 'arm64' }
        'armeabi-v7a' { 'arm' }
        'x86' { 'x86' }
        'x86_64' { 'x86_64' }
        default { throw "Unsupported Android ABI: $deviceAbi" }
    }
    $serverPayload = Join-Path $PSScriptRoot "rs4a-smb-server-$payloadSuffix"
    if (-not (Test-Path -LiteralPath $serverPayload -PathType Leaf)) {
        throw "Missing Android SMB payload for ABI: $deviceAbi"
    }
    if (Stop-Requested) { return }
    if ($Root) {
        $step = 'Android Root access'
        if ((@(Invoke-Phone @('shell', "timeout 15 su -c 'id -u'")) -join ' ').Trim() -ne '0') {
            throw 'The Android su command did not grant Root access'
        }
    }
    if (Stop-Requested) { return }
    $step = 'drive selection'
    $reserved = @([IO.DriveInfo]::GetDrives() | ForEach-Object { $_.Name.Substring(0, 2) })
    $reserved += @(Get-SmbMapping | ForEach-Object LocalPath)
    $drive = 90..68 | ForEach-Object { "$([char]$_):" } |
        Where-Object { $_ -notin $reserved } | Select-Object -First 1
    if (-not $drive) { throw 'No free Windows drive letter is available' }
    if (Stop-Requested) { return }

    $step = 'server deployment'
    Invoke-Phone @('shell', "mkdir -m 700 '$remote'") | Out-Null
    $remoteCreated = $true
    if (Stop-Requested) { return }
    Invoke-Phone @('push', $serverPayload, "$remote/server") | Out-Null
    if (Stop-Requested) { return }
    Invoke-Phone @('shell', "chmod 700 '$remote/server' && touch '$remote/lease' '$remote/server.pid' '$remote/server.log'") | Out-Null
    if (Stop-Requested) { return }
    $password = [guid]::NewGuid().ToString('N') + [guid]::NewGuid().ToString('N')
    $mode = if ($ReadOnly) { '-read-only' } elseif ($NamespaceWrite) { '-confined-write -namespace-write' } else { '' }
    $shell = if ($Root) { 'su -c' } else { 'sh -c' }
    $serverCommand = "echo `$(id -u) `$`$ > $remote/server.pid && export RS4A_PROBE_PASSWORD=$password && exec $remote/server -addr 127.0.0.1:0 $rootArgument $mode $shareArgument -debug -lease-file $remote/lease"
    $launch = "$shell '$serverCommand' </dev/null > '$remote/server.log' 2>&1 &"
    Invoke-Phone @('shell', $launch) | Out-Null

    for ($i = 0; $i -lt 24 -and -not (Stop-Requested); $i++) {
        Start-Sleep -Milliseconds 200
        $log = @(Invoke-Phone @('shell', "cat '$remote/server.log'")) -join ' '
        if ($log -match 'msg="smb server listening"\s+addr=127\.0\.0\.1:(\d+)\b') {
            $devicePort = [int]$Matches[1]
            break
        }
    }
    if (Stop-Requested) { return }
    if (-not $devicePort) {
        if ($log.Trim()) { throw "Android SMB server did not report a listening port. $log" }
        throw 'Android SMB server did not report a listening port. Its startup log was empty.'
    }
    $text = @(Invoke-Phone @('shell', "cat '$remote/server.pid'"))[-1].Trim()
    if ($text -notmatch '^([0-9]+) ([1-9][0-9]*)$') { throw 'Android SMB server did not report its UID and PID' }
    if ($Root -and $Matches[1] -ne '0') { throw 'Android SMB server did not start as Root' }
    $serverPid = [int]$Matches[2]
    if (Stop-Requested) { return }
    $step = 'ADB forwarding'
    Write-State "START forwarding"
    $portText = (Invoke-Phone @('forward', 'tcp:0', "tcp:$devicePort")).Trim()
    if ($portText -notmatch '^\d+$') { throw 'ADB did not return a local port' }
    $forward = [int]$portText
    if (Stop-Requested) { return }

    $ip = "127.0.0.1"
    $proxyArgs = "-listen $($ip):0 -upstream 127.0.0.1:$forward -quiet -traffic-file `"$trafficFile`""
    $step = 'proxy startup'
    Write-State "START proxy"
    $proxyInfo = [Diagnostics.ProcessStartInfo]::new()
    $proxyInfo.FileName = Join-Path $PSScriptRoot 'rs4a-smb-proxy.exe'
    $proxyInfo.Arguments = $proxyArgs
    $proxyInfo.UseShellExecute = $false
    $proxyInfo.CreateNoWindow = $true
    $proxyInfo.RedirectStandardOutput = $true
    $proxyInfo.RedirectStandardError = $true
    $proxy = [Diagnostics.Process]::Start($proxyInfo)
    $proxy.BeginOutputReadLine()
    $proxy.BeginErrorReadLine()
    for ($i = 0; $i -lt 24 -and -not (Stop-Requested); $i++) {
        if ($proxy.HasExited) { break }
        $listener = Get-NetTCPConnection -OwningProcess $proxy.Id -LocalAddress $ip -State Listen -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($listener) { break }
        Start-Sleep -Milliseconds 150
    }
    if (Stop-Requested) { return }
    if (-not $listener) { throw 'Windows SMB proxy did not listen' }
    $names = if ($NumericAlias) { @('127.0.0.1', 'localhost.') } else { @('localhost.', '127.0.0.1') }
    $step = 'Windows drive mapping'
    Write-State "START mapping"
    # Windows can retain SMB credentials or the old port for a server name after a disconnect.
    foreach ($name in $names) {
        if (Stop-Requested) { return }
        $share = "\\$name\$shareName"
        try {
            $preferenceLock = [Threading.Mutex]::new($false, 'Local\RS4A.SmbMappingPreference')
            $lockHeld = $false
            try {
                try { $lockHeld = $preferenceLock.WaitOne(10000) }
                catch [Threading.AbandonedMutexException] { $lockHeld = $true }
                if (-not $lockHeld) { throw 'Timed out waiting for another RSA SMB mapping' }
                if (Stop-Requested) { return }
                # net use publishes the drive to Explorer and changes the default persistence.
                $previous = (Get-ItemProperty -LiteralPath $networkPreferences -ErrorAction SilentlyContinue).SaveConnections
                try {
                    $connection = Invoke-NetUse @(
                        $drive, $share, $password, '/USER:WORKGROUP\rs4aprobe',
                        "/TCPPORT:$($listener.LocalPort)", '/REQUIREPRIVACY', '/PERSISTENT:NO'
                    )
                    $mapped = $connection.ExitCode -eq 0
                } finally {
                    Restore-MappingPreference $previous
                }
            } finally {
                if ($lockHeld) { $preferenceLock.ReleaseMutex() }
                $preferenceLock.Dispose()
            }
            if (-not $mapped) { throw $connection.Output.Replace($password, '[redacted]') }
            break
        } catch {
            if ($mapped -or $name -eq $names[-1]) { throw }
            $firstMappingError = "$($share): $($_.Exception.Message)"
        }
    }
    if (Stop-Requested) { return }
    $step = 'mount heartbeat'
    Write-State "READY $drive"
    while (-not (Stop-Requested)) {
        if ($proxy.HasExited) { throw 'Windows SMB proxy exited' }
        Invoke-Phone @('shell', "test -d /proc/$serverPid && touch '$remote/lease'") | Out-Null
        for ($i = 0; $i -lt 20 -and -not (Stop-Requested); $i++) { Start-Sleep -Milliseconds 200 }
    }
} catch {
    if (-not (Stop-Requested)) {
        $errorDetail = $_.Exception.GetBaseException()
        $code = $errorDetail.HResult.ToString('X8')
        $result = "$($step): $($errorDetail.Message) [$code]"
        if ($step -eq 'Windows drive mapping') {
            $details = $_.ErrorDetails.Message
            if ($details) { $result += " $details" }
            if ($firstMappingError) { $result += " SMB: $firstMappingError" }
            try {
                $handled = @(Invoke-Phone @('shell', "grep 'request handled' '$remote/server.log' | tail -8"))
                if ($handled.Count) { $result += " SMB: " + ($handled -join '; ') }
                else { $result += ' No SMB request reached the phone.' }
            } catch { }
        }
    }
} finally {
    if ($mapped) {
        try {
            if (Get-SmbMapping -LocalPath $drive -ErrorAction SilentlyContinue | Where-Object RemotePath -eq $share) {
                $removed = Invoke-NetUse @($drive, '/DELETE', '/Y')
                if ($removed.ExitCode -ne 0) { throw $removed.Output }
            }
        } catch { $result = "$result Could not remove the Windows SMB mapping $drive.".Trim() }
    }
    if ($proxy -and -not $proxy.HasExited) { Stop-Process -Id $proxy.Id -ErrorAction SilentlyContinue }
    if ($forward) {
        try { Invoke-Phone @('forward', '--remove', "tcp:$forward") | Out-Null }
        catch { $result = "$result ADB forward cleanup failed.".Trim() }
    }
    if ($remoteCreated) {
        try {
            try {
                $cleanupEntry = (Invoke-Phone @('shell', "cat '$remote/server.pid' 2>/dev/null || true")) -join ''
                if ($cleanupEntry -match '^[0-9]+ ([1-9][0-9]*)$') {
                    $cleanupPid = $Matches[1]
                    $stopServer = "if test -r /proc/$cleanupPid/cmdline && grep -aFq $remote/server /proc/$cleanupPid/cmdline; then kill -TERM $cleanupPid; fi"
                    if ($Root) { $stopServer = "timeout 6 su -c '$stopServer'" }
                    Invoke-Phone @('shell', $stopServer) | Out-Null
                }
            } finally {
                Invoke-Phone @('shell', "rm -f '$remote/server' '$remote/server.log' '$remote/server.pid' '$remote/lease' && rmdir '$remote'") | Out-Null
            }
        } catch { $result = "$result Android cleanup unavailable: $($_.Exception.Message) The server lease will expire.".Trim() }
    }
    if ($owner -and -not $owner.HasExited) {
        Write-State "DONE $result"
    } else {
        [IO.File]::Delete($stateFile)
        [IO.File]::Delete($stopFile)
        [IO.File]::Delete($trafficFile)
        if ([IO.Directory]::Exists($ControlDir)) { [IO.Directory]::Delete($ControlDir) }
    }
}

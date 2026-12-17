# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

<#
.SYNOPSIS
Verifies symbolic links over the Android SMB server.

.DESCRIPTION
Builds the Android server and the Windows TCP proxy from the adjacent source.
Creates an isolated fixture with relative, absolute, chained, dangling, looping and
escaping links, then checks through Windows SMB that links are exposed as Windows
reparse points, contained targets can be opened, and outside targets are rejected.

With -RootExport the server exports / as Root and checks the Android link chain
/sdcard -> /storage/self/primary -> /storage/emulated/0 plus other absolute links.

.EXAMPLE
.\test-links.ps1

.EXAMPLE
.\test-links.ps1 -Serial 192.0.2.10:43285 -RootExport
#>
[CmdletBinding()]
param(
    [string]$Serial,
    [switch]$RootExport,
    [ValidateRange(1024, 65535)][int]$DevicePort = 4453,
    [ValidateRange(1024, 65535)][int]$ProxyPort = 14648
)

$ErrorActionPreference = 'Stop'
$base = $PSScriptRoot
if (-not $Serial) {
    $devices = @(adb devices | Select-String '^(\S+)\s+device$')
    if ($LASTEXITCODE -ne 0 -or $devices.Count -ne 1) {
        throw 'Connect one ADB device or select it with -Serial.'
    }
    $Serial = $devices[0].Matches[0].Groups[1].Value
}
$testName = 'rs4a-links-' + [guid]::NewGuid().ToString('N')
$remote = "/data/local/tmp/$testName"
$shareRoot = "$remote/share"
$share = '\\localhost.\probe'
$password = [guid]::NewGuid().ToString('N') + [guid]::NewGuid().ToString('N')
$buildDir = $null
$proxy = $null
$serverPid = $null
$forward = $null
$createdMapping = $false

function Invoke-Adb {
    param([string[]]$Arguments)
    $result = & adb -s $Serial @Arguments
    if ($LASTEXITCODE -ne 0) { throw "ADB operation failed: $($Arguments[0])" }
    return $result
}

function Assert-True {
    param([string]$Message, [bool]$Condition)
    if (-not $Condition) { throw $Message }
}

function Get-Entry {
    param([string]$Name)
    return Get-ChildItem $share -Force -ErrorAction SilentlyContinue | Where-Object Name -eq $Name
}

function Get-Names {
    param([string]$Path)
    return @(Get-ChildItem $Path -Force -ErrorAction Stop | ForEach-Object Name | Sort-Object)
}

function Read-DirectoryEntryTag {
    param([string]$Path)
    if (-not ('Rs4aFindProbe' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
public static class Rs4aFindProbe {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct FindData {
        public uint Attributes;
        public FILETIME CreationTime, LastAccessTime, LastWriteTime;
        public uint SizeHigh, SizeLow, ReparseTag, Reserved;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string Name;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 14)] public string AlternateName;
    }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr FindFirstFile(string path, out FindData data);
    [DllImport("kernel32.dll")]
    public static extern bool FindClose(IntPtr handle);
}
'@ | Out-Null
    }
    $data = New-Object 'Rs4aFindProbe+FindData'
    $handle = [Rs4aFindProbe]::FindFirstFile($Path, [ref]$data)
    if ($handle -eq [IntPtr](-1)) {
        throw "FindFirstFile '$Path' failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())"
    }
    try {
        return $data
    } finally {
        [Rs4aFindProbe]::FindClose($handle) | Out-Null
    }
}

function Read-ReparsePoint {
    param([string]$Path)
    if (-not ('Rs4aLinkProbe' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Rs4aLinkProbe {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr CreateFile(string name, uint access, uint share, IntPtr security, uint creation, uint flags, IntPtr template);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool DeviceIoControl(IntPtr handle, uint code, IntPtr input, uint inputSize, byte[] output, uint outputSize, out uint returned, IntPtr overlapped);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool CloseHandle(IntPtr handle);
}
'@ | Out-Null
    }
    $handle = [Rs4aLinkProbe]::CreateFile($Path, 0x80, 7, [IntPtr]::Zero, 3, 0x02200000, [IntPtr]::Zero)
    if ($handle -eq [IntPtr](-1)) {
        throw "Opening reparse point '$Path' failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())"
    }
    try {
        $buffer = New-Object byte[] 16384
        [uint32]$returned = 0
        if (-not [Rs4aLinkProbe]::DeviceIoControl($handle, 0x000900A8, [IntPtr]::Zero, 0, $buffer, $buffer.Length, [ref]$returned, [IntPtr]::Zero)) {
            $winError = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
            $tail = @(Invoke-Adb @('shell', "tail -n 20 '$remote/server.log'")) -join ' | '
            throw "FSCTL_GET_REPARSE_POINT '$Path' failed: $winError; server: $tail"
        }
        $tag = [BitConverter]::ToUInt32($buffer, 0)
        $substituteOffset = [BitConverter]::ToUInt16($buffer, 8)
        $substituteLength = [BitConverter]::ToUInt16($buffer, 10)
        $flags = [BitConverter]::ToUInt32($buffer, 16)
        $target = [Text.Encoding]::Unicode.GetString($buffer, 20 + $substituteOffset, $substituteLength)
        return [pscustomobject]@{ Tag = $tag; Relative = (($flags -band 1) -ne 0); Target = $target }
    } finally {
        [Rs4aLinkProbe]::CloseHandle($handle) | Out-Null
    }
}

function Build-Probes {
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
        if ($LASTEXITCODE -ne 0) { throw 'Android SMB server build failed' }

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

function Start-Server {
    param([string]$Root, [switch]$AsRoot)
    if ($AsRoot) {
        $runner = @(
            '#!/system/bin/sh',
            "export RS4A_PROBE_PASSWORD='$password'",
            "exec '$remote/server' -addr 127.0.0.1:$DevicePort -root '$Root' -read-only -debug"
        ) -join "`n"
        $runnerFile = Join-Path $buildDir 'run.sh'
        [IO.File]::WriteAllText($runnerFile, $runner, [Text.Encoding]::ASCII)
        Invoke-Adb @('push', $runnerFile, "$remote/run.sh") | Out-Null
        Invoke-Adb @('shell', "chmod 700 '$remote/run.sh'") | Out-Null
        $pidText = @(Invoke-Adb @('shell', "su -c 'nohup $remote/run.sh > $remote/server.log 2>&1 & echo `$!'"))[-1].Trim()
    } else {
        $pidText = @(Invoke-Adb @('shell', "RS4A_PROBE_PASSWORD='$password' '$remote/server' -addr 127.0.0.1:$DevicePort -root '$Root' -read-only -debug > '$remote/server.log' 2>&1 & echo " + '$!'))[-1].Trim()
    }
    if ($pidText -notmatch '^\d+$') { throw 'Unable to identify the Android server process' }
    $script:serverPid = [int]$pidText
    for ($i = 0; $i -lt 40; $i++) {
        Start-Sleep -Milliseconds 200
        if ((@(Invoke-Adb @('shell', "cat '$remote/server.log'")) -join "`n") -match 'listening') { return }
    }
    throw 'Android server did not become ready'
}

function Open-Share {
    $script:forward = [int](Invoke-Adb @('forward', 'tcp:0', "tcp:$DevicePort")).Trim()
    $script:proxy = Start-Process -FilePath "$buildDir/proxy.exe" -ArgumentList "-listen 127.0.0.1:$ProxyPort -upstream 127.0.0.1:$forward -quiet" -PassThru -WindowStyle Hidden
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Milliseconds 200
        if ($proxy.HasExited) { throw 'Proxy exited before becoming ready' }
        if (Get-NetTCPConnection -LocalPort $ProxyPort -State Listen -ErrorAction SilentlyContinue) { break }
    }
    if (-not (Get-NetTCPConnection -LocalPort $ProxyPort -State Listen -ErrorAction SilentlyContinue)) {
        throw 'Proxy did not become ready'
    }
    New-SmbMapping -RemotePath $share -UserName 'WORKGROUP\rs4aprobe' -Password $password `
        -TcpPort $ProxyPort -RequirePrivacy $true -Persistent $false -ErrorAction Stop | Out-Null
    $script:createdMapping = $true
}

function Test-IsolatedExport {
    $fixture = @"
mkdir -p '$shareRoot/sub'
printf hello > '$shareRoot/real.txt'
printf inner > '$shareRoot/sub/inner.txt'
ln -s real.txt '$shareRoot/link-file-rel'
ln -s sub '$shareRoot/link-dir-rel'
ln -s '$shareRoot/sub' '$shareRoot/link-dir-abs'
ln -s link-dir-rel '$shareRoot/link-chain'
ln -s link-file-rel '$shareRoot/link-file-chain'
ln -s missing-target '$shareRoot/link-broken'
ln -s link-loop-b '$shareRoot/link-loop-a'
ln -s link-loop-a '$shareRoot/link-loop-b'
ln -s link-self '$shareRoot/link-self'
ln -s ../../../system/bin/sh '$shareRoot/link-escape'
ln -s ../share/sub '$shareRoot/link-dotdot'
ln -s /storage/emulated/0 '$shareRoot/link-outside-abs'
"@ -replace "`r", ''
    Invoke-Adb @('shell', $fixture) | Out-Null

    Start-Server -Root $shareRoot
    Open-Share

    foreach ($name in 'link-dir-rel', 'link-dir-abs', 'link-chain', 'sub') {
        $entry = Get-Entry $name
        Assert-True "Directory link $name is missing from the listing" ($null -ne $entry)
        Assert-True "Directory link $name was reported as a file" ($entry.PSIsContainer)
    }
    foreach ($name in 'link-file-rel', 'link-file-chain', 'real.txt') {
        $entry = Get-Entry $name
        Assert-True "File link $name is missing from the listing" ($null -ne $entry)
        Assert-True "File link $name reported the link length instead of the target length" ($entry.Length -eq 5)
    }
    foreach ($name in 'link-broken', 'link-loop-a', 'link-loop-b', 'link-self', 'link-escape', 'link-outside-abs', 'link-dotdot') {
        $entry = Get-Entry $name
        Assert-True "Reparse point $name is missing from the listing" ($null -ne $entry)
        Assert-True "Entry $name lacks FILE_ATTRIBUTE_REPARSE_POINT" (([int]$entry.Attributes -band 0x400) -ne 0)
    }

    foreach ($name in 'link-file-rel', 'link-file-chain') {
        $content = [IO.File]::ReadAllText("$share\$name")
        Assert-True "Reading $name returned '$content'" ($content -ceq 'hello')
    }
    foreach ($name in 'link-dir-rel', 'link-dir-abs', 'link-chain') {
        $names = Get-Names "$share\$name"
        Assert-True "Enumerating $name did not reach sub" (($names -join ',') -ceq 'inner.txt')
    }
    $nested = [IO.File]::ReadAllText("$share\link-chain\inner.txt")
    Assert-True "Reading through a chained directory link returned '$nested'" ($nested -ceq 'inner')
    foreach ($name in 'link-broken', 'link-escape', 'link-outside-abs', 'link-loop-a') {
        $point = Read-ReparsePoint "$share\$name"
        Assert-True "Path $name returned reparse tag $($point.Tag)" ($point.Tag.ToString('X8') -ceq 'A000000C')
    }
    foreach ($name in 'link-file-rel', 'link-dir-rel', 'link-broken') {
        $entry = Read-DirectoryEntryTag "$share\$name"
        Assert-True "Directory entry $name lacks the symbolic-link tag" ($entry.ReparseTag.ToString('X8') -ceq 'A000000C')
    }
    $entry = Read-DirectoryEntryTag "$share\real.txt"
    Assert-True 'Ordinary file unexpectedly has a reparse tag' ($entry.ReparseTag -eq 0)
    foreach ($name in @(@('link-file-rel', 'real.txt'), @('link-dir-rel', 'sub'), @('link-dir-abs', 'sub'), @('link-file-chain', 'link-file-rel'))) {
        $point = Read-ReparsePoint "$share\$($name[0])"
        Assert-True "Path $($name[0]) returned reparse tag $($point.Tag)" ($point.Tag.ToString('X8') -ceq 'A000000C')
        Assert-True "Path $($name[0]) target '$($point.Target)' differs from '$($name[1])'" ($point.Target -ceq $name[1])
        Assert-True "Path $($name[0]) was not marked relative" $point.Relative
    }
    foreach ($name in 'link-broken', 'link-loop-a', 'link-self', 'link-escape', 'link-outside-abs', 'link-dotdot') {
        $openError = $null
        try {
            [IO.File]::ReadAllBytes("$share\$name") | Out-Null
        } catch {
            $openError = $_
        }
        Assert-True "Opening $name unexpectedly followed an unavailable or out-of-share target" ($null -ne $openError)
    }
    Write-Output 'PASS: isolated export exposes Windows symbolic links; follows contained links and rejects external targets'
}

function Test-RootExport {
    Start-Server -Root '/' -AsRoot
    Open-Share

    $sdcard = Get-Item "$share\sdcard" -Force
    Assert-True '/sdcard was reported as a file' ($sdcard.PSIsContainer)
    $sdcardNames = Get-Names "$share\sdcard"
    $emulatedNames = Get-Names "$share\storage\emulated\0"
    Assert-True '/sdcard and /storage/emulated/0 list different content' (($sdcardNames -join "`n") -ceq ($emulatedNames -join "`n"))
    $sdcardLink = Read-ReparsePoint "$share\sdcard"
    Assert-True '/sdcard did not return a symbolic-link reparse tag' ($sdcardLink.Tag.ToString('X8') -ceq 'A000000C')
    Assert-True '/sdcard did not map to the share-relative storage target' ($sdcardLink.Target -ceq 'storage\emulated\0')
    Assert-True '/sdcard reparse point was not marked relative' $sdcardLink.Relative
    $sdcardEntry = Read-DirectoryEntryTag "$share\sdcard"
    Assert-True '/sdcard directory entry lacks the symbolic-link tag' ($sdcardEntry.ReparseTag.ToString('X8') -ceq 'A000000C')

    $bin = Get-Item "$share\bin" -Force
    Assert-True '/bin was reported as a file' ($bin.PSIsContainer)
    Assert-True '/bin does not match /system/bin' (((Get-Names "$share\bin") -join "`n") -ceq ((Get-Names "$share\system\bin") -join "`n"))

    $init = Get-Item "$share\init" -Force
    Assert-True '/init was reported as a directory' (-not $init.PSIsContainer)
    Assert-True '/init reported the link length instead of the target length' ($init.Length -gt 1024)

    Write-Output 'PASS: root export follows /sdcard, /bin, and /init through absolute links'
}

try {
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
    $buildDir = (New-Item -Path (Join-Path ([IO.Path]::GetTempPath()) "rs4a-smb-links-$([guid]::NewGuid().ToString('N'))") -ItemType Directory).FullName
    Build-Probes
    Invoke-Adb @('shell', "mkdir -p '$remote'") | Out-Null
    Invoke-Adb @('push', "$buildDir/server", "$remote/server") | Out-Null
    Invoke-Adb @('shell', "chmod 700 '$remote/server'") | Out-Null

    if ($RootExport) {
        Test-RootExport
    } else {
        Test-IsolatedExport
    }
} finally {
    if ($createdMapping) { Remove-SmbMapping -RemotePath $share -Force -UpdateProfile:$false -ErrorAction SilentlyContinue | Out-Null }
    if ($proxy -and -not $proxy.HasExited) { Stop-Process -Id $proxy.Id -ErrorAction SilentlyContinue }
    if ($forward) { & adb -s $Serial forward --remove "tcp:$forward" 2>$null | Out-Null }
    if ($serverPid) {
        if ($RootExport) {
            & adb -s $Serial shell "su -c 'kill -TERM $serverPid'" 2>$null | Out-Null
        } else {
            & adb -s $Serial shell "kill -TERM $serverPid" 2>$null | Out-Null
        }
    }
    & adb -s $Serial shell "rm -rf '$remote'" 2>$null | Out-Null
    if ($buildDir) { Remove-Item -Recurse -Force $buildDir -ErrorAction SilentlyContinue }
}

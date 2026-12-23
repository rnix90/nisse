# SPDX-License-Identifier: GPL-2.0-or-later
# Write an ISO image to a USB stick, byte for byte, on the Windows build host, and check what was written.
#
#   powershell -File tools/build/write-usb.ps1 -Iso D:\nisse-build-vm\out\nisse-live.iso -DiskNumber 5 -ExpectName "USB DISK 3.0"            (a dry run: checks only)
#   ... -Write -VerifyOnly: no erase, no write; reads the stick back and compares it with the image.
#   powershell -File tools/build/write-usb.ps1 -Iso ... -DiskNumber 5 -ExpectName "USB DISK 3.0" -Write                                       (needs an administrator shell)
#
# It refuses anything that is not a USB disk, the system or boot disk, a disk whose name is not the one expected, a disk over 128 GB, and an ISO that is not on a
# local drive. The stick's old contents are erased. The ISO is an isohybrid image, so it boots from the stick as it is.
param(
    [Parameter(Mandatory = $true)][string]$Iso,
    [Parameter(Mandatory = $true)][int]$DiskNumber,
    [Parameter(Mandatory = $true)][string]$ExpectName,
    [switch]$Write,
    [switch]$VerifyOnly
)
$ErrorActionPreference = 'Stop'

function Fail($message) { Write-Host "REFUSED: $message"; exit 1 }

if (-not (Test-Path -LiteralPath $Iso)) { Fail "the image $Iso does not exist" }
$isoItem = Get-Item -LiteralPath $Iso
if ($isoItem.FullName.StartsWith('\\') -or ((Get-PSDrive -Name $isoItem.FullName.Substring(0, 1) -ErrorAction SilentlyContinue).DisplayRoot)) { Fail 'the image is on a network share: copy it to a local drive first' }
$disk = Get-Disk -Number $DiskNumber -ErrorAction SilentlyContinue
if (-not $disk) { Fail "there is no disk $DiskNumber" }
if ($disk.BusType -ne 'USB') { Fail "disk $DiskNumber is on the $($disk.BusType) bus, not USB" }
if ($disk.IsSystem -or $disk.IsBoot) { Fail "disk $DiskNumber is the system or boot disk" }
if ($disk.FriendlyName.Trim() -ne $ExpectName.Trim()) { Fail "disk $DiskNumber is called '$($disk.FriendlyName)', not '$ExpectName'" }
if ($disk.Size -gt 128GB) { Fail "disk $DiskNumber is $([math]::Round($disk.Size / 1GB, 1)) GB: too big to be a stick" }
if ($disk.Size -lt $isoItem.Length) { Fail "the image ($([math]::Round($isoItem.Length / 1GB, 2)) GB) does not fit on the disk" }

Write-Host ("Image : {0} ({1:N0} bytes)" -f $isoItem.FullName, $isoItem.Length)
Write-Host ("Disk  : {0} '{1}', {2} GB, {3}, USB" -f $DiskNumber, $disk.FriendlyName, [math]::Round($disk.Size / 1GB, 1), $disk.PartitionStyle)
Get-Partition -DiskNumber $DiskNumber -ErrorAction SilentlyContinue | ForEach-Object { Write-Host ("  partition {0}: {1} GB {2} {3}" -f $_.PartitionNumber, [math]::Round($_.Size / 1GB, 2), $_.Type, $_.DriveLetter) }
if (-not $Write -and -not $VerifyOnly) { Write-Host 'Dry run: all checks passed. Nothing was written. Add -Write (in an administrator shell) to erase this disk and write the image.'; exit 0 }

$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $admin) { Fail 'reading or writing a raw disk needs an administrator shell' }

$path = "\\.\PhysicalDrive$DiskNumber"
$bufferSize = 4MB
$started = Get-Date

if ($VerifyOnly) {
    # no erase and no write: hash the image, then read the same number of bytes back from the stick
    $in = [System.IO.File]::OpenRead($isoItem.FullName)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $total = $in.Length
    $sha.ComputeHash($in) | Out-Null
    $in.Dispose()
} else {
Write-Host 'Erasing the stick...'
Clear-Disk -Number $DiskNumber -RemoveData -RemoveOEM -Confirm:$false
Start-Sleep -Seconds 2

$in = [System.IO.File]::OpenRead($isoItem.FullName)
$sha = [System.Security.Cryptography.SHA256]::Create()
try {
    $out = New-Object System.IO.FileStream($path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::ReadWrite, 8, [System.IO.FileOptions]::WriteThrough)
    try {
        $buffer = New-Object byte[] $bufferSize
        $total = 0L
        $lastShown = 0L
        while (($read = $in.Read($buffer, 0, $bufferSize)) -gt 0) {
            # a raw disk takes whole sectors only: pad the last block with zeros
            $count = [int]([math]::Ceiling($read / 512.0) * 512)
            if ($count -gt $read) { [Array]::Clear($buffer, $read, $count - $read) }
            $out.Write($buffer, 0, $count)
            [void]$sha.TransformBlock($buffer, 0, $read, $null, 0)
            $total += $read
            if ($total - $lastShown -ge 256MB) { Write-Host ("  written {0:N0} MB" -f ($total / 1MB)); $lastShown = $total }
        }
        [void]$sha.TransformFinalBlock($buffer, 0, 0)
        $out.Flush()
    } finally { $out.Dispose() }
} finally { $in.Dispose() }
}
$want = ([BitConverter]::ToString($sha.Hash)).Replace('-', '')
Write-Host ("{0:N0} bytes, {1:N0} s so far. Reading the stick back to check..." -f $total, ((Get-Date) - $started).TotalSeconds)

$check = [System.IO.File]::Open($path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
$sha2 = [System.Security.Cryptography.SHA256]::Create()
try {
    $left = $total
    $buffer = New-Object byte[] $bufferSize
    while ($left -gt 0) {
        $want_now = [int][math]::Min([long]$bufferSize, [long]([math]::Ceiling($left / 512.0) * 512))
        $got = $check.Read($buffer, 0, $want_now)
        if ($got -le 0) { break }
        $use = [int][math]::Min([long]$got, [long]$left)
        [void]$sha2.TransformBlock($buffer, 0, $use, $null, 0)
        $left -= $use
    }
    [void]$sha2.TransformFinalBlock($buffer, 0, 0)
} finally { $check.Dispose() }
$got = ([BitConverter]::ToString($sha2.Hash)).Replace('-', '')
Update-Disk -Number $DiskNumber -ErrorAction SilentlyContinue
if ($got -eq $want) { Write-Host "VERIFIED: the stick holds exactly the image (SHA-256 $got)."; exit 0 }
Write-Host "MISMATCH: image $want, stick $got"
exit 2

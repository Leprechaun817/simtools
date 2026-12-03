param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$Case,
    [Parameter(Mandatory)][string]$EvidenceRoot,
    [string]$FaultExecutable,
    [string]$MediaRoot = 'G:\SimtoolsRawCopyTests'
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$MediaRoot = [IO.Path]::GetFullPath($MediaRoot)
if (-not $MediaRoot.StartsWith('G:\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'All RawCopy fixture media must be on G:.'
}
$id = "$Case-$([guid]::NewGuid().ToString('N'))"
$media = Join-Path $MediaRoot $id
$evidence = Join-Path $EvidenceRoot $id
New-Item -ItemType Directory -Path $media, $evidence -Force | Out-Null
$files = [Collections.Generic.List[string]]::new()
$directories = [Collections.Generic.List[string]]::new()
$mounted = $null
$lock = $null
$receipt = [ordered]@{
    case = $Case; status = 'running'; startedUtc = [DateTime]::UtcNow.ToString('o')
    executable = (Resolve-Path -LiteralPath $Executable).Path
    executableSha256 = (Get-FileHash -LiteralPath $Executable).Hash
    media = $media; invocations = @(); checks = @(); mediaDeleted = $false
}

function Require([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
    $receipt.checks += $Message
}
function Fixture([string]$Name) {
    $path = [IO.Path]::GetFullPath((Join-Path $media $Name))
    if ([IO.Path]::GetDirectoryName($path) -ne $media) { throw 'Fixture escaped owned directory' }
    if (-not $files.Contains($path)) { $files.Add($path) }
    return $path
}
function Payload([string]$Path, [int]$Length) {
    $bytes = [byte[]]::new($Length)
    [Random]::new(17012026).NextBytes($bytes)
    if ($Length -gt 0) { $bytes[$Length - 1] = 0 }
    [IO.File]::WriteAllBytes($Path, $bytes)
}
function Run-Copy([string[]]$Arguments, [string]$Fault = '') {
    $exe = $Executable
    if ($Fault) { $exe = $FaultExecutable }
    $psi = [Diagnostics.ProcessStartInfo]::new($exe)
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.WorkingDirectory = $media
    $psi.Environment['PATH'] = "$env:SystemRoot\System32;$env:SystemRoot"
    foreach ($argument in $Arguments) { $psi.ArgumentList.Add($argument) }
    if ($Fault) { $psi.Environment['RAWCOPY_TEST_FAULT'] = $Fault }
    $p = [Diagnostics.Process]::new()
    $p.StartInfo = $psi
    $timer = [Diagnostics.Stopwatch]::StartNew()
    try {
        if (-not $p.Start()) { throw 'RawCopy did not start' }
        $stdout = $p.StandardOutput.ReadToEndAsync()
        $stderr = $p.StandardError.ReadToEndAsync()
        if (-not $p.WaitForExit(300000)) {
            $p.Kill($true)
            $p.WaitForExit()
            throw 'RawCopy timed out'
        }
        $text = $stderr.GetAwaiter().GetResult()
        $n = $receipt.invocations.Count
        $text | Set-Content -LiteralPath (Join-Path $evidence "$n-stderr.txt")
        $stdout.GetAwaiter().GetResult() | Set-Content -LiteralPath (Join-Path $evidence "$n-stdout.txt")
        $result = @{ arguments = $Arguments; exitCode = $p.ExitCode; fault = $Fault
            seconds = $timer.Elapsed.TotalSeconds; stderr = $text }
        $receipt.invocations += $result
        if ($Fault) { Require ($text.Contains("TEST-FAULT $Fault fired=1")) 'Requested test fault actually fired' }
        return $result
    } finally { $p.Dispose() }
}
function Match-Copy([string]$Source, [string]$Destination, $Result) {
    $length = (Get-Item -LiteralPath $Source).Length
    Require ($Result.exitCode -eq 0) 'Copy reports success'
    Require ((Get-Item -LiteralPath $Destination).Length -eq $length) "Exact output length: $length"
    $hash = (Get-FileHash -LiteralPath $Source).Hash
    Require ((Get-FileHash -LiteralPath $Destination).Hash -eq $hash) "Full SHA-256 matches: $hash"
    Require ($Result.stderr.Contains("($length bytes)")) 'Exact 64-bit byte count is printed'
}
function Rejected($Result) {
    Require ($Result.exitCode -ne 0) 'Operation returns nonzero'
    Require (-not $Result.stderr.Contains('Total Data:')) 'Failure does not print success summary'
}

try {
    $source = Fixture 'source data.img'
    $destination = Fixture 'output data.img'
    switch ($Case) {
        'help' {
            foreach ($option in @('--help', '-h')) {
                $r = Run-Copy @($option)
                Require ($r.exitCode -eq 0 -and $r.stderr.Contains('Usage: RawCopy')) "Help: $option"
            }
        }
        'arguments' {
            foreach ($argumentSet in @(@(), @('missing'), @('a', 'b', 'c'))) {
                $r = Run-Copy $argumentSet
                Require ($r.exitCode -eq 2 -and $r.stderr.Contains('Usage: RawCopy')) 'Invalid argument count returns usage status 2'
            }
        }
        'boundaries' {
            foreach ($length in @(0, 1, 511, 512, 513, 2047, 2048, 2049, 1048575, 1048576, 1048577, 2097169)) {
                Payload $source $length
                Match-Copy $source $destination (Run-Copy @($source, $destination))
            }
        }
        'overwrite' {
            Payload $source 513
            Payload $destination 1048577
            Match-Copy $source $destination (Run-Copy @($source, $destination))
            Payload $source 0
            Match-Copy $source $destination (Run-Copy @($source, $destination))
        }
        'missing-input' {
            Payload $destination 513
            $hash = (Get-FileHash -LiteralPath $destination).Hash
            Rejected (Run-Copy @($source, $destination))
            Require ((Get-FileHash -LiteralPath $destination).Hash -eq $hash) 'Input-open failure preserves existing destination'
        }
        'missing-output-parent' {
            Payload $source 513
            Rejected (Run-Copy @($source, (Join-Path $media 'absent\output.img')))
            Require ((Get-Item -LiteralPath $source).Length -eq 513) 'Failed output open preserves source'
        }
        'input-directory' {
            Rejected (Run-Copy @($media, $destination))
            Require (-not (Test-Path -LiteralPath $destination)) 'Invalid input creates no output'
        }
        'output-directory' {
            Payload $source 513
            Rejected (Run-Copy @($source, $media))
        }
        { $_ -in @('same-file', 'hardlink', 'alias') } {
            Payload $source 1048593
            $hash = (Get-FileHash -LiteralPath $source).Hash
            $target = $source
            if ($Case -eq 'hardlink') {
                New-Item -ItemType HardLink -Path $destination -Target $source | Out-Null
                $target = $destination
            } elseif ($Case -eq 'alias') {
                $target = Join-Path $media '.\SOURCE DATA.IMG'
            }
            $r = Run-Copy @($source, $target)
            Rejected $r
            Require ($r.stderr.Contains('same file')) 'Actual identity check diagnoses identical files'
            Require ((Get-FileHash -LiteralPath $source).Hash -eq $hash) 'Source remains byte-for-byte unchanged'
        }
        'read-only-output' {
            Payload $source 513
            Payload $destination 17
            $hash = (Get-FileHash -LiteralPath $destination).Hash
            [IO.File]::SetAttributes($destination, [IO.FileAttributes]::ReadOnly)
            Rejected (Run-Copy @($source, $destination))
            Require ((Get-FileHash -LiteralPath $destination).Hash -eq $hash) 'Read-only destination unchanged'
        }
        { $_ -in @('locked-input', 'locked-output') } {
            Payload $source 513
            Payload $destination 17
            $sourceHash = (Get-FileHash -LiteralPath $source).Hash
            $outputHash = (Get-FileHash -LiteralPath $destination).Hash
            $path = if ($Case -eq 'locked-input') { $source } else { $destination }
            $lock = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
            Rejected (Run-Copy @($source, $destination))
            $lock.Dispose(); $lock = $null
            Require ((Get-FileHash -LiteralPath $source).Hash -eq $sourceHash) 'Sharing violation preserves source'
            Require ((Get-FileHash -LiteralPath $destination).Hash -eq $outputHash) 'Sharing violation preserves output'
        }
        'device-output' {
            Payload $source 513
            $r = Run-Copy @($source, 'NUL')
            Rejected $r
            Require ($r.stderr.Contains('regular file')) 'Non-file output is refused'
        }
        'large-file' {
            $length = 4294967313L
            $stream = [IO.File]::Open($source, [IO.FileMode]::Create)
            try {
                $stream.SetLength($length)
                $marker = [byte[]]::new(17)
                [Random]::new(1701).NextBytes($marker)
                foreach ($offset in @(0L, 2147483632L, 4294967280L, 4294967296L)) {
                    $stream.Position = $offset
                    $stream.Write($marker)
                }
            } finally { $stream.Dispose() }
            Match-Copy $source $destination (Run-Copy @($source, $destination))
        }
        'raw-device' {
            . (Join-Path $PSScriptRoot 'New-RawCopyIso.ps1')
            $iso = Fixture 'fixture.iso'
            New-RawCopyIso $iso
            $hash = (Get-FileHash -LiteralPath $iso).Hash
            $mounted = $iso
            Mount-DiskImage -ImagePath $iso -StorageType ISO -NoDriveLetter -PassThru | Out-Null
            $diskImage = Get-DiskImage -ImagePath $iso
            Require ($diskImage.Attached -and $diskImage.DevicePath -match '^\\\\\.\\CDROM\d+$') 'Mounted owned ISO exposes a CDROM raw device'
            $receipt.device = @{ image = $iso; path = $diskImage.DevicePath; imageSha256 = $hash; bytes = (Get-Item -LiteralPath $iso).Length }
            $r = Run-Copy @($diskImage.DevicePath, $destination)
            Match-Copy $iso $destination $r
            Require ((Get-FileHash -LiteralPath $iso).Hash -eq $hash) 'Mounted source unchanged'
        }
        { $_ -in @('read-error', 'short-read', 'premature-eof', 'zero-read', 'short-write', 'flush-error', 'close-output', 'close-input') } {
            Payload $source 1048593
            $receipt.faultExecutableSha256 = (Get-FileHash -LiteralPath $FaultExecutable).Hash
            $r = Run-Copy @($source, $destination) $Case
            if ($Case -eq 'short-read') {
                Match-Copy $source $destination $r
            } else {
                Rejected $r
                Require ($r.stderr.Contains('Copy incomplete:')) 'Partial-output diagnostic is explicit'
                $expected = switch ($Case) {
                    'short-write' { 17 }
                    { $_ -in @('read-error', 'premature-eof', 'zero-read') } { 1048576 }
                    default { 1048593 }
                }
                Require ((Get-Item -LiteralPath $destination).Length -eq $expected) "Actual accepted-output size: $expected"
            }
        }
        default { throw "Unknown case: $Case" }
    }
    $receipt.status = 'passed'
} catch {
    $receipt.status = 'failed'
    $receipt.error = $_.ToString()
    throw
} finally {
    try {
        if ($lock) { $lock.Dispose() }
        if ($mounted) {
            $state = Get-DiskImage -ImagePath $mounted
            if ($state.Attached) { Dismount-DiskImage -ImagePath $mounted | Out-Null }
            if ((Get-DiskImage -ImagePath $mounted).Attached) { throw 'Owned ISO remains attached' }
            $receipt.detached = $true
        }
        # Delete only the explicitly registered fixture files in this unique
        # owned directory. No recursive removal or disk-number-based cleanup.
        foreach ($path in $files) {
            if ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($path)) -ne $media) { throw 'Cleanup escaped owned directory' }
            if (Test-Path -LiteralPath $path) {
                [IO.File]::SetAttributes($path, [IO.FileAttributes]::Normal)
                Remove-Item -LiteralPath $path -Force
            }
            if (Test-Path -LiteralPath $path) { throw "Fixture remains: $path" }
        }
        Remove-Item -LiteralPath $media
        $receipt.mediaDeleted = -not (Test-Path -LiteralPath $media)
    } catch {
        $receipt.status = 'failed'
        $receipt.cleanupError = $_.ToString()
        throw
    } finally {
        $receipt.finishedUtc = [DateTime]::UtcNow.ToString('o')
        $receipt | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $evidence 'result.json')
    }
}
Write-Output "$Case passed; $($receipt.invocations.Count) invocations; media deleted. Evidence: $evidence"

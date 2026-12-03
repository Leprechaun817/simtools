param([string]$BuildRoot = 'D:\GitHub\simtools\bld\winlibs-x64\rawcopy')
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$source = Split-Path $PSScriptRoot -Parent
$repo = [IO.Path]::GetFullPath((Join-Path $source '..\..'))
$expected = 'AAF9B751540714E1055AB41F0BAB7FCFD9E21775BCCAD334D0253EEB6849EB16'
$report = [ordered]@{ status = 'passed'; recordedUtc = [DateTime]::UtcNow.ToString('o')
    scope = 'RawCopy Windows x64 ordinary files and owned mounted-ISO raw CD input'
    head = (& git -C $repo rev-parse HEAD).Trim(); tools = @(); sources = @(); copies = @(); suites = @()
    baselineSelfCopy = 'not-run: automatic review rejected the original destructive demonstration'
    gitDelivery = 'not requested; no staging, commit or push' }
if ($LASTEXITCODE -ne 0) { throw 'Cannot identify repository revision' }
foreach ($tool in @(
    @{path='C:\gcc-winlibs-x86_64\bin\gcc.exe'; arguments=@('--version')},
    @{path='C:\Program Files\CMake\bin\cmake.exe'; arguments=@('--version')},
    @{path='C:\Program Files\CMake\bin\ctest.exe'; arguments=@('--version')},
    @{path='C:\gcc-winlibs-x86_64\bin\ninja.exe'; arguments=@('--version')},
    @{path='C:\gcc-winlibs-x86_64\bin\objdump.exe'; arguments=@('--version')}
)) {
    $version = @(& $tool.path @($tool.arguments))
    if ($LASTEXITCODE -ne 0) { throw "Tool verification failed: $($tool.path)" }
    $report.tools += @{ path = $tool.path; version = $version[0]; sha256 = (Get-FileHash -LiteralPath $tool.path).Hash }
}
$report.tools += @{ path = (Join-Path $PSHOME 'pwsh.exe'); version = $PSVersionTable.PSVersion.ToString()
    sha256 = (Get-FileHash -LiteralPath (Join-Path $PSHOME 'pwsh.exe')).Hash }
$report.host = @{ version = [Environment]::OSVersion.VersionString
    mediaVolume = (Get-Volume -DriveLetter G | Select-Object DriveLetter,FileSystem,FileSystemLabel) }
foreach ($path in @((Join-Path $BuildRoot 'bin\RawCopy.exe'), (Join-Path $source 'RawCopy.exe'),
        (Join-Path $repo 'bld\install\winlibs-x64\bin\RawCopy.exe'))) {
    $hash = (Get-FileHash -LiteralPath $path).Hash
    if ($hash -ne $expected) { throw "Unexpected binary: $path" }
    $report.copies += @{ path = $path; bytes = (Get-Item -LiteralPath $path).Length; sha256 = $hash }
}
$suiteExpected = @{ checks = 25; 'deployed-installed' = 6; 'deployed-utility' = 6 }
$faultHash = (Get-FileHash -LiteralPath (Join-Path $BuildRoot 'tests\rawcopy_fault.exe')).Hash
$report.faultExecutableSha256 = $faultHash
foreach ($suite in @('checks','deployed-installed','deployed-utility')) {
    $selected = @()
    $invocations = 0
    foreach ($file in Get-ChildItem -LiteralPath (Join-Path $BuildRoot $suite) -Filter result.json -File -Recurse) {
        $result = Get-Content -LiteralPath $file.FullName -Raw | ConvertFrom-Json
        if ($result.status -ne 'passed' -or -not $result.mediaDeleted -or $result.executableSha256 -ne $expected) {
            throw "Unqualified receipt: $($file.FullName)"
        }
        if (Test-Path -LiteralPath $result.media) { throw "Media remains: $($result.media)" }
        if ($result.PSObject.Properties['faultExecutableSha256'] -and $result.faultExecutableSha256 -ne $faultHash) {
            throw 'Fault harness identity changed'
        }
        $invocations += $result.invocations.Count
        $selected += @{ case = $result.case; receipt = $file.FullName; sha256 = (Get-FileHash -LiteralPath $file.FullName).Hash }
    }
    if ($selected.Count -ne $suiteExpected[$suite] -or @($selected.case | Sort-Object -Unique).Count -ne $selected.Count) {
        throw "Unexpected or duplicate suite receipts: $suite"
    }
    $report.suites += @{ name = $suite; groups = $selected.Count; invocations = $invocations; receipts = $selected }
}
$snapshot = Join-Path $BuildRoot 'source-snapshot'
New-Item -ItemType Directory -Path $snapshot -Force | Out-Null
$sourcePaths = @(& rg --files $source)
if ($LASTEXITCODE -ne 0) { throw 'Source inventory failed' }
foreach ($path in $sourcePaths) {
    $relative = [IO.Path]::GetRelativePath($source, $path)
    $target = Join-Path $snapshot $relative
    New-Item -ItemType Directory -Path (Split-Path $target -Parent) -Force | Out-Null
    Copy-Item -LiteralPath $path -Destination $target
    $hash = (Get-FileHash -LiteralPath $path).Hash
    if ((Get-FileHash -LiteralPath $target).Hash -ne $hash) { throw 'Source snapshot mismatch' }
    $report.sources += @{ path = $relative; sha256 = $hash }
}
$imports = @(Select-String -LiteralPath (Join-Path $BuildRoot 'pe-imports.txt') -Pattern 'DLL Name: (.+)' |
    ForEach-Object { $_.Matches[0].Groups[1].Value.Trim() })
if (($imports -join ',') -ne 'KERNEL32.dll,msvcrt.dll') { throw 'Unexpected runtime imports' }
$report.imports = $imports
$report.installedDocuments = @()
foreach ($name in @('RawCopy.txt','README.cmake.md','windows-gcc-validation.md')) {
    $hash = (Get-FileHash -LiteralPath (Join-Path $source $name)).Hash
    $installed = Join-Path $repo "bld\install\winlibs-x64\share\doc\rawcopy\$name"
    if ((Get-FileHash -LiteralPath $installed).Hash -ne $hash) { throw "Installed document differs: $name" }
    $report.installedDocuments += @{ path = $installed; sha256 = $hash }
}
$report.mediaAudit = @{ root = 'G:\SimtoolsRawCopyTests'; remainingEntries = @(Get-ChildItem -LiteralPath 'G:\SimtoolsRawCopyTests' -Force).Count }
if ($report.mediaAudit.remainingEntries -ne 0) { throw 'RawCopy test root is not empty' }
$report.baseline = @{ sourceSha256 = (Get-FileHash -LiteralPath (Join-Path $BuildRoot 'baseline\RawCopy.c')).Hash
    buildLog = 'baseline/build.log'; warningCount = @(Select-String -LiteralPath (Join-Path $BuildRoot 'baseline\build.log') -Pattern 'warning:').Count }
$report.build = @{ log = 'build-01.log'; warnings = @(Select-String -LiteralPath (Join-Path $BuildRoot 'build-01.log') -Pattern 'warning:').Count
    ctestLogs = @('ctest-01.log','ctest-large.log'); jobs = 1 }
$report.sourceLineEndings = 'RawCopy.c retains tracked CRLF; per-file Git whitespace check recognizes cr-at-eol; repository configuration unchanged'
if ($report.build.warnings -ne 0) { throw 'Build has unresolved warnings' }
$report | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath (Join-Path $BuildRoot 'qualification.json')
$report.suites | Select-Object name,groups,invocations | Format-Table
Write-Output "Qualification recorded; binary $expected; media root empty."

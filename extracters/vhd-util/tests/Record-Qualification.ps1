param(
    [string]$BuildRoot='D:\GitHub\simtools\bld\winlibs-x64\vhd-util',
    [string]$InstallRoot='D:\GitHub\simtools\bld\install\winlibs-x64'
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$sourceRoot=Split-Path $PSScriptRoot
$repoRoot=[IO.Path]::GetFullPath((Join-Path $sourceRoot '..\..'))
$libraryRoot=Join-Path (Split-Path $sourceRoot) 'libvhd'
$expected='1047BCFFF1F95B3682532D58694EB33B8A7BCF770A4AB3FF957018892F9F234C'
function Require([bool]$Condition,[string]$Message) {if(-not $Condition){throw $Message}}
function Identity([string]$Path) {
    $item=Get-Item -LiteralPath $Path
    return [ordered]@{path=$item.FullName;bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $Path).Hash}
}
function Tool([string]$Path,[string[]]$Arguments) {
    $record=Identity $Path
    $record.version=(& $Path @Arguments 2>&1|Out-String).Trim()
    Require ($LASTEXITCODE -eq 0) "Version command failed: $Path"
    return $record
}
$copies=@()
foreach($path in @("$BuildRoot\bin\vhd-util.exe","$sourceRoot\vhd-util.exe","$InstallRoot\bin\vhd-util.exe")) {
    $copy=Identity $path
    Require ($copy.sha256 -eq $expected) "Qualified binary changed: $path"
    $copies+=$copy
}
$fixture=Identity "$BuildRoot\tests\vhd-fixture.exe"
$tools=[ordered]@{
    powershell=Tool 'C:\Program Files\PowerShell\7\pwsh.exe' @('--version')
    gcc=Tool 'C:\gcc-winlibs-x86_64\bin\gcc.exe' @('--version')
    cmake=Tool 'C:\Program Files\CMake\bin\cmake.exe' @('--version')
    ctest=Tool 'C:\Program Files\CMake\bin\ctest.exe' @('--version')
    ninja=Tool 'C:\gcc-winlibs-x86_64\bin\ninja.exe' @('--version')
    objdump=Tool 'C:\gcc-winlibs-x86_64\bin\objdump.exe' @('--version')
    qemuImg=Tool 'G:\Program_Files\Virtual_OS_Museum\virtual_os_museum-2026.08.26-full\apps\qemu\qemu-windows-x86_64\qemu-img.exe' @('--version')
}
$imports=@(Select-String -LiteralPath "$BuildRoot\pe-imports.txt" -Pattern 'DLL Name:\s*(.+)' |
    ForEach-Object {$_.Matches[0].Groups[1].Value.Trim()} | Sort-Object)
Require (($imports -join ',') -eq 'KERNEL32.dll,msvcrt.dll,RPCRT4.dll') 'Unexpected runtime dependency'
Require (@(Select-String -LiteralPath "$BuildRoot\build-final.log" -Pattern 'warning:|error:').Count -eq 0) 'Final build has compiler diagnostics'
Require ((Get-Content "$BuildRoot\ctest-final.log" -Raw).Contains('100% tests passed out of 26')) 'Final CTest suite did not pass'

$groups=@();$allReceipts=@()
foreach($run in @(@{name='checks';expected=26;commands=277},
                 @{name='deployed-installed';expected=6;commands=79},
                 @{name='deployed-utility';expected=6;commands=79})) {
    $records=@()
    foreach($path in (rg --files --no-ignore "$BuildRoot\$($run.name)" -g result.json)) {
        $r=Get-Content -LiteralPath $path -Raw|ConvertFrom-Json
        Require ($r.mediaDeleted -and -not(Test-Path -LiteralPath $r.media)) "Media not deleted: $path"
        $allReceipts+=@{path=$path;case=$r.case;status=$r.status;mediaDeleted=$r.mediaDeleted}
        if($r.status -ne 'passed' -or $r.executableSha256 -ne $expected){continue}
        Require ($r.fixtureSha256 -eq $fixture.sha256) 'Test helper identity mismatch'
        Require ($r.qemuImgSha256 -eq $tools.qemuImg.sha256) 'Independent QEMU identity mismatch'
        Require (@($r.invocations|Where-Object {$_.exitCode -lt 0}).Count -eq 0) 'A qualified command terminated with an exception status'
        $item=Identity $path
        $item.case=$r.case;$item.invocations=$r.invocations.Count;$item.mediaDeleted=$r.mediaDeleted
        $records+=$item
    }
    Require ($records.Count -eq $run.expected) "Wrong qualified group count: $($run.name)"
    Require (@($records.case|Select-Object -Unique).Count -eq $run.expected) 'Duplicate qualified case'
    $count=($records|ForEach-Object {$_.invocations}|Measure-Object -Sum).Sum
    Require ($count -eq $run.commands) 'Invocation count changed'
    $groups+=@{name=$run.name;groups=$records.Count;invocations=$count;receipts=$records}
}
Require (@(Get-ChildItem -LiteralPath G:\SimtoolsVhdUtilTests -Force).Count -eq 0) 'Temporary media root is not empty'

$snapshot=Join-Path $BuildRoot 'source-snapshot'
$sources=@()
foreach($directory in @($sourceRoot,$libraryRoot)) {
    foreach($path in (rg --files $directory)) {
        if([IO.Path]::GetFileName($path) -eq 'vhd-util'){continue} # Supplied historical Linux executable.
        $rel=[IO.Path]::GetRelativePath($repoRoot,$path)
        $dest=Join-Path $snapshot $rel
        New-Item -ItemType Directory -Path (Split-Path $dest) -Force|Out-Null
        Copy-Item -LiteralPath $path -Destination $dest
        $item=Identity $path
        Require ((Get-FileHash -LiteralPath $dest).Hash -eq $item.sha256) 'Source snapshot differs'
        $item.repositoryPath=$rel;$item.snapshot=$dest;$sources+=$item
    }
}
$docs=@()
foreach($name in @('README','INSTALL','COPYING','README.cmake.md','windows-gcc-validation.md')) {
    $path=Join-Path "$InstallRoot\share\doc\vhd-util" $name
    Require ((Get-FileHash $path).Hash -eq (Get-FileHash (Join-Path $sourceRoot $name)).Hash) 'Installed documentation differs'
    $docs+=Identity $path
}
$baseline=@(rg --files --no-ignore "$BuildRoot\baseline"|ForEach-Object {Identity $_})
$evidence=@(rg --files --no-ignore $BuildRoot -g '*.log' -g 'pe-imports.txt' -g 'compile_commands.json' -g 'CMakeCache.txt' -g '*stdout.txt' -g '*stderr.txt' -g result.json |
    Where-Object {$_ -notlike '*\source-snapshot\*'} | ForEach-Object {Identity $_})
$os=Get-CimInstance Win32_OperatingSystem
$manifest=[ordered]@{
    status='passed';qualifiedLocalDate='2026-11-17';recordedUtc=[DateTime]::UtcNow.ToString('o')
    repository=$repoRoot;revision=(& git -C $repoRoot rev-parse HEAD).Trim()
    host=@{caption=$os.Caption;version=$os.Version;build=$os.BuildNumber;architecture=$os.OSArchitecture}
    tools=$tools;executables=$copies;testOnlyFixture=$fixture;imports=$imports
    build=@{standard='gnu99';flags='-O2 -DNDEBUG -D_FILE_OFFSET_BITS=64 -Wall -Wextra -Wformat=2';jobs=1;warnings=0}
    qualifiedGroups=38;qualifiedInvocations=435;runs=$groups
    sources=$sources;installedDocumentation=$docs;baseline=$baseline;evidence=$evidence
    policies=@((Identity "$repoRoot\AGENTS.md"),(Identity "$repoRoot\WINDOWS-BUILD-WORKFLOW.md"))
    allReceipts=$allReceipts;allRecordedMediaDeleted=$true;remainingMedia=0
    limits=@('Dynamic shrink remains unimplemented and refuses with rollback.',
        'Windows VHD API evidence is metadata acceptance only; no attach/mount/guest was run.',
        'Dynamic END recovery differs in 16 bytes of unreferenced alignment padding; logical contents and active metadata match.',
        'QEMU sparse host containers need byte-identical ordinary-file copies for this Windows native metadata probe.',
        'No Linux, LVM scan, VHDX, raw-device/raw-parent, arbitrary-corruption, full-capacity-range, or power-loss qualification.')
}
$manifest|ConvertTo-Json -Depth 14|Set-Content -LiteralPath "$BuildRoot\qualification.json"
Write-Output 'Qualification: passed; 38 groups / 435 invocations; 3 identical executable copies; no temporary media'
Get-FileHash -LiteralPath "$BuildRoot\qualification.json"|Select-Object Path,Hash

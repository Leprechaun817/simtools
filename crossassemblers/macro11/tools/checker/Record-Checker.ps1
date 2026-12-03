[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$repo = (Get-Item -LiteralPath "$PSScriptRoot/../../../..").FullName
$macro = "$repo/crossassemblers/macro11"
$build = "$repo/bld/winlibs-x64/checker"
$media = 'G:\SimtoolsConverterTests\checker'
$objdump = 'C:\gcc-winlibs-x86_64\bin\objdump.exe'

function Identity([string]$Path) {
    $f = Get-Item -LiteralPath $Path
    [ordered]@{path=$f.FullName; bytes=$f.Length; sha256=(Get-FileHash -LiteralPath $f.FullName).Hash}
}
function Check-File($Recorded, [string]$Path) {
    $actual = Identity $Path
    if ($actual.path -ne $Recorded.path -or $actual.sha256 -ne $Recorded.sha256) {
        throw "Recorded file differs: $Path"
    }
}
function Get-Imports([string]$Path) {
    & $objdump -p $Path | Select-String 'DLL Name:\s*(\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }
}

$cache = @{}
foreach ($line in Get-Content -LiteralPath "$build/CMakeCache.txt") {
    if ($line -match '^(\w+):\w+=(.*)$') { $cache[$Matches[1]] = $Matches[2] }
}
$install = $cache.CMAKE_INSTALL_PREFIX
$perl = Identity $cache.PERL_EXECUTABLE
$python = Identity $cache.Python3_EXECUTABLE
$source = Identity "$macro/tools/checker.pl"
$authorityFile = "$repo/bld/winlibs-x64/crossassemblers/qualification.json"
$authority = Get-Content -Raw -LiteralPath $authorityFile | ConvertFrom-Json
if ($authority.status -ne 'passed') { throw 'Missing assembler qualification' }
$dumper = Identity "$macro/dumpobj.exe"
$assembler = Identity "$macro/macro11.exe"
$priorDump = $authority.dumpobj.copies | Where-Object path -eq $dumper.path
$priorAsm = ($authority.results | Where-Object utility -eq macro11).copies | Where-Object role -eq utility
Check-File $priorDump $dumper.path
Check-File $priorAsm.executable $assembler.path
$fixtures = foreach ($name in 'test-complex-reloc.mac','test-complex-reloc.objd.ok') {
    $fixture = Identity "$macro/tests/$name"
    Check-File ($authority.macro11Fixtures | Where-Object path -eq $fixture.path) $fixture.path
    $fixture
}

$copies = [ordered]@{build="$build/bin"; installed="$install/bin"; utility="$macro/tools"}
$caseNames = $null
$runs = foreach ($role in $copies.Keys) {
    $folder = $copies[$role]
    $script = Identity "$folder/checker.pl"
    $helper = if ($role -eq 'utility') { $dumper } else { Identity "$folder/dumpobj.exe" }
    if ($script.sha256 -ne $source.sha256 -or $helper.sha256 -ne $dumper.sha256) {
        throw "Mismatched deployment for $role"
    }
    $latest = Get-ChildItem -File -Recurse -Filter result.json -LiteralPath "$build/checks/$role" |
        Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
    $r = Get-Content -Raw -LiteralPath $latest.FullName | ConvertFrom-Json
    Check-File $r.executable $script.path
    Check-File $r.interpreter $perl.path
    Check-File $r.python $python.path
    Check-File $r.runner "$repo/converters/support/check_converter.py"
    Check-File $r.tests "$PSScriptRoot/checks.py"
    $names = @($r.cases.case | Sort-Object)
    if ($r.status -ne 'passed' -or $r.failures.Count -or !$names.Count -or
        ($null -ne $caseNames -and (Compare-Object $caseNames $names))) { throw "Incomplete suite for $role" }
    $caseNames = $names
    $calls = 0
    $standalone = 0
    $external = 0
    foreach ($case in $r.cases) {
        if (!$case.mediaDeleted -or (Split-Path -Parent $case.directory) -ne $media -or
            (Test-Path -LiteralPath $case.directory)) { throw "Unverified cleanup: $($case.directory)" }
        foreach ($call in $case.commands) {
            if ($call.argv[0] -ne $perl.path -or $call.argv[1] -ne $script.path) { throw 'Wrong script invocation' }
            $calls++
        }
        foreach ($call in $case.standalone) {
            if ($call.argv[0] -ne $perl.path -or (Split-Path -Parent (Split-Path -Parent $call.argv[1])) -ne $case.directory) {
                throw 'Wrong standalone script invocation'
            }
            $standalone++
        }
        foreach ($cmp in $case.comparisons) {
            if ($cmp.sha256 -ne $cmp.expected) { throw "Comparison failed: $($cmp.file)" }
        }
        foreach ($call in $case.external) {
            $exe = Identity $call.argv[0]
            if ($exe.path -notin $assembler.path,$dumper.path -or $exe.sha256 -ne $call.sha256 -or $call.exitCode) {
                throw "Wrong fixture tool: $($exe.path)"
            }
            $external++
        }
    }
    if ($calls -ne $r.invocations -or !$calls -or !$standalone) { throw "Missing invocations for $role" }
    [ordered]@{role=$role; script=$script; dumpobj=$helper; receipt=(Identity $latest.FullName);
        groups=$names.Count; checkerInvocations=$calls; standaloneInvocations=$standalone; fixtureToolInvocations=$external}
}
if (@(Get-ChildItem -LiteralPath $media -Force).Count) { throw "Leftover data in $media" }
$doc = Identity "$install/share/doc/checker/README.windows.md"
if ($doc.sha256 -ne (Identity "$PSScriptRoot/README.windows.md").sha256) { throw 'Installed guide differs' }
$perlVersion = & $cache.CMAKE_COMMAND -E env LC_ALL=C $perl.path -e 'print $^V'
$pyVersion = & $python.path --version
$perlImports = @(Get-Imports $perl.path)
$coreName = @($perlImports | Where-Object { $_ -match '^perl\d+\.dll$' })
if ($coreName.Count -ne 1) { throw "Review Strawberry Perl imports: $perlImports" }
$perlBin = Split-Path -Parent $perl.path
$core = Identity (Join-Path $perlBin $coreName[0])
$coreImports = @(Get-Imports $core.path)
$localDlls = @(foreach ($name in $coreImports) {
    $dll = Join-Path $perlBin $name
    if (Test-Path -LiteralPath $dll -PathType Leaf) { Identity $dll }
})
$dumpImports = @(Get-Imports $dumper.path)
if (Compare-Object $authority.dumpobj.imports $dumpImports) { throw 'Decoder imports differ' }
$tools = foreach ($p in $cache.CMAKE_COMMAND,$cache.CMAKE_CTEST_COMMAND,$cache.CMAKE_MAKE_PROGRAM,$objdump) {
    [ordered]@{file=(Identity $p); version=@(& $p --version)[0]}
}
$tracked = @($source) + @(Get-ChildItem -LiteralPath $PSScriptRoot -File | ForEach-Object { Identity $_.FullName })
$logs = foreach ($name in 'configure.log','build-final.log','ctest-final.log','install.log','CMakeCache.txt','install_manifest.txt') {
    Identity "$build/$name"
}
foreach ($optional in 'powershell-usage.log','native-runner-regression.log') {
    if (Test-Path -LiteralPath "$build/$optional") { $logs += Identity "$build/$optional" }
}
$baseline = @(if (Test-Path -LiteralPath "$build/baseline") {
    Get-ChildItem -File -LiteralPath "$build/baseline" | ForEach-Object { Identity $_.FullName }
})
$proof = [ordered]@{utility='checker.pl'; status='passed'; utc=[DateTimeOffset]::UtcNow.ToString('o');
    revision=(& git -C $repo rev-parse HEAD); platform=[Environment]::OSVersion.VersionString; copies=$runs; cases=$caseNames;
    perl=@{file=$perl; version=$perlVersion; imports=$perlImports; core=$core; coreImports=$coreImports; localCoreDependencies=$localDlls};
    testPython=@{file=$python; version=$pyVersion}; powershell=@{file=(Identity (Get-Process -Id $PID).Path); version=$PSVersionTable.PSVersion.ToString()};
    tools=$tools; dumpobjImports=$dumpImports; assembler=$assembler; assemblerQualification=(Identity $authorityFile); fixtures=$fixtures;
    sources=$tracked; sharedRunner=(Identity "$repo/converters/support/check_converter.py"); externalRunner=(Identity "$repo/converters/support/prom_checks.py");
    installedGuide=$doc; logs=$logs; baseline=$baseline; mediaRoot=$media; remainingMedia=0}
$history = [IO.Directory]::CreateDirectory("$build/qualifications").FullName
$id = [guid]::NewGuid().ToString('N')
$data = ($proof | ConvertTo-Json -Depth 10) + [Environment]::NewLine
[IO.File]::WriteAllText("$history/$id.json", $data)
[IO.File]::WriteAllText("$build/$id.tmp", $data)
[IO.File]::Move("$build/$id.tmp", "$build/qualification.json", $true)
$runs | ForEach-Object { "$($_.role): $($_.groups) groups, $($_.checkerInvocations) deployed and $($_.standaloneInvocations) standalone invocations" }
"Checker SHA-256 $($source.sha256). G: temporary entries remaining 0."

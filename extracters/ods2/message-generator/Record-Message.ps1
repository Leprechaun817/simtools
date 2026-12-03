#requires -Version 7.0
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:LC_ALL = 'C'
$ods = (Get-Item -LiteralPath "$PSScriptRoot/..").FullName
$repo = (Get-Item -LiteralPath "$ods/../..").FullName
$build = "$repo/bld/winlibs-x64/ods2-message"
$parent = "$repo/bld/winlibs-x64/ods2"
$media = 'G:\SimtoolsConverterTests\message'
$cache = @{}
foreach ($line in Get-Content -LiteralPath "$build/CMakeCache.txt") {
    if ($line -match '^(\w+):\w+=(.*)$') { $cache[$Matches[1]] = $Matches[2] }
}
$install = $cache.CMAKE_INSTALL_PREFIX
$objdump = Join-Path (Split-Path -Parent $cache.CMAKE_C_COMPILER) 'objdump.exe'
function Identity([string]$Name) {
    $file = Get-Item -LiteralPath $Name
    [ordered]@{path=$file.FullName; bytes=$file.Length; sha256=(Get-FileHash -LiteralPath $file.FullName).Hash}
}
function Assert-Recorded($Record, [string]$Name) {
    $f = Identity $Name
    if ($f.sha256 -ne $Record.sha256 -or $f.path -ne $Record.path) { throw "File differs: $Name" }
}
function Imports([string]$Name) {
    & $objdump -p $Name | Select-String 'DLL Name:\s*(\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }
}
function Check-Cleanup([string]$Dir, [string]$Root, [bool]$Verified) {
    if (!$Verified -or (Split-Path -Parent $Dir) -ne $Root -or (Test-Path -LiteralPath $Dir)) {
        throw "Cleanup not verified for $Dir"
    }
}
$source = Identity "$ods/message"
$catalog = Identity "$build/catalog/messages.mdf"
$perl = Identity $cache.PERL_EXECUTABLE
$python = Identity $cache.Python3_EXECUTABLE
$consumer = Identity "$ods/ods2.exe"
$writer = Identity "$ods/genmsg.exe"
$roles = [ordered]@{build="$build/bin";installed="$install/bin";utility=$ods}
$caseNames = $null
$runs = foreach ($role in $roles.Keys) {
    $script = Identity "$($roles[$role])/message"
    $bin = if ($role -eq 'build') { "$parent/bin" } else { $roles[$role] }
    $mdf = Identity "$bin/ods2_en_us.mdf"
    $exe = Identity "$bin/ods2.exe"
    $gen = Identity "$bin/genmsg.exe"
    if ($script.sha256 -ne $source.sha256 -or $mdf.sha256 -ne $catalog.sha256 -or
        $exe.sha256 -ne $consumer.sha256 -or $gen.sha256 -ne $writer.sha256) { throw "Products differ for $role" }
    $latest = Get-ChildItem -Recurse -File -LiteralPath "$build/checks/$role" -Filter result.json |
        Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
    $r = Get-Content -Raw -LiteralPath $latest.FullName | ConvertFrom-Json
    Assert-Recorded $r.executable $script.path
    Assert-Recorded $r.tests "$PSScriptRoot/checks.py"
    Assert-Recorded $r.runner "$repo/converters/support/check_converter.py"
    Assert-Recorded $r.python $python.path
    Assert-Recorded $r.interpreter $perl.path
    $names = @($r.cases.case | Sort-Object)
    if ($r.status -ne 'passed' -or $r.failures.Count -or $names.Count -ne 7 -or
        ($null -ne $caseNames -and (Compare-Object $caseNames $names))) { throw "Incomplete suite for $role" }
    $caseNames = $names
    $calls = 0
    $external = 0
    foreach ($case in $r.cases) {
        Check-Cleanup $case.directory $media $case.mediaDeleted
        foreach ($call in $case.commands) {
            if ($call.argv[0] -ne $perl.path -or $call.argv[1] -ne $script.path) { throw 'Wrong generator' }
            $calls++
        }
        foreach ($call in $case.external) {
            if ($call.exitCode -ne 0) { throw "Failed external tool: $($call.argv[0])" }
            if ($call.argv[0] -in $exe.path,$gen.path,$cache.CMAKE_C_COMPILER.Replace('/','\')) {
                if ((Identity $call.argv[0]).sha256 -ne $call.sha256) { throw "Changed external tool: $($call.argv[0])" }
            } elseif ($call.argv[0] -ne (Join-Path $case.directory 'table-writer.exe')) { throw 'Unexpected tool' }
            $external++
        }
        foreach ($cmp in $case.comparisons) { if ($cmp.sha256 -ne $cmp.expected) { throw "Mismatch: $($cmp.file)" } }
    }
    if ($calls -ne $r.invocations -or $calls -ne 34 -or $external -ne 8) { throw "Missing checks for $role" }
    [ordered]@{role=$role; script=$script; ods2=$exe; genmsg=$gen; catalog=$mdf; groups=$names.Count;
        scriptInvocations=$calls; externalInvocations=$external; receipt=(Identity $latest.FullName)}
}

$junit = Get-Item -LiteralPath "$build/ods2-final.xml"
$suite = ([xml](Get-Content -Raw -LiteralPath $junit.FullName)).testsuite
if ($suite.tests -ne '14' -or $suite.failures -ne '0' -or $suite.skipped -ne '0' -or $suite.disabled -ne '0') {
    throw 'ODS2 regression suite incomplete'
}
$nativeRuns = foreach ($test in $suite.testcase) {
    $name = $test.name -replace '^ods2\.',''
    $candidate = Get-ChildItem -Directory -LiteralPath "$parent/checks" -Filter "$name-*" |
        Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
    $path = Join-Path $candidate.FullName receipt.json
    $r = Get-Content -Raw -LiteralPath $path | ConvertFrom-Json
    if (!$r.passed -or $r.case -ne $name -or $r.executableSha256 -ne $consumer.sha256 -or
        $r.testScriptSha256 -ne (Identity "$ods/tests/Check-Ods2.ps1").sha256 -or
        $r.completedUtc -gt $junit.LastWriteTimeUtc.AddSeconds(2) -or
        $r.startedUtc -lt $junit.LastWriteTimeUtc.AddSeconds(-[int]$suite.time - 10)) { throw "Wrong ODS2 run: $name" }
    Check-Cleanup $r.mediaDirectory 'G:\SimtoolsOds2Tests' $r.cleanupVerified
    Identity $path
}
foreach ($root in $media,'G:\SimtoolsOds2Tests') {
    if (@(Get-ChildItem -Force -LiteralPath $root).Count) { throw "Unaccounted temporary files in $root" }
}
$inputs = foreach ($name in 'en_us.msg','vms_messages_en_us.msg','vms_msgdefs.h','vms_msgdump.en_us.msg') {
    $f = Identity "$ods/$name"
    $copy = Identity "$install/share/ods2/message/$name"
    if ($f.sha256 -ne $copy.sha256) { throw "Installed input differs: $name" }
    @{source=$f; installed=$copy}
}
$guide = Identity "$install/share/doc/ods2-message/README.windows.md"
if ($guide.sha256 -ne (Identity "$PSScriptRoot/README.windows.md").sha256) { throw 'Installed guide differs' }
$perlModules = & $perl.path -MFile::Temp -MFile::Basename -MIO::Handle -MGetopt::Std -e 'print "$INC{$_}\n" for qw(File/Temp.pm File/Basename.pm IO/Handle.pm Getopt/Std.pm)'
$perlImports = @(Imports $perl.path)
$coreName = @($perlImports | Where-Object { $_ -match '^perl\d+\.dll$' })
if ($coreName.Count -ne 1) { throw 'Check the current Perl core DLL' }
$core = Identity (Join-Path (Split-Path -Parent $perl.path) $coreName[0])
$tools = foreach ($p in $cache.CMAKE_C_COMPILER,$cache.CMAKE_COMMAND,$cache.CMAKE_CTEST_COMMAND,$cache.CMAKE_MAKE_PROGRAM,$objdump) {
    @{file=(Identity $p); version=@(& $p --version)[0]}
}
$sources = @($source) + @(Get-ChildItem -File -LiteralPath $PSScriptRoot | ForEach-Object { Identity $_.FullName })
foreach ($p in 'genmsg.c','sysmsg.h','sysmsg.c','stsdef.h','ssdef.h','ssdef.msg','default.md','tests/Check-Ods2.ps1') {
    $sources += Identity "$ods/$p"
}
$logs = @(Get-ChildItem -File -LiteralPath $build | Where-Object { $_.Extension -in '.log','.xml' } |
    ForEach-Object { Identity $_.FullName })
foreach ($p in 'compile_commands.json','CMakeCache.txt','install_manifest.txt') { $logs += Identity "$build/$p" }
$example = @(if (Test-Path -LiteralPath "$build/custom-preset.log") {
    foreach ($p in 'custom language.msg','verify.cmd','custom build/CMakeCache.txt','custom build/catalog/messages.mdf') {
        Identity "$build/custom-preset/$p"
    }
})
$baseline = @(Get-ChildItem -File -LiteralPath "$build/baseline" | ForEach-Object { Identity $_.FullName })
$proof = [ordered]@{utility='ODS2 message'; status='passed'; utc=[DateTimeOffset]::UtcNow.ToString('o');
    revision=(& git -C $repo rev-parse HEAD); platform=[Environment]::OSVersion.VersionString; roles=$runs; cases=$caseNames;
    definitions=1464; facilities=22; messages=1378; translatedMessages=1379; englishMdf=$catalog;
    perl=@{file=$perl; version=(& $perl.path -e 'print $^V'); imports=$perlImports; core=$core; coreImports=@(Imports $core.path);
        modules=@($perlModules | ForEach-Object { Identity $_ })}; testPython=@{file=$python; version=(& $python.path --version)};
    powershell=@{file=(Identity (Get-Process -Id $PID).Path); version=$PSVersionTable.PSVersion.ToString()};
    tools=$tools; nativeImports=@{ods2=@(Imports $consumer.path); genmsg=@(Imports $writer.path)};
    catalogWriter=(Identity "$build/catalog_writer.exe"); writerImports=@(Imports "$build/catalog_writer.exe");
    messageTable=(Identity "$build/catalog/messages.mt"); inputs=$inputs; installedGuide=$guide; sources=$sources;
    runner=(Identity "$repo/converters/support/check_converter.py"); externalRunner=(Identity "$repo/converters/support/prom_checks.py");
    nativeRegression=$nativeRuns; initialClrFailure=(Identity "$build/ods2-regression-initial.xml");
    earlierOds2Qualification=(Identity "$parent/completion.json"); earlierProductHashes=(Identity "$parent/executable-and-data-hashes.json");
    baseline=$baseline; logs=$logs; customPresetExample=$example; gRoots=@($media,'G:\SimtoolsOds2Tests'); remainingMedia=0}
$id = [guid]::NewGuid().ToString('N')
$history = [IO.Directory]::CreateDirectory("$build/qualifications").FullName
$data = ($proof | ConvertTo-Json -Depth 12) + [Environment]::NewLine
[IO.File]::WriteAllText("$history/$id.json", $data)
[IO.File]::WriteAllText("$build/$id.tmp", $data)
[IO.File]::Move("$build/$id.tmp", "$build/qualification.json", $true)
$runs | ForEach-Object { "$($_.role): $($_.groups) groups, $($_.scriptInvocations) script calls, $($_.externalInvocations) native calls" }
"$($nativeRuns.Count) ODS2 cases passed. MDF $($catalog.bytes) bytes SHA-256 $($catalog.sha256)."

[CmdletBinding()]
param([Parameter(Mandatory)][string]$UtilityDirectory, [string]$ExecutableName)
$ErrorActionPreference = 'Stop'
$utility = Get-Item -LiteralPath $UtilityDirectory
$name = if ($ExecutableName) { $ExecutableName } else { $utility.Name }
$repo = & git -C $utility.FullName rev-parse --show-toplevel
if ($LASTEXITCODE) { throw "Cannot locate the checkout for $utility" }
$support = $PSScriptRoot
$build = Join-Path $repo "bld/winlibs-x64/$name"
$install = Join-Path $repo 'bld/install/winlibs-x64'
$media = "G:\SimtoolsConverterTests\$name"

function Identity([string]$path) {
    $item = Get-Item -LiteralPath $path
    [ordered]@{path=$item.FullName; bytes=$item.Length; sha256=(Get-FileHash -LiteralPath $item.FullName).Hash}
}
$copies = [ordered]@{build="$build/bin/$name.exe"; installed="$install/bin/$name.exe"; utility="$utility/$name.exe"}
$exe = Identity $copies.build
$tests = Identity "$utility/checks.py"
$runner = Identity "$support/check_converter.py"
$caseNames = $null
$summaries = foreach ($role in $copies.Keys) {
    $actual = Identity $copies[$role]
    if ($actual.sha256 -ne $exe.sha256) { throw "Deployment mismatch for $role" }
    $match = $null
    foreach ($file in (Get-ChildItem -LiteralPath "$build/checks/$role" -Filter result.json -Recurse -File | Sort-Object LastWriteTimeUtc)) {
        $result = Get-Content -Raw -LiteralPath $file.FullName | ConvertFrom-Json
        foreach ($case in $result.cases) {
            if (!$case.mediaDeleted -or [IO.Path]::GetDirectoryName($case.directory) -ne $media -or (Test-Path -LiteralPath $case.directory)) {
                throw "Media cleanup unverified in $file"
            }
        }
        if ($result.executable.sha256 -eq $exe.sha256 -and
            $result.executable.path -eq $actual.path -and $result.runner.sha256 -eq $runner.sha256 -and $result.tests.sha256 -eq $tests.sha256) {
            $match = $file
        }
    }
    if (!$match) { throw "No matching receipt for $role" }
    $qualified = Get-Content -Raw -LiteralPath $match.FullName | ConvertFrom-Json
    if ($qualified.status -ne 'passed' -or $qualified.failures.Count) { throw "Latest matching $role run failed: $match" }
    $names = @($qualified.cases.case | Sort-Object)
    if (!$names.Count -or ($null -ne $caseNames -and (Compare-Object $caseNames $names))) { throw "$role case inventory differs" }
    $caseNames = $names
    $calls = @($qualified.cases.commands | ForEach-Object { $_ })
    if (!$calls.Count -or $calls.Count -ne $qualified.invocations -or @($calls | Where-Object { $_.argv[0] -ne $actual.path }).Count) {
        throw "$role command inventory differs"
    }
    [ordered]@{role=$role; executable=$actual; receipt=(Identity $match.FullName); python=$qualified.python; cases=$names.Count; invocations=$calls.Count}
}
if (@(Get-ChildItem -Force -LiteralPath $media).Count) { throw "Temporary media remain in $media" }
$toolRoot = 'C:\gcc-winlibs-x86_64\bin'
$cmakeRoot = 'C:\Program Files\CMake\bin'
$tools = foreach ($tool in ("$toolRoot/gcc.exe","$toolRoot/ninja.exe","$toolRoot/objdump.exe","$cmakeRoot/cmake.exe","$cmakeRoot/ctest.exe")) {
    $version = @(& $tool --version)[0]
    if ($LASTEXITCODE) { throw "Cannot identify $tool" }
    [ordered]@{file=(Identity $tool); version=$version}
}
$dump = & "$toolRoot/objdump.exe" -p $exe.path
if ($LASTEXITCODE) { throw 'PE inspection failed' }
$imports = @($dump | Select-String 'DLL Name:\s*(\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value })
if (Compare-Object @('KERNEL32.dll','msvcrt.dll') ($imports | Sort-Object)) { throw "Review PE imports: $imports" }
$dump | Set-Content -LiteralPath "$build/pe-imports.txt"
$logs = @(Get-ChildItem -File -LiteralPath $build | Where-Object { $_.Extension -eq '.log' -or $_.Name -in 'pe-imports.txt','compile_commands.json','install_manifest.txt' } | ForEach-Object { Identity $_.FullName })
if (Select-String -LiteralPath "$build/build-final.log" -Pattern '\b(warning|error):' -Quiet) { throw 'Final compile log has a diagnostic' }
$sources = @(Get-ChildItem -File -LiteralPath $utility.FullName | Where-Object Extension -ne '.exe' | ForEach-Object { Identity $_.FullName })
$shared = @(Get-ChildItem -File -LiteralPath $support | ForEach-Object { Identity $_.FullName })
$installedDocs = @(Get-ChildItem -File -LiteralPath "$install/share/doc/$name" | ForEach-Object {
    $doc = Identity $_.FullName
    if ($doc.sha256 -ne (Identity (Join-Path $utility.FullName $_.Name)).sha256) { throw "Installed document differs: $_" }
    $doc
})
$head = (& git -C $repo rev-parse HEAD).Trim()
if ($LASTEXITCODE) { throw 'Cannot identify checkout' }
$baseline = @(if (Test-Path -LiteralPath "$build/baseline") {
    Get-ChildItem -File -LiteralPath "$build/baseline" | ForEach-Object { Identity $_.FullName }
})
$proof = [ordered]@{status='passed'; utc=[DateTimeOffset]::UtcNow.ToString('o'); utility=$name; revision=$head; platform=[Environment]::OSVersion.VersionString
    copies=$summaries; tools=$tools; powershell=@{file=(Identity (Get-Process -Id $PID).Path); version=$PSVersionTable.PSVersion.ToString()}
    cases=$caseNames; imports=$imports; mediaRoot=$media; remainingMedia=0; sources=$sources; sharedFiles=$shared; installedDocs=$installedDocs; logs=$logs
    baseline=$baseline}
$history = [IO.Directory]::CreateDirectory("$build/qualifications")
$record = Join-Path $history.FullName (([guid]::NewGuid()).ToString('N') + '.json')
$proof | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath $record -Encoding utf8NoBOM
Copy-Item -LiteralPath $record -Destination "$build/qualification.json"
$summaries | ForEach-Object { "$($_.role): $($_.cases) cases, $($_.invocations) calls" }
"$name SHA-256 $($exe.sha256), imports $($imports -join ', '), G: media remaining 0"

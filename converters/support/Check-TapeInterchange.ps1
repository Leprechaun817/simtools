#requires -Version 7.4
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$repo = (Get-Item -LiteralPath "$PSScriptRoot/../..").FullName
$parent = 'G:\SimtoolsConverterTests\tape-interchange'
$id = [guid]::NewGuid().ToString('N')
$work = Join-Path $parent $id
$evidence = Join-Path $repo 'bld/winlibs-x64/tape-interchange'
$history = [IO.Directory]::CreateDirectory("$evidence/qualifications")
$paths = [ordered]@{}
$proof = [ordered]@{status='failed'; utc=[DateTimeOffset]::UtcNow.ToString('o'); directory=$work
    mediaDeleted=$false; tools=@(); commands=@(); comparisons=@(); scriptSHA256=(Get-FileHash $PSCommandPath).Hash
    powershell=$PSVersionTable.PSVersion.ToString(); powershellSHA256=(Get-FileHash (Get-Process -Id $PID).Path).Hash}

function Check-Bytes([string]$name, [byte[]]$expected) {
    $actual = Get-Item -LiteralPath $name
    $wanted = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($expected))
    $hash = (Get-FileHash -LiteralPath $actual.FullName).Hash
    $proof.comparisons += @{file=$name; bytes=$actual.Length; sha256=$hash; expected=$wanted}
    if ($hash -ne $wanted -or $actual.Length -ne $expected.Length) {throw "Byte mismatch in $name"}
}

foreach ($name in 'mksimtape','rawtap','cpytap','dbtap') {
    $group = if ($name -eq 'mksimtape') {'converters'} else {'extracters'}
    $paths[$name] = (Get-Item -LiteralPath "$repo/$group/$name/$name.exe").FullName
    $q = Get-Content -LiteralPath "$repo/bld/winlibs-x64/$name/qualification.json" -Raw | ConvertFrom-Json
    $sha = (Get-FileHash -LiteralPath $paths[$name]).Hash
    $copy = @($q.copies | Where-Object role -eq utility)
    if ($q.status -ne 'passed' -or $copy.Count -ne 1 -or $copy[0].executable.sha256 -ne $sha) {
        throw "$name does not match its utility-folder qualification"
    }
    $proof.tools += @{name=$name; path=$paths[$name]; sha256=$sha}
}

[IO.Directory]::CreateDirectory($parent) | Out-Null
New-Item -ItemType Directory -Path $work | Out-Null
$originalPath = $env:PATH
Push-Location -LiteralPath $work
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $payload = [byte[]](0,26,10,13,10,255,128,65,66,67,68,69,70,71)
    [IO.File]::WriteAllBytes("$work/ALPHA.BIN", $payload)

    $proof.commands += 'dbtap -c -P 12,34 base.tap ALPHA.BIN'
    & $paths.dbtap -c -P '12,34' base.tap ALPHA.BIN
    $base = [IO.File]::ReadAllBytes("$work/base.tap")
    if ($base.Length -ne 52) {throw 'Expected two 14-byte records and two marks'}
    $proof.commands += 'rawtap -e base.tap'
    & $paths.rawtap -e base.tap
    Check-Bytes '00001.dat' ([byte[]]($base[4..17] + $payload))

    $proof.commands += 'mksimtape 00001.dat:14 > rebuilt.tap'
    & $paths.mksimtape '00001.dat:14' > rebuilt.tap
    Check-Bytes 'rebuilt.tap' $base

    $proof.commands += 'cpytap rebuilt.tap edited.tap -r 14 -A 00001.dat'
    & $paths.cpytap rebuilt.tap edited.tap -r 14 -A 00001.dat
    $oneFile = $base[0..($base.Length - 5)]
    Check-Bytes 'edited.tap' ([byte[]]($oneFile + $oneFile + [byte[]]::new(4)))

    $proof.commands += 'dbtap -l edited.tap'
    $listing = @(& $paths.dbtap -l edited.tap)
    $proof.listing = $listing
    if (@($listing -match 'ALPHA\s+\.BIN.*\[ 12, 34\] 14 bytes').Count -ne 2) {
        throw 'Directory did not identify both labelled files'
    }
    $proof.commands += 'dbtap -e -E edited.tap'
    $proof.extraction = @(& $paths.dbtap -e -E edited.tap)
    Check-Bytes 'ALPHA_12_34.BIN' $payload
    Check-Bytes 'ALPHA.BIN' $payload
    $proof.status = 'passed'
} catch {
    $proof.error = $_.Exception.Message
    throw
} finally {
    $env:PATH = $originalPath
    Pop-Location
    try {
        $resolved = (Get-Item -LiteralPath $work).FullName
        if ($resolved -ne $work -or [IO.Path]::GetDirectoryName($resolved) -ne $parent) {
            throw "Unexpected cleanup path $resolved"
        }
        foreach ($item in (Get-ChildItem -LiteralPath $resolved -Force)) {
            if ($item.PSIsContainer -or $item.DirectoryName -ne $resolved) {throw "Unexpected item $item"}
            Remove-Item -LiteralPath $item.FullName -Force
        }
        Remove-Item -LiteralPath $resolved
        $proof.mediaDeleted = !(Test-Path -LiteralPath $resolved)
        if (!$proof.mediaDeleted) {throw "Cleanup failed for $resolved"}
    } finally {
        if (!$proof.mediaDeleted) {$proof.status = 'failed'}
        $record = Join-Path $history.FullName "$id.json"
        $proof | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $record -Encoding utf8NoBOM
        Copy-Item -LiteralPath $record -Destination "$evidence/qualification.json"
    }
}
"Passed four-utility interchange, $($proof.commands.Count) commands and $($proof.comparisons.Count) byte comparisons; removed $work."

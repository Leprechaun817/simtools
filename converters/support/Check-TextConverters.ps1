#requires -Version 7.4
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$repo = (Get-Item -LiteralPath "$PSScriptRoot/../..").FullName
$parent = 'G:\SimtoolsConverterTests\text-utilities'
$run = [guid]::NewGuid().ToString('N')
$work = Join-Path $parent $run
$evidence = Join-Path $repo 'bld/winlibs-x64/text-utilities'
$history = [IO.Directory]::CreateDirectory("$evidence/qualifications")
$ascii = [Text.Encoding]::ASCII
$proof = [ordered]@{
    status='failed'; utc=[DateTimeOffset]::UtcNow.ToString('o'); directory=$work; directoryDeleted=$false
    scriptHash=(Get-FileHash -LiteralPath $PSCommandPath).Hash; powershell=$PSVersionTable.PSVersion.ToString()
    tools=@(); commands=@(); comparisons=@()
}
$paths = @{}
foreach ($name in 'asc','indent','noff','strrem','strsub') {
    $record = Get-Item -LiteralPath "$repo/bld/winlibs-x64/$name/qualification.json"
    $q = Get-Content -Raw -LiteralPath $record.FullName | ConvertFrom-Json
    $copy = @($q.copies | Where-Object role -eq utility)
    $paths[$name] = (Get-Item -LiteralPath "$repo/converters/$name/$name.exe").FullName
    $hash = (Get-FileHash -LiteralPath $paths[$name]).Hash
    if ($q.status -ne 'passed' -or $copy.Count -ne 1 -or $copy[0].executable.sha256 -ne $hash) {
        throw "Executable differs from the qualification for $name"
    }
    $recordHash = (Get-FileHash -LiteralPath $record.FullName).Hash
    $immutable = Get-ChildItem -LiteralPath "$($record.DirectoryName)/qualifications" -File |
        Where-Object { (Get-FileHash -LiteralPath $_.FullName).Hash -eq $recordHash } | Select-Object -First 1
    if (!$immutable) {throw "Missing historical qualification for $name"}
    $proof.tools += @{name=$name; executable=$paths[$name]; sha256=$hash; record=$immutable.FullName
                      recordHash=$recordHash; casesPerCopy=$copy[0].cases; callsPerCopy=$copy[0].invocations}
}

function Invoke-Filter([string]$name, [string[]]$arguments, [string]$inputName, [string]$expected) {
    $inputPath = Join-Path $work $inputName
    $arguments += $inputPath
    $outputPath = [IO.Path]::ChangeExtension($inputPath, '.new')
    $proof.commands += @{utility=$name; arguments=$arguments}
    & $paths[$name] @arguments
    $actual = Get-FileHash -LiteralPath $outputPath
    $wanted = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($ascii.GetBytes($expected)))
    $proof.comparisons += @{file=$outputPath; sha256=$actual.Hash; expected=$wanted}
    if ($actual.Hash -ne $wanted) {throw "Unexpected $name output in $outputPath"}
}

$null = [IO.Directory]::CreateDirectory($parent)
$null = New-Item -ItemType Directory -Path $work
$oldPath = $env:PATH
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $legacy = "SERIAL`r`tstart=e-drive\p.c; next=e-drive\q.c`f`rdo {`twork()`r"
    $marked = [byte[]]($ascii.GetBytes($legacy) | ForEach-Object {$_ -bor 128})
    [IO.File]::WriteAllBytes("$work/parity.src", $marked)
    $unix = $legacy.Replace("`r","`n")
    Invoke-Filter asc @('-u') 'parity.src' $unix
    Copy-Item -LiteralPath "$work/parity.new" -Destination "$work/pages.lst"
    $pages = $unix.Replace("`f",'').Replace("`n","`r`n")
    Invoke-Filter noff @() 'pages.lst' $pages
    Copy-Item -LiteralPath "$work/pages.new" -Destination "$work/layout.c"
    $layout = "SERIAL`r`n    start=e-drive\p.c; next=e-drive\q.c`r`ndo {`r`n    work()`r`n"
    Invoke-Filter indent @() 'layout.c' $layout
    Copy-Item -LiteralPath "$work/layout.new" -Destination "$work/paths.txt"
    $withoutDrive = $layout.Replace('start=e-drive\', 'start=')
    Invoke-Filter strrem @() 'paths.txt' $withoutDrive
    Copy-Item -LiteralPath "$work/layout.new" -Destination "$work/equivalent.txt"
    Invoke-Filter strsub @('e-drive\','') 'equivalent.txt' $withoutDrive
    Copy-Item -LiteralPath "$work/paths.new" -Destination "$work/send.txt"
    Invoke-Filter strsub @('work()','emit listing') 'send.txt' $withoutDrive.Replace('work()','emit listing')
    Invoke-Filter strsub @('','X') 'send.txt' 'XXXX'
    $proof.status = 'passed'
} catch {
    $proof.error = $_.Exception.Message
    throw
} finally {
    $env:PATH = $oldPath
    try {
        $actual = (Get-Item -LiteralPath $work).FullName
        if ($actual -ne $work -or [IO.Path]::GetDirectoryName($actual) -ne $parent) {
            throw "Unexpected cleanup path $actual"
        }
        foreach ($item in (Get-ChildItem -LiteralPath $actual -Force)) {
            if ($item.PSIsContainer -or $item.DirectoryName -ne $actual) {throw "Unexpected child $item"}
            Remove-Item -LiteralPath $item.FullName -Force
        }
        Remove-Item -LiteralPath $actual
        $proof.directoryDeleted = !(Test-Path -LiteralPath $actual)
        if (!$proof.directoryDeleted) {throw "Cleanup failed for $actual"}
    } finally {
        if (!$proof.directoryDeleted) {$proof.status = 'failed'}
        $recordPath = Join-Path $history.FullName "$run.json"
        $proof | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $recordPath -Encoding utf8NoBOM
        Copy-Item -LiteralPath $recordPath -Destination "$evidence/qualification.json"
    }
}
"Passed $($proof.comparisons.Count) PowerShell byte comparisons. Removed $work."

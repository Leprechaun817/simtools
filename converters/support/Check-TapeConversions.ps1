#requires -Version 7.0
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$repo = (Get-Item -LiteralPath "$PSScriptRoot/../..").FullName
$build = Join-Path $repo 'bld/winlibs-x64'
$history = [IO.Directory]::CreateDirectory("$build/tape-conversions/qualifications").FullName
$media = 'G:\SimtoolsConverterTests\tape-conversions'
[IO.Directory]::CreateDirectory($media) | Out-Null
$artifacts = 'D:\GitHub\CS_Printf_Library\artifacts'
$bsd = Join-Path $artifacts '4.3BSD Distribution'
$dos = Join-Path $artifacts 'SimtoolsArchiveReview/native-kit-inventory-20261113/kits/dos-v09-20c'
$checks = @(
    @{name='vfont'; archive="$bsd/vfont.tar.gz"; source='vfont.tar'; image='vfont.tar.tap'
      compressed='ae56bc515efcab409cf39d11ef84e270e5e6c3d701c2728172290d2d42c93745'
      raw='d685940413833ec13c0c0e765d29b5a494bf7e07d9bd8b4ba79c49348e50b870'
      tap='9a6de8cf9f7a0fe34b15a6d694da223774ab4491dfd8c65cb6ed2905c7731c29'
      tpc='dc594143c4976da491b058bdd9c60e2e62a3f730c201fc2ba23886db3ac0c272'}
    @{name='stand'; archive="$bsd/stand.gz"; source='stand.tp'; image='stand.tap'
      compressed='8f5f38d1c141f598bf4fca16277960f463486f5d678e883a7de97af11ab148a2'
      raw='e943e6937d926ee04f4920db423fdd7c1de6374634cf473e781f4a9c90c2d1a7'
      tap='97684c803fbb71ac14314473db967735971d4c109e89591bad4305e84aeecb3b'
      tpc='dad02379a18b111e6d479ac2cc0da7768f7a4fdd7a2f4429e9db22379e931c4d'}
    @{name='dos11'; archive="$dos/DEC-11-ODBFA-B-MC9_DOS11wFTN_9-20C.tap.gz"; source='dos.tap'; image='dos.tap'
      compressed='9fc7555bdc7a4e43d14a07daf7cca846c5d5cd13beeb8fca9fb23d5ce0c9fc77'
      raw='587a749bdac0977c570d626ee0eb8964a68c6f5a97d3b1d36a6ec2f8c9cc3759'
      tap='587a749bdac0977c570d626ee0eb8964a68c6f5a97d3b1d36a6ec2f8c9cc3759'
      tpc='bb81d056c44d05ff1fd6cc01e2e119c5cbf69e356e795520b77109358bdcd148'}
)

function Check-File([string]$path, [string]$expected) {
    $item = Get-Item -LiteralPath $path
    $actual = (Get-FileHash -LiteralPath $item.FullName).Hash
    $case.comparisons += @{path=$item.FullName; bytes=$item.Length; sha256=$actual; expected=$expected}
    if ($actual -ne $expected) {throw "Unexpected bytes in $path"}
}

function Run-Converter([string]$name, [string[]]$arguments) {
    $exe = $programs[$name]
    $lines = @(& $exe @arguments 2>&1 | ForEach-Object { $_.ToString() })
    $code = $LASTEXITCODE
    $case.commands += @{exe=$exe; arguments=$arguments; exitCode=$code; output=$lines}
    if ($code -ne 0) {throw "$name exited with $code"}
}

function Expand-Source([string]$archive, [string]$destination) {
    $compressed = [IO.File]::OpenRead($archive)
    try {
        $gzip = [IO.Compression.GZipStream]::new($compressed, [IO.Compression.CompressionMode]::Decompress)
        try {
            $raw = [IO.File]::Open($destination, [IO.FileMode]::CreateNew)
            try { $gzip.CopyTo($raw) } finally { $raw.Dispose() }
        } finally { $gzip.Dispose() }
    } finally { $compressed.Dispose() }
}

$programs = @{}
$proof = [ordered]@{status='failed'; utc=[DateTimeOffset]::UtcNow.ToString('o'); tools=@(); cases=@()
    scriptSHA256=(Get-FileHash -LiteralPath $PSCommandPath).Hash
    powershell=$PSVersionTable.PSVersion.ToString(); powershellSHA256=(Get-FileHash (Get-Process -Id $PID).Path).Hash}
$oldPath = $env:PATH
try {
    foreach ($name in 'tar2mt','tp512cvt','mt2tpc','tpc2mt','mtcvtv23') {
        $dir = if ($name -eq 'mtcvtv23') {'mtcvt23'} else {$name}
        $exe = (Get-Item -LiteralPath "$repo/converters/$dir/$name.exe").FullName
        $qpath = "$build/$name/qualification.json"
        $q = Get-Content -Raw -LiteralPath $qpath | ConvertFrom-Json
        $copy = @($q.copies | Where-Object role -eq 'utility')
        $hash = (Get-FileHash -LiteralPath $exe).Hash
        if ($q.status -ne 'passed' -or $copy.Count -ne 1 -or $copy[0].executable.path -ne $exe -or
            $hash -ne $copy[0].executable.sha256) {throw "Utility-folder qualification differs for $name"}
        $programs[$name] = $exe
        $proof.tools += @{name=$name; path=$exe; sha256=$hash; qualificationSHA256=(Get-FileHash -LiteralPath $qpath).Hash}
    }
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    foreach ($check in $checks) {
        $work = Join-Path $media ([guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $work | Out-Null
        $case = [ordered]@{name=$check.name; directory=$work; mediaDeleted=$false; comparisons=@(); commands=@()}
        $proof.cases += $case
        Push-Location -LiteralPath $work
        try {
            Check-File $check.archive $check.compressed
            Expand-Source $check.archive (Join-Path $work $check.source)
            Check-File $check.source $check.raw
            if ($check.name -eq 'vfont') { Run-Converter tar2mt @('-b','8191',$check.source) }
            if ($check.name -eq 'stand') { Run-Converter tp512cvt @($check.source) }
            Check-File $check.image $check.tap
            Run-Converter mt2tpc @($check.image)
            $tpc = [IO.Path]::ChangeExtension($check.image, '.tpc')
            Check-File $tpc $check.tpc
            Copy-Item -LiteralPath $tpc -Destination 'restored.tpc'
            if ($check.name -eq 'vfont') {
                Run-Converter tpc2mt @('--padded', 'restored.tpc')
            } else {
                Run-Converter tpc2mt @('restored.tpc')
            }
            Check-File 'restored.tap' $check.tap
            Copy-Item -LiteralPath $tpc -Destination 'legacy.tpc'
            Run-Converter mtcvtv23 @('legacy.tpc')
            Check-File 'legacy.tap' $check.tap
            Check-File $check.source $check.raw
        } finally {
            Pop-Location
            $resolved = (Get-Item -LiteralPath $work).FullName
            if ($resolved -ne $work -or [IO.Path]::GetDirectoryName($resolved) -ne $media) {throw "Unexpected directory $resolved"}
            foreach ($file in Get-ChildItem -LiteralPath $work -Force) {
                if ($file.PSIsContainer -or $file.DirectoryName -ne $resolved) {throw "Unexpected case entry $file"}
                Remove-Item -LiteralPath $file.FullName -Force
            }
            Remove-Item -LiteralPath $resolved
            $case.mediaDeleted = !(Test-Path -LiteralPath $resolved)
            if (!$case.mediaDeleted) {throw "Media cleanup failed in $resolved"}
        }
    }
    $proof.status = 'passed'
} catch {
    $proof.error = $_.Exception.Message
    throw
} finally {
    $env:PATH = $oldPath
    $record = Join-Path $history (([guid]::NewGuid().ToString('N')) + '.json')
    $proof | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $record -Encoding utf8NoBOM
    Copy-Item -LiteralPath $record -Destination "$history/../qualification.json"
}
$proof.cases | ForEach-Object { "$($_.name): $($_.commands.Count) calls, $($_.comparisons.Count) comparisons, media deleted: $($_.mediaDeleted)" }

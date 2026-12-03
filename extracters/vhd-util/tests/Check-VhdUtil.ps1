param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$FixtureExecutable,
    [Parameter(Mandatory)][string]$Case,
    [Parameter(Mandatory)][string]$EvidenceRoot,
    [string]$QemuImg = 'G:\Program_Files\Virtual_OS_Museum\virtual_os_museum-2026.08.26-full\apps\qemu\qemu-windows-x86_64\qemu-img.exe',
    [string]$MediaRoot = 'G:\SimtoolsVhdUtilTests'
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$MediaRoot = [IO.Path]::GetFullPath($MediaRoot)
if (-not $MediaRoot.StartsWith('G:\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Test media must be on G:' }
$id = "$Case-$([guid]::NewGuid().ToString('N'))"
$media = Join-Path $MediaRoot $id
$evidence = Join-Path $EvidenceRoot $id
New-Item -ItemType Directory -Path $media,$evidence -Force | Out-Null
$files = [Collections.Generic.List[string]]::new()
$lock = $null
$receipt = [ordered]@{
    case=$Case; status='running'; startedUtc=[DateTime]::UtcNow.ToString('o')
    executable=(Resolve-Path -LiteralPath $Executable).Path
    executableSha256=(Get-FileHash -LiteralPath $Executable).Hash
    fixtureSha256=(Get-FileHash -LiteralPath $FixtureExecutable).Hash
    qemuImgSha256=(Get-FileHash -LiteralPath $QemuImg).Hash
    media=$media; invocations=@(); checks=@(); mediaDeleted=$false
}
function Require([bool]$Condition,[string]$Message) {
    if (-not $Condition) { throw $Message }
    $receipt.checks += $Message
}
function Fixture([string]$Name) {
    $p=[IO.Path]::GetFullPath((Join-Path $media $Name))
    if ([IO.Path]::GetDirectoryName($p) -ne $media) { throw 'Fixture escaped owned directory' }
    if (-not $files.Contains($p)) { $files.Add($p) }
    return $p
}
function Run([string[]]$Arguments,[int]$Expected=0,[string]$Tool=$Executable,
             [string]$BinaryOutput='',[hashtable]$Environment=@{}) {
    $n=$receipt.invocations.Count
    $outPath=if($BinaryOutput){$BinaryOutput}else{Join-Path $evidence "$n-stdout.txt"}
    $psi=[Diagnostics.ProcessStartInfo]::new($Tool)
    $psi.UseShellExecute=$false; $psi.CreateNoWindow=$true
    $psi.RedirectStandardOutput=$true; $psi.RedirectStandardError=$true
    $psi.WorkingDirectory=$media
    $psi.Environment['PATH']="$env:SystemRoot\System32;$env:SystemRoot"
    foreach($key in @($psi.Environment.Keys)) {
        if($key.StartsWith('VHD_UTIL_TEST_FAIL_')) { $null=$psi.Environment.Remove($key) }
    }
    foreach($key in $Environment.Keys) { $psi.Environment[$key]=[string]$Environment[$key] }
    foreach($arg in $Arguments) { $psi.ArgumentList.Add($arg) }
    $p=[Diagnostics.Process]::new(); $p.StartInfo=$psi
    $stream=[IO.File]::Create($outPath)
    $timer=[Diagnostics.Stopwatch]::StartNew()
    try {
        if(-not $p.Start()) { throw 'Child did not start' }
        $outTask=$p.StandardOutput.BaseStream.CopyToAsync($stream)
        $errTask=$p.StandardError.ReadToEndAsync()
        if(-not $p.WaitForExit(120000)) {
            $p.Kill($true); $p.WaitForExit(); throw "Timed out: $Tool $Arguments"
        }
        $null=$outTask.GetAwaiter().GetResult(); $stream.Dispose(); $stream=$null
        $stderr=$errTask.GetAwaiter().GetResult()
        [IO.File]::WriteAllText((Join-Path $evidence "$n-stderr.txt"),$stderr)
        $stdout=if($BinaryOutput){''}else{[IO.File]::ReadAllText($outPath)}
        $r=[ordered]@{ tool=$Tool; arguments=$Arguments; environment=$Environment
            exitCode=$p.ExitCode; seconds=$timer.Elapsed.TotalSeconds; stdout=$stdout; stderr=$stderr
            outputLength=(Get-Item -LiteralPath $outPath).Length
            outputSha256=(Get-FileHash -LiteralPath $outPath).Hash; binary=[bool]$BinaryOutput }
        $receipt.invocations += $r
        Require (($Expected -eq 0 -and $p.ExitCode -eq 0) -or
                 ($Expected -eq 1 -and $p.ExitCode -ne 0) -or $Expected -eq 2) "Exit status for invocation $n is expected"
        return $r
    } finally {
        if($null -ne $stream){$stream.Dispose()}
        $p.Dispose()
    }
}
function New-Vhd([string]$Path,[int]$MiB=8,[switch]$Fixed) {
    $a=@('create','-n',$Path,'-s',[string]$MiB)
    if($Fixed){$a+='-r'}
    $null=Run $a
}
function Pattern([int]$Seed) {
    $b=[byte[]]::new(512)
    for($i=0;$i -lt 512;$i++){$b[$i]=[byte](($i*37+$Seed) -band 255)}
    $b[9]=10; $b[10]=13; $b[11]=26; $b[511]=0
    return ,$b
}
function Seed([string]$Path,[long]$Sector,[int]$Value) {
    $null=Run @('write',$Path,[string]$Sector,[string]$Value) -Tool $FixtureExecutable
}
function Expect-Sector([string]$Path,[long]$Sector,[int]$Value) {
    $dest=Fixture "sector-$($receipt.invocations.Count).raw"
    $null=Run @('read','-n',$Path,'-r',[string]$Sector) -BinaryOutput $dest
    $expected=if($Value -lt 0){[byte[]]::new(512)}else{Pattern $Value}
    $actual=[IO.File]::ReadAllBytes($dest)
    Require ([Convert]::ToHexString($actual) -eq [Convert]::ToHexString($expected)) "Sector $Sector retains exact binary data ($Value)"
}
function Check([string]$Path,[switch]$Parents) {
    $a=@('check','-n',$Path); if($Parents){$a+='-p'}
    $null=Run $a
}
function Native([string]$Path,[long]$Bytes) {
    $r=Run @('native-info',$Path) -Tool $FixtureExecutable
    Require ($r.stdout.Contains("native virtual-size=$Bytes sector=512")) 'Windows VHD API reports expected size and sector size without mounting'
}
function Size([string]$Path,[int]$MiB) {
    $r=Run @('query','-n',$Path,'-v')
    Require ($r.stdout.Trim() -eq [string]$MiB) "Virtual size is $MiB MiB"
}
function Bytes-At([string]$Path,[long]$Offset,[int]$Length) {
    $s=[IO.File]::OpenRead($Path)
    try{$null=$s.Seek($Offset,[IO.SeekOrigin]::Begin);$b=[byte[]]::new($Length);$s.ReadExactly($b);return ,$b}
    finally{$s.Dispose()}
}
function Put-Bytes([string]$Path,[long]$Offset,[byte[]]$Bytes) {
    $s=[IO.File]::Open($Path,[IO.FileMode]::Open,[IO.FileAccess]::Write)
    try{$null=$s.Seek($Offset,[IO.SeekOrigin]::Begin);$s.Write($Bytes)}finally{$s.Dispose()}
}
function BE([byte[]]$Bytes,[int]$Offset,[int]$Width) {
    [uint64]$n=0
    for($i=0;$i -lt $Width;$i++){$n=($n -shl 8) -bor $Bytes[$Offset+$i]}
    return $n
}
function Footer([string]$Path,[long]$Bytes,[int]$Type) {
    $b=Bytes-At $Path ((Get-Item -LiteralPath $Path).Length-512) 512
    Require ([Text.Encoding]::ASCII.GetString($b,0,8) -eq 'conectix') 'Footer cookie matches format'
    Require ((BE $b 48 8) -eq $Bytes -and (BE $b 60 4) -eq $Type) 'Footer capacity/type match expected big endian values'
    [uint64]$sum=0
    for($i=0;$i -lt 512;$i++){if($i -lt 64 -or $i -ge 68){$sum+=$b[$i]}}
    Require ((BE $b 64 4) -eq (4294967295-$sum)) 'Independent footer checksum is correct'
}
function Qemu-Compare([string]$Path,[long]$Bytes,[hashtable]$Sectors) {
    $raw=Fixture "qemu-$($receipt.invocations.Count).raw"
    $expected=Fixture "expected-$($receipt.invocations.Count).raw"
    $s=[IO.File]::Create($expected)
    try{$s.SetLength($Bytes);foreach($key in $Sectors.Keys){$null=$s.Seek([long]$key*512,[IO.SeekOrigin]::Begin);$s.Write((Pattern $Sectors[$key]))}}
    finally{$s.Dispose()}
    $null=Run @('convert','-f','vpc','-O','raw',$Path,$raw) -Tool $QemuImg
    Require ((Get-Item $raw).Length -eq $Bytes) 'Independent QEMU export has exact capacity'
    Require ((Get-FileHash $raw).Hash -eq (Get-FileHash $expected).Hash) 'Independent QEMU export full SHA-256 matches expected payload'
}
try {
    $disk=Fixture 'disk with spaces.vhd'; $child=Fixture 'child.vhd'
    $journal=Fixture 'resize.journal'; $other=Fixture 'other.vhd'
    switch($Case) {
        'cli' {
            $r=Run @('--help'); Require ($r.stdout.Contains('coalesce') -and -not $r.stdout.Contains(' | scan')) 'Windows command inventory excludes Linux LVM scan'
            $null=Run @('unknown-command') 1
            foreach($cmd in @('create','snapshot','query','read','set','repair','resize','fill','coalesce','modify','check','revert')) {
                $r=Run @($cmd,'-h') 2; Require ($r.stdout.Contains('options:')) "Usage available for $cmd"
            }
        }
        'invalid-arguments' {
            foreach($value in @('0','-1','1junk','18446744073709551616','2097152','')) {
                $null=Run @('create','-n',$disk,'-s',$value) 1
                Require (-not(Test-Path $disk)) "Invalid create size $value creates no image"
            }
            New-Vhd $disk; $before=(Get-FileHash $disk).Hash
            foreach($argsForCommand in @(
                @('resize','-n',$disk,'-j',$journal,'-s','4junk'),
                @('set','-n',$disk,'-f','hidden','-v','abc'),
                @('set','-n',$disk,'-f','hidden','-v','256'),
                @('read','-n',$disk,'-r','-1'),
                @('read','-n',$disk,'-r','0','-c','0'),
                @('read','-n',$disk,'-r','0','-c','2147483648'),
                @('snapshot','-n',$child,'-p',$disk,'-l','oops'),
                @('modify','-n',$disk,'-s','4096junk'),
                @('modify','-n',$disk,'-s','4097'))) {
                $null=Run $argsForCommand 1
            }
            Require ((Get-FileHash $disk).Hash -eq $before -and -not(Test-Path $journal)) 'Invalid commands leave image unchanged and no journal'
        }
        'create-dynamic' {
            foreach($mib in @(1,2,3,8)) {
                $p=Fixture "dynamic-$mib.vhd"; New-Vhd $p $mib
                $rounded=[int]([Math]::Ceiling($mib/2.0)*2)
                Footer $p ($rounded*1MB) 3; Check $p; Size $p $rounded; Native $p ($rounded*1MB)
                Expect-Sector $p 0 -1
                Qemu-Compare $p ($rounded*1MB) @{}
            }
        }
        'create-fixed' {
            New-Vhd $disk 8 -Fixed; Footer $disk 8MB 2; Check $disk; Size $disk 8; Native $disk 8MB
            Require ((Get-Item $disk).Length -eq (8MB+512)) 'Fixed image has payload plus one footer'
            Seed $disk 0 7; Seed $disk 16383 201
            Expect-Sector $disk 0 7; Expect-Sector $disk 16383 201
            Qemu-Compare $disk 8MB @{0=7;16383=201}
        }
        'existing-output' {
            New-Vhd $disk; $before=(Get-FileHash $disk).Hash
            $null=Run @('create','-n',$disk,'-s','4') 1
            $null=Run @('snapshot','-n',$disk,'-p',$disk) 1
            Require ((Get-FileHash $disk).Hash -eq $before) 'Creation/same-parent snapshot cannot overwrite existing image'
        }
        'read-bitmap' {
            New-Vhd $disk; Seed $disk 1 29; Seed $disk 4095 41; Seed $disk 4096 99
            foreach($s in @(1,4095,4096)){Expect-Sector $disk $s (@{1=29;4095=41;4096=99}[$s])}
            Expect-Sector $disk 0 -1
            $r=Run @('read','-n',$disk,'-i','4095','-c','2'); Require ($r.stdout.Contains('sec: 4095: 1') -and $r.stdout.Contains('sec: 0: 1')) 'Bitmap inspection crosses a block boundary correctly'
            $r=Run @('read','-n',$disk,'-i','0'); Require ($r.stdout.Contains('sec: 0: 0')) 'Bitmap indexes the requested sector rather than its block number'
            $block=Fixture 'block.raw'; $null=Run @('read','-n',$disk,'-d','0') -BinaryOutput $block
            Require ((Get-Item $block).Length -eq 2MB) 'Allocated block dump has exact length'
            Require ([Convert]::ToHexString((Bytes-At $block 512 512)) -eq [Convert]::ToHexString((Pattern 29))) 'Allocated block dump retains binary bytes'
            $bitmap=Fixture 'bitmap.raw'; $null=Run @('read','-n',$disk,'-m','0') -BinaryOutput $bitmap
            $b=[IO.File]::ReadAllBytes($bitmap); Require ($b.Length -eq 512 -and $b[0] -eq 64 -and $b[511] -eq 1) 'Bitmap has exact MSB-first written-sector bits'
            $null=Run @('read','-n',$disk,'-t','4096'); $null=Run @('read','-n',$disk,'-b','0','-c','2')
            $batmap=Fixture 'batmap.raw'; $null=Run @('read','-n',$disk,'-a') -BinaryOutput $batmap
            $null=Run @('read','-n',$disk,'-j','0'); Check $disk
            Qemu-Compare $disk 8MB @{1=29;4095=41;4096=99}
        }
        'fill' {
            New-Vhd $disk; Seed $disk 5 18; $before=(Get-Item $disk).Length
            $null=Run @('fill','-n',$disk); Check $disk
            Require ((Get-Item $disk).Length -gt $before) 'Fill allocates previously absent blocks'
            Qemu-Compare $disk 8MB @{5=18}
        }
        'snapshot' {
            New-Vhd $disk; Seed $disk 1 7; Seed $disk 4096 88
            $before=(Get-FileHash $disk).Hash
            $null=Run @('snapshot','-n',$child,'-p',$disk)
            Footer $child 8MB 4; Check $child -Parents; Native $child 8MB
            Expect-Sector $child 1 7; Expect-Sector $child 4096 88
            Seed $child 1 91; Expect-Sector $child 1 91; Expect-Sector $disk 1 7
            Require ((Get-FileHash $disk).Hash -eq $before) 'Child writes preserve parent container'
            $r=Run @('query','-n',$child,'-p','-d'); Require ($r.stdout.Contains('chain depth: 2')) 'Snapshot chain depth is two'
            $null=Run @('read','-n',$child,'-P')
        }
        'snapshot-depth' {
            New-Vhd $disk; $null=Run @('snapshot','-n',$child,'-p',$disk,'-l','1') 1
            Require (-not(Test-Path $child)) 'Depth refusal creates no child'
            $null=Run @('snapshot','-n',$child,'-p',$disk,'-l','2')
            $null=Run @('snapshot','-n',$other,'-p',$child,'-l','2') 1
            Require (-not(Test-Path $other)) 'Empty child also counts toward actual parent-chain depth'
            Seed $child 2 42
            $null=Run @('snapshot','-n',$other,'-p',$child,'-l','2') 1
            Require (-not(Test-Path $other)) 'Nonempty child counts toward depth limit'
        }
        'coalesce' {
            New-Vhd $disk; Seed $disk 1 7; Seed $disk 9 17
            $null=Run @('snapshot','-n',$child,'-p',$disk); Seed $child 1 88; Seed $child 4096 99
            $null=Run @('coalesce','-n',$child); Check $disk
            Expect-Sector $disk 1 88; Expect-Sector $disk 9 17; Expect-Sector $disk 4096 99
            Qemu-Compare $disk 8MB @{1=88;9=17;4096=99}
        }
        'modify-parent' {
            New-Vhd $disk; Seed $disk 3 14
            $null=Run @('snapshot','-n',$child,'-p',$disk)
            Copy-Item -LiteralPath $disk -Destination $other
            $null=Run @('modify','-n',$child,'-P',$other); Check $child -Parents; Expect-Sector $child 3 14
            $wrong=Fixture 'wrong-parent.vhd'; New-Vhd $wrong
            $before=(Get-FileHash $child).Hash
            $null=Run @('modify','-n',$child,'-P',$wrong) 1
            $null=Run @('modify','-n',$child,'-p',$wrong) 1
            Require ((Get-FileHash $child).Hash -eq $before) 'UUID mismatch and single unsafe parent option preserve child'
        }
        'hidden' {
            New-Vhd $disk
            foreach($value in @(1,0,255)) {
                $null=Run @('set','-n',$disk,'-f','hidden','-v',"$value")
                $r=Run @('query','-n',$disk,'-f'); Require ($r.stdout.Contains("hidden: $value")) 'Xen hidden byte round-trips'
            }
        }
        'resize-dynamic' {
            New-Vhd $disk; Seed $disk 1 29; Seed $disk 4096 77
            $null=Run @('resize','-n',$disk,'-j',$journal,'-s','514')
            Require (-not(Test-Path $journal)) 'Successful resize removes journal'
            Size $disk 514; Check $disk; Native $disk 514MB
            Expect-Sector $disk 1 29; Expect-Sector $disk 4096 77
            Seed $disk 1052671 61; Expect-Sector $disk 1052671 61
            Footer $disk 514MB 3
        }
        'resize-fixed' {
            New-Vhd $disk 8 -Fixed; Seed $disk 1 31
            $null=Run @('resize','-n',$disk,'-j',$journal,'-s','12')
            Size $disk 12; Check $disk; Expect-Sector $disk 24575 -1
            $null=Run @('resize','-n',$disk,'-j',$journal,'-s','4')
            Size $disk 4; Check $disk; Expect-Sector $disk 1 31; Native $disk 4MB
            Require ((Get-Item $disk).Length -eq (4MB+512) -and -not(Test-Path $journal)) 'Fixed shrink truncates image and removes journal'
        }
        'shrink-refusal' {
            New-Vhd $disk; Seed $disk 1 22; $before=(Get-FileHash $disk).Hash
            $r=Run @('resize','-n',$disk,'-j',$journal,'-s','4') 1
            Require ($r.stdout.Contains('not fully implemented')) 'Dynamic shrink explicitly reports its existing implementation limit'
            Require ((Get-FileHash $disk).Hash -eq $before -and -not(Test-Path $journal)) 'Refused shrink restores original bytes and removes journal'
            Check $disk
        }
        'journal-revert' {
            foreach($point in @('BEGIN','DATA_MOVED','METADATA_MOVED','END')) {
                $p=Fixture "$point.vhd"; $j=Fixture "$point.journal"
                New-Vhd $p; Seed $p 1 66; $before=(Get-FileHash $p).Hash
                $originalBytes=[IO.File]::ReadAllBytes($p)
                $envFault=@{}; $envFault["VHD_UTIL_TEST_FAIL_RESIZE_$point"]='1'
                $r=Run @('resize','-n',$p,'-j',$j,'-s','514') 1 -Environment $envFault
                Require ($r.stdout.Contains("Failing at VHD_UTIL_TEST_FAIL_RESIZE_$point")) "Built-in resize fault $point fired"
                Require (Test-Path $j) 'Interrupted resize leaves recovery journal'
                $null=Run @('revert','-n',$p,'-j',$j)
                if((Get-FileHash $p).Hash -ne $before) {
                    $restoredBytes=[IO.File]::ReadAllBytes($p);$diffs=@();$differenceCount=0
                    $batOffset=BE $originalBytes (512+16) 8
                    $entries=BE $originalBytes (512+28) 4
                    $batmapHeader=$batOffset+[long]([Math]::Ceiling($entries*4/512.0)*512)
                    $gapStart=(BE $originalBytes ([int]$batmapHeader+8) 8)+(BE $originalBytes ([int]$batmapHeader+16) 4)*512
                    $gapEnd=(BE $originalBytes ([int]$batOffset) 4)*512
                    $onlyGap=$originalBytes.Length -eq $restoredBytes.Length
                    for($index=0;$index -lt [Math]::Min($originalBytes.Length,$restoredBytes.Length);$index++) {
                        if($originalBytes[$index] -ne $restoredBytes[$index]) {
                            $differenceCount++
                            if($index -lt $gapStart -or $index -ge $gapEnd){$onlyGap=$false}
                            if($diffs.Count -lt 32){$diffs+=@{offset=$index;before=$originalBytes[$index];after=$restoredBytes[$index]}}
                        }
                    }
                    $receipt.recoveryDifference=@{point=$point;count=$differenceCount;first=$diffs;originalLength=$originalBytes.Length;restoredLength=$restoredBytes.Length}
                    Require ($point -eq 'END' -and $onlyGap) 'Only unreferenced alignment padding differs after final-stage dynamic recovery'
                }
                Require (-not(Test-Path $j)) "Recovery journal $point is removed"
                if((Get-FileHash $p).Hash -eq $before){Require $true "Journal $point restores exact original container bytes"}
                Check $p; Size $p 8; Expect-Sector $p 1 66
                Qemu-Compare $p 8MB @{1=66}
            }
        }
        'fixed-revert' {
            foreach($target in @(4,12)) {
                $p=Fixture "fixed-$target.vhd"; $j=Fixture "fixed-$target.journal"
                New-Vhd $p 8 -Fixed; Seed $p 1 35; Seed $p 16383 77
                $before=(Get-FileHash $p).Hash
                $r=Run @('resize','-n',$p,'-j',$j,'-s',"$target") 1 -Environment @{VHD_UTIL_TEST_FAIL_RESIZE_END='1'}
                Require ($r.stdout.Contains('Failing at VHD_UTIL_TEST_FAIL_RESIZE_END')) 'Fixed resize reaches final injected interruption'
                $null=Run @('revert','-n',$p,'-j',$j)
                Require ((Get-FileHash $p).Hash -eq $before -and -not(Test-Path $j)) 'Fixed grow/shrink recovery restores the entire original container including discarded tail'
                Check $p; Native $p 8MB
            }
        }
        'repair' {
            New-Vhd $disk; Seed $disk 1 82; $before=(Get-FileHash $disk).Hash
            Put-Bytes $disk ((Get-Item $disk).Length-512) ([byte[]]::new(512))
            $null=Run @('check','-n',$disk) 1
            $null=Run @('repair','-n',$disk); Check $disk; Expect-Sector $disk 1 82
            Require ((Get-FileHash $disk).Hash -eq $before) 'Backup-footer repair restores exact original bytes'
        }
        'corruption' {
            New-Vhd $disk; Put-Bytes $disk 512 ([byte[]]::new(8)); $before=(Get-FileHash $disk).Hash
            $null=Run @('check','-n',$disk) 1; $null=Run @('query','-n',$disk,'-v') 1
            Require ((Get-FileHash $disk).Hash -eq $before) 'Read-only commands reject damaged header without writing'
            [IO.File]::WriteAllBytes($other,[byte[]]::new(63))
            $null=Run @('check','-n',$other) 1
            $null=Run @('query','-n',(Fixture 'missing.vhd'),'-v') 1
        }
        'read-bounds' {
            New-Vhd $disk
            foreach($a in @(@('read','-n',$disk,'-r','16384'),@('read','-n',$disk,'-r','16383','-c','2'),@('read','-n',$disk,'-b','4'),@('read','-n',$disk,'-b','4294967295','-c','2'))) {$null=Run $a 1}
            Expect-Sector $disk 16383 -1
        }
        'large-offset' {
            New-Vhd $disk 8194; Size $disk 8194; Footer $disk 8194MB 3; Native $disk 8194MB
            foreach($s in @(8388607,8388608,16781311)){Seed $disk $s 57; Expect-Sector $disk $s 57}
            Check $disk
        }
        'large-physical-offset' {
            $null=Run @('create','-f','vpc','-o','subformat=fixed,force_size=on',$disk,'4098M') -Tool $QemuImg
            Footer $disk 4098MB 2; Size $disk 4098
            foreach($sector in @(4194303,4194304,8388607,8388608,8392703)) {
                Seed $disk $sector 119; Expect-Sector $disk $sector 119
            }
            Check $disk
            $out=Fixture 'independent-sector.raw'
            # QEMU 10.2's count limits the input endpoint, including skipped blocks.
            $null=Run @('dd','-f','vpc',"if=$disk","of=$out",'bs=512','skip=8388608','count=8388609') -Tool $QemuImg
            Require ([Convert]::ToHexString([IO.File]::ReadAllBytes($out)) -eq [Convert]::ToHexString((Pattern 119))) 'Independent QEMU read confirms physical seek beyond 4 GiB'
        }
        'library-contracts' {
            New-Vhd $disk; Seed $disk 1 71; $before=(Get-FileHash $disk).Hash
            $null=Run @('contracts',$disk) -Tool $FixtureExecutable
            Require ((Get-FileHash $disk).Hash -eq $before) 'Aligned block writes succeed, misaligned writes fail, and read-only batmap writes report an error without changing bytes'
        }
        'physical-size' {
            New-Vhd $disk; Seed $disk 2 59
            $old=(Get-Item $disk).Length; $new=$old+4096
            $s=[IO.File]::Open($disk,[IO.FileMode]::Open,[IO.FileAccess]::Write)
            try{$s.SetLength($new)}finally{$s.Dispose()}
            $null=Run @('modify','-n',$disk,'-s',"$new")
            Check $disk; Expect-Sector $disk 2 59; Size $disk 8; Native $disk 8MB
            $null=Run @('modify','-n',$disk,'-s',"$old")
            $s=[IO.File]::Open($disk,[IO.FileMode]::Open,[IO.FileAccess]::Write)
            try{$s.SetLength($old)}finally{$s.Dispose()}
            Check $disk; Expect-Sector $disk 2 59
        }
        'qemu-import' {
            foreach($kind in @('fixed','dynamic')) {
                $p=Fixture "qemu-$kind.vhd"; $raw=Fixture "input-$kind.raw"
                $s=[IO.File]::Create($raw);try{$s.SetLength(8MB);$null=$s.Seek(512,[IO.SeekOrigin]::Begin);$s.Write((Pattern 102))}finally{$s.Dispose()}
                $null=Run @('convert','-f','raw','-O','vpc','-o',"subformat=$kind,force_size=on",$raw,$p) -Tool $QemuImg
                Check $p; Size $p 8; Expect-Sector $p 1 102
                # QEMU creates an NTFS sparse host file. Probe an identical, ordinary
                # file because Windows' VHD provider rejects sparse host containers.
                $native=Fixture "native-$kind.vhd"
                $src=[IO.File]::OpenRead($p);$dst=[IO.File]::Create($native)
                try{$src.CopyTo($dst)}finally{$src.Dispose();$dst.Dispose()}
                Require ((Get-FileHash $p).Hash -eq (Get-FileHash $native).Hash) 'Native-probe container copy has identical image bytes'
                $receipt.checks+="QEMU host attributes: $((Get-Item $p).Attributes); copied container: $((Get-Item $native).Attributes)"
                Native $native 8MB
                $before=(Get-FileHash $p).Hash
                $null=Run @('resize','-n',$p,'-j',$journal,'-s','10') 1
                Require ((Get-FileHash $p).Hash -eq $before -and -not(Test-Path $journal)) 'Non-Xen creator resize is explicitly refused without mutation'
            }
        }
        'locked-readonly' {
            New-Vhd $disk; $before=(Get-FileHash $disk).Hash
            $lock=[IO.File]::Open($disk,[IO.FileMode]::Open,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
            try{$null=Run @('query','-n',$disk,'-v') 1}finally{$lock.Dispose();$lock=$null}
            (Get-Item $disk).IsReadOnly=$true
            try{$null=Run @('set','-n',$disk,'-f','hidden','-v','1') 1}finally{(Get-Item $disk).IsReadOnly=$false}
            Require ((Get-FileHash $disk).Hash -eq $before) 'Locked/read-only refusals preserve image'
        }
        default { throw "Unknown case $Case" }
    }
    $receipt.status='passed'
} catch {
    $receipt.status='failed'; $receipt.error=$_.Exception.Message
    $receipt.errorDetail=$_.ScriptStackTrace
} finally {
    if($null -ne $lock){$lock.Dispose()}
    $receipt.mediaFiles=@()
    try {
        foreach($p in $files) {
            if([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($p)) -ne $media){throw 'Cleanup escaped owned directory'}
            if(Test-Path -LiteralPath $p){
                $receipt.mediaFiles+=@{name=[IO.Path]::GetFileName($p);length=(Get-Item $p).Length;sha256=(Get-FileHash $p).Hash}
                (Get-Item $p).IsReadOnly=$false
                Remove-Item -LiteralPath $p -Force
            }
            if(Test-Path -LiteralPath $p){throw "Image remains: $p"}
        }
        Remove-Item -LiteralPath $media
        $receipt.mediaDeleted=-not(Test-Path -LiteralPath $media)
    } catch {$receipt.status='failed';$receipt.cleanupError=$_.Exception.Message}
    $receipt.finishedUtc=[DateTime]::UtcNow.ToString('o')
    $receipt|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $evidence 'result.json')
}
Write-Output "$Case`: $($receipt.status); $($receipt.invocations.Count) invocations; mediaDeleted=$($receipt.mediaDeleted); $evidence"
if($receipt.status -ne 'passed') {if($receipt.Contains('error')){Write-Output $receipt.error};exit 1}

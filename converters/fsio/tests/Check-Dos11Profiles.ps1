#requires -Version 7.0
param([Parameter(Mandatory)][string]$Executable,[Parameter(Mandatory)][string]$EvidenceRoot,
      [ValidateSet('boundaries','malformed','operations','geometry','edges')][string]$Case='boundaries')
$ErrorActionPreference='Stop';Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot 'Dos11-Fixtures.ps1')
$Executable=(Resolve-Path -LiteralPath $Executable).Path
$run=Join-Path ([IO.Path]::GetFullPath($EvidenceRoot)) ($Case+'-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $run -Force | Out-Null
$rows=[Collections.Generic.List[object]]::new();$script:sequence=0
function Assert([bool]$Condition,[string]$Message){if(-not $Condition){throw $Message}}
function Hash([byte[]]$Bytes){[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($Bytes))}
function Same([byte[]]$A,[byte[]]$B,[string]$Label){Assert ($A.Length -eq $B.Length -and (Hash $A) -eq (Hash $B)) "$Label bytes differ: $($A.Length) / $($B.Length)"}
function Run-Fsio([string[]]$Commands,[string]$ErrorPattern='') {
 $script:sequence++;$stem=Join-Path $script:record ('command-{0:D3}' -f $script:sequence)
 $psi=[Diagnostics.ProcessStartInfo]::new($Executable);$psi.UseShellExecute=$false;$psi.CreateNoWindow=$true;$psi.WorkingDirectory=$script:work;$psi.RedirectStandardInput=$true;$psi.RedirectStandardOutput=$true;$psi.RedirectStandardError=$true
 $psi.Environment['PATH']="$env:SystemRoot\System32;$env:SystemRoot";foreach($key in 'HOME','FSioForceLocal','FSioDebugLog'){$psi.Environment.Remove($key)|Out-Null};$psi.ArgumentList.Add('-q')
 $inputText=($Commands -join "`n")+"`nquit`n";[IO.File]::WriteAllText($stem+'.commands.txt',$inputText)
 $p=[Diagnostics.Process]::new();$p.StartInfo=$psi;$started=$false
 try {
  $started=$p.Start();$outTask=$p.StandardOutput.ReadToEndAsync();$errTask=$p.StandardError.ReadToEndAsync();$p.StandardInput.Write($inputText);$p.StandardInput.Close()
  $timedOut=-not $p.WaitForExit(45000);if($timedOut){$p.Kill($true);$p.WaitForExit()}
  $out=$outTask.GetAwaiter().GetResult();$err=$errTask.GetAwaiter().GetResult();[IO.File]::WriteAllText($stem+'.stdout.txt',$out);[IO.File]::WriteAllText($stem+'.stderr.txt',$err)
  @{exitCode=$p.ExitCode;timedOut=$timedOut;executableSha256=(Get-FileHash -LiteralPath $Executable).Hash} | ConvertTo-Json | Set-Content ($stem+'.json')
  Assert (-not $timedOut -and $p.ExitCode -eq 0) 'fsio crashed or timed out'
  if($ErrorPattern){Assert ($err -match $ErrorPattern) "Missing diagnostic $ErrorPattern : $err"}else{Assert ([string]::IsNullOrEmpty($err)) "Unexpected stderr: $err"}
  $out
 }finally{if($started -and -not $p.HasExited){$p.Kill($true);$p.WaitForExit()};$p.Dispose()}
}
function Test-Case([string]$Id,[scriptblock]$Body) {
 $script:work=[IO.Path]::GetFullPath((Join-Path 'G:\SimtoolsDosProfiles' ($Id+'-'+[guid]::NewGuid().ToString('N'))));$script:record=Join-Path $run $Id
 New-Item -ItemType Directory -Path $script:work,$script:record -Force | Out-Null
 $row=[ordered]@{id=$Id;kind='derived-rule-regression';passed=$false;cleanupVerified=$false;workingDirectory=$script:work}
 try{& $Body;$row.passed=$true}catch{$row.error=$_.Exception.Message}
 finally{
  Assert ($script:work.StartsWith('G:\SimtoolsDosProfiles\',[StringComparison]::OrdinalIgnoreCase)) 'Cleanup escaped G: root'
  foreach($disk in Get-ChildItem -LiteralPath $script:work -File | Where-Object Extension -In '.dsk','.img'){$row[$disk.Name+'-sha256']=(Get-FileHash -LiteralPath $disk.FullName).Hash}
  Remove-Item -LiteralPath $script:work -Recurse -Force;$row.cleanupVerified=-not(Test-Path -LiteralPath $script:work)
  $row | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $script:record 'receipt.json');$rows.Add($row)
  $rows | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $run 'results.json')
 }
 if(-not $row.passed){throw "$Id failed: $($row.error) ($script:record)"}
}
function Save-Image([byte[]]$Image,[string]$Name='disk.dsk'){[IO.File]::WriteAllBytes((Join-Path $script:work $Name),$Image)}
function Read-Image([string]$Name='disk.dsk'){,[IO.File]::ReadAllBytes((Join-Path $script:work $Name))}
function Input-Bytes([int]$Length){$b=[byte[]]::new($Length);for($i=0;$i -lt $Length;$i++){$b[$i]=[byte](($i*73+19)%256)};[IO.File]::WriteAllBytes((Join-Path $script:work 'input.bin'),$b);,$b}
$profiles=@('dos-v004a','dos-v09-19','dos-v10-01a','xxdp-rk05-1976','xxdp-rl02-xm25')
if($Case -eq 'boundaries') {
 foreach($profile in $profiles){foreach($layout in 'linked','contiguous'){foreach($length in 0,1,2,15,16,17,509,510,511,512,513,1019,1020,1021,1023,1024,1025){
  Test-Case "$profile-$layout-$length" {
   $image=New-DosDerivedImage $profile;Save-Image $image;$input=Input-Bytes $length;$before=Hash $image
   $contig=$layout -eq 'contiguous';$reject=$contig -and ($profile -eq 'xxdp-rl02-xm25' -or ($profile -eq 'xxdp-rk05-1976' -and $length -eq 0))
   $flag=if($contig){'-c 0'}else{''}
   if($reject){Run-Fsio @("mount -p $profile dd disk.dsk dos11","copy $flag input.bin dd:SAMPLE.BIN",'umount dd') 'contiguous output' | Out-Null;Assert ((Hash (Read-Image)) -eq $before) 'Rejected output changed disk';return}
   Run-Fsio @("mount -p $profile dd disk.dsk dos11","copy $flag input.bin dd:SAMPLE.BIN",'copy dd:SAMPLE.BIN out.bin','copy -r dd:SAMPLE.BIN raw.bin','info dd:','umount dd') | Out-Null
   $actual=Read-Image;$entries=Dos-Entries $actual;Assert ($entries.Count -eq 1) 'Wrong entry count';$e=$entries[0];$raw=Dos-Payload $actual $e
   $blocks=if($contig){[Math]::Max(1,[int][Math]::Ceiling($length/512))}else{[int][Math]::Floor($length/510)+1};$payload=if($contig){512}else{510}
   Assert ($e.words[6] -eq $blocks) 'Native allocation convention differs'
   $rounded=[byte[]]::new($blocks*$payload);$input.CopyTo($rounded,0);Same $raw.bytes $rounded 'Physical payload';Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'raw.bin'))) $rounded 'Raw export'
   $later=$profile -in 'dos-v09-19','dos-v10-01a';$expected=if($later){,$input}else{,$rounded}
   Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'out.bin'))) $expected 'Logical export'
   $ebp=if(-not $later){0}elseif($contig){if($length){($length-1)%512+1}else{0}}else{$length%510+2}
   Assert ($e.words[4] -eq $ebp) 'Fifth word differs'
   Assert ($e.words[8] -eq $(if($profile -like 'xxdp-*'){0}else{155})) 'Ninth word differs'
   Same ([byte[]]$actual[0..1023]) ([byte[]]$image[0..1023]) 'Boot/MFD header'
   if($profile -eq 'xxdp-rl02-xm25'){Same ([byte[]]$actual[(170*512)..(202*512-1)]) ([byte[]]$image[(170*512)..(202*512-1)]) 'Device tables';Same ([byte[]]$actual[(20460*512)..($actual.Length-1)]) ([byte[]]$image[(20460*512)..($image.Length-1)]) 'Unsupported physical tail'}
   @{entry=$e;blocks=$raw.blocks;logicalBytes=$expected.Length;physicalBytes=$rounded.Length;logicalSha256=(Hash $expected);physicalSha256=(Hash $rounded)} | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $script:record 'comparison.json')
  }
 }}}
} elseif($Case -eq 'malformed') {
 foreach($fault in 'ebp-0','ebp-1','ebp-513','ebp-65535','last-outside','cycle','truncated-chain','long-chain','start-zero','extent-overflow','cross-link','metadata-overlap','free-data','mfd-cycle','ufd-cycle','map-cycle','map-length','entry-size','unaligned','map-overflow') {
  Test-Case $fault {
   $image=New-DosDerivedImage 'dos-v09-19';Dos-InjectFile $image 'SAMPLE.BIN' @(20,21) 19
   switch($fault) {
    'ebp-0' {Dos-Put $image 2 5 0};'ebp-1'{Dos-Put $image 2 5 1};'ebp-513'{Dos-Put $image 2 5 513};'ebp-65535'{Dos-Put $image 2 5 65535}
    'last-outside'{Dos-Put $image 2 8 100};'cycle'{Dos-Put $image 21 0 20};'truncated-chain'{Dos-Put $image 20 0 0};'long-chain'{Dos-Put $image 21 0 22}
    'start-zero'{Dos-Put $image 2 6 0};'extent-overflow'{Dos-Put $image 2 4 32768;Dos-Put $image 2 6 4799}
    'cross-link'{Dos-InjectFile $image 'OTHER.BIN' @(21) 19 -Slot 1};'metadata-overlap'{Dos-Put $image 2 6 2};'free-data'{Dos-SetUsed $image 21 $false}
    'mfd-cycle'{Dos-Put $image 4794 0 4794};'ufd-cycle'{Dos-Put $image 2 0 2};'map-cycle'{Dos-Put $image 4799 0 4795};'map-length'{Dos-Put $image 4795 2 65535};'entry-size'{Dos-Put $image 4794 3 0}
    'unaligned'{$image=[byte[]]$image[0..($image.Length-2)]}
    'map-overflow'{for($b=50;$b -lt 179;$b++){Dos-Put $image $b 0 $(if($b -eq 178){0}else{$b+1});Dos-Put $image $b 1 ($b-49);Dos-Put $image $b 2 60;Dos-Put $image $b 3 50};Dos-Put $image 1 2 50}
   }
   Save-Image $image;$before=Hash $image
   Run-Fsio @('mount -p dos-v09-19 dd disk.dsk dos11','copy dd:SAMPLE.BIN out.bin','umount dd') 'invalid|ambiguous|unsafe|outside|wrong|conflict|cyclic|overlapping|unaligned|unaddressable' | Out-Null
   Assert ((Hash (Read-Image)) -eq $before) 'Malformed case changed disk'
  }
 }
 foreach($profile in 'dos-v09-19','dos-v10-01a') {Test-Case "$profile-empty-close" {
  $image=New-DosDerivedImage $profile;Dos-InjectFile $image 'SAMPLE.BIN' @(20,21,22) 512 -Contiguous -Last 19;Save-Image $image
  Run-Fsio @("mount -p $profile dd disk.dsk dos11",'copy dd:SAMPLE.BIN bad.bin','copy -r dd:SAMPLE.BIN raw.bin','umount dd') 'empty-CLOSE anomaly' | Out-Null
  Assert (-not(Test-Path (Join-Path $script:work 'bad.bin'))) 'Anomaly logical export created a file';Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'raw.bin'))) ([byte[]]::new(1536)) 'Anomaly raw payload'
 }}
 Test-Case 'profile-cli-rejections' {
  $image=New-DosDerivedImage 'dos-v004a';Save-Image $image;$null=Input-Bytes 17
  Run-Fsio @('mount -p bogus dd disk.dsk dos11','mount -p xxdp-rl02-xm25 dd disk.dsk dos11','mount -p dos-v004a dd disk.dsk rt11','mount -p dos-v004a -o 1 dd disk.dsk dos11') 'profile' | Out-Null
  Run-Fsio @('mount -p DOS-V004A dd disk.dsk dos11','copy input.bin dd:SAMPLE.BIN','copy -ar dd:SAMPLE.BIN raw.bin','copy -r dd:SAMPLE.BIN dd:OTHER.BIN','copy input.bin dd:SAMPLE.BIN','info dd:','umount dd') 'requires binary.*|already exists' | Out-Null
  $after=Hash (Read-Image);Run-Fsio @('mount -rp dos-v004a dd disk.dsk dos11','copy input.bin dd:OTHER.BIN','delete dd:SAMPLE.BIN','umount dd') 'read-only' | Out-Null;Assert ((Hash (Read-Image)) -eq $after) 'Read-only mutation'
 }
} elseif($Case -eq 'operations') {
 foreach($profile in $profiles) {Test-Case "$profile-copy-directory-reuse" {
  $image=New-DosDerivedImage $profile;Save-Image $image;Save-Image $image 'other.dsk';$null=Input-Bytes 510
  $commands=@("mount -p $profile dd disk.dsk dos11","mount -p $profile ee other.dsk dos11",'copy input.bin dd:SAMPLE.BIN','copy dd:SAMPLE.BIN ee:COPY.BIN','copy ee:COPY.BIN dd:AGAIN.BIN')
  for($i=0;$i -lt 57;$i++){$commands+='copy input.bin dd:F{0:D5}.BIN' -f $i};$commands+=@('umount ee','umount dd');Run-Fsio $commands | Out-Null
  $disk=Read-Image;$entries=Dos-Entries $disk;Assert ($entries.Count -eq 59) 'Directory crossing lost entries'
  $a=@($entries|Where-Object name -EQ 'SAMPLE.BIN')[0];$b=@($entries|Where-Object name -EQ 'AGAIN.BIN')[0]
  Assert ($a.words[6] -eq 2 -and $b.words[6] -eq 2) 'Same-profile copy accumulated padding';Same (Dos-Payload $disk $a).bytes (Dos-Payload $disk $b).bytes 'Same-profile payload'
  Assert ($a.words[3] -eq $b.words[3] -and $a.words[4] -eq $b.words[4] -and $a.words[8] -eq $b.words[8]) 'Copied metadata differs'
  Run-Fsio @("mount -p $profile dd disk.dsk dos11",'delete dd:SAMPLE.BIN','copy input.bin dd:NEW.BIN','umount dd') | Out-Null
  $new=@((Dos-Entries (Read-Image))|Where-Object name -EQ 'NEW.BIN')[0];Assert ($new.words[5] -eq $a.words[5]) 'Deleted space was not reused'
 }}
 foreach($profile in 'dos-v09-19','dos-v10-01a') {foreach($ebp in 0,512){foreach($last in 0,20,22){Test-Case "$profile-contiguous-ebp$ebp-last$last" {
  $image=New-DosDerivedImage $profile;Dos-InjectFile $image 'SAMPLE.BIN' @(20,21,22) $ebp -Contiguous -Last $last;Save-Image $image;Save-Image (New-DosDerivedImage $profile) 'other.dsk'
  if($last -eq 0 -and $ebp -ne 0){Run-Fsio @("mount -p $profile dd disk.dsk dos11",'copy dd:SAMPLE.BIN out.bin','umount dd') 'last block' | Out-Null;return}
  Run-Fsio @("mount -p $profile dd disk.dsk dos11","mount -p $profile ee other.dsk dos11",'copy dd:SAMPLE.BIN out.bin','copy dd:SAMPLE.BIN ee:COPY.BIN','copy ee:COPY.BIN copy.bin','umount ee','umount dd') | Out-Null
  $n=if($last){($last-20+1)*512}else{0};Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'out.bin'))) ([byte[]]::new($n)) 'ALLOC logical size';Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'copy.bin'))) ([byte[]]::new($n)) 'ALLOC preserved copy'
  $copy=(Dos-Entries (Read-Image 'other.dsk'))[0];Assert ($copy.words[6] -eq 3 -and $copy.words[4] -eq $ebp) 'ALLOC extent/EBP was normalized'
 }}}}
} elseif($Case -eq 'edges') {
 foreach($source in $profiles){foreach($destination in $profiles){if($source -eq $destination){continue};Test-Case "$source-to-$destination" {
  Save-Image (New-DosDerivedImage $source);Save-Image (New-DosDerivedImage $destination) 'other.dsk';$input=Input-Bytes 17
  Run-Fsio @("mount -p $source dd disk.dsk dos11","mount -p $destination ee other.dsk dos11",'copy input.bin dd:SAMPLE.BIN','copy dd:SAMPLE.BIN ee:COPY.BIN','copy ee:COPY.BIN out.bin','umount ee','umount dd') | Out-Null
  $sourceLength=if($source -in 'dos-v09-19','dos-v10-01a'){17}else{510};$blocks=[int][Math]::Floor($sourceLength/510)+1
  $n=if($destination -in 'dos-v09-19','dos-v10-01a'){$sourceLength}else{$blocks*510};$expected=[byte[]]::new($n);$input.CopyTo($expected,0)
  Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'out.bin'))) $expected 'Cross-profile stream'
  Assert ((Dos-Entries (Read-Image 'other.dsk'))[0].words[6] -eq $blocks) 'Cross-profile allocation'
 }}}
 foreach($profile in $profiles[0..3]){Test-Case "$profile-fragmented-contiguous" {
  $image=New-DosDerivedImage $profile;foreach($map in (Dos-MapBlocks $image)){for($w=4;$w -lt 64;$w++){Dos-Put $image $map $w 65535}}
  foreach($b in 300,302,304){Dos-SetUsed $image $b $false};Save-Image $image;$null=Input-Bytes 513;$before=Hash $image
  Run-Fsio @("mount -p $profile dd disk.dsk dos11",'copy -c 0 input.bin dd:FAIL.BIN','umount dd') 'contiguous space' | Out-Null;Assert ((Hash (Read-Image)) -eq $before) 'Fragmented failure mutated disk'
  Run-Fsio @("mount -p $profile dd disk.dsk dos11",'copy input.bin dd:PASS.BIN','umount dd') | Out-Null
  Assert (((Dos-Payload (Read-Image) ((Dos-Entries (Read-Image))[0])).blocks -join ',') -eq '300,302') 'Linked fragmentation allocation'
 }}
 Test-Case 'rl02-archived-header-preserved' {
  $image=New-DosDerivedImage 'xxdp-rl02-xm25';Dos-Put $image 1 6 513;Dos-Put $image 1 8 203;Dos-Put $image 1 12 0;Dos-SetUsed $image 202
  $image[202*512]=93;Save-Image $image;$null=Input-Bytes 1
  Run-Fsio @('mount -p xxdp-rl02-xm25 dd disk.dsk dos11','copy input.bin dd:SAMPLE.BIN','delete dd:SAMPLE.BIN','umount dd') | Out-Null
  $after=Read-Image;Same ([byte[]]$after[512..1023]) ([byte[]]$image[512..1023]) 'Opaque header';Assert ($after[202*512] -eq 93) '203-block preallocation changed'
 }
 foreach($fault in 'first-map-pointer','duplicate-name'){Test-Case $fault {
  $image=New-DosDerivedImage 'dos-v09-19';Dos-InjectFile $image 'SAMPLE.BIN' @(20) 19
  if($fault -eq 'first-map-pointer'){Dos-Put $image 4795 3 4796}else{Dos-InjectFile $image 'SAMPLE.BIN' @(21) 19 -Slot 1}
  Save-Image $image;$before=Hash $image;Run-Fsio @('mount -p dos-v09-19 dd disk.dsk dos11') 'invalid|unsafe' | Out-Null;Assert ((Hash (Read-Image)) -eq $before) 'Malformed metadata changed'
 }}
 Test-Case 'legacy-zero-and-size-overflow' {
  $image=New-DosDerivedImage 'dos-v004a';Dos-InjectFile $image 'SAMPLE.BIN' @(20) 0;Save-Image $image;$null=Input-Bytes 17;$before=Hash $image
  Run-Fsio @('mount dd disk.dsk dos11','copy dd:SAMPLE.BIN bad.bin','copy -r dd:SAMPLE.BIN raw.bin','copy -c 18446744073709551615 input.bin dd:FAIL.BIN','copy -c -1 input.bin dd:FAIL.BIN','umount dd') 'ambiguous|overflowing' | Out-Null
  Assert (-not(Test-Path (Join-Path $script:work 'bad.bin'))) 'Legacy ambiguous export created output';Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'raw.bin'))) ([byte[]]::new(510)) 'Legacy safe raw';Assert ((Hash (Read-Image)) -eq $before) 'Rejected sizes changed disk'
 }
} elseif($Case -eq 'geometry') {
 foreach($profile in $profiles) {Test-Case "$profile-full-tail-reuse" {
  $image=New-DosDerivedImage $profile;$maps=Dos-MapBlocks $image;$supported=if($profile -eq 'xxdp-rl02-xm25'){20460}else{4800}
  # Retain only blocks 959,960 and the final usable data block as free.
  $last=if($profile -eq 'xxdp-rl02-xm25'){20459}elseif($profile -eq 'xxdp-rk05-1976'){4783}else{4793}
  foreach($map in $maps){for($w=4;$w -lt 64;$w++){Dos-Put $image $map $w 65535}}
  foreach($b in 959,960,$last){Dos-SetUsed $image $b $false};Save-Image $image;$null=Input-Bytes 1020
  Run-Fsio @("mount -p $profile dd disk.dsk dos11",'copy input.bin dd:FULL.BIN','info dd:','umount dd') | Out-Null
  $full=Read-Image;$entry=(Dos-Entries $full)[0];$payload=Dos-Payload $full $entry;Assert (($payload.blocks -join ',') -eq "959,960,$last") 'Allocation did not cross map/tail correctly'
  $hash=Hash $full;Run-Fsio @("mount -p $profile dd disk.dsk dos11",'copy input.bin dd:FAIL.BIN','umount dd') 'no space' | Out-Null;Assert ((Hash (Read-Image)) -eq $hash) 'No-space request changed disk'
  Run-Fsio @("mount -p $profile dd disk.dsk dos11",'delete dd:FULL.BIN','copy input.bin dd:REUSE.BIN','umount dd') | Out-Null
  $reuse=Dos-Payload (Read-Image) ((Dos-Entries (Read-Image))[0]);Assert (($reuse.blocks -join ',') -eq "959,960,$last") 'Final blocks not reused'
 }}
 foreach($profile in 'xxdp-rk05-1976','xxdp-rl02-xm25'){Test-Case "$profile-fixed-directory-full" {
  $image=New-DosDerivedImage $profile;$ufd=if($profile -eq 'xxdp-rl02-xm25'){24}else{3};$count=if($profile -eq 'xxdp-rl02-xm25'){146}else{16};$seq=0
  for($b=$ufd;$b -lt $ufd+$count;$b++){for($w=1;$w+9 -le 256;$w+=9){$stem=('F{0:D5}' -f $seq++);Dos-Put $image $b $w (Dos-Rad $stem.Substring(0,3));Dos-Put $image $b ($w+1) (Dos-Rad $stem.Substring(3,3));Dos-Put $image $b ($w+2) (Dos-Rad 'BIN')}}
  Save-Image $image;$null=Input-Bytes 1;$before=Hash $image;Run-Fsio @("mount -p $profile dd disk.dsk dos11",'copy input.bin dd:FAIL.BIN','umount dd') 'fixed XXDP directory is full' | Out-Null;Assert ((Hash (Read-Image)) -eq $before) 'Full directory changed disk'
 }}
}
@{passed=$true;group=$Case;cases=$rows.Count;executable=$Executable;sha256=(Get-FileHash -LiteralPath $Executable).Hash;allMediaDeleted=(@($rows|Where-Object{-not $_.cleanupVerified}).Count -eq 0);completedUtc=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json | Set-Content (Join-Path $run 'summary.json')
"PASS $Case : $($rows.Count) cases; media cleanup verified; $run"

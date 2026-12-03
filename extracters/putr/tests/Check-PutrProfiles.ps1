#requires -Version 7.0
param([string]$Executable='D:\GitHub\simtools\extracters\putr\putr.com',
 [string]$EvidenceRoot='D:\GitHub\simtools\bld\dos\putr\profile-checks',
 [ValidateSet('read','boundaries','malformed','operations','geometry','edges','io','segments','interop')][string]$Case='read')
$ErrorActionPreference='Stop';Set-StrictMode -Version Latest
. 'D:\GitHub\simtools\converters\fsio\tests\Dos11-Fixtures.ps1'
$run=Join-Path $EvidenceRoot ($Case+'-'+[guid]::NewGuid().ToString('N'));New-Item -ItemType Directory $run|Out-Null
& 'C:\gcc-winlibs-x86_64\bin\nasm.exe' -f bin (Join-Path $PSScriptRoot 'capture.asm') -o (Join-Path $run 'CAPTURE.COM')
if($LASTEXITCODE){throw 'Capture build failed'}
$rows=[Collections.Generic.List[object]]::new();$script:sequence=0
function Assert([bool]$c,[string]$message){if(-not $c){throw $message}}
function Hash([byte[]]$b){[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($b))}
function Same([byte[]]$a,[byte[]]$b,[string]$message){Assert ($a.Length -eq $b.Length -and (Hash $a) -eq (Hash $b)) "$message ($($a.Length)/$($b.Length))"}
function Putr-Mount([string]$profile,[string]$drive='X',[string]$image='DISK.DSK'){
 $medium=if($profile -eq 'xxdp-rl02-xm25'){'RL02 /XXDP'}else{'RK05 /DOSBATCH'}
 "MOUNT $drive`: $image /$medium /PROFILE:$profile"
}
function Run-Putr([string[]]$commands,[string]$errorPattern=''){
 $script:sequence++;$dir=Join-Path $script:record ('process-{0:D3}' -f $script:sequence);New-Item -ItemType Directory $dir|Out-Null
 [IO.File]::WriteAllText((Join-Path $script:work 'PUTR.INI'),((@('SET MORE OFF')+$commands+@('QUIT')) -join "`r`n")+"`r`n",[Text.Encoding]::ASCII)
 [IO.File]::WriteAllText((Join-Path $script:work 'RUN.BAT'),"@echo off`r`nCAPTURE.COM`r`nif errorlevel 1 goto failed`r`necho OK > CHILD.OK`r`ngoto done`r`n:failed`r`necho FAIL > CHILD.BAD`r`n:done`r`n",[Text.Encoding]::ASCII)
 foreach($name in 'CHILD.OK','CHILD.BAD','PUTR.OUT'){if(Test-Path (Join-Path $script:work $name)){Remove-Item -LiteralPath (Join-Path $script:work $name)}}
 Copy-Item -LiteralPath (Join-Path $script:work 'PUTR.INI') -Destination $dir
 & (Join-Path $PSScriptRoot '..\scripts\Invoke-PutrDosBox.ps1') -WorkingDirectory $script:work -EvidenceDirectory $dir
 $output=Get-Content (Join-Path $script:work 'PUTR.OUT') -Raw;[IO.File]::WriteAllText((Join-Path $dir 'output.txt'),$output)
 Assert (Test-Path (Join-Path $script:work 'CHILD.OK')) 'DOS child failed'
 if($errorPattern){Assert ($output -match $errorPattern) "Missing diagnostic $errorPattern : $output"}else{Assert ($output -notmatch '(?m)^\?|^[A-Z]+\?\s*$') "Unexpected diagnostic: $output"}
 $output
}
function Test-Case([string]$id,[scriptblock]$body){
 $script:work=[IO.Path]::GetFullPath((Join-Path 'G:\SimtoolsPutrProfiles' ($id+'-'+[guid]::NewGuid().ToString('N'))));$script:record=Join-Path $run $id
 New-Item -ItemType Directory $script:work,$script:record|Out-Null
 Copy-Item -LiteralPath $Executable -Destination (Join-Path $script:work 'PUTR.COM');Copy-Item -LiteralPath (Join-Path $run 'CAPTURE.COM') -Destination $script:work
 $receipt=[ordered]@{id=$id;passed=$false;mediaDeleted=$false;kind='derived-rule-fixture';workingDirectory=$script:work;executableSha256=(Get-FileHash $Executable).Hash}
 try{& $body;$receipt.passed=$true}catch{$receipt.error=$_.Exception.Message;$receipt.location=$_.ScriptStackTrace}
 finally{
  Assert ($script:work.StartsWith('G:\SimtoolsPutrProfiles\',[StringComparison]::OrdinalIgnoreCase)) 'Unsafe cleanup'
  foreach($disk in Get-ChildItem $script:work -File -Filter '*.DSK'){$receipt[$disk.Name]=(Get-FileHash $disk.FullName).Hash}
  Remove-Item -LiteralPath $script:work -Recurse -Force;$receipt.mediaDeleted=-not(Test-Path $script:work);$rows.Add($receipt)
  $rows|ConvertTo-Json -Depth 7|Set-Content (Join-Path $run 'results.json')
 }
 if(-not $receipt.passed){throw "$id failed: $($receipt.error) ($script:record)"}
 Write-Host "PASS $id"
}
function Save-Image([byte[]]$bytes,[string]$name='DISK.DSK'){[IO.File]::WriteAllBytes((Join-Path $script:work $name),$bytes)}
function Read-Image([string]$name='DISK.DSK'){,[IO.File]::ReadAllBytes((Join-Path $script:work $name))}
function Run-Fsio([string[]]$commands){
 $exe='D:\GitHub\simtools\converters\fsio\fsio.exe';$psi=[Diagnostics.ProcessStartInfo]::new($exe);$psi.UseShellExecute=$false;$psi.CreateNoWindow=$true;$psi.WorkingDirectory=$script:work;$psi.RedirectStandardInput=$true;$psi.RedirectStandardOutput=$true;$psi.RedirectStandardError=$true;$psi.ArgumentList.Add('-q');$psi.Environment['PATH']="$env:SystemRoot\System32;$env:SystemRoot"
 foreach($key in 'HOME','FSioForceLocal','FSioDebugLog'){$psi.Environment.Remove($key)|Out-Null};$p=[Diagnostics.Process]::new();$p.StartInfo=$psi;$started=$false
 $script:sequence++;$stem=Join-Path $script:record ('fsio-'+$script:sequence);$inputText=($commands -join "`n")+"`nquit`n"
 try{$started=$p.Start();$stdout=$p.StandardOutput.ReadToEndAsync();$stderr=$p.StandardError.ReadToEndAsync();$p.StandardInput.Write($inputText);$p.StandardInput.Close();if(-not $p.WaitForExit(45000)){$p.Kill($true);$p.WaitForExit();throw 'fsio timed out'};$out=$stdout.GetAwaiter().GetResult();$err=$stderr.GetAwaiter().GetResult();[IO.File]::WriteAllText($stem+'.log',$out+"`n"+$err);[IO.File]::WriteAllText($stem+'.commands',$inputText);@{exitCode=$p.ExitCode;sha256=(Get-FileHash $exe).Hash}|ConvertTo-Json|Set-Content ($stem+'.json');Assert ($p.ExitCode -eq 0 -and -not $err) "fsio failed: $err"}
 finally{if($started -and -not $p.HasExited){$p.Kill($true);$p.WaitForExit()};$p.Dispose()}
}
$profiles=@('dos-v004a','dos-v09-19','dos-v10-01a','xxdp-rk05-1976','xxdp-rl02-xm25')
if($Case -eq 'read'){
 foreach($profile in $profiles){Test-Case $profile {
  $image=New-DosDerivedImage $profile;$later=$profile -in 'dos-v09-19','dos-v10-01a';Dos-InjectFile $image 'SAMPLE.BIN' @(300) $(if($later){19}else{0})
  $raw=[byte[]]::new(510);for($i=0;$i -lt 17;$i++){$raw[$i]=[byte](19+$i*7)};$raw.CopyTo($image,300*512+2);Save-Image $image
  $out=Run-Putr @((Putr-Mount $profile),'SHOW X:','COPY/B X:SAMPLE.BIN OUT.BIN','COPY/B/RAW X:SAMPLE.BIN RAW.BIN','DISMOUNT X:')
  Assert ($out -match [regex]::Escape($profile)) 'Profile display missing'
  $expected=if($later){,[byte[]]$raw[0..16]}else{,$raw}
  Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'OUT.BIN'))) $expected 'Profile reader'
  Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'RAW.BIN'))) $raw 'Raw reader';Same (Read-Image) $image 'Read-only operations'
 }}
} elseif($Case -eq 'boundaries'){
 foreach($profile in $profiles){foreach($layout in 'linked','contiguous'){Test-Case "$profile-$layout" {
  $image=New-DosDerivedImage $profile;Save-Image $image;$commands=@((Putr-Mount $profile));$expectedErrors=0;$files=@()
  foreach($n in 0,1,2,15,16,17,509,510,511,512,513,1019,1020,1021,1023,1024,1025){
   $stem=$n.ToString('D5');$inputBytes=[byte[]]::new($n);for($i=0;$i -lt $n;$i++){$inputBytes[$i]=[byte](($i*73+19)%256)}
   [IO.File]::WriteAllBytes((Join-Path $script:work ('I'+$stem+'.BIN')),$inputBytes)
   $flag=if($layout -eq 'contiguous'){'/CONTIGUOUS'}else{''};$commands+="COPY/B$flag I$stem.BIN X:F$stem.BIN"
   $reject=$layout -eq 'contiguous' -and ($profile -eq 'xxdp-rl02-xm25' -or ($profile -eq 'xxdp-rk05-1976' -and $n -eq 0))
   if($reject){$expectedErrors++;continue}
   $commands+="COPY/B X:F$stem.BIN O$stem.BIN";$commands+="COPY/B/RAW X:F$stem.BIN R$stem.BIN"
   $files+=@{stem=$stem;n=$n;input=$inputBytes}
  }
  $commands+=@('SHOW X:','DISMOUNT X:');$pattern=if($expectedErrors){'Contiguous output unsupported'}else{''};$output=Run-Putr $commands $pattern
  Assert ([regex]::Matches($output,'(?m)^\?').Count -eq $expectedErrors) 'Unexpected number of diagnostics'
  $disk=Read-Image;$entries=Dos-Entries $disk;Assert ($entries.Count -eq $files.Count) 'Wrong file count'
  foreach($f in $files){
   $e=@($entries|Where-Object name -EQ ('F'+$f.stem+'.BIN'))[0];$contiguous=$layout -eq 'contiguous';$blocks=if($contiguous){[Math]::Max(1,[int][Math]::Ceiling($f.n/512))}else{[int][Math]::Floor($f.n/510)+1}
   $raw=[byte[]]::new($blocks*$(if($contiguous){512}else{510}));$f.input.CopyTo($raw,0);$logical=if($profile -in 'dos-v09-19','dos-v10-01a'){,$f.input}else{,$raw}
   Same ([IO.File]::ReadAllBytes((Join-Path $script:work ('O'+$f.stem+'.BIN')))) $logical 'Logical boundary'
   Same ([IO.File]::ReadAllBytes((Join-Path $script:work ('R'+$f.stem+'.BIN')))) $raw 'Raw boundary';Same (Dos-Payload $disk $e).bytes $raw 'Independent physical payload'
   Assert ($e.words[6] -eq $blocks -and (($e.words[3] -band 32768) -ne 0) -eq $contiguous) 'Layout/allocation mismatch'
   $ebp=if($profile -notin 'dos-v09-19','dos-v10-01a'){0}elseif($contiguous){if($f.n){($f.n-1)%512+1}else{0}}else{$f.n%510+2}
   Assert ($e.words[4] -eq $ebp -and $e.words[8] -eq $(if($profile -like 'xxdp-*'){0}else{155})) 'EOF/protection fields differ'
  }
  if(-not $files.Count){Same $disk $image 'Unsupported layout changed disk'}
  Same ([byte[]]$disk[0..1023]) ([byte[]]$image[0..1023]) 'Boot/header preservation'
 }}}
} elseif($Case -eq 'operations'){
 foreach($profile in $profiles){Test-Case "$profile-directory-copy-replace" {
  $image=New-DosDerivedImage $profile;Save-Image $image;Save-Image $image 'OTHER.DSK';[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](1..255+1..255))
  $commands=@((Putr-Mount $profile),(Putr-Mount $profile 'Y' 'OTHER.DSK'),'COPY/B INPUT.BIN X:SAMPLE.BIN','COPY/B X:SAMPLE.BIN Y:COPY.BIN','COPY/B Y:COPY.BIN X:AGAIN.BIN')
  for($i=0;$i -lt 57;$i++){$commands+='COPY/B INPUT.BIN X:F{0:D5}.BIN' -f $i};$commands+=@('DISMOUNT X:','DISMOUNT Y:');Run-Putr $commands|Out-Null
  $disk=Read-Image;$entries=Dos-Entries $disk;Assert ($entries.Count -eq 59) 'Directory extension lost entries';$a=@($entries|Where-Object name -EQ 'SAMPLE.BIN')[0];$b=@($entries|Where-Object name -EQ 'AGAIN.BIN')[0]
  Assert ($a.words[6] -eq 2 -and $b.words[6] -eq 2) 'Same-profile padding accumulated';Same (Dos-Payload $disk $a).bytes (Dos-Payload $disk $b).bytes 'Same-profile payload'
  foreach($w in 3,4,8){Assert ($a.words[$w] -eq $b.words[$w]) 'Same-profile metadata changed'}
  [IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](91,92,93));Run-Putr @((Putr-Mount $profile),'COPY/B INPUT.BIN X:SAMPLE.BIN','DELETE/NOQUERY X:AGAIN.BIN','COPY/B INPUT.BIN X:REUSE.BIN','DISMOUNT X:')|Out-Null
  $after=Read-Image;$entry=@((Dos-Entries $after)|Where-Object name -EQ 'SAMPLE.BIN')[0];Assert ($entry.words[6] -eq 1) 'Replacement did not shrink';$p=(Dos-Payload $after $entry).bytes;Same ([byte[]]$p[0..2]) ([byte[]](91,92,93)) 'Replacement payload'
  $reuse=@((Dos-Entries $after)|Where-Object name -EQ 'REUSE.BIN')[0];Assert ($reuse.words[5] -eq $a.words[5]) 'Freed original allocation not reused';Same ([byte[]]$disk[0..1023]) ([byte[]]$image[0..1023]) 'Growth changed boot/header'
 }}
 foreach($profile in $profiles[0..3]){Test-Case "$profile-contiguous-copy-delete" {
  $image=New-DosDerivedImage $profile;$ebp=if($profile -in 'dos-v09-19','dos-v10-01a'){17}else{0};Dos-InjectFile $image 'SAMPLE.BIN' @(300,301,302) $ebp -Contiguous -Last $(if($ebp){301}else{302});Save-Image $image;Save-Image (New-DosDerivedImage $profile) 'OTHER.DSK'
  Run-Putr @((Putr-Mount $profile),(Putr-Mount $profile 'Y' 'OTHER.DSK'),'COPY/B X:SAMPLE.BIN Y:COPY.BIN','COPY/B Y:COPY.BIN OUT.BIN','DELETE/NOQUERY X:SAMPLE.BIN','DISMOUNT X:','DISMOUNT Y:')|Out-Null
  $entry=(Dos-Entries (Read-Image 'OTHER.DSK'))[0];Assert ($entry.words[6] -eq 3 -and $entry.words[4] -eq $ebp -and ($entry.words[3] -band 32768)) 'Contiguous metadata not preserved';Assert ((Dos-Entries (Read-Image)).Count -eq 0) 'Contiguous deletion failed'
  Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'OUT.BIN'))) ([byte[]]::new($(if($ebp){529}else{1536}))) 'Contiguous copied endpoint'
 }}
 foreach($profile in 'dos-v09-19','dos-v10-01a'){Test-Case "$profile-alloc-endpoints" {
  $image=New-DosDerivedImage $profile;$commands=@((Putr-Mount $profile),(Putr-Mount $profile 'Y' 'OTHER.DSK'));$slot=0
  foreach($ebp in 0,512){foreach($lastIndex in -1,0,2){$start=300+$slot*3;$name='F'+$slot.ToString('D5')+'.BIN';Dos-InjectFile $image $name @($start,($start+1),($start+2)) $ebp -Contiguous -Last $(if($lastIndex -lt 0){0}else{$start+$lastIndex}) -Slot $slot
   $commands+="COPY/B X:$name Y:$name";$commands+="COPY/B Y:$name O$slot.BIN";$slot++
  }};Save-Image $image;Save-Image (New-DosDerivedImage $profile) 'OTHER.DSK';$commands+=@('DISMOUNT X:','DISMOUNT Y:');Run-Putr $commands 'Ambiguous EOF'|Out-Null
  foreach($i in 0,1,2,4,5){$n=@(0,512,1536,0,512,1536)[$i];Same ([IO.File]::ReadAllBytes((Join-Path $script:work "O$i.BIN"))) ([byte[]]::new($n)) 'ALLOC endpoint'}
  Assert ((Dos-Entries (Read-Image 'OTHER.DSK')).Count -eq 5) 'Invalid last accepted or valid ALLOC lost'
 }}
} elseif($Case -eq 'malformed'){
 foreach($fault in 'ebp-0','ebp-1','ebp-513','ebp-65535','last-outside','cycle','truncated-chain','long-chain','start-zero','extent-overflow','cross-link','metadata-overlap','free-data','mfd-cycle','ufd-cycle','map-cycle','map-length','entry-size','unaligned','map-overflow','first-map-pointer','duplicate-name','duplicate-uic'){
  Test-Case $fault {
   $image=New-DosDerivedImage 'dos-v09-19';Dos-InjectFile $image 'SAMPLE.BIN' @(300,301) 19
   switch($fault){
    'ebp-0'{Dos-Put $image 2 5 0};'ebp-1'{Dos-Put $image 2 5 1};'ebp-513'{Dos-Put $image 2 5 513};'ebp-65535'{Dos-Put $image 2 5 65535}
    'last-outside'{Dos-Put $image 2 8 100};'cycle'{Dos-Put $image 301 0 300};'truncated-chain'{Dos-Put $image 300 0 0};'long-chain'{Dos-Put $image 301 0 302}
    'start-zero'{Dos-Put $image 2 6 0};'extent-overflow'{Dos-Put $image 2 4 32768;Dos-Put $image 2 6 4799}
    'cross-link'{Dos-InjectFile $image 'OTHER.BIN' @(301) 19 -Slot 1};'metadata-overlap'{Dos-Put $image 2 6 2};'free-data'{Dos-SetUsed $image 301 $false}
    'mfd-cycle'{Dos-Put $image 4794 0 4794};'ufd-cycle'{Dos-Put $image 2 0 2};'map-cycle'{Dos-Put $image 4799 0 4795};'map-length'{Dos-Put $image 4795 2 65535};'entry-size'{Dos-Put $image 4794 3 0}
    'unaligned'{$image=[byte[]]$image[0..($image.Length-2)]}
    'map-overflow'{for($b=50;$b -lt 179;$b++){Dos-Put $image $b 0 $(if($b -eq 178){0}else{$b+1});Dos-Put $image $b 1 ($b-49);Dos-Put $image $b 2 60;Dos-Put $image $b 3 50};Dos-Put $image 1 2 50}
    'first-map-pointer'{Dos-Put $image 4795 3 4796};'duplicate-name'{Dos-InjectFile $image 'SAMPLE.BIN' @(302) 19 -Slot 1}
    'duplicate-uic'{Dos-Put $image 4794 5 257;Dos-Put $image 4794 6 3;Dos-Put $image 4794 7 9;Dos-SetUsed $image 3}
   };Save-Image $image;Run-Putr @((Putr-Mount 'dos-v09-19'),'COPY/B X:SAMPLE.BIN OUT.BIN','DISMOUNT X:') 'Invalid|Ambiguous|conflicts'|Out-Null;Same (Read-Image) $image 'Malformed read mutated disk'
  }
 }
 foreach($profile in 'dos-v09-19','dos-v10-01a'){Test-Case "$profile-empty-close" {
  $image=New-DosDerivedImage $profile;Dos-InjectFile $image 'SAMPLE.BIN' @(300,301,302) 512 -Contiguous -Last 299;Save-Image $image
  Run-Putr @((Putr-Mount $profile),'COPY/B X:SAMPLE.BIN BAD.BIN','COPY/B/RAW X:SAMPLE.BIN RAW.BIN','DISMOUNT X:') 'Ambiguous EOF'|Out-Null
  Assert (-not(Test-Path (Join-Path $script:work 'BAD.BIN'))) 'Anomaly created logical output';Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'RAW.BIN'))) ([byte[]]::new(1536)) 'Raw anomaly';Same (Read-Image) $image 'Anomaly read changed image'
 }}
 Test-Case 'unsafe-volume-write-refused' {
  $image=New-DosDerivedImage 'dos-v09-19';Dos-InjectFile $image 'SAMPLE.BIN' @(300) 19;Dos-InjectFile $image 'OTHER.BIN' @(300) 19 -Slot 1;Save-Image $image;[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](1,2,3))
  Run-Putr @((Putr-Mount 'dos-v09-19'),'COPY/B INPUT.BIN X:NEW.BIN','DELETE/NOQUERY X:SAMPLE.BIN','DISMOUNT X:') 'Unsafe'|Out-Null;Same (Read-Image) $image 'Unsafe mutation changed image'
 }
} elseif($Case -eq 'geometry'){
 foreach($profile in $profiles){Test-Case "$profile-full-tail-reuse" {
  $image=New-DosDerivedImage $profile;$last=if($profile -eq 'xxdp-rl02-xm25'){20459}elseif($profile -eq 'xxdp-rk05-1976'){4783}else{4793}
  foreach($map in (Dos-MapBlocks $image)){for($w=4;$w -lt 64;$w++){Dos-Put $image $map $w 65535}};foreach($b in 959,960,$last){Dos-SetUsed $image $b $false};Save-Image $image;[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]]::new(1020))
  Run-Putr @((Putr-Mount $profile),'COPY/B INPUT.BIN X:FULL.BIN','DISMOUNT X:')|Out-Null;$full=Read-Image;$entry=(Dos-Entries $full)[0];Assert (((Dos-Payload $full $entry).blocks -join ',') -eq "959,960,$last") 'Map/tail allocation'
  Run-Putr @((Putr-Mount $profile),'COPY/B INPUT.BIN X:FULL.BIN','COPY/B INPUT.BIN X:FAIL.BIN','DISMOUNT X:') 'No space'|Out-Null;Same (Read-Image) $full 'Full/replacement failure changed disk'
  Run-Putr @((Putr-Mount $profile),'DELETE/NOQUERY X:FULL.BIN','COPY/B INPUT.BIN X:REUSE.BIN','DISMOUNT X:')|Out-Null;$disk=Read-Image;Assert (((Dos-Payload $disk (Dos-Entries $disk)[0]).blocks -join ',') -eq "959,960,$last") 'Tail reuse'
  if($profile -eq 'xxdp-rl02-xm25'){Same ([byte[]]$disk[(170*512)..(202*512-1)]) ([byte[]]$image[(170*512)..(202*512-1)]) 'RL tables';Same ([byte[]]$disk[(20460*512)..($disk.Length-1)]) ([byte[]]$image[(20460*512)..($image.Length-1)]) 'Unsupported RL tail'}
 }}
 foreach($profile in 'xxdp-rk05-1976','xxdp-rl02-xm25'){Test-Case "$profile-directory-full" {
  $image=New-DosDerivedImage $profile;$ufd=if($profile -eq 'xxdp-rl02-xm25'){24}else{3};$count=if($profile -eq 'xxdp-rl02-xm25'){146}else{16};$seq=0
  for($b=$ufd;$b -lt $ufd+$count;$b++){for($w=1;$w+9 -le 256;$w+=9){$stem=('F{0:D5}' -f $seq++);Dos-Put $image $b $w (Dos-Rad $stem.Substring(0,3));Dos-Put $image $b ($w+1) (Dos-Rad $stem.Substring(3,3));Dos-Put $image $b ($w+2) (Dos-Rad 'BIN')}}
  Save-Image $image;[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](17));Run-Putr @((Putr-Mount $profile),'COPY/B INPUT.BIN X:FAIL.BIN','DISMOUNT X:') 'Fixed XXDP'|Out-Null;Same (Read-Image) $image 'Fixed directory full changed image'
  Run-Putr @((Putr-Mount $profile),'COPY/B INPUT.BIN X:F00000.BIN','DISMOUNT X:')|Out-Null;Assert ((Dos-Entries (Read-Image)).Count -eq $seq) 'Full directory replacement lost slot'
 }}
} elseif($Case -eq 'edges'){
 foreach($source in $profiles){Test-Case "$source-cross-profiles" {
  Save-Image (New-DosDerivedImage $source);[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](1..17));$commands=@((Putr-Mount $source),'COPY/B INPUT.BIN X:SAMPLE.BIN');$index=0
  foreach($dest in $profiles){if($dest -eq $source){continue};Save-Image (New-DosDerivedImage $dest) "D$index.DSK";$commands+=@((Putr-Mount $dest 'Y' "D$index.DSK"),'COPY/B X:SAMPLE.BIN Y:COPY.BIN',"COPY/B Y:COPY.BIN O$index.BIN",'DISMOUNT Y:');$index++};$commands+='DISMOUNT X:';Run-Putr $commands|Out-Null
  $index=0;foreach($dest in $profiles){if($dest -eq $source){continue};$sourceN=if($source -in 'dos-v09-19','dos-v10-01a'){17}else{510};$blocks=[int][Math]::Floor($sourceN/510)+1;$n=if($dest -in 'dos-v09-19','dos-v10-01a'){$sourceN}else{$blocks*510};$expected=[byte[]]::new($n);([byte[]](1..17)).CopyTo($expected,0);Same ([IO.File]::ReadAllBytes((Join-Path $script:work "O$index.BIN"))) $expected 'Cross-profile stream';Assert ((Dos-Entries (Read-Image "D$index.DSK"))[0].words[6] -eq $blocks) 'Cross-profile allocation';$index++}
 }}
 foreach($profile in $profiles[0..3]){Test-Case "$profile-fragmented" {
  $image=New-DosDerivedImage $profile;foreach($map in (Dos-MapBlocks $image)){for($w=4;$w -lt 64;$w++){Dos-Put $image $map $w 65535}};foreach($b in 300,302,304){Dos-SetUsed $image $b $false};Save-Image $image;[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]]::new(513))
  Run-Putr @((Putr-Mount $profile),'COPY/B/CONTIGUOUS INPUT.BIN X:FAIL.BIN','DISMOUNT X:') 'No space'|Out-Null;Same (Read-Image) $image 'Fragmented contiguous failure mutation';Run-Putr @((Putr-Mount $profile),'COPY/B INPUT.BIN X:PASS.BIN','DISMOUNT X:')|Out-Null;Assert (((Dos-Payload (Read-Image) (Dos-Entries (Read-Image))[0]).blocks -join ',') -eq '300,302') 'Fragmented linked allocation'
 }}
 Test-Case 'archived-rl-header' {
  $image=New-DosDerivedImage 'xxdp-rl02-xm25';Dos-Put $image 1 6 513;Dos-Put $image 1 8 203;Dos-Put $image 1 12 0;Dos-SetUsed $image 202;$image[202*512]=93;Save-Image $image;[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](17))
  Run-Putr @((Putr-Mount 'xxdp-rl02-xm25'),'COPY/B INPUT.BIN X:SAMPLE.BIN','DELETE/NOQUERY X:SAMPLE.BIN','DISMOUNT X:')|Out-Null;$after=Read-Image;Same ([byte[]]$after[512..1023]) ([byte[]]$image[512..1023]) 'Opaque RL header';Assert ($after[202*512] -eq 93) 'Archived preallocation'
 }
 Test-Case 'cli-and-readonly' {
  $image=New-DosDerivedImage 'dos-v004a';Dos-InjectFile $image 'SAMPLE.BIN' @(300) 0;Save-Image $image;[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](17))
  Run-Putr @('MOUNT X: DISK.DSK /RK05 /DOSBATCH /PROFILE:BOGUS','MOUNT X: DISK.DSK /RK05 /RT11 /PROFILE:DOS-V004A','MOUNT X: DISK.DSK /RK05 /DOSBATCH /PROFILE:XXDP-RL02-XM25') 'Profile conflicts'|Out-Null
  Run-Putr @((Putr-Mount 'DOS-V004A'),'COPY/ASCII/RAW X:SAMPLE.BIN BAD.BIN','COPY/B/RAW X:SAMPLE.BIN X:BAD.BIN','DISMOUNT X:') 'RAW requires'|Out-Null
  Run-Putr @(((Putr-Mount 'dos-v004a')+' /RONLY'),'COPY/B INPUT.BIN X:NEW.BIN','DELETE/NOQUERY X:SAMPLE.BIN','DISMOUNT X:') 'read.only|write.protect'|Out-Null;Same (Read-Image) $image 'Rejected CLI mutation'
 }
} elseif($Case -eq 'io'){
 foreach($mode in 1..5){foreach($nth in $(if($mode -in 2,4){@(1,2)}else{@(1)})){Test-Case "fault-$mode-$nth" {
  $image=New-DosDerivedImage 'dos-v09-19';Dos-InjectFile $image 'SAMPLE.BIN' @(300) 19;Save-Image $image;[IO.File]::WriteAllBytes((Join-Path $script:work 'INPUT.BIN'),[byte[]](1..17))
  & 'C:\gcc-winlibs-x86_64\bin\nasm.exe' -f bin "-DMODE=$mode" "-DNTH=$nth" (Join-Path $PSScriptRoot 'fault-capture.asm') -o (Join-Path $script:work 'CAPTURE.COM');Assert ($LASTEXITCODE -eq 0) 'Fault helper assembly'
  $copy=if($mode -in 1,3){'COPY/B X:SAMPLE.BIN OUT.BIN'}else{'COPY/B INPUT.BIN X:SAMPLE.BIN'}
  Run-Putr @((Putr-Mount 'dos-v09-19'),$copy,'DISMOUNT X:') 'Invalid|Write/flush failure|I/O error'|Out-Null
  Assert (([IO.File]::ReadAllBytes((Join-Path $script:work 'FIRED.BIN')))[0] -eq 1) 'Fault injection did not fire'
  $after=Read-Image
  if($mode -in 1,3){Same $after $image 'Read fault changed image'}elseif($mode -ne 5){$e=(Dos-Entries $after)[0];Assert ($e.words[5] -eq 300 -and $e.words[4] -eq 19) 'Write fault removed old entry'}
 }}}
} elseif($Case -eq 'segments'){
 foreach($profile in $profiles){Test-Case "$profile-large-and-text" {
  Save-Image (New-DosDerivedImage $profile);Save-Image (New-DosDerivedImage $profile) 'OTHER.DSK';$commands=@((Putr-Mount $profile),(Putr-Mount $profile 'Y' 'OTHER.DSK'));foreach($n in 32769,65536,131073){$bytes=[byte[]]::new($n);for($i=0;$i -lt $n;$i++){$bytes[$i]=[byte](($i*17+3)%256)};[IO.File]::WriteAllBytes((Join-Path $script:work "I$n.BIN"),$bytes);$stem='F'+$n.ToString('X5');$commands+="COPY/B I$n.BIN X:$stem.BIN";$commands+="COPY/B X:$stem.BIN O$n.BIN"}
  [IO.File]::WriteAllBytes((Join-Path $script:work 'TEXT.TXT'),[byte[]](([byte[]](65)*510)+([byte[]](0)*3000)));$commands+=@('COPY/ASCII TEXT.TXT X:TEXT.TXT','COPY/ASCII X:TEXT.TXT OUT.TXT','COPY/ASCII X:TEXT.TXT Y:TEXT.TXT','COPY/ASCII Y:TEXT.TXT BACK.TXT','DISMOUNT X:','DISMOUNT Y:');Run-Putr $commands|Out-Null
  foreach($n in 32769,65536,131073){$len=if($profile -in 'dos-v09-19','dos-v10-01a'){$n}else{([int][Math]::Floor($n/510)+1)*510};$expected=[byte[]]::new($len);([IO.File]::ReadAllBytes((Join-Path $script:work "I$n.BIN"))).CopyTo($expected,0);Same ([IO.File]::ReadAllBytes((Join-Path $script:work "O$n.BIN"))) $expected 'Segment-crossing stream'}
  Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'OUT.TXT'))) ([byte[]]([byte[]](65)*510)) 'Text NUL stripping';Same ([IO.File]::ReadAllBytes((Join-Path $script:work 'BACK.TXT'))) ([byte[]]([byte[]](65)*510)) 'Text shrink';Assert ((Dos-Entries (Read-Image 'OTHER.DSK'))[0].words[6] -eq 2) 'Text allocation did not shrink';$disk=Read-Image;$textEntry=@((Dos-Entries $disk)|Where-Object name -EQ 'TEXT.TXT')[0];$null=Dos-Payload $disk $textEntry
 }}
} elseif($Case -eq 'interop'){
 foreach($profile in $profiles){Test-Case "$profile-fsio-putr-fsio" {
  $image=New-DosDerivedImage $profile;Save-Image $image;Save-Image $image 'OTHER.DSK';$inputs=@();$fsioCommands=@("mount -p $profile dd DISK.DSK dos11");$putrCommands=@((Putr-Mount $profile),(Putr-Mount $profile 'Y' 'OTHER.DSK'))
  foreach($layout in 'linked','contiguous'){foreach($n in 0,1,2,15,16,17,509,510,511,512,513,1019,1020,1021,1023,1024,1025){
   if($layout -eq 'contiguous' -and ($profile -eq 'xxdp-rl02-xm25' -or ($profile -eq 'xxdp-rk05-1976' -and $n -eq 0))){continue}
   $name=$(if($layout -eq 'linked'){'L'}else{'C'})+$n.ToString('D5')+'.BIN';$bytes=[byte[]]::new($n);for($i=0;$i -lt $n;$i++){$bytes[$i]=[byte](($i*73+19)%256)};[IO.File]::WriteAllBytes((Join-Path $script:work $name),$bytes)
   $flag=if($layout -eq 'contiguous'){'-c 0'}else{''};$fsioCommands+="copy $flag $name dd:$name";$putrCommands+=@("COPY/B X:$name O$name","COPY/B X:$name Y:$name")
   $blocks=if($layout -eq 'linked'){[int][Math]::Floor($n/510)+1}else{[Math]::Max(1,[int][Math]::Ceiling($n/512))};$len=if($profile -in 'dos-v09-19','dos-v10-01a'){$n}else{$blocks*$(if($layout -eq 'linked'){510}else{512})};$expected=[byte[]]::new($len);$bytes.CopyTo($expected,0);$inputs+=@{name=$name;expected=$expected}
  }}
  $fsioCommands+='umount dd';Run-Fsio $fsioCommands;$before=Read-Image;$putrCommands+=@('DISMOUNT X:','DISMOUNT Y:');Run-Putr $putrCommands|Out-Null;Same (Read-Image) $before 'Cross-tool source modified'
  $fsioCommands=@("mount -p $profile dd OTHER.DSK dos11");foreach($f in $inputs){$fsioCommands+="copy dd:$($f.name) F$($f.name)"};$fsioCommands+='umount dd';Run-Fsio $fsioCommands
  $dest=Read-Image 'OTHER.DSK';$sourceEntries=Dos-Entries $before;$destEntries=Dos-Entries $dest
  foreach($f in $inputs){Same ([IO.File]::ReadAllBytes((Join-Path $script:work ('O'+$f.name)))) $f.expected 'PUTR reading fsio';Same ([IO.File]::ReadAllBytes((Join-Path $script:work ('F'+$f.name)))) $f.expected 'fsio reading PUTR copy';$a=@($sourceEntries|Where-Object name -EQ $f.name)[0];$b=@($destEntries|Where-Object name -EQ $f.name)[0];foreach($w in 3,4,6,8){Assert ($a.words[$w] -eq $b.words[$w]) 'Cross-tool metadata normalization'};Same (Dos-Payload $before $a).bytes (Dos-Payload $dest $b).bytes 'Cross-tool allocation bytes'}
 }}
 Test-Case 'legacy-bounded-cycle' {
  $image=New-DosDerivedImage 'dos-v004a';Dos-InjectFile $image 'SAMPLE.BIN' @(300,301) 0;Dos-Put $image 301 0 300;Save-Image $image
  Run-Putr @('MOUNT X: DISK.DSK /RK05 /DOSBATCH','COPY/B X:SAMPLE.BIN OUT.BIN','COPY/B/RAW X:SAMPLE.BIN RAW.BIN','DISMOUNT X:') 'Invalid DOS/XXDP'|Out-Null;Same (Read-Image) $image 'Legacy malformed mutation'
 }
} else {throw "Test group not implemented yet: $Case"}
@{passed=$true;group=$Case;cases=$rows.Count;allMediaDeleted=$true;executableSha256=(Get-FileHash $Executable).Hash}|ConvertTo-Json|Set-Content (Join-Path $run 'summary.json')
"PASS $Case : $($rows.Count) cases; $run"

# Derived layouts from the named native observations, not retained native disks.
# No disk is created here: callers own G: creation, lifetime and cleanup.
function Dos-Word([byte[]]$Image,[int]$Block,[int]$Word) { [BitConverter]::ToUInt16($Image,$Block*512+$Word*2) }
function Dos-Put([byte[]]$Image,[int]$Block,[int]$Word,[int]$Value) { [BitConverter]::GetBytes([uint16]$Value).CopyTo($Image,$Block*512+$Word*2) }
function Dos-Rad([string]$Text) {
 $alphabet=' ABCDEFGHIJKLMNOPQRSTUVWXYZ$.%0123456789';$n=0
 foreach($c in $Text.ToUpperInvariant().PadRight(3).ToCharArray()){$n=$n*40+$alphabet.IndexOf($c)};[uint16]$n
}
function Dos-Name([byte[]]$Image,[int]$Block,[int]$Word) {
 $alphabet=' ABCDEFGHIJKLMNOPQRSTUVWXYZ$.%0123456789';$parts=@()
 foreach($offset in 0,1,2){$v=Dos-Word $Image $Block ($Word+$offset);$s='';foreach($d in 1600,40,1){$s+=$alphabet[[int][Math]::Floor($v/$d)];$v%=$d};$parts+=$s}
 ($parts[0]+$parts[1]).TrimEnd()+'.'+$parts[2].TrimEnd()
}
function Dos-MapBlocks([byte[]]$Image) {
 $map=if((Dos-Word $Image 1 0) -eq 0){Dos-Word $Image 1 3}else{Dos-Word $Image 1 2}
 $seen=[Collections.Generic.HashSet[int]]::new();$maps=@()
 while($map){if(-not $seen.Add($map) -or $map*512 -ge $Image.Length){throw 'Invalid derived map chain'};$maps+=$map;$map=Dos-Word $Image $map 0};,$maps
}
function Dos-SetUsed([byte[]]$Image,[int]$Block,[bool]$Used=$true) {
 $maps=Dos-MapBlocks $Image;$map=$maps[[int][Math]::Floor($Block/960)];$word=4+[int][Math]::Floor(($Block%960)/16);$mask=1 -shl ($Block%16);$v=Dos-Word $Image $map $word
 Dos-Put $Image $map $word $(if($Used){$v -bor $mask}else{$v -band (65535 -bxor $mask)})
}
function New-DosDerivedImage([string]$Profile) {
 $rl=$Profile -eq 'xxdp-rl02-xm25';$rkxx=$Profile -eq 'xxdp-rk05-1976'
 $count=if($rl){20480}else{4800};$img=[byte[]]::new($count*512)
 $maps=if($rl){@(2..23)}else{@(4795..4799)}
 $first=if($rl){24}elseif($rkxx){3}else{2};$ufds=if($rl){146}elseif($rkxx){16}else{1}
 if($rl){$header=@(0,24,146,2,22,1,514,20460,202,1,0,170,1,256,255,256,511);for($i=0;$i -lt $header.Count;$i++){Dos-Put $img 1 $i $header[$i]}}
 else {Dos-Put $img 1 0 4794;Dos-Put $img 1 1 5;for($i=0;$i -lt $maps.Count;$i++){Dos-Put $img 1 (2+$i) $maps[$i]};Dos-Put $img 4794 1 257;Dos-Put $img 4794 2 $first;Dos-Put $img 4794 3 9}
 for($i=0;$i -lt $maps.Count;$i++){Dos-Put $img $maps[$i] 0 $(if($i+1 -lt $maps.Count){$maps[$i+1]}else{0});Dos-Put $img $maps[$i] 1 ($i+1);Dos-Put $img $maps[$i] 2 60;Dos-Put $img $maps[$i] 3 $maps[0]}
 for($i=0;$i -lt $ufds;$i++){Dos-Put $img ($first+$i) 0 $(if($i+1 -lt $ufds){$first+$i+1}else{0})}
 $reserved=if($rl){@(0..201)}elseif($rkxx){@(0..63)+@(4784..4799)}else{@(0,1,2)+@(4794..4799)}
 foreach($b in $reserved){Dos-SetUsed $img $b}
 if($rl){for($i=170*512;$i -lt 202*512;$i++){$img[$i]=[byte](($i*13+7)%256)};for($i=20460*512;$i -lt $img.Length;$i++){$img[$i]=0xA7}}
 ,$img
}
function Dos-Entries([byte[]]$Image) {
 $first=if((Dos-Word $Image 1 0) -eq 0){Dos-Word $Image 1 1}else{Dos-Word $Image (Dos-Word $Image 1 0) 2}
 $seen=[Collections.Generic.HashSet[int]]::new();$entries=@()
 for($b=$first;$b;$b=(Dos-Word $Image $b 0)) {
  if(-not $seen.Add($b) -or $b*512 -ge $Image.Length){throw 'Invalid derived UFD'}
  for($w=1;$w+9 -le 256;$w+=9){if((Dos-Word $Image $b $w) -or (Dos-Word $Image $b ($w+1)) -or (Dos-Word $Image $b ($w+2))){$entry=@{name=(Dos-Name $Image $b $w);block=$b;word=$w;words=@(0..8|ForEach-Object{Dos-Word $Image $b ($w+$_)})};$entries+=,$entry}}
 };,$entries
}
function Dos-Payload([byte[]]$Image,$Entry) {
 $contig=($Entry.words[3] -band 32768) -ne 0;$b=$Entry.words[5];$data=[Collections.Generic.List[byte]]::new();$blocks=@();$seen=[Collections.Generic.HashSet[int]]::new()
 for($i=0;$i -lt $Entry.words[6];$i++) {
  if($b -le 0 -or ($b+1)*512 -gt $Image.Length -or -not $seen.Add($b)){throw 'Invalid payload allocation'}
  $blocks+=$b;$offset=$b*512+$(if($contig){0}else{2});$length=if($contig){512}else{510}
  $data.AddRange([byte[]]$Image[$offset..($offset+$length-1)])
  $b=if($contig){$b+1}else{Dos-Word $Image $b 0}
 }
 if(-not $contig -and $b){throw 'Unterminated file chain'}
 @{bytes=$data.ToArray();blocks=$blocks}
}
function Dos-InjectFile([byte[]]$Image,[string]$Name,[int[]]$Blocks,[int]$Ebp,[switch]$Contiguous,[int]$Last=-1,[int]$Slot=0) {
 $first=if((Dos-Word $Image 1 0) -eq 0){Dos-Word $Image 1 1}else{Dos-Word $Image (Dos-Word $Image 1 0) 2}
 $stem=$Name.Split('.')[0].PadRight(6);$b=$first;$w=1+$Slot*9
 if($Last -eq -1){$Last=$Blocks[-1]}
 $fields=@((Dos-Rad $stem.Substring(0,3)),(Dos-Rad $stem.Substring(3,3)),(Dos-Rad $Name.Split('.')[1]),$(if($Contiguous){32768+4074}else{4074}),$Ebp,$Blocks[0],$Blocks.Count,$Last,155)
 for($i=0;$i -lt 9;$i++){Dos-Put $Image $b ($w+$i) $fields[$i]}
 for($i=0;$i -lt $Blocks.Count;$i++){Dos-SetUsed $Image $Blocks[$i];if(-not $Contiguous){Dos-Put $Image $Blocks[$i] 0 $(if($i+1 -lt $Blocks.Count){$Blocks[$i+1]}else{0})}}
}

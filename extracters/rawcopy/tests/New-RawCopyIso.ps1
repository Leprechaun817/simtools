# Deterministic, minimal ISO9660 test medium. Not a general ISO authoring tool.
# 1025 sectors deliberately leave a 2048-byte tail after two 1 MiB reads.
function New-RawCopyIso([string]$Path) {
    $bytes = [byte[]]::new(1025 * 2048)
    function Text([int]$At, [string]$Value) {
        [Text.Encoding]::ASCII.GetBytes($Value).CopyTo($bytes, $At)
    }
    function Little([int]$At, [uint32]$Value, [int]$Width) {
        for ($i=0; $i -lt $Width; $i++) { $bytes[$At+$i] = [byte](($Value -shr (8*$i)) -band 255) }
    }
    function Big([int]$At, [uint32]$Value, [int]$Width) {
        for ($i=0; $i -lt $Width; $i++) { $bytes[$At+$Width-1-$i] = [byte](($Value -shr (8*$i)) -band 255) }
    }
    function Both([int]$At, [uint32]$Value, [int]$Width) { Little $At $Value $Width; Big ($At+$Width) $Value $Width }
    function Record([int]$At, [byte[]]$Name, [int]$Extent, [int]$Size, [byte]$Flags) {
        $n = 33 + $Name.Length
        if ($n % 2) { $n++ }
        $bytes[$At] = [byte]$n
        Both ($At+2) $Extent 4; Both ($At+10) $Size 4
        ([byte[]]@(126,11,17,0,0,0,0)).CopyTo($bytes, $At+18)
        $bytes[$At+25] = $Flags
        Both ($At+28) 1 2
        $bytes[$At+32] = [byte]$Name.Length
        $Name.CopyTo($bytes, $At+33)
    }
    $p = 16 * 2048
    $bytes[$p] = 1; Text ($p+1) 'CD001'; $bytes[$p+6] = 1
    Text ($p+8) ('RAWCOPY'.PadRight(32)); Text ($p+40) ('RAWCOPY_TEST'.PadRight(32))
    Both ($p+80) 1025 4; Both ($p+120) 1 2; Both ($p+124) 1 2; Both ($p+128) 2048 2
    Both ($p+132) 10 4; Little ($p+140) 18 4; Big ($p+148) 19 4
    Record ($p+156) ([byte[]]@(0)) 20 2048 2
    $bytes[$p+881] = 1
    $bytes[17*2048] = 255; Text (17*2048+1) 'CD001'; $bytes[17*2048+6] = 1
    $bytes[18*2048] = 1; Little (18*2048+2) 20 4; Little (18*2048+6) 1 2
    $bytes[19*2048] = 1; Big (19*2048+2) 20 4; Big (19*2048+6) 1 2
    Record (20*2048) ([byte[]]@(0)) 20 2048 2
    Record (20*2048+34) ([byte[]]@(1)) 20 2048 2
    Record (20*2048+68) ([Text.Encoding]::ASCII.GetBytes('DATA.BIN;1')) 21 1048593 0
    $payload = [byte[]]::new(1048593)
    [Random]::new(1701).NextBytes($payload)
    $payload.CopyTo($bytes, 21*2048)
    Text ($bytes.Length-32) 'RAWCOPY-END-OF-MEDIUM'
    [IO.File]::WriteAllBytes($Path, $bytes)
}

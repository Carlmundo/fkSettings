# Creates two temporary public rooms on the selected server, waits beyond its
# ten-minute idle timeout, compares visibility, and leaves the retained room.
# Example: ./ServerKeepAliveLiveTests.ps1 -ServerName worms2.333networks.com
# To check a real frontend left idle in its Hosting game dialog:
# ./ServerKeepAliveLiveTests.ps1 -ServerName worms2.333networks.com -RoomName TestRoom -GameName TestHost
param(
    [Parameter(Mandatory=$true)][string]$ServerName,
    [ValidateRange(620,3600)][int]$DurationSeconds = 660,
    # Observe a real frontend host without sending any keepalives on its behalf.
    [string]$RoomName,
    [string]$GameName,
    [switch]$AwaitGameClose,
    [switch]$ExpectClosed
)
$ErrorActionPreference = 'Stop'
$clients = [Collections.Generic.List[object]]::new()
function Read-Frame($c) {
    $r=$c.Reader; $code=$r.ReadInt32(); $mask=$r.ReadInt32(); $v=@{}
    foreach ($bit in @(1,2,4,8,16,1024)) { if ($mask -band $bit) { $v[$bit]=$r.ReadInt32() } }
    $n=0; if ($mask -band 32) { $n=$r.ReadInt32() }
    if ($mask -band 64) { $null=$r.ReadBytes($n) }
    if ($mask -band 128) { $v[128]=$r.ReadInt32() }
    $name=''; if ($mask -band 256) { $name=[Text.Encoding]::ASCII.GetString($r.ReadBytes(20)).TrimEnd([char]0) }
    if ($mask -band 512) { $null=$r.ReadBytes(50) }
    return @{ Code=$code; Mask=$mask; Values=$v; Name=$name }
}
function Wait-Reply($c, [int]$code) {
    do { $p=Read-Frame $c } while ($p.Code -ne $code)
    if ($p.Values.ContainsKey(128) -and $p.Values[128] -ne 0) { throw "Server rejected $code" }
    return $p
}
function Flush-Frame($c) {
    $c.Writer.Flush(); $bytes=$c.Buffer.ToArray(); $c.Stream.Write($bytes,0,$bytes.Length); $c.Buffer.SetLength(0); $c.Buffer.Position=0
}
function Write-Header($c,[int]$code,[int]$mask) { $c.Writer.Write($code); $c.Writer.Write($mask) }
function Session([int]$type) {
    $s=[byte[]]::new(50)
    [BitConverter]::GetBytes([uint32]0x17171717).CopyTo($s,0)
    [BitConverter]::GetBytes([uint32]0x02010101).CopyTo($s,4)
    $s[9]=49; $s[10]=49; $s[11]=$type; $s[12]=1; $s[13]=1
    return ,$s
}
function NameBytes([string]$name) { return ,[Text.Encoding]::ASCII.GetBytes($name.PadRight(20,[char]0)) }
function Connect-Test([string]$name) {
    Write-Host "Connecting $name to $ServerName"
    $tcp=[Net.Sockets.TcpClient]::new()
    if (!$tcp.ConnectAsync($ServerName,17000).Wait(5000)) { throw 'Connect timeout' }
    $stream=$tcp.GetStream(); $stream.ReadTimeout=5000
    $buffer=[IO.MemoryStream]::new()
    $c=@{ Tcp=$tcp; Stream=$stream; Buffer=$buffer; Reader=[IO.BinaryReader]::new($stream); Writer=[IO.BinaryWriter]::new($buffer) }
    $clients.Add($c)
    Write-Header $c 600 0x312
    $c.Writer.Write([int]0); $c.Writer.Write([int]0)
    $c.Writer.Write((NameBytes $name)); $c.Writer.Write((Session 5)); Flush-Frame $c
    $p=Wait-Reply $c 601; $c.ID=$p.Values[2]
    return $c
}
function Create-Room($c,[string]$name) {
    Write-Header $c 700 0x372
    $c.Writer.Write([int]0); $c.Writer.Write([int]0); $c.Writer.Write([int]1); $c.Writer.Write([byte]0)
    $c.Writer.Write((NameBytes $name)); $c.Writer.Write((Session 1)); Flush-Frame $c
    $p=Wait-Reply $c 701; $room=$p.Values[2]
    Write-Header $c 800 0x404
    $c.Writer.Write([int]$room); $c.Writer.Write([int]$c.ID); Flush-Frame $c
    $null=Wait-Reply $c 801
    return $room
}
function Read-List($c,[int]$code,[int]$room=0) {
    if ($code -eq 200) { Write-Header $c $code 16 }
    else { Write-Header $c $code 20; $c.Writer.Write($room) }
    $c.Writer.Write([int]0); Flush-Frame $c
    do { $p=Read-Frame $c; if ($p.Code -eq 350) { $p } } while ($p.Code -ne 351)
}
try {
    $suffix=Get-Random -Minimum 1000 -Maximum 9999
    if ($ExpectClosed -and (!$RoomName -or !$GameName)) { throw 'ExpectClosed requires RoomName and GameName' }
    if ($RoomName -or $GameName) {
        if (!$RoomName -or !$GameName) { throw 'Supply both RoomName and GameName to observe a frontend-hosted game' }
        $observer=Connect-Test "ObserverTest$suffix"
        $room=@(Read-List $observer 200 | Where-Object Name -eq $RoomName)
        if ($ExpectClosed -and !$room.Count) {
            Write-Output 'PASS: closing the frontend removed its temporary room and game listings.'
            return
        }
        if ($room.Count -ne 1) { throw 'Expected exactly one matching room' }
        $roomID=$room[0].Values[2]
        Write-Header $observer 800 0x404
        $observer.Writer.Write([int]$roomID); $observer.Writer.Write([int]$observer.ID); Flush-Frame $observer
        $null=Wait-Reply $observer 801
        if ($ExpectClosed) {
            $games=@(Read-List $observer 500 $roomID | Where-Object Name -eq $GameName)
            if ($games.Count) { throw 'Closed frontend game is still listed' }
            Write-Output 'PASS: the closed game is absent while other room participants may remain.'
            return
        }
        $watch=[Diagnostics.Stopwatch]::StartNew()
        do {
            $games=@(Read-List $observer 500 $roomID | Where-Object Name -eq $GameName)
            if ($games.Count -ne 1) { throw "Hosted game disappeared at $([int]$watch.Elapsed.TotalSeconds) seconds" }
            Write-Output "At $([int]$watch.Elapsed.TotalSeconds) seconds: frontend-hosted game $GameName visible (ID $($games[0].Values[2]))"
            if ($watch.Elapsed.TotalSeconds -ge $DurationSeconds) { break }
            $next=[Math]::Min($DurationSeconds,$watch.Elapsed.TotalSeconds+60)
            while ($watch.Elapsed.TotalSeconds -lt $next) { Start-Sleep -Milliseconds 500 }
        } while ($true)
        Write-Output 'PASS: real frontend-hosted game remains listed beyond ten minutes without room-browser polling.'
        if ($AwaitGameClose) {
            Write-Output 'Waiting up to 90 seconds for the test host to close its game.'
            $closing=[Diagnostics.Stopwatch]::StartNew()
            do {
                $games=@(Read-List $observer 500 $roomID | Where-Object Name -eq $GameName)
                if (!$games.Count) { break }
                if ($closing.Elapsed.TotalSeconds -ge 90) { throw 'Test game remained listed after cleanup wait' }
                Start-Sleep -Milliseconds 1000
            } while ($true)
            Write-Output 'PASS: closing the frontend removes its game listing normally.'
        }
        return
    }
    $idle=Connect-Test "IdleTest$suffix"; $idleRoom=Create-Room $idle "IdleTest$suffix"
    $active=Connect-Test "KeepaliveTest$suffix"; $activeRoom=Create-Room $active "KeepaliveTest$suffix"
    Write-Output "Created idle control and keepalive rooms on $ServerName; observing for $DurationSeconds seconds."
    $watch=[Diagnostics.Stopwatch]::StartNew(); $next=60
    while ($watch.Elapsed.TotalSeconds -lt $DurationSeconds) {
        if ($watch.Elapsed.TotalSeconds -ge $next) {
            Write-Header $active 200 0; Flush-Frame $active
            Write-Output "Keepalive at $([int]$watch.Elapsed.TotalSeconds) seconds"
            $next += 60
        }
        Start-Sleep -Milliseconds 500
    }
    $observer=Connect-Test "ObserverTest$suffix"
    Write-Header $observer 200 16; $observer.Writer.Write([int]0); Flush-Frame $observer
    $rooms=@()
    do { $p=Read-Frame $observer; if ($p.Code -eq 350) { $rooms += $p.Values[2] } } while ($p.Code -ne 351)
    $activeVisible=$rooms -contains $activeRoom; $idleVisible=$rooms -contains $idleRoom
    Write-Output "At $([int]$watch.Elapsed.TotalSeconds) seconds: keepalive visible=$activeVisible; idle control visible=$idleVisible"
    if (!$activeVisible) { throw 'Keepalive room disappeared' }
    if ($idleVisible) { throw 'Idle control did not reproduce the expiry' }
    Write-Output 'PASS: live server expires idle control but retains keepalive room beyond ten minutes.'
    # Explicitly leave our still-live room, then confirm it is removed.
    Write-Header $active 900 0x404
    $active.Writer.Write([int]$activeRoom); $active.Writer.Write([int]$active.ID); Flush-Frame $active
    $null=Wait-Reply $active 901
    Write-Header $observer 200 16; $observer.Writer.Write([int]0); Flush-Frame $observer
    do { $p=Read-Frame $observer; if ($p.Code -eq 350 -and $p.Values[2] -eq $activeRoom) { throw 'Room survived explicit leave' } } while ($p.Code -ne 351)
    Write-Output 'PASS: explicitly leaving removes the keepalive room normally.'
} finally { foreach ($c in $clients) { $c.Tcp.Dispose() } }

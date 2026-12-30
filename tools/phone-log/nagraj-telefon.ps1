# Records the phone's whole log during a drive (Android Auto drops). Read-only on the phone.
# Started by NAGRAJ-TELEFON.cmd. Q = stop. It never touches adb forwards, ports or the adb server's state.
param([string]$Adb = '', [int]$Seconds = 0)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Adb) {
    $found = Get-ChildItem -Path (Join-Path $root 'car-link') -Filter adb.exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { $Adb = $found.FullName } else { $Adb = (Get-Command adb.exe).Source }
}
$drop = 'releaseAutomotiveProjection'   # AA's first system trace at every drop of 30.12 (also at a normal end)
$dir = Join-Path $root ('telefon-logi\' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$events = Join-Path $dir 'zdarzenia.txt'
function Note($t) { $l = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + ' ' + $t; Add-Content -Path $events -Value $l -Encoding UTF8; Write-Host ("`r" + $l.PadRight(100)) }
function Phone {
    # One phone on USB; network devices (host:port) and emulators are skipped.
    $old = $ErrorActionPreference; $ErrorActionPreference = 'SilentlyContinue'
    $rows = & $Adb devices 2>$null; $ErrorActionPreference = $old
    foreach ($r in $rows) { if ($r -match '^(\S+)\tdevice\s*$' -and $Matches[1] -notmatch ':|^emulator-|_tcp') { return $Matches[1] } }
    return ''
}
function Run($arguments, $file) {
    $line = '/d /s /c ""' + $Adb + '" -s ' + $script:serial + ' ' + $arguments + ' >> "' + $file + '" 2>&1"'
    return Start-Process -FilePath $env:ComSpec -ArgumentList $line -NoNewWindow -PassThru
}
function Stop-Tree($p) { if ($p -and -not $p.HasExited) { $old = $ErrorActionPreference; $ErrorActionPreference = 'SilentlyContinue'; & taskkill.exe /T /F /PID $p.Id 2>$null | Out-Null; $ErrorActionPreference = $old } }
function Dump($why) { $f = Join-Path $dir ('aa-' + (Get-Date -Format 'HHmmss') + '-' + $why + '.txt'); Run 'shell dumpsys activity service com.google.android.projection.gearhead' $f | Out-Null }

# Keep the laptop awake while this runs (closing the lid may still put it to sleep).
Add-Type -Namespace W -Name P -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint f);'
[W.P]::SetThreadExecutionState([uint32]2147483649) | Out-Null
$old = $ErrorActionPreference; $ErrorActionPreference = 'SilentlyContinue'; & $Adb start-server 2>$null | Out-Null; $ErrorActionPreference = $old

$log = $null; $wifi = $null; $part = 0; $offset = 0L; $tail = ''; $last = ''; $drops = 0; $lastDrop = [datetime]::MinValue
$due = New-Object System.Collections.ArrayList; $periodic = (Get-Date).AddMinutes(5); $grown = Get-Date; $begin = Get-Date; $file = ''; $waiting = $false
Write-Host "Nagrywam do: $dir"; Write-Host 'Q = koniec. Okno musi zostac otwarte.'
try {
    while ($true) {
        if ([Console]::IsInputRedirected -eq $false) { while ([Console]::KeyAvailable) { if ([Console]::ReadKey($true).Key -eq 'Q') { return } } }
        if ($Seconds -gt 0 -and ((Get-Date) - $begin).TotalSeconds -ge $Seconds) { return }
        if (-not $log -or $log.HasExited) {
            if ($log) { Note 'polaczenie z telefonem przerwane'; Stop-Tree $wifi; $log = $null }
            $serial = Phone
            if (-not $serial) {
                if (-not $waiting) { Note 'BRAK TELEFONU: podlacz kabel, odblokuj ekran, zezwol na debugowanie USB'; $waiting = $true; [Console]::Beep(600, 300) }
                Write-Host -NoNewline -ForegroundColor Red ("`r" + ('NIE NAGRYWA, czekam na telefon ' + (Get-Date -Format 'HH:mm:ss')).PadRight(100))
                Start-Sleep -Seconds 2; continue
            }
            $waiting = $false; $part++; $offset = 0L; $tail = ''; $grown = Get-Date
            $file = Join-Path $dir ('logcat-{0:d2}.txt' -f $part)
            # After a loose cable go on from the last line seen: the phone's own buffer fills the gap.
            $from = ''; if ($last) { $from = ' -T "' + $last + '"' }
            $log = Run ('logcat -b all -v threadtime -v year' + $from) $file
            $wifi = Run 'shell "while date; do cmd wifi status; sleep 5; done"' (Join-Path $dir 'wifi.txt')
            Note ('nagrywanie, czesc ' + $part)
        }
        if (Test-Path $file) {
            $s = New-Object System.IO.FileStream($file, 'Open', 'Read', 'ReadWrite')
            try {
                while ($s.Length -gt $offset) {
                    $s.Position = $offset
                    $b = New-Object byte[] ([int][Math]::Min(4MB, $s.Length - $offset))
                    $n = $s.Read($b, 0, $b.Length); if ($n -le 0) { break }
                    $offset += $n; $grown = Get-Date
                    $text = $tail + [Text.Encoding]::UTF8.GetString($b, 0, $n)
                    $cut = $text.LastIndexOf("`n"); if ($cut -lt 0) { $tail = $text; continue }
                    $tail = $text.Substring($cut + 1); $text = $text.Substring(0, $cut)
                    $at = [regex]::Match($text, '^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})', 'Multiline, RightToLeft')
                    if ($at.Success) { $last = $at.Groups[1].Value }
                    foreach ($m in [regex]::Matches($text, '(?m)^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\.\d{3}.*' + $drop)) {
                        $t = [datetime]::ParseExact($m.Groups[1].Value, 'yyyy-MM-dd HH:mm:ss', [Globalization.CultureInfo]::InvariantCulture)
                        if ($t -ge $begin.AddSeconds(-1) -and ($t - $lastDrop).TotalSeconds -gt 3) {
                            $lastDrop = $t; $drops++; Note ('ZERWANIE lub koniec Android Auto o ' + $t.ToString('HH:mm:ss')); [Console]::Beep(900, 200)
                            Dump 'zerwanie'; [void]$due.Add((Get-Date).AddSeconds(8))
                        }
                    }
                }
            } finally { $s.Close() }
        }
        $now = Get-Date
        if ($due.Count -gt 0 -and $now -ge $due[0]) { $due.RemoveAt(0); Dump 'po-zerwaniu' }
        if ($now -ge $periodic) { $periodic = $now.AddMinutes(5); Dump 'co5min' }
        $quiet = ($now - $grown).TotalSeconds; $color = 'Green'; $state = 'NAGRYWA'
        if ($quiet -gt 20) { $color = 'Red'; $state = 'CISZA W LOGU ' + [int]$quiet + ' s, sprawdz kabel' }
        Write-Host -NoNewline -ForegroundColor $color ("`r" + ('{0}  {1}  od startu {2:hh\:mm\:ss}  {3:n1} MB  zerwania: {4}  (Q = koniec)' -f $state, $now.ToString('HH:mm:ss'), ($now - $begin), ($offset / 1MB), $drops).PadRight(100))
        Start-Sleep -Milliseconds 1000
    }
} finally {
    if ($serial -and $log -and -not $log.HasExited) { Dump 'koniec'; Start-Sleep -Seconds 3 }
    Stop-Tree $log; Stop-Tree $wifi
    [W.P]::SetThreadExecutionState([uint32]2147483648) | Out-Null
    Note ('koniec, zerwania: ' + $drops)
    Write-Host "Zapisane w: $dir"
}

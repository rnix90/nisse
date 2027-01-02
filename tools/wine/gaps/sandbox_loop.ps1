# SPDX-License-Identifier: GPL-2.0-or-later
# Runs inside Windows Sandbox: takes each program put into the shared folder, runs it with a time limit and leaves its output there.
# A job NAME is NAME.exe plus an empty NAME.go; the answer is NAME.out (both streams), then NAME.done with the exit code.
param([string]$Share = 'C:\gap', [int]$Limit = 60)
Set-Content "$Share\alive.txt" ([Environment]::OSVersion.VersionString)
$running = @(); $beat = 0
while (-not (Test-Path "$Share\stop.txt")) {
    $beat++; Set-Content "$Share\beat.txt" $beat -ErrorAction SilentlyContinue
    foreach ($go in @(Get-ChildItem $Share -Filter *.go)) {
        if ($running.Count -ge 4) { break }
        $n = $go.BaseName; Remove-Item $go.FullName -Force
        $w = "C:\work\$n"; Remove-Item $w -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $w | Out-Null
        try {
            Copy-Item "$Share\$n.exe" "$w\$n.exe" -ErrorAction Stop
            $p = Start-Process "$w\$n.exe" -WorkingDirectory $w -PassThru -WindowStyle Hidden -RedirectStandardOutput "$w\out.txt" -RedirectStandardError "$w\err.txt" -ErrorAction Stop
            $null = $p.Handle
            $running += [pscustomobject]@{ n = $n; p = $p; w = $w; t = Get-Date }
        } catch { Set-Content "$Share\$n.out" "not started: $($_.Exception.Message)"; Set-Content "$Share\$n.done" '-1' }
    }
    $left = @()
    foreach ($r in $running) {
        $late = ((Get-Date) - $r.t).TotalSeconds -gt $Limit
        if ($r.p.HasExited -or $late) {
            $code = if ($late -and -not $r.p.HasExited) { taskkill /f /t /pid $r.p.Id | Out-Null; 'timeout' } else { $r.p.ExitCode }
            Start-Sleep -Milliseconds 100
            cmd /c "copy /b `"$($r.w)\out.txt`"+`"$($r.w)\err.txt`" `"$Share\$($r.n).out`" /y" | Out-Null
            Set-Content "$Share\$($r.n).done" $code
        } else { $left += $r }
    }
    $running = $left; Start-Sleep -Milliseconds 300
}

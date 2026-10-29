# gen2 training run on the G14: start / stop / status.  (G12, 2026-10-29; copy of gen1.ps1)
#
# Data: Lichess plus the gen2 self-play shards (gen1 playing itself) after train\fix_lone_king.py
# (data\gen2-fixed, D48, D49), listed by name in sorted order because argparse
# does not glob on Windows. The trainer draws from each file in proportion
# to its size.
#
#   powershell -File data\gen2.ps1 start    # starts, or resumes from nets\gen2\last.pt
#   powershell -File data\gen2.ps1 stop     # stops; at most the current epoch (~2.5 min) is lost
#   powershell -File data\gen2.ps1 status
#
# The run is launched through a scheduled task so it belongs to no terminal
# or Claude session, under `conhost --headless` so it has no window at all:
# a scheduled console task otherwise opens in a Windows Terminal window, and
# closing that kills the run (G4: the first launch popped an empty window, it
# was closed, and the run died with exit 0xC000013A).
# Output appends to data\gen2-train.log. Keep --epochs the same on every
# resume: the cosine schedule is fixed by it.
param([Parameter(Mandatory)][ValidateSet('start', 'stop', 'status', 'run')][string]$cmd)

$repo = Split-Path -Parent $PSScriptRoot  # this file lives in data\
$task = 'horizon-gen2'
$log = "$repo\data\gen2-train.log"
$ckpt = "$repo\nets\gen2\last.pt"
$shards = (Get-ChildItem "$repo\data\gen2-fixed\*.bin" | Sort-Object Name | ForEach-Object { "data\gen2-fixed\$($_.Name)" }) -join ' '
$trainArgs = "-u train\train.py --out nets\gen2 --epochs 200 --lam 0.7 --workers 3 --data data\lichess.bin $shards"

function Get-Trainer {
    Get-CimInstance Win32_Process -Filter "Name = 'python.exe'" |
        Where-Object { $_.CommandLine -like '*train\train.py*nets\gen2*' -and $_.CommandLine -notlike '*multiprocessing*' }
}

switch ($cmd) {
    'run' {
        # Inside the scheduled task.
        Set-Location $repo
        $a = $trainArgs
        if (Test-Path $ckpt) { $a += " --resume nets\gen2\last.pt" }
        "== $(Get-Date -Format s) start: python $a" | Out-File -Append -Encoding ascii $log
        cmd /c "train\.venv\Scripts\python.exe $a >> data\gen2-train.log 2>&1"
        "== $(Get-Date -Format s) exit $LASTEXITCODE" | Out-File -Append -Encoding ascii $log
    }
    'start' {
        if (Get-Trainer) { Write-Output 'gen2 is already running.'; exit 1 }
        $action = New-ScheduledTaskAction -Execute 'conhost.exe' `
            -Argument "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$repo\data\gen2.ps1`" run" `
            -WorkingDirectory $repo
        $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
            -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 4  # default 7 is below normal
        Register-ScheduledTask -TaskName $task -Action $action -Settings $settings -Force | Out-Null
        Start-ScheduledTask -TaskName $task
        Start-Sleep -Seconds 5
        if (Get-Trainer) { Write-Output "gen2 started; log: $log" } else { Write-Output "gen2 did not start; see $log"; exit 1 }
    }
    'stop' {
        $p = Get-Trainer
        if (-not $p) { Write-Output 'gen2 is not running.'; exit 0 }
        # taskkill complains about workers that are already exiting; they do exit.
        foreach ($x in $p) { taskkill /T /F /PID $x.ProcessId 2>$null | Out-Null }
        Stop-ScheduledTask -TaskName $task -ErrorAction SilentlyContinue
        "== $(Get-Date -Format s) stopped by gen2.ps1" | Out-File -Append -Encoding ascii $log
        Write-Output 'gen2 stopped. Resume with: powershell -File data\gen2.ps1 start'
    }
    'status' {
        $p = Get-Trainer
        Write-Output ($(if ($p) { "running (pid $($p.ProcessId -join ', '))" } else { 'not running' }))
        if (Test-Path $log) { Get-Content $log -Tail 5 }
    }
}

# G11's compute overnight, then gen2 datagen if gen1 passes (2026-10-27, the
# user's choice: "G11 + gen2 at 5k").
#
#   powershell -File data\night-g11.ps1 start    # registers and starts task horizon-g11-night
#   powershell -File data\night-g11.ps1 status   # the night log
#   powershell -File data\night-g11.ps1 stop     # stops this task only (not training, not datagen)
#
# `run`, inside the task:
#   1. waits for gen1 training to end (final.hnn written, trainer gone). If
#      the trainer dies without a net, resumes it with gen1.ps1 start, at most
#      3 times.
#   2. stops the nvidia-smi logger; keeps the gen0 fixture as data\parity-gen0
#      and writes gen1's to data\parity (dump_parity.py, as G5).
#   3. runs data/night-g11.sh in WSL: parity on 3 builds (stops on failure),
#      SPRT gen1 vs gen0, gen1 vs Classic, the 50 ms match, the endings probes,
#      footage.
#   4. only if the SPRT accepted (exit 0): gen2-datagen.ps1 start (gen1 plays
#      itself, the gen1 settings), and ten minutes later a clip of it.
# Under `conhost --headless` like the other launchers (G4). Log:
# data\g11-night.log (the WSL side stamps the same file).
param([Parameter(Mandatory)][ValidateSet('start', 'stop', 'status', 'run')][string]$cmd)

$repo = Split-Path -Parent $PSScriptRoot  # this file lives in data\
$task = 'horizon-g11-night'
$log = "$repo\data\g11-night.log"
$trainLog = "$repo\data\gen1-train.log"
$final = "$repo\nets\gen1\final.hnn"
$wslRepo = '/mnt/c/Users/tahir/projects/horizon'

function Write-Log([string]$text) {
    [IO.File]::AppendAllText($log, "== $(Get-Date -Format 'yyyy-MM-ddTHH:mm:sszzz') ps1: $text`n")
}

function Get-Trainer {
    Get-CimInstance Win32_Process -Filter "Name = 'python.exe'" |
        Where-Object { $_.CommandLine -like '*train\train.py*nets\gen1*' -and $_.CommandLine -notlike '*multiprocessing*' }
}

function Test-TrainingDone {
    (Test-Path $final) -and (Select-String -Path $trainLog -SimpleMatch 'wrote nets\gen1\final.hnn' -Quiet) -and -not (Get-Trainer)
}

switch ($cmd) {
    'run' {
        Set-Location $repo
        Write-Log 'start; waiting for gen1 training'
        $resumes = 0
        while (-not (Test-TrainingDone)) {
            if (-not (Get-Trainer) -and -not (Test-Path $final)) {
                Start-Sleep -Seconds 90  # the launcher may be between its exit line and a restart
                if (-not (Get-Trainer) -and -not (Test-Path $final)) {
                    if ($resumes -ge 3) { Write-Log 'trainer gone without a net after 3 resumes; giving up'; exit 1 }
                    $resumes++
                    Write-Log "trainer not running and no final.hnn; resuming it (resume $resumes of 3)"
                    powershell -NoProfile -File "$repo\data\gen1.ps1" start | Out-Null
                }
            }
            Start-Sleep -Seconds 60
        }
        Write-Log "gen1 training done: $((Get-Content $trainLog | Select-String '^epoch' | Select-Object -Last 1).Line)"

        Get-Process nvidia-smi -ErrorAction SilentlyContinue | Stop-Process -Force
        Write-Log 'nvidia-smi logger stopped'

        if ((Test-Path "$repo\data\parity") -and -not (Test-Path "$repo\data\parity-gen0")) {
            Rename-Item "$repo\data\parity" 'parity-gen0'
        }
        cmd /c "train\.venv\Scripts\python.exe -u train\dump_parity.py nets\gen1\last.pt data\lichess.bin data\parity > data\g11-dump-parity.log 2>&1"
        if ($LASTEXITCODE -ne 0) { Write-Log "dump_parity exit $LASTEXITCODE; stopping"; exit 1 }
        Write-Log 'gen1 parity fixture written to data\parity (gen0''s kept in data\parity-gen0)'

        wsl.exe -d FedoraLinux-43 -- bash "$wslRepo/data/night-g11.sh" | Out-Null
        $verdict = $LASTEXITCODE
        Write-Log "night-g11.sh exit $verdict"

        if ($verdict -eq 0) {
            Write-Log 'SPRT accepted: starting gen2 datagen'
            powershell -NoProfile -File "$repo\data\gen2-datagen.ps1" start | Out-File -Append -Encoding ascii $log
            Start-Sleep -Seconds 600
            wsl.exe -d FedoraLinux-43 --cd $wslRepo -- bash testing/record_run.sh --below 'tail -n 7 -f data/gen2-datagen.log' `
                --note 'gen2 datagen, live, ten minutes in: gen1 plays itself on all 14 cores' gen2-htop-datagen 120 -- htop |
                Out-File -Append -Encoding ascii "$repo\data\g11-record.log"
            Write-Log 'gen2 clip recorded; done'
        } else {
            Write-Log 'SPRT did not accept (or a stage failed): gen2 not started; waiting for the user'
        }
    }
    'start' {
        $action = New-ScheduledTaskAction -Execute 'conhost.exe' `
            -Argument "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$repo\data\night-g11.ps1`" run" `
            -WorkingDirectory $repo
        $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
            -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 4
        Register-ScheduledTask -TaskName $task -Action $action -Settings $settings -Force | Out-Null
        Start-ScheduledTask -TaskName $task
        Start-Sleep -Seconds 5
        Write-Output "started; log: $log"
        if (Test-Path $log) { Get-Content $log -Tail 3 }
    }
    'stop' {
        Stop-ScheduledTask -TaskName $task -ErrorAction SilentlyContinue
        Write-Log 'stopped by night-g11.ps1 stop'
        Write-Output 'stopped (training and any datagen are untouched)'
    }
    'status' {
        $t = Get-ScheduledTask -TaskName $task -ErrorAction SilentlyContinue
        Write-Output "task: $(if ($t) { $t.State } else { 'not registered' })"
        if (Test-Path $log) { Get-Content $log -Tail 12 }
    }
}

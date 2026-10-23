# gen1 self-play datagen on the G14: start / stop / status.  (G8, 2026-10-23; D44)
#
#   powershell -File data\gen1-datagen.ps1 start    # starts, or resumes with the positions still missing
#   powershell -File data\gen1-datagen.ps1 stop     # games in progress finish; shards stay whole
#   powershell -File data\gen1-datagen.ps1 status
#
# -Out and -Positions point it somewhere else (tests): -Out is a path relative
# to the repo, with forward slashes, as WSL sees it.
#
# Launched through a scheduled task, under `conhost --headless`, as gen0.ps1
# is: the run belongs to no terminal or Claude session, has no window to
# close by accident (G4), and the task's wsl.exe stays attached for the whole
# run, which is what keeps WSL from shutting the distro down when nothing
# else is using it. The datagen itself runs in WSL (data/gen1-datagen.sh),
# logging to <Out>-datagen.log.
param(
    [Parameter(Mandatory)][ValidateSet('start', 'stop', 'status', 'run')][string]$cmd,
    [string]$Out = 'data/gen1',
    [long]$Positions = 200000000
)

$repo = Split-Path -Parent $PSScriptRoot  # this file lives in data\
$task = 'horizon-gen1-datagen'
$sh = '/mnt/c/Users/tahir/projects/horizon/data/gen1-datagen.sh'

function Invoke-Sh([string]$what) {
    wsl.exe -d FedoraLinux-43 -- bash $sh $what $Out $Positions
}

switch ($cmd) {
    'run' {
        # Inside the scheduled task. Blocks until the run ends.
        Invoke-Sh 'run' | Out-Null
    }
    'start' {
        Invoke-Sh 'status' | Out-Null
        if ($LASTEXITCODE -eq 0) { Write-Output 'datagen is already running.'; exit 1 }
        $action = New-ScheduledTaskAction -Execute 'conhost.exe' `
            -Argument "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$repo\data\gen1-datagen.ps1`" run -Out $Out -Positions $Positions" `
            -WorkingDirectory $repo
        $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
            -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 4  # default 7 is below normal
        Register-ScheduledTask -TaskName $task -Action $action -Settings $settings -Force | Out-Null
        Start-ScheduledTask -TaskName $task
        Start-Sleep -Seconds 8
        Invoke-Sh 'status'
        if ($LASTEXITCODE -ne 0) { Write-Output 'datagen did not start; see the log.'; exit 1 }
    }
    'stop' {
        Invoke-Sh 'stop'
        # The task's run returns once datagen has exited; this only tidies up.
        Start-Sleep -Seconds 3  # lets the run write its exit line first
        Stop-ScheduledTask -TaskName $task -ErrorAction SilentlyContinue
    }
    'status' {
        Invoke-Sh 'status'
    }
}

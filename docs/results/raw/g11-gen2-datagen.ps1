# gen2 self-play datagen on the G14 (gen1 plays itself): start / stop / status.  (2026-10-27, copy of gen1-datagen.ps1)
#
#   powershell -File data\gen2-datagen.ps1 start    # starts, or resumes with the positions still missing
#   powershell -File data\gen2-datagen.ps1 stop     # games in progress finish; shards stay whole
#   powershell -File data\gen2-datagen.ps1 status
#
# -Out and -Positions point it somewhere else (tests): -Out is a path relative
# to the repo, with forward slashes, as WSL sees it.
#
# Launched through a scheduled task, under `conhost --headless`, as gen0.ps1
# is: the run belongs to no terminal or Claude session, has no window to
# close by accident (G4), and the task's wsl.exe stays attached for the whole
# run, which is what keeps WSL from shutting the distro down when nothing
# else is using it. The datagen itself runs in WSL (data/gen2-datagen.sh),
# logging to <Out>-datagen.log.
#
# The task resumes by itself (2026-10-26). On 2026-10-26 a run was sent a
# stop signal after 315 s by something outside it, cause not found. So
# `run` starts the WSL side again whenever it returns, unless `stop` left
# <Out>\stop.flag, or the run lasted under a minute (target reached, or
# failing fast), or it has already restarted 50 times. Each restart is a
# line in the log. A deliberate stop must go through `stop`: anything else
# looks like the unexplained stop and is resumed.
param(
    [Parameter(Mandatory)][ValidateSet('start', 'stop', 'status', 'run')][string]$cmd,
    [string]$Out = 'data/gen2',
    [long]$Positions = 200000000
)

$repo = Split-Path -Parent $PSScriptRoot  # this file lives in data\
$task = 'horizon-gen2-datagen'
$sh = '/mnt/c/Users/tahir/projects/horizon/data/gen2-datagen.sh'

$flag = Join-Path $repo ($Out + '/stop.flag')
$log = Join-Path $repo ($Out + '-datagen.log')

function Invoke-Sh([string]$what) {
    wsl.exe -d FedoraLinux-43 -- bash $sh $what $Out $Positions
}

function Write-Log([string]$text) {
    # LF, like the lines the WSL side writes.
    [IO.File]::AppendAllText($log, "== $(Get-Date -Format 'yyyy-MM-ddTHH:mm:sszzz') task: $text`n")
}

switch ($cmd) {
    'run' {
        # Inside the scheduled task. Blocks until the run ends for good.
        for ($restarts = 0; ; $restarts++) {
            $began = Get-Date
            Invoke-Sh 'run' | Out-Null
            $code = $LASTEXITCODE
            $seconds = [int]((Get-Date) - $began).TotalSeconds
            if (Test-Path $flag) { break }
            if ($seconds -lt 60) { Write-Log "run returned after $seconds s (exit $code); not restarting"; break }
            if ($restarts -ge 50) { Write-Log "run returned (exit $code); 50 restarts already, giving up"; break }
            Write-Log "run returned after $seconds s (exit $code) without a stop request; restarting in 30 s"
            Start-Sleep -Seconds 30
        }
    }
    'start' {
        Invoke-Sh 'status' | Out-Null
        if ($LASTEXITCODE -eq 0) { Write-Output 'datagen is already running.'; exit 1 }
        Remove-Item $flag -ErrorAction SilentlyContinue
        $action = New-ScheduledTaskAction -Execute 'conhost.exe' `
            -Argument "--headless powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$repo\data\gen2-datagen.ps1`" run -Out $Out -Positions $Positions" `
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
        New-Item -ItemType File -Force $flag | Out-Null  # before the signal, so `run` sees it
        Invoke-Sh 'stop'
        # The task's run returns once datagen has exited; this only tidies up.
        Start-Sleep -Seconds 3  # lets the run write its exit line first
        Stop-ScheduledTask -TaskName $task -ErrorAction SilentlyContinue
    }
    'status' {
        Invoke-Sh 'status'
    }
}

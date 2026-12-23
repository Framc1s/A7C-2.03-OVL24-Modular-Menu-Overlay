# ASCII-only one-shot OVL24-fix2 deployment wrapper for Windows.
# It performs local + read-only PnP preflight, launches the reviewed runner
# exactly once, keeps fresh logs, and never retries or cleans a scene.
[CmdletBinding()]
param(
    [string]$Python = $env:OVL24_PYTHON,
    [string]$PMCA = $env:OVL24_PMCA_ROOT,
    [switch]$OwnerAuthorized,
    [switch]$BackupVerified
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

if (-not $OwnerAuthorized) {
    Write-Error "-OwnerAuthorized is required: obtain explicit owner authorization for this single run."
    exit 2
}
if (-not $BackupVerified) {
    Write-Error "-BackupVerified is required: the owner must have verified an intact full nflasha backup."
    exit 2
}
if (-not $Python) {
    Write-Error "No Python given. Set OVL24_PYTHON or pass -Python <absolute python.exe>."
    exit 2
}
$pyCmd = Get-Command -Name $Python -ErrorAction SilentlyContinue
if ($null -eq $pyCmd) {
    Write-Error "Python executable not found: $Python"
    exit 2
}
$py = $pyCmd.Source
$root = Split-Path -Parent $PSScriptRoot
$runner = Join-Path $PSScriptRoot "firstlight_ovl24_fix2.py"
$preflight = Join-Path $PSScriptRoot "preflight.py"
if (-not (Test-Path -LiteralPath $runner -PathType Leaf)) {
    Write-Error "Runner missing: $runner"
    exit 2
}
if ($PMCA) {
    $env:OVL24_PMCA_ROOT = $PMCA
}
if (-not $env:OVL24_PMCA_ROOT) {
    Write-Error "Set OVL24_PMCA_ROOT (or pass -PMCA) to the reviewed Sony-PMCA-RE checkout."
    exit 2
}

$runsRoot = Join-Path $root "runs"
New-Item -ItemType Directory -Force -Path $runsRoot | Out-Null
$stamp = Get-Date -Format "yyyyMMdd-HHmmssfff"
$sessionDir = Join-Path $runsRoot ("session-" + $stamp)
New-Item -ItemType Directory -Force -Path $sessionDir | Out-Null
$preflightDir = Join-Path $sessionDir "preflight"
New-Item -ItemType Directory -Force -Path $preflightDir | Out-Null
$env:OVL24_RUNS_ROOT = $runsRoot
$env:OVL24_RUNS_DIR = $sessionDir

$offlineLog = Join-Path $preflightDir "offline.log"
& $py -X utf8 $preflight --root $root --offline *> $offlineLog
$offlineRc = $LASTEXITCODE
if ($offlineRc -ne 0) {
    Write-Output "OFFLINE PREFLIGHT FAILED rc=$offlineRc; no USB operation was performed."
    Get-Content -LiteralPath $offlineLog -Encoding UTF8
    exit $offlineRc
}
Write-Output "OFFLINE PREFLIGHT PASS"
Get-Content -LiteralPath $offlineLog -Encoding UTF8 | Select-Object -First 2

$liveLog = Join-Path $preflightDir "live-pnp.log"
& $py -X utf8 $preflight --root $root --live-pnp --report (Join-Path $preflightDir "live-pnp.json") *> $liveLog
$liveRc = $LASTEXITCODE
if ($liveRc -ne 0) {
    Write-Output "LIVE COLD-0D29 PREFLIGHT FAILED rc=$liveRc; runner NOT started."
    Get-Content -LiteralPath $liveLog -Encoding UTF8
    exit $liveRc
}
Write-Output "LIVE COLD-0D29 PREFLIGHT PASS (read-only PnP; runner not yet started)"

$out = Join-Path $sessionDir "ovl24-console.out"
$err = Join-Path $sessionDir "ovl24-console.err"
$launchFile = Join-Path $sessionDir "host-launch.json"
$resultFile = Join-Path $sessionDir "host-guard-result.json"
$exitFile = Join-Path $sessionDir "firstlight-ovl24-fix2-exit.txt"
$hardKillMs = 480000
$start = Get-Date
$runnerArg = '"' + $runner + '"'
$argsList = @("-X", "utf8", "-u", $runnerArg)
$p = Start-Process -FilePath $py -ArgumentList $argsList -WorkingDirectory $root `
    -RedirectStandardOutput $out -RedirectStandardError $err -PassThru
$launch = [ordered]@{
    wrapper_pid = $PID
    python_pid = $p.Id
    started = $start.ToString("o")
    cwd = $root
    python = $py
    runner = $runner
    runs_dir = $sessionDir
    ownerauthorized = [bool]$OwnerAuthorized
    backupverified = [bool]$BackupVerified
    stdout = $out
    stderr = $err
    hard_kill_ms = $hardKillMs
}
($launch | ConvertTo-Json -Depth 5) | Set-Content -LiteralPath $launchFile -Encoding UTF8

$deadline = $start.AddMilliseconds($hardKillMs)
$killed = $false
while (-not $p.HasExited) {
    if ((Get-Date) -ge $deadline) {
        $killed = $true
        break
    }
    Start-Sleep -Milliseconds 500
    try { $p.Refresh() } catch { break }
}
if ($killed) {
    try { Stop-Process -Id $p.Id -Force -ErrorAction Stop } catch {}
    try { $p.WaitForExit(10000) | Out-Null } catch {}
}
$end = Get-Date
# Start-Process -PassThru can return a null ExitCode after redirection in some
# Windows PowerShell hosts.  The runner writes its authoritative code to
# firstlight-ovl24-fix2-exit.txt before exiting; use that, and fail closed to
# 125 if neither a valid exit file nor a non-null process exit code exists.
$exitCode = 125
$reportedExit = $null
if ($killed) {
    $exitCode = 124
} elseif (Test-Path -LiteralPath $exitFile) {
    $exitText = Get-Content -LiteralPath $exitFile -Raw -ErrorAction SilentlyContinue
    if ($exitText -match "exit=(\d+)") { $reportedExit = [int]$Matches[1] }
}
if (-not $killed -and $null -eq $reportedExit) {
    try {
        $p.Refresh()
        if ($null -ne $p.ExitCode) { $reportedExit = [int]$p.ExitCode }
    } catch {}
}
if (-not $killed -and $null -ne $reportedExit) { $exitCode = $reportedExit }
$result = [ordered]@{
    wrapper_pid = $PID
    python_pid = $p.Id
    started = $start.ToString("o")
    ended = $end.ToString("o")
    elapsed_s = [math]::Round(($end - $start).TotalSeconds, 1)
    hard_kill_triggered = $killed
    exit_code = $exitCode
    stdout_bytes = if (Test-Path -LiteralPath $out) { (Get-Item -LiteralPath $out).Length } else { 0 }
    stderr_bytes = if (Test-Path -LiteralPath $err) { (Get-Item -LiteralPath $err).Length } else { 0 }
    runs_dir = $sessionDir
}
($result | ConvertTo-Json -Depth 5) | Set-Content -LiteralPath $resultFile -Encoding UTF8
Write-Output ("RUN FINISHED exit=" + $exitCode + " killed=" + $killed + " evidence=" + $sessionDir)
Write-Output "HOST RETURN != real-device acceptance. fix2 remains NOT GO until the owner completes docs/ACCEPTANCE.md."
if ($exitCode -eq 3) {
    Write-Output "EXIT 3 IS A SAFE STOP. Read the logs and docs/TROUBLESHOOTING.md. Do not rerun in the same boot."
}
exit $exitCode

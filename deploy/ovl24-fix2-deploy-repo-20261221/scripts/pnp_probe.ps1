# Read-only Windows PnP snapshot for the OVL24-fix2 deployment gate.
# This script never opens, resets, authenticates, or writes a USB device.
# It deliberately redacts the raw instance suffix and friendly names are
# limited to the fields needed by preflight.py.
param(
    [string]$OutFile = ""
)

$ErrorActionPreference = "Stop"
try {
    $sony = @(
        Get-PnpDevice -PresentOnly -ErrorAction Stop |
            Where-Object { $_.InstanceId -match '^USB\\VID_054C&PID_[0-9A-Fa-f]{4}\\' } |
            ForEach-Object {
                $pidText = ([regex]::Match($_.InstanceId, 'PID_([0-9A-Fa-f]{4})')).Groups[1].Value.ToUpperInvariant()
                $problemValue = $null
                if ($null -ne $_.Problem) {
                    try { $problemValue = [int]$_.Problem } catch { $problemValue = $null }
                }
                [ordered]@{
                    pid = $pidText
                    friendly_name = [string]$_.FriendlyName
                    status = [string]$_.Status
                    problem = $problemValue
                    device_class = [string]$_.Class
                    service = [string]$_.Service
                    present = $true
                    instance_redacted = "USB\VID_054C&PID_$pidText\<redacted>"
                }
            }
    )

    $runners = @()
    try {
        $runners = @(
            Get-CimInstance -ClassName Win32_Process -ErrorAction Stop |
                Where-Object {
                    $_.Name -match '^pythonw?\.exe$' -and
                    $_.CommandLine -and
                    $_.CommandLine -match 'firstlight_ovl24(_fix2)?\.py'
                } |
                ForEach-Object {
                    [ordered]@{ pid = [int]$_.ProcessId; name = [string]$_.Name }
                }
        )
    } catch {
        throw ("cannot enumerate competing runner processes: " + $_.Exception.Message)
    }

    $payload = [ordered]@{
        schema = "ovl24-fix2-pnp-probe-v1"
        captured_at = (Get-Date).ToString("o")
        source = "Get-PnpDevice -PresentOnly"
        sony_usb = @($sony)
        runner_processes = @($runners)
        usb_was_opened = $false
    }
    $json = $payload | ConvertTo-Json -Depth 8 -Compress
    if ($OutFile) {
        $utf8 = New-Object System.Text.UTF8Encoding($false)
        [System.IO.File]::WriteAllText($OutFile, $json, $utf8)
    } else {
        Write-Output $json
    }
} catch {
    $message = $_.Exception.Message
    $payload = [ordered]@{
        schema = "ovl24-fix2-pnp-probe-v1"
        ok = $false
        error = $message
    }
    $json = $payload | ConvertTo-Json -Depth 4 -Compress
    if ($OutFile) {
        $utf8 = New-Object System.Text.UTF8Encoding($false)
        [System.IO.File]::WriteAllText($OutFile, $json, $utf8)
    } else {
        Write-Output $json
    }
    exit 2
}

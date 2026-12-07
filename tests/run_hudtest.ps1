# Start Tribes 1.40 with a test script. The window is hidden.
# If the game does not stop in TimeoutSec seconds, this script stops it.
# Use a COPY of your Tribes folder: the game writes to config files when it stops.
#
#   .\run_hudtest.ps1 -Root C:\TribesCopy -Script hudkit_test.cs
#
# Put the test .cs files in <Root>\config first. The results are in <Root>\console.log.
param(
    [Parameter(Mandatory = $true)][string]$Root,
    [string]$Script = 'hudtest.cs',
    [int]$TimeoutSec = 120
)
$p = Start-Process -FilePath (Join-Path $Root 'Tribes.exe') -ArgumentList '-host','Raindance','+exec',$Script `
     -WorkingDirectory $Root -WindowStyle Hidden -PassThru
if (-not $p.WaitForExit($TimeoutSec * 1000)) {
    Write-Output "timeout: stopping pid $($p.Id)"
    Stop-Process -Id $p.Id -Force
    exit 2
}
Write-Output "exit $($p.ExitCode)"

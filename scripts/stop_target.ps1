param([Parameter(Mandatory=$true)][string]$Target)
$ErrorActionPreference='Stop'
$expected=[IO.Path]::GetFullPath($Target)
foreach ($item in @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $expected })) {
    $identity=$item.StartTime
    [void]$item.CloseMainWindow()
    if (!$item.WaitForExit(5000)) {
        $current=Get-Process -Id $item.Id -ErrorAction SilentlyContinue
        if ($current -and $current.Path -eq $expected -and $current.StartTime -eq $identity) {
            throw "Target did not close normally; preserve active device/recording state (PID $($item.Id))."
        }
    }
}

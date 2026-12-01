# Creates a Windows Desktop shortcut for OS Virtual File System Studio

$baseDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$targetExe = Join-Path $baseDir "VFS_Studio.exe"
$iconPath = Join-Path $baseDir "vfs_studio.ico"

$wscript = New-Object -ComObject WScript.Shell

$desktopPaths = @(
    [System.Environment]::GetFolderPath([System.Environment+SpecialFolder]::Desktop),
    (Join-Path $env:USERPROFILE "Desktop"),
    (Join-Path $env:USERPROFILE "OneDrive\Desktop")
) | Select-Object -Unique

foreach ($dp in $desktopPaths) {
    if (Test-Path $dp) {
        $scPath = Join-Path $dp "OS Virtual File System Studio.lnk"
        $shortcut = $wscript.CreateShortcut($scPath)
        $shortcut.TargetPath = $targetExe
        $shortcut.WorkingDirectory = $baseDir
        $shortcut.Description = "OS Virtual File System Studio"
        if (Test-Path $iconPath) {
            $shortcut.IconLocation = "$iconPath,0"
        }
        $shortcut.Save()
        Write-Host "[SUCCESS] Created Desktop Shortcut: $scPath" -ForegroundColor Green
    }
}

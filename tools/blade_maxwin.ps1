param([string]$Name, [int]$Delay = 10, [int]$Cmd = 3)
Add-Type -Namespace LW -Name U -MemberDefinition '[DllImport("user32.dll")] public static extern bool ShowWindow(System.IntPtr h, int c);'
Start-Sleep -Seconds $Delay
for ($i = 0; $i -lt 30; $i++) {
  $p = Get-Process -Name $Name -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
  if ($p) { [LW.U]::ShowWindow($p.MainWindowHandle, $Cmd) | Out-Null; "shown $Cmd"; break }
  Start-Sleep -Seconds 1
}

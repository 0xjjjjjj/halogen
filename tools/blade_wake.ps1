Add-Type -Namespace LW -Name M -MemberDefinition '[DllImport("user32.dll")] public static extern void mouse_event(int f, int dx, int dy, int d, System.IntPtr e);'
[LW.M]::mouse_event(1, 1, 0, 0, [System.IntPtr]::Zero)
Start-Sleep -Milliseconds 200
[LW.M]::mouse_event(1, -1, 0, 0, [System.IntPtr]::Zero)
Start-Sleep -Seconds 2

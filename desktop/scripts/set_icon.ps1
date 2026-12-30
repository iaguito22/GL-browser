# Writes an .ico into an .exe as its icon. Blood's linker step takes no resource files.
param([string]$Exe, [string]$Ico)
$ErrorActionPreference='Stop'
Add-Type -Namespace Gl -Name Res -MemberDefinition @'
[DllImport("kernel32", CharSet=CharSet.Unicode, SetLastError=true)] public static extern IntPtr BeginUpdateResource(string file, bool clear);
[DllImport("kernel32", SetLastError=true)] public static extern bool UpdateResource(IntPtr h, IntPtr type, IntPtr name, ushort lang, byte[] data, int size);
[DllImport("kernel32", SetLastError=true)] public static extern bool EndUpdateResource(IntPtr h, bool discard);
'@
$bytes=[IO.File]::ReadAllBytes((Resolve-Path $Ico))
$count=[BitConverter]::ToUInt16($bytes,4)
$h=[Gl.Res]::BeginUpdateResource((Resolve-Path $Exe),$false)
if ($h -eq [IntPtr]::Zero) {throw 'Cannot open the executable'}
$group=New-Object Collections.Generic.List[byte]
$group.AddRange([byte[]]$bytes[0..5])
$ok=$true
for ($i=0; $i -lt $count; $i++) {
    # The directory of the resource is the one of the file with an id in place of each offset.
    $at=6+16*$i
    $size=[BitConverter]::ToInt32($bytes,$at+8); $offset=[BitConverter]::ToInt32($bytes,$at+12)
    $group.AddRange([byte[]]$bytes[$at..($at+11)])
    $group.AddRange([BitConverter]::GetBytes([uint16]($i+1)))
    $image=New-Object byte[] $size
    [Array]::Copy($bytes,$offset,$image,0,$size)
    $ok=$ok -and [Gl.Res]::UpdateResource($h,[IntPtr]3,[IntPtr]($i+1),0,$image,$size)
}
$ok=$ok -and [Gl.Res]::UpdateResource($h,[IntPtr]14,[IntPtr]1,0,$group.ToArray(),$group.Count)
if (![Gl.Res]::EndUpdateResource($h,!$ok) -or !$ok) {throw 'Cannot write the icon'}

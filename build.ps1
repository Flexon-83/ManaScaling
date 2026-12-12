param([switch]$Clean)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$sdk = Join-Path $root '.build\union-plugin-template'
$pin = '42a8a0cb61a5390696cdbcfe1a918c9e1b25b6f8'
function Run([string]$program, [string[]]$arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$program returned $LASTEXITCODE" }
}
if ($Clean -and (Test-Path $sdk)) { Remove-Item -Recurse -Force $sdk }
if (!(Test-Path (Join-Path $sdk '.git'))) {
    New-Item -ItemType Directory -Force (Split-Path $sdk) | Out-Null
    Run 'git' @('clone','https://github.com/Patrix9999/union-plugin-template.git',$sdk)
}
Run 'git' @('-C',$sdk,'checkout','--detach',$pin)
Run 'git' @('-C',$sdk,'submodule','update','--init','--recursive')
Copy-Item "$root\src\Plugin.ipp" "$sdk\src\Plugin.ipp" -Force
Copy-Item "$root\src\Scaling.hpp" "$sdk\src\Scaling.hpp" -Force
$cmake = Join-Path $sdk 'CMakeLists.txt'
$c = Get-Content -Raw $cmake
$c = $c.Replace('project(UnionPlugin','project(ManaScaling').Replace('set(GENERATE_UNION_API_DLL ON)','set(GENERATE_UNION_API_DLL OFF)')
[IO.File]::WriteAllText($cmake,$c)
Push-Location $sdk
try {
    Run 'cmake' @('--preset','G2A-Release','-DPROJECT_VERSION=0.1.1.0')
    Run 'cmake' @('--build','--preset','G2A-Release')
} finally { Pop-Location }
$dll = Join-Path $sdk 'out\build\G2A-Release\ManaScaling.dll'
if (!(Test-Path $dll)) { throw "Expected DLL not produced: $dll" }
$install = Join-Path $root 'dist\System\Autorun'
New-Item -ItemType Directory -Force $install | Out-Null
Copy-Item $dll $install -Force
Copy-Item "$root\INSTALL.txt" "$root\dist\INSTALL.txt" -Force
$vdf = Join-Path $sdk 'out\build\G2A-Release\vdf\ManaScaling.vdf'
if (!(Test-Path $vdf)) { throw "Expected VDF not produced: $vdf" }
$vdfInstall = Join-Path $root 'dist\Data\Plugins'
New-Item -ItemType Directory -Force $vdfInstall | Out-Null
Copy-Item $vdf $vdfInstall -Force
Write-Host "Built: $install\ManaScaling.dll and $vdfInstall\ManaScaling.vdf"

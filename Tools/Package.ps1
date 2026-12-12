param([string]$Build = "build", [string]$Config = "Release")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$buildDir = (Resolve-Path -LiteralPath $Build).Path
$bin = Join-Path $buildDir $Config
$archive = Join-Path $buildDir "Nova2D-Windows-x64.zip"
$stage = Join-Path $buildDir ("package-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $stage | Out-Null
foreach ($name in @("Plugins", "Games/SkySteps", "Games/StickmanRivals", "Tests")) {
    New-Item -ItemType Directory -Path (Join-Path $stage $name) | Out-Null
}
foreach ($name in @("Nova2D_Editor.exe", "Nova2D_Runtime.exe", "Nova2D-Notices.txt", "Plugins/HelloPlugin.dll", "Plugins/AssetContextMenu.dll")) {
    Copy-Item -LiteralPath (Join-Path $bin $name) -Destination (Join-Path $stage $name)
}
foreach ($name in @("README.md", "Tests/Run.json", "Games/SkySteps/project.json", "Games/SkySteps/Scenes", "Games/SkySteps/Audio", "Games/SkySteps/Scripts", "Games/StickmanRivals/project.json", "Games/StickmanRivals/Scenes", "Games/StickmanRivals/Scripts", "Games/StickmanRivals/Audio", "Games/StickmanRivals/Assets")) {
    Copy-Item -LiteralPath (Join-Path $root $name) -Destination (Join-Path $stage $name) -Recurse -Exclude "*.bak"
}
Copy-Item -LiteralPath (Join-Path $buildDir "_deps/imgui-src/LICENSE.txt") -Destination (Join-Path $stage "ImGui-LICENSE.txt")
Copy-Item -LiteralPath (Join-Path $buildDir "_deps/rlimgui-src/LICENSE") -Destination (Join-Path $stage "rlImGui-LICENSE.txt")
Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $archive -Force
Write-Output $archive

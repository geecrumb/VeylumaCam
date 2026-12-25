$ErrorActionPreference='Stop'
cmake --install build --prefix stage --config Release
Copy-Item build/Release/VeylumaCam.exe,build/native/Release/VeylumaCamera.dll,ort/lib/onnxruntime.dll stage
Copy-Item legal stage -Recurse
Copy-Item build/_deps/sdk-src/LICENSE* stage/legal/
windeployqt --release --no-translations --no-compiler-runtime --no-opengl-sw stage/VeylumaCam.exe
if ($LASTEXITCODE) {throw 'Deployment failed'}
$compiler = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (!(Test-Path $compiler)) {choco install innosetup -y --no-progress}
& $compiler cpp/setup.iss
if ($LASTEXITCODE) {throw 'Setup failed'}
$setup = (Get-ChildItem packages/*.exe).FullName
$p = Start-Process $setup -ArgumentList '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART' -PassThru -Wait
if ($p.ExitCode) {throw "Installation failed $($p.ExitCode)"}
$exe = Join-Path $env:ProgramFiles 'VeylumaCam\VeylumaCam.exe'
$env:QT_QPA_PLATFORM='offscreen'
Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$p = Start-Process $exe -ArgumentList '--smoke-test' -PassThru
if (!$p.WaitForExit(60000) -or $p.ExitCode -ne 0) {throw 'Installed app check failed'}
$p = Start-Process $exe -ArgumentList '--test-record',"$env:TEMP\clip.mp4" -PassThru
if (!$p.WaitForExit(30000) -or $p.ExitCode -ne 0) {throw 'MP4 test failed'}

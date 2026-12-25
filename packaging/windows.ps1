$ErrorActionPreference='Stop'
cmake --install build --prefix stage --config Release
Copy-Item build/Release/VeylumaCam.exe,build/native/Release/VeylumaCamera.dll,ort/lib/onnxruntime.dll stage
Copy-Item legal stage -Recurse
Copy-Item build/_deps/sdk-src/LICENSE* stage/legal/
windeployqt --release --no-translations --no-compiler-runtime --no-opengl-sw stage/VeylumaCam.exe
if ($LASTEXITCODE) {throw 'Deployment failed'}
$compiler = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (!(Test-Path $compiler)) {choco install innosetup -y --no-progress}
$version = (Get-Content -Raw VERSION).Trim()
& $compiler "/DVeylumaVersion=$version" packaging/setup.iss
if ($LASTEXITCODE) {throw 'Setup failed'}
$setup = (Get-ChildItem packages/*.exe).FullName
$p = Start-Process $setup -ArgumentList '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/LOG=setup.log' -PassThru
if (!$p.WaitForExit(90000)) {Get-Content setup.log -Tail 30; throw 'Installer timed out'}
Write-Host 'Setup finished'
if ($p.ExitCode) {throw "Installation failed $($p.ExitCode)"}
$exe = Join-Path $env:ProgramFiles 'VeylumaCam\VeylumaCam.exe'
$env:QT_QPA_PLATFORM='windows'
Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue
python -m pip install imageio-ffmpeg==0.6.0
$ffmpeg = python -c "import imageio_ffmpeg as f; print(f.get_ffmpeg_exe())"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
Write-Host "Running installed client offline test"
$p = Start-Process $exe -ArgumentList '--smoke-test' -PassThru
if (!$p.WaitForExit(60000) -or $p.ExitCode -ne 0) {throw 'Installed app check failed'}
$p = Start-Process $exe -ArgumentList '--test-record',"$env:TEMP\clip.mp4" -PassThru
if (!$p.WaitForExit(30000) -or $p.ExitCode -ne 0) {throw 'MP4 test failed'}
$sender = Start-Process $exe -ArgumentList '--test-camera','--quality-output' -PassThru
Start-Sleep -Seconds 2
& $ffmpeg -v error -f dshow -i video=VeylumaCam -frames:v 1 -vf scale=1:1 -pix_fmt rgb24 -f rawvideo pixel.bin
if ($LASTEXITCODE) {throw 'Failed to read the registered camera'}
$pixel = [IO.File]::ReadAllBytes("$PWD\pixel.bin")
Write-Host "Received RGB $pixel"
if ($pixel[0] -lt 180 -or $pixel[1] -gt 85 -or $pixel[2] -gt 55) {throw 'Unexpected Windows camera frame'}
if (!$sender.WaitForExit(15000) -or $sender.ExitCode -ne 0) {throw 'Camera sender failed'}

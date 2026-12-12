# Build with Python 3.12 x64 and PyInstaller 6.22.3. No Python installation on author PCs.
$ErrorActionPreference = 'Stop'
$build = Join-Path ([IO.Path]::GetTempPath()) ('gc-runtime-' + [guid]::NewGuid())
$dist = Join-Path $PSScriptRoot '../../workbench'
python -m PyInstaller --clean --noconfirm --onefile --windowed --log-level WARN --name GC-MissionRuntime --specpath $build --workpath $build --distpath $dist (Join-Path $PSScriptRoot 'mission_runtime.py')
if ($LASTEXITCODE) { throw 'Mission verifier build failed.' }
$license = python -c "import sys; print(sys.base_prefix + '/LICENSE.txt')"
$notice = [IO.File]::ReadAllText($license) -replace '(?m)[ \t]+(?=\r?$)', ''
[IO.File]::WriteAllText((Join-Path $dist 'Python-LICENSE.txt'), $notice.TrimEnd() + [Environment]::NewLine)

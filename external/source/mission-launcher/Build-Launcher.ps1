#requires -Version 5.1
# Bundle the editable sources for single-file installation on Windows.
param([string]$Output = (Join-Path $PSScriptRoot '..\..\Start-GCMission.bat'))
$ErrorActionPreference = 'Stop'
$script = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'Start-GCMission.ps1'))
$reader = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'GcNativeBlock.cs')).TrimEnd()
$loader = 'Add-Type -Path "$PSScriptRoot\GcNativeBlock.cs"'
if (!$script.Contains($loader)) { throw 'Cannot locate native reader loader' }
$script = $script.Replace($loader, "Add-Type -TypeDefinition @'" + [Environment]::NewLine + $reader + [Environment]::NewLine + "'@" + [Environment]::NewLine)
$stub = @'
@echo off
setlocal DisableDelayedExpansion
rem Let Windows PowerShell discover its own modules when called from PowerShell 7.
set "PSModulePath="
if "%~1"=="" (
  echo Run Start-GCMission.bat RaceDayKunar.conf -Config "server.json"
  echo Drop a GC mission header or its .launch.json on this file.
  echo Or run Start-GCMission.bat "{GUID}Missions/Author/Mission.conf" [-AddonDirectory "addons folder"] [-ServerDirectory "server folder"] [-Config "server.json"] [-PlanOnly]
  exit /b 2
)
set "GC_LAUNCH_BUNDLE=%~f0"
set "GC_LAUNCH_TEMP=%TEMP%\gc-launch-%RANDOM%-%RANDOM%-%RANDOM%.ps1"
set "GC_LAUNCH_PS=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if /i "%~1"=="--website-launch" goto website_console
:run
"%GC_LAUNCH_PS%" -NoProfile -Command "$ErrorActionPreference='Stop'; $s=[IO.File]::ReadAllText($env:GC_LAUNCH_BUNDLE); $i=$s.IndexOf([char]10+'#requires -Version'); if ($i -lt 0) {throw 'Missing launcher payload'}; $b=[Text.Encoding]::UTF8.GetBytes($s.Substring($i+1)); $f=[IO.File]::Open($env:GC_LAUNCH_TEMP,'CreateNew','Write','None'); try {$f.Write($b,0,$b.Length)} finally {$f.Dispose()}"
if errorlevel 1 exit /b 1
if /i "%~1"=="--website-launch" goto website_launch
"%GC_LAUNCH_PS%" -NoProfile -ExecutionPolicy RemoteSigned -File "%GC_LAUNCH_TEMP%" %*
goto launch_finished
:website_launch
"%GC_LAUNCH_PS%" -NoProfile -ExecutionPolicy RemoteSigned -Command "$ErrorActionPreference='Stop'; $job=Get-Content -LiteralPath $env:GC_LOBBY_JOB -Raw -Encoding UTF8 | ConvertFrom-Json; $params=@{}; foreach($field in $job.PSObject.Properties){$params[$field.Name]=$field.Value}; $log=Join-Path $params.WorkerDirectory 'launcher.log'; Start-Transcript -LiteralPath $log | Out-Null; try { Write-Host ('Mission: '+$params.Mission); Write-Host ('Launcher transcript: '+$log); & $env:GC_LAUNCH_TEMP @params } catch { Write-Host ($_ | Out-String) -ForegroundColor Red; exit 1 } finally { Stop-Transcript | Out-Null }"
:launch_finished
set "GC_LAUNCH_EXIT=%ERRORLEVEL%"
"%GC_LAUNCH_PS%" -NoProfile -Command "[IO.File]::Delete($env:GC_LAUNCH_TEMP); if ($env:GC_LAUNCH_EXIT -ne '0') { $cmd=(Get-CimInstance Win32_Process -Filter ('ProcessId='+$PID)).ParentProcessId; $parent=(Get-CimInstance Win32_Process -Filter ('ProcessId='+$cmd)).ParentProcessId; if ((Get-Process -Id $parent -ErrorAction SilentlyContinue).ProcessName -eq 'explorer') { $null=Read-Host 'Press Enter to close' } }"
exit /b %GC_LAUNCH_EXIT%
:website_console
rem Explicitly attach launcher and engine streams to the new console, even when the worker redirects its own output.
call :run --website-launch <CON >CON 2>&1
set "GC_WEBSITE_EXIT=%ERRORLEVEL%"
if "%GC_WEBSITE_EXIT%"=="0" exit /b 0
echo Mission launcher exited with code %GC_WEBSITE_EXIT%. >CON
rem Keep this same console open for inspection while returning the failure immediately to the worker.
start "" /b "%ComSpec%" /d /c pause <CON >CON 2>&1
exit /b %GC_WEBSITE_EXIT%
'@
$bundle = ($stub + [Environment]::NewLine + $script) -replace '\r?\n', "`r`n"
[IO.File]::WriteAllText([IO.Path]::GetFullPath($Output),$bundle,[Text.UTF8Encoding]::new($false))

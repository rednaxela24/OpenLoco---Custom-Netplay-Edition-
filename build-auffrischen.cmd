@echo off
REM Frischt den Build im GitLab-Ordner aus build\windows\Release auf.
REM Nach jedem Neubau in Visual Studio 2022 (Release / x64) ausfuehren.
setlocal
set SRC=%~dp0..\build\windows\Release
set DST=%~dp0build

if not exist "%SRC%\OpenLoco.exe" (
    echo Keine Programmdatei in %SRC% gefunden. Erst in Visual Studio bauen.
    exit /b 1
)

echo Kopiere aus %SRC% ...
copy /Y "%SRC%\OpenLoco.exe"      "%DST%\" >nul
copy /Y "%SRC%\OpenLoco.pdb"      "%DST%\" >nul
copy /Y "%SRC%\LIESMICH.txt"      "%DST%\" >nul
copy /Y "%SRC%\LICENSE.txt"       "%DST%\" >nul
copy /Y "%SRC%\CONTRIBUTORS.md"   "%DST%\" >nul
copy /Y "%SRC%\RECHTE.txt"        "%DST%\" >nul
if not exist "%DST%\SETUP" mkdir "%DST%\SETUP"
copy /Y "%SRC%\SETUP\openloco.yml" "%DST%\SETUP\" >nul
robocopy "%SRC%\data" "%DST%\data" /MIR /NFL /NDL /NJH /NJS /NP >nul

echo.
echo Fertig. Jetzt BUILD-INFO.txt pruefen und die Unterlagen nachziehen.
echo Veroeffentlicht wird mit release.ps1, nicht von Hand.
endlocal

param([switch]$Clean, [switch]$Package)
$ErrorActionPreference = "Stop"
$ver = "8.3.1"
if ($Clean) { Remove-Item dist -Recurse -Force -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Force -Path dist | Out-Null

windres src\chitscript.rc -O coff -o dist\chitscript_res.o
if ($LASTEXITCODE -ne 0) { exit 1 }
x86_64-w64-mingw32-g++ -std=c++20 -O2 -Wall -Wextra -Werror -s -static src\chitlang.cpp -o dist\chitlang.exe
if ($LASTEXITCODE -ne 0) { exit 1 }
x86_64-w64-mingw32-g++ -std=c++20 -O2 -Wall -Wextra -Werror -mwindows -s -static src\chitscript_gui.cpp dist\chitscript_res.o -lcomctl32 -lcomdlg32 -lgdiplus -luxtheme -ldwmapi -ldwmapi -o dist\ChitScript.exe
if ($LASTEXITCODE -ne 0) { exit 1 }

Copy-Item dist\chitlang.exe "$env:LOCALAPPDATA\Microsoft\WinGet\Links\chit.exe" -Force -ErrorAction SilentlyContinue
Write-Host "[OK] Built pure C++20 v$ver dist\chitlang.exe & dist\ChitScript.exe" -ForegroundColor Green

if ($Package) {
    $stage = "release_stage\ChitScript-v$ver-win64"
    Remove-Item release_stage -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force -Path "$stage\examples", "$stage\editors" | Out-Null
    Copy-Item dist\chitlang.exe, dist\ChitScript.exe, README.md, CHANGELOG.md, LICENSE "$stage\" -ErrorAction SilentlyContinue
    Copy-Item examples_kinetic_feel.chit "$stage\examples\"
    Copy-Item editors\chitlang-vscode "$stage\editors\" -Recurse
    $zip = "dist\ChitScript-v$ver-win64.zip"
    Compress-Archive -Path "$stage\*" -DestinationPath $zip -Force
    Remove-Item release_stage -Recurse -Force
    $h = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
    "$h  ChitScript-v$ver-win64.zip" | Out-File -FilePath dist\SHA256SUMS.txt -Encoding ascii
    Write-Host "[OK] Packaged $zip ($h)" -ForegroundColor Cyan
}





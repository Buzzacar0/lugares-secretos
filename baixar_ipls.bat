@echo off
rem Baixa as listas de IPL da Alchyy/RAGE-Strings-Resources-Discoveries e monta o ipls.txt do Lugares Secretos.
setlocal
cd /d "%~dp0"
set "URL=https://raw.githubusercontent.com/Alchyy/RAGE-Strings-Resources-Discoveries/main/GTA6/Coordinates"
if exist ipls.txt del ipls.txt
for %%F in (ipl_environment ipl_terrain ipl_minigame) do (
  echo Baixando %%F.txt...
  curl -fsSL "%URL%/%%F.txt" >> ipls.txt || (echo Falhou ao baixar %%F.txt & pause & exit /b 1)
)
echo.
echo Pronto: ipls.txt
echo Copie para mods\Kerosene\addons\meumod.lugaressecretos\ipls.txt
pause

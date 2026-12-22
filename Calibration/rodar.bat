@echo off
cd /d "%~dp0"
set "RSCRIPT=Rscript"
for /d %%D in ("%ProgramFiles%\R\R-*") do if exist "%%D\bin\Rscript.exe" set "RSCRIPT=%%D\bin\Rscript.exe"
echo Usando: %RSCRIPT%
:inicio
echo [%date% %time%] Iniciando calibracao_kfold.R >> execucao.log
"%RSCRIPT%" calibracao_kfold.R >> execucao.log 2>&1
if exist resultados_hgrr_kfold.csv (
    echo [%date% %time%] Concluido. >> execucao.log
    echo Concluido.
    goto fim
)
echo [%date% %time%] O processo parou antes de terminar. Reiniciando em 60 s... >> execucao.log
echo O processo parou antes de terminar. Reiniciando em 60 s...
timeout /t 60 /nobreak > nul
goto inicio
:fim
pause

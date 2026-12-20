@echo off
setlocal
cd /d "%~dp0"
echo Installing STM32 driver...
start "" /wait "%~dp0stm_driver.exe"
set "STM_RESULT=%ERRORLEVEL%"
echo Installing Silicon Labs CP210x driver...
"%SystemRoot%\System32\pnputil.exe" /add-driver "%~dp0cp210x\silabser.inf" /install
set "CP_RESULT=%ERRORLEVEL%"
>"%~dp0driver-results.txt" echo STM32: %STM_RESULT%
>>"%~dp0driver-results.txt" echo CP210x: %CP_RESULT%
if not "%STM_RESULT%"=="0" if not "%STM_RESULT%"=="3010" exit /b %STM_RESULT%
if not "%CP_RESULT%"=="0" if not "%CP_RESULT%"=="3010" exit /b %CP_RESULT%
if "%STM_RESULT%"=="3010" exit /b 3010
exit /b %CP_RESULT%

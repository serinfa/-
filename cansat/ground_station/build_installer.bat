@echo off
chcp 65001 > nul
rem ============================================================
rem  CanSat 지상국 설치 프로그램(Setup.exe) 만들기
rem  필요: Python 3.9 이상 (PATH 등록), Inno Setup 6 (https://jrsoftware.org/isdl.php)
rem  결과: dist\CanSatGroundStation-Setup-1.0.0.exe
rem ============================================================
cd /d "%~dp0"

set PY=
where py >nul 2>nul && set PY=py -3
if not defined PY (
  where python >nul 2>nul && set PY=python
)
if not defined PY (
  echo [오류] Python 을 찾을 수 없습니다. python.org 에서 설치하고 "Add python.exe to PATH" 를 체크하세요.
  pause
  exit /b 1
)

set ISCC=
if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set ISCC="%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" set ISCC="%ProgramFiles%\Inno Setup 6\ISCC.exe"
if exist "%LocalAppData%\Programs\Inno Setup 6\ISCC.exe" set ISCC="%LocalAppData%\Programs\Inno Setup 6\ISCC.exe"
if not defined ISCC (
  echo [오류] Inno Setup 6 을 찾을 수 없습니다.
  echo        https://jrsoftware.org/isdl.php 에서 설치한 뒤 다시 실행하세요.
  pause
  exit /b 1
)

echo [1/3] 필요한 패키지 설치 중...
%PY% -m pip install -r requirements.txt pyinstaller
if errorlevel 1 goto fail

echo [2/3] 프로그램 빌드 중... (1~3분)
%PY% -m PyInstaller --noconfirm --clean --onedir --windowed ^
  --name CanSatGroundStation ^
  --icon icon.ico ^
  --add-data "icon.ico;." ^
  cansat_ground_station.py
if errorlevel 1 goto fail

echo [3/3] 설치 프로그램 만드는 중...
%ISCC% installer\CanSatGroundStation.iss
if errorlevel 1 goto fail

echo.
echo ============================================================
echo  완료!  dist\CanSatGroundStation-Setup-1.0.0.exe
echo  이 파일을 다른 PC 로 복사해서 실행하면 설치됩니다.
echo ============================================================
explorer dist
pause
exit /b 0

:fail
echo [오류] 실패했습니다. 위의 메시지를 확인하세요.
pause
exit /b 1

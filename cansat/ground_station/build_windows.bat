@echo off
chcp 65001 > nul
rem ============================================================
rem  CanSat 지상국 Windows 실행 파일(.exe) 만들기
rem  이 파일을 더블클릭하면 dist\CanSatGroundStation.exe 가 만들어집니다.
rem  필요: Python 3.9 이상 (python.org 설치 시 "Add python.exe to PATH" 체크)
rem ============================================================
cd /d "%~dp0"

set PY=
where py >nul 2>nul && set PY=py -3
if not defined PY (
  where python >nul 2>nul && set PY=python
)
if not defined PY (
  echo [오류] Python 을 찾을 수 없습니다.
  echo        https://www.python.org/downloads/ 에서 설치하고
  echo        설치 화면에서 "Add python.exe to PATH" 를 꼭 체크하세요.
  pause
  exit /b 1
)

echo [1/2] 필요한 패키지 설치 중...
%PY% -m pip install --upgrade pip
%PY% -m pip install -r requirements.txt pyinstaller
if errorlevel 1 (
  echo [오류] 패키지 설치 실패. 인터넷 연결을 확인하세요.
  pause
  exit /b 1
)

echo [2/2] exe 만드는 중... (1~3분)
%PY% -m PyInstaller --noconfirm --clean --onefile --windowed ^
  --name CanSatGroundStation ^
  --icon icon.ico ^
  --add-data "icon.ico;." ^
  cansat_ground_station.py
if errorlevel 1 (
  echo [오류] exe 만들기 실패. 위의 메시지를 확인하세요.
  pause
  exit /b 1
)

echo.
echo ============================================================
echo  완료!  dist\CanSatGroundStation.exe
echo  이 exe 하나만 복사하면 Python 없는 PC 에서도 실행됩니다.
echo  기록은 [문서\CanSat_logs] 폴더에 저장됩니다.
echo ============================================================
explorer dist
pause

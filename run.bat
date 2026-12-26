@echo off
chcp 65001 > nul
echo ======================================================================
echo    HỆ THỐNG THI TRẮC NGHIỆM TRỰC TUYẾN (QUIZNET PRO) - 100%% C SERVER
echo ======================================================================
echo.
echo [1/2] Đang biên dịch mã nguồn C (c_backend) bằng GCC trên WSL Ubuntu...
wsl -d Ubuntu-24.04 --cd "%~dp0c_backend" make
if %ERRORLEVEL% NEQ 0 (
    echo [LỖI] Biên dịch C Server thất bại!
    pause
    exit /b 1
)
echo.
echo [2/2] Đang khởi động C HTTP ^& WebSocket Server tại http://127.0.0.1:8000 ...
echo Vui lòng mở trình duyệt và truy cập: http://127.0.0.1:8000
echo.
echo Nhấn Ctrl+C để dừng máy chủ bất cứ lúc nào.
echo ----------------------------------------------------------------------

wsl -d Ubuntu-24.04 --cd "%~dp0" ./c_backend/quiznet_server quiz_system.db
pause

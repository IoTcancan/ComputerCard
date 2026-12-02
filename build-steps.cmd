@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_ARG_TGT_ARCH (
  for /f "usebackq tokens=*" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%v\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  echo Please run from an x64 MSVC Native Tools prompt.
  exit /b 1
)
if not exist build mkdir build
if not exist dist mkdir dist
if not defined CC_BUILD_EXE set "CC_BUILD_EXE=dist\ComputerCard.exe"
set "TASK_FLAGS=/nologo /TC /utf-8 /O1 /W4 /GS /Zl /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0502 /DWINVER=0x0502 /D_WIN32_IE=0x0600 /D_CRT_SECURE_NO_WARNINGS /D_NO_CRT_STDIO_INLINE /DNDEBUG /Isrc /Ivendor/sqlite"
if defined CC_DIAGNOSTICS set "TASK_FLAGS=%TASK_FLAGS% /DCC_DIAGNOSTICS=1"
where cl
where rc
echo VCToolsVersion=%VCToolsVersion%
echo WindowsSDKVersion=%WindowsSDKVersion%
echo Compiler flags: %TASK_FLAGS%
@echo on
if not exist build\sqlite3.obj (
  cl %TASK_FLAGS% /w /DSQLITE_THREADSAFE=1 /DSQLITE_WIN32_MALLOC=1 /DSQLITE_OMIT_LOAD_EXTENSION=1 /DSQLITE_OMIT_LOCALTIME=1 /DSQLITE_MAX_WORKER_THREADS=0 /DSQLITE_WIN32_NO_ANSI=1 /DSQLITE_DEFAULT_MEMSTATUS=0 /DSQLITE_DQS=0 /c vendor\sqlite\sqlite3.c /Fobuild\sqlite3.obj
  if errorlevel 1 exit /b 1
)
lib /nologo /machine:x64 /def:src\legacy-crt.def /out:build\legacy-crt.lib
if errorlevel 1 exit /b 1
ml64 /nologo /c /Fobuild\stack.obj src\stack.asm
if errorlevel 1 exit /b 1
rc /nologo /c65001 /fosrc\app.res src\app.rc
if errorlevel 1 exit /b 1
cl %TASK_FLAGS% /WX /c src\base.c src\log.c src\store.c src\csv.c src\json.c src\hardware.c src\hardware_smbios.c src\hardware_devices.c src\selftest.c src\worker.c src\workercheck.c src\app.c /Fobuild\
if errorlevel 1 exit /b 1
cl %TASK_FLAGS:/TC=/TP% /WX /c src\ui_paint.cpp /Fobuild\ui_paint.obj
if errorlevel 1 exit /b 1
link /nologo /NODEFAULTLIB /MACHINE:X64 /SUBSYSTEM:WINDOWS,5.02 /OSVERSION:5.2 /ENTRY:AppEntry /STACK:8388608 /DYNAMICBASE /NXCOMPAT /OPT:REF /OPT:ICF /INCREMENTAL:NO /OUT:"%CC_BUILD_EXE%" build\base.obj build\log.obj build\store.obj build\csv.obj build\json.obj build\hardware.obj build\hardware_smbios.obj build\hardware_devices.obj build\selftest.obj build\worker.obj build\workercheck.obj build\app.obj build\ui_paint.obj build\sqlite3.obj build\stack.obj src\app.res build\legacy-crt.lib BufferOverflowU.lib libcmt.lib kernel32.lib user32.lib gdi32.lib msimg32.lib comctl32.lib comdlg32.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib uuid.lib setupapi.lib
if errorlevel 1 exit /b 1
dumpbin /nologo /imports "%CC_BUILD_EXE%" >build\imports.txt
dumpbin /nologo /headers "%CC_BUILD_EXE%" >build\pe-headers.txt
echo Built %CC_BUILD_EXE%

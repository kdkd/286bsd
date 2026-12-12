@echo off
if "%1"=="INSTALL" goto install
if "%1"=="STOCK" goto stock
if not exist C:\NEWNET.OK goto base
if not exist C:\NEWNET.COM goto base
if not exist C:\NEWNET.IMG goto base
C:\NEWNET.COM /I:NEWNET.IMG %1
goto end

:stock
shift
:base
C:\286NET.COM %1
goto end

:install
if exist C:\NEWNET.OK goto occupied
if exist C:\NEWNET.COM goto occupied
if exist C:\NEWNET.IMG goto occupied
if not exist C:\SPOOLGET.COM goto failed
C:\SPOOLGET.COM /I C:\286NET.IMG C:\286NET.IMG C:\NEWNET.IMG C:\NEWNET.COM
if errorlevel 1 goto failed
if not exist C:\NEWNET.COM goto failed
if not exist C:\NEWNET.IMG goto failed
echo ready>C:\NEWNET.OK
if not exist C:\NEWNET.OK goto failed
echo 286BSD update ready. Run 286BOOT to start it.
goto end

:occupied
echo The NEWNET boot slot has files. Save them before installing another build.
goto end

:failed
echo 286BSD update failed. 286BOOT STOCK starts the existing pair.
:end

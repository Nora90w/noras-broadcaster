; Al actualizar se copian solo los archivos que cambiaron.
SetOverwrite ifdiff
; En la pregunta de cómo instalar, «Actualizar» viene marcado.
!define MUI_CUSTOMFUNCTION_GUIINIT ElegirActualizar
!macro NSIS_HOOK_PREFINISHPAGE
  Function ElegirActualizar
    StrCpy $ReinstallPageCheck 2
    ReadRegStr $0 SHCTX "${UNINSTKEY}" "DisplayVersion"
    ${IfThen} $0 == "${VERSION}" ${|} StrCpy $ReinstallPageCheck 1 ${|}
  FunctionEnd
!macroend
; El motor y la ventana se cierran un momento después que la app, y Windows no deja cambiarlos mientras siguen abiertos.
!macro NORA_ESPERAR programa
  StrCpy $1 0
  ${Do}
    nsis_tauri_utils::FindProcess "${programa}"
    Pop $0
    ${If} $0 <> 0
    ${OrIf} $1 >= 20
      ${ExitDo}
    ${EndIf}
    Sleep 250
    IntOp $1 $1 + 1
  ${Loop}
!macroend
!macro NORA_QUITAR archivo
  Delete "$INSTDIR\motor\bin\64bit\${archivo}"
!macroend
!macro NSIS_HOOK_PREINSTALL
  !insertmacro CheckIfAppIsRunning "$INSTDIR\${MAINBINARYNAME}.exe" "${PRODUCTNAME}"
  !insertmacro NORA_ESPERAR "nora-nucleo.exe"
  !insertmacro NORA_ESPERAR "nora-motor.exe"
  ; Hasta la 1.0.3 la app traía también el motor de OBS (libobs): sus archivos ya no se usan.
  RMDir /r "$INSTDIR\motor\core"
  RMDir /r "$INSTDIR\motor\data"
  !insertmacro NORA_QUITAR "nora-motor.exe"
  !insertmacro NORA_QUITAR "obs.dll"
  !insertmacro NORA_QUITAR "libobs-d3d11.dll"
  !insertmacro NORA_QUITAR "libobs-winrt.dll"
  !insertmacro NORA_QUITAR "w32-pthreads.dll"
  !insertmacro NORA_QUITAR "obs-ffmpeg-mux.exe"
  !insertmacro NORA_QUITAR "obs-nvenc-test.exe"
  !insertmacro NORA_QUITAR "obs-amf-test.exe"
  !insertmacro NORA_QUITAR "obs-qsv-test.exe"
  ; Hasta la 1.0.7 el motor usaba FFmpeg MSVC con estas DLL dinamicas; desde 1.0.8 van enlazadas estaticamente y ya no se importan.
  !insertmacro NORA_QUITAR "libx264-164.dll"
  !insertmacro NORA_QUITAR "srt.dll"
  !insertmacro NORA_QUITAR "librist.dll"
  !insertmacro NORA_QUITAR "zlib.dll"
  ; cacert.pem NO se quita: desde 1.0.10 el motor lo usa de nuevo para verificar el TLS de RTMPS (Kick, TikTok, YouTube).
  Delete "$INSTDIR\licencias\OBS-GPL-2.0.txt"
  Delete "$INSTDIR\licencias\jansson.txt"
  !insertmacro NORA_ESPERAR "nora-ventana.exe"
!macroend

; El motor de video usa el "Visual C++ Redistributable" de Microsoft. Casi todos los Windows ya lo tienen.
; Si falta, se descarga del sitio oficial de Microsoft y se instala (Windows pedirá permiso).
!macro NSIS_HOOK_POSTINSTALL
  ; Restos del motor de la versión 0.2 (168 MB).
  Delete "$INSTDIR\bin\ffmpeg.exe"
  Delete "$INSTDIR\bin\LICENCIA-FFMPEG.txt"
  RMDir "$INSTDIR\bin"
  SetRegView 64
  ReadRegDWORD $0 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Installed"
  ReadRegDWORD $1 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Minor"
  SetRegView lastused
  ${If} $0 != 1
  ${OrIf} $1 < 40
    DetailPrint "Descargando Visual C++ de Microsoft..."
    nsExec::Exec '"$SYSDIR\curl.exe" -fsSL --max-time 180 -o "$TEMP\nora-vc.exe" https://aka.ms/vs/17/release/vc_redist.x64.exe'
    Pop $0
    ${If} $0 == "0"
      ExecShellWait "runas" "$TEMP\nora-vc.exe" "/install /quiet /norestart"
      Delete "$TEMP\nora-vc.exe"
    ${Else}
      MessageBox MB_OK|MB_ICONEXCLAMATION "No se pudo descargar Visual C++ de Microsoft. La vista previa puede no abrir hasta instalarlo desde https://aka.ms/vs/17/release/vc_redist.x64.exe" /SD IDOK
    ${EndIf}
  ${EndIf}
!macroend

; Accesos directos que quedaron apuntando a la app ya borrada.
!macro NSIS_HOOK_POSTUNINSTALL
  ${If} $UpdateMode <> 1
  ${AndIfNot} ${FileExists} "$INSTDIR\${MAINBINARYNAME}.exe"
    Delete "$DESKTOP\${PRODUCTNAME}.lnk"
    Delete "$SMPROGRAMS\${PRODUCTNAME}.lnk"
  ${EndIf}
!macroend

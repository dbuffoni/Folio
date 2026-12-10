; Folio NSIS installer hooks (FR-APP-19, FR-APP-20).
; Per-user install (installMode currentUser): everything lives under HKCU, no admin rights, and the
; keys are removed on uninstall. Folio never becomes the default app here; the verbs sit in the
; Explorer context menu of every .pdf whatever its default app is.

!macro NSIS_HOOK_POSTINSTALL
  WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioOpen" "" "Open with Folio"
  WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioOpen" "Icon" '"$INSTDIR\${MAINBINARYNAME}.exe",0'
  WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioOpen\command" "" '"$INSTDIR\${MAINBINARYNAME}.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioAutofill" "" "Auto-fill with Folio"
  WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioAutofill" "Icon" '"$INSTDIR\${MAINBINARYNAME}.exe",0'
  WriteRegStr HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioAutofill\command" "" '"$INSTDIR\${MAINBINARYNAME}.exe" --autofill "%1"'
!macroend

!macro NSIS_HOOK_PREUNINSTALL
  DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioOpen"
  DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\.pdf\shell\FolioAutofill"
!macroend

# Instala la 1.0.6 publicada, la actualiza con el parche y abre la app de verdad.
param($modo)
$ErrorActionPreference='Continue'; New-Item -ItemType Directory -Force salida | Out-Null
$dir="$env:LOCALAPPDATA\Nora's Broadcaster"; $cfg="$env:APPDATA\app.norasbroadcaster"
Write-Host "APP $modo"
Start-Process .\i.exe '/S' -Wait; Write-Host "instalada:" (Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Nora's Broadcaster" -EA 0).DisplayVersion
Start-Process "$dir\noras-broadcaster.exe"; Start-Sleep 12
Write-Host "primera vez abierta, procesos:" ((Get-Process nora* -EA 0 | % { $_.Name }) -join ', ')
Get-Process nora* -EA 0 | Stop-Process -Force; Start-Sleep 2
$antes = Get-ChildItem -Recurse -File $cfg -EA 0 | ? Extension -eq '.json' | Get-FileHash
$act = if($modo -eq 'desde5'){'actualiza5.exe'}elseif($modo -eq 'limpia'){'completo.exe'}else{'actualiza.exe'}
Start-Process ".\prueba\$act" '/S','/UPDATE' -Wait
Write-Host "despues de actualizar:" (Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Nora's Broadcaster" -EA 0).DisplayVersion
$l=(Get-Content prueba\l7.json -Raw | ConvertFrom-Json).archivos; $bien=0;$mal=@()
foreach($p in $l.PSObject.Properties){ $f=Join-Path $dir $p.Name; if((Test-Path -LiteralPath $f) -and (Get-FileHash -LiteralPath $f).Hash -eq $p.Value){$bien++}else{$mal+=$p.Name} }
Write-Host "archivos iguales: $bien, distintos: $($mal.Count) $($mal -join ', ')"
$ig=0; foreach($a in $antes){ if((Get-FileHash $a.Path -EA 0).Hash -eq $a.Hash){$ig++} }; Write-Host "configuracion igual: $ig de $($antes.Count)"
python -u prueba/app.py $modo
Get-ChildItem -Recurse -File $cfg -Include *.txt -EA 0 | % { Write-Host "--- $($_.Name)"; Get-Content $_.FullName -Tail 60 | ? { $_ -notmatch 'no está en este|nvcuda|amfrt|AMF' } }
Get-Process nora*,juego -EA 0 | Stop-Process -Force

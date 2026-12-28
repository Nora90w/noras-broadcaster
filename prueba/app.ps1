# Instala la 1.0.6 publicada, la actualiza con el parche y abre la app de verdad.
param($modo)
$ErrorActionPreference='Continue'; New-Item -ItemType Directory -Force salida | Out-Null
$dir="$env:LOCALAPPDATA\Nora's Broadcaster"; $cfg="$env:APPDATA\app.norasbroadcaster"
Write-Host "APP $modo"
Start-Process .\i.exe '/S' -Wait; Write-Host "instalada:" (Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Nora's Broadcaster" -EA 0).DisplayVersion
Start-Process "$dir\noras-broadcaster.exe"; Start-Sleep 12
Write-Host "1.0.6 abierta, procesos:" ((Get-Process nora* -EA 0 | % { $_.Name }) -join ', ')
Get-Process nora* -EA 0 | Stop-Process -Force; Start-Sleep 2
$antes = Get-ChildItem -Recurse -File $cfg -EA 0 | ? Extension -eq '.json' | Get-FileHash
Start-Process .\prueba\actualiza.exe '/S','/UPDATE' -Wait
Write-Host "despues de actualizar:" (Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Nora's Broadcaster" -EA 0).DisplayVersion
$l=(Get-Content prueba\l7.json -Raw | ConvertFrom-Json).archivos; $bien=0;$mal=@()
foreach($p in $l.PSObject.Properties){ $f=Join-Path $dir $p.Name; if((Test-Path -LiteralPath $f) -and (Get-FileHash -LiteralPath $f).Hash -eq $p.Value){$bien++}else{$mal+=$p.Name} }
Write-Host "archivos iguales: $bien, distintos: $($mal.Count) $($mal -join ', ')"
$ig=0; foreach($a in $antes){ if((Get-FileHash $a.Path -EA 0).Hash -eq $a.Hash){$ig++} }; Write-Host "configuracion igual: $ig de $($antes.Count)"
if($modo -eq 'tarjeta'){ $env:NORA_PRUEBA_TARJETA='14' }
Start-Process prueba\juego.exe '90','1','0','salida\j.txt','2','0','16.6'; Start-Sleep 3
Start-Process "$dir\noras-broadcaster.exe"
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
foreach($i in 1..11){ Start-Sleep 5; $n=Get-Process nora-nucleo -EA 0; Write-Host "$($i*5) s, motor:" ($n.Id -join ',') "ventana:" ((Get-Process nora-ventana -EA 0).Id -join ',')
 if($i -in 3,10){ $b=New-Object Drawing.Bitmap 1024,768; $g=[Drawing.Graphics]::FromImage($b); $g.CopyFromScreen(0,0,0,0,$b.Size); $b.Save("$pwd\salida\app-$modo-$i.png") } }
Get-ChildItem -Recurse -File $cfg -Include *.txt -EA 0 | % { Write-Host "--- $($_.Name)"; Get-Content $_.FullName -Tail 25 }
Get-Process nora*,juego -EA 0 | Stop-Process -Force

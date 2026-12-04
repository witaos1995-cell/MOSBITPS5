# Chequeo Mosbit PS5 - revisa que el PC este listo para el audio de la PS5 sin lag ni cortes
$ErrorActionPreference = 'SilentlyContinue'
$Host.UI.RawUI.WindowTitle = 'Chequeo Mosbit PS5'
$ok = 0; $mal = 0
function Bien($t){ Write-Host "  [OK]  $t" -ForegroundColor Green; $script:ok++ }
function Ojo($t,$arreglo){ Write-Host "  [!]   $t" -ForegroundColor Yellow; if($arreglo){ Write-Host "        -> $arreglo" -ForegroundColor Gray }; $script:mal++ }
Write-Host ''
Write-Host '  ===== CHEQUEO MOSBIT PS5 =====' -ForegroundColor Red
Write-Host '  Revisando red, audio y Mosbit. Tarda unos 20 segundos...' -ForegroundColor Gray
Write-Host ''

# 1) Red: cable o WiFi
Write-Host '  RED' -ForegroundColor Cyan
$ad = Get-NetAdapter -Physical | Where-Object Status -eq 'Up'
$cable = $ad | Where-Object { $_.MediaType -eq '802.3' -or $_.PhysicalMediaType -match '802.3' }
$wifi  = $ad | Where-Object { $_.PhysicalMediaType -match '802.11|Wireless' -or $_.InterfaceDescription -match 'Wi-?Fi|Wireless' }
if($cable){ Bien ("Conectado por cable (" + ($cable | Select-Object -First 1).LinkSpeed + ")") }
elseif($wifi){
  $sig = (netsh wlan show interfaces) -match '^\s*(Se.al|Signal)\s*:' | Select-Object -First 1
  $pct = if($sig){ [int](($sig -replace '[^0-9]','')) } else { -1 }
  if($pct -ge 80){ Bien "WiFi con buena senal ($pct%)" ; Ojo 'Por WiFi puede haber saltos de red' 'Lo ideal: PC y PS5 por cable al router' }
  elseif($pct -ge 0){ Ojo "WiFi con senal de $pct%" 'Acerca el PC al router o conectalo por cable (y la PS5 tambien)' }
  else { Ojo 'Conectado por WiFi' 'Lo ideal: PC y PS5 por cable al router' }
} else { Ojo 'No encontre una conexion de red activa' 'Conecta el PC a la misma red que la PS5' }

$prof = Get-NetConnectionProfile | Select-Object -First 1
if($prof.NetworkCategory -eq 'Public'){ Ojo 'La red esta marcada como Publica' 'Configuracion > Red > tu red > Perfil: Privada (si no, el PC no encuentra la PS5)' } elseif($prof){ Bien 'Red marcada como Privada' }

# 2) Calidad de la red (ping al router)
$gw = (Get-NetRoute -DestinationPrefix '0.0.0.0/0' | Sort-Object RouteMetric | Select-Object -First 1).NextHop
if($gw){
  $p = 1..40 | ForEach-Object { $r = Test-Connection -ComputerName $gw -Count 1 -ErrorAction SilentlyContinue; if($r){ [int]$r.ResponseTime } else { -1 }; Start-Sleep -Milliseconds 100 }
  $vals = $p | Where-Object { $_ -ge 0 }; $perd = ($p | Where-Object { $_ -lt 0 }).Count
  if($vals.Count -gt 0){
    $max = ($vals | Measure-Object -Maximum).Maximum; $avg = [math]::Round(($vals | Measure-Object -Average).Average,1)
    if($perd -eq 0 -and $max -le 15){ Bien "Red estable al router: promedio $avg ms, maximo $max ms, 0 perdidos" }
    elseif($perd -le 1 -and $max -le 40){ Ojo "Red con algunos saltos: promedio $avg ms, maximo $max ms, $perd perdidos" 'Mosbit lo absorbe, pero por cable sonara mas fino' }
    else { Ojo "Red inestable: promedio $avg ms, maximo $max ms, $perd perdidos de 40" 'Usa cable o acerca el router: con esta red puede haber cortes' }
  } else { Ojo 'El router no responde al ping' 'Normal en algunos routers; revisa que el PC tenga internet' }
}
Write-Host ''

# 3) Audio de Windows
Write-Host '  AUDIO' -ForegroundColor Cyan
$snd = Get-CimInstance Win32_SoundDevice | Where-Object Status -eq 'OK'
if($snd){ Bien ("Tarjetas de sonido: " + (($snd | Select-Object -ExpandProperty Name) -join ', ')) } else { Ojo 'No encontre tarjetas de sonido activas' 'Conecta los audifonos y revisa el driver' }
$svc = Get-Service Audiosrv
if($svc.Status -eq 'Running'){ Bien 'Servicio de audio de Windows funcionando' } else { Ojo 'El servicio de audio de Windows no esta corriendo' 'Reinicia el PC' }
$pp = (powercfg /getactivescheme) -join ' '
if($pp -match 'Alto rendimiento|High performance|Ultimate|M.ximo rendimiento|Mosbit|SONEXIUM'){ Bien 'Plan de energia de alto rendimiento' } else { Ojo 'Plan de energia normal' 'Pon "Alto rendimiento" para que el audio no se atrase' }
Write-Host ''

# 4) Mosbit
Write-Host '  MOSBIT' -ForegroundColor Cyan
$exe = @("$env:ProgramFiles\Mosbit\Mosbit.exe","${env:ProgramFiles(x86)}\Mosbit\Mosbit.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if($exe){ $v = (Get-Item $exe).VersionInfo.ProductVersion; Bien "Mosbit instalado ($v)" } else { Ojo 'No encontre Mosbit instalado' 'Vuelve a correr el instalador' }
$fw = Get-NetFirewallApplicationFilter | Where-Object { $_.Program -like '*Mosbit*' }
if($fw){ Bien 'Mosbit tiene permiso en el firewall' } else { Ojo 'Mosbit aun no tiene regla en el firewall' 'La primera vez que lo abras, acepta "Permitir acceso" (redes privadas)' }
$log = Get-ChildItem "$env:APPDATA","$env:LOCALAPPDATA" -Recurse -Filter 'mosbit_audio_registro.txt' -ErrorAction SilentlyContinue | Select-Object -First 1
if($log){
  $last = Get-Content $log.FullName -Tail 1
  $n = if($last -match 'cortes suaves: (\d+)'){ [int]$Matches[1] } else { 0 }
  if($n -eq 0){ Bien 'Ultima sesion de Mosbit sin cortes' } else { Ojo "Ultima sesion: $n cortes suaves (la red se atraso)" 'Revisa la red de arriba; Mosbit ya sube su colchon solo' }
} else { Write-Host '  [i]   Todavia no hay registro de audio (se crea al usar Mosbit con la PS5)' -ForegroundColor Gray }

Write-Host ''
if($mal -eq 0){ Write-Host '  RESULTADO: LISTO. Todo en orden para jugar.' -ForegroundColor Green }
else { Write-Host "  RESULTADO: $ok bien, $mal para revisar (en amarillo arriba)." -ForegroundColor Yellow }
Write-Host ''
Read-Host '  Presiona Enter para cerrar'

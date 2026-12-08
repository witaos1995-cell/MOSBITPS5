#!/bin/bash
# Prueba de humo del APK de Mosbit PS5 en el emulador: instala, abre, revisa que no se cierre y toma capturas.
set -u
APK="$1"; OUT="$2"; mkdir -p "$OUT"; PKG=com.mosbit.ps5; FALLAS=0
adb root > /dev/null 2>&1; sleep 3
adb install -r "$APK" || { echo "FALLA: no se pudo instalar"; exit 1; }
adb logcat -c
adb shell am start -W -n $PKG/com.metallic.chiaki.main.MainActivity
sleep 8
adb shell pidof $PKG > /dev/null && echo "OK: la app sigue abierta (pantalla principal)" || { echo "FALLA: la app se cerro"; FALLAS=1; }
adb exec-out screencap -p > "$OUT/captura_principal.png"
adb shell am start -W -n $PKG/com.metallic.chiaki.settings.SettingsActivity
sleep 5
adb shell pidof $PKG > /dev/null && echo "OK: ajustes abiertos" || { echo "FALLA: se cerro en ajustes"; FALLAS=1; }
adb exec-out screencap -p > "$OUT/captura_ajustes.png"
adb shell uiautomator dump /sdcard/ui.xml > /dev/null 2>&1 && adb shell cat /sdcard/ui.xml > "$OUT/ajustes_ui.xml"
grep -q "Mosbit activado" "$OUT/ajustes_ui.xml" && echo "OK: ajustes de Mosbit visibles" || { echo "FALLA: no aparecen los ajustes de Mosbit"; FALLAS=1; }
# la libreria nativa con el motor carga (se nota por que la pantalla de ajustes ya uso Preferences; y por logcat sin UnsatisfiedLinkError)
adb logcat -d > "$OUT/logcat.txt"
if grep -E "FATAL EXCEPTION|UnsatisfiedLinkError|AndroidRuntime: Process: $PKG" "$OUT/logcat.txt"; then echo "FALLA: errores en logcat"; FALLAS=1; else echo "OK: sin cierres ni errores nativos en logcat"; fi
grep -A30 "FATAL EXCEPTION" "$OUT/logcat.txt" | head -60
grep -E "DEBUG   :|libc    :.*Fatal" "$OUT/logcat.txt" | head -40
echo "RESULTADO_FALLAS=$FALLAS" | tee "$OUT/resultado.txt"
exit $FALLAS

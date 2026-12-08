# Mosbit

Mosbit es una versión modificada de [chiaki-ng](https://github.com/streetpea/chiaki-ng) (licencia AGPL-3.0) para escuchar el audio de tu PS5 en tu PC con Windows.

Cambios frente a chiaki-ng:
- Marca Mosbit (nombre, icono y colores).
- Modo solo audio por defecto: la consola manda el video mínimo (360p) y Mosbit lo descarta antes de procesarlo, así queda todo el PC y la red para el audio.
- Instalador y programa en español.

Todo el código de este repositorio sigue bajo la licencia AGPL-3.0 (ver `COPYING` y `LICENSES/`). Créditos a Street Pea, Florian Markl y todos los colaboradores de chiaki y chiaki-ng.

## Mosbit PS5 para Android (`android/`)
- App "Mosbit PS5" (`com.mosbit.ps5`): juegas en la TV con tu control y escuchas la consola por el celular.
- Motor Mosbit dentro de la app (pasos +18, balas, juego -12 dB, limitador -1 dBFS), misma cadena que Mosbit Premium 13.1.
- Modo solo audio por defecto y servicio en primer plano: sigue sonando con la pantalla apagada.
- Ajustes de Mosbit en Ajustes > Mosbit. Compilación: `.github/workflows/build-mosbit-android.yml`.

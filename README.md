# Drowzy Vintage VCA Comp 0.9.0 (beta) — proyecto JUCE

**Este ZIP contiene el código fuente, no un VST3 compilado.** El motor de audio está probado;
la capa JUCE (procesador e interfaz) todavía no se ha compilado contra JUCE.

## Obtener el VST3 sin instalar nada (GitHub)
1. Crea un repositorio en github.com y sube el contenido de esta carpeta (incluida `.github`;
   con GitHub Desktop se sube todo).
2. Pestaña **Actions** → "Compilar VST3 para Windows". Arranca solo al subir los archivos.
3. Al terminar en verde, descarga el artefacto **DrowzyVintageVCAComp-VST3**.
4. Copia la carpeta `Drowzy Vintage VCA Comp.vst3` a `C:\Program Files\Common Files\VST3\`.
5. En tu DAW, vuelve a buscar plugins.

## O compilar en tu PC
Instala Visual Studio (carga "Desarrollo para el escritorio con C++"), CMake y Git, y ejecuta
`build_windows.bat`. JUCE 9.0.1 se descarga solo (hace falta internet la primera vez).

Si la compilación falla, envíame el texto del error completo.

## Uso
- Escala de la interfaz: lista de arriba a la derecha, o clic derecho sobre el panel.
- Sidechain externo: activa el bus "Sidechain" en tu DAW y sube INT / EXT.
- Oversampling: perilla manual; no se automatiza y nunca cambia solo. La lectura CPU avisa si hay riesgo de cortes.

## Licencia de JUCE
JUCE se usa bajo su propia licencia (plan gratuito con límite de ingresos, planes de pago o AGPLv3).
Revisa https://juce.com antes de vender o distribuir el plugin.

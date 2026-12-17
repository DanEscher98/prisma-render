# Prisma Engine

Motor experimental de renderizado offline en CPU para imágenes de producto.
La biblioteca C++20 es independiente de la escena y no requiere un motor gráfico externo.

| Frambuesa | Fresa |
| :---: | :---: |
| ![Frambuesa de gel rojo](examples/berry-pop/reference/F000.png) | ![Fresa de gel rojo](examples/berry-pop/reference/F001.png) |

## Núcleo

Se necesita GNU Make y un compilador C++20 con hilos. Desde la raíz:

```sh
make check
```

Esta prueba compila y usa la biblioteca sin Node, Python ni archivos de escenas.
Para integrarla en otro proyecto, agregá `include/` al directorio de cabeceras
e incluí `<prisma/render.hpp>`. Compilá con `-std=c++20 -pthread -ffp-contract=off`.

- [math.hpp](include/prisma/math.hpp): vectores, óptica y muestreo determinista.
- [mesh.hpp](include/prisma/mesh.hpp): triángulos, jerarquía BVH e intersecciones.
- [studio.hpp](include/prisma/studio.hpp): luces de área, oclusión, reflejos y transmisión del gel.
- [render.hpp](include/prisma/render.hpp): cámara ortográfica, muestreo multihilo y salida PPM.

El motor recibe una malla, una función de materiales y luces. La malla debe estar
construida con `Mesh::build()` antes del render y permanecer viva e inmutable mientras
se usa el estudio. La primera versión expone un encuadre cuadrado y un modelo de
gel calibrado para producto, no un simulador óptico de propósito general.

## Ejemplo Berry POP

[La escena](examples/berry-pop/main.cpp) define acabados, luces y encuadre.
En el flujo offline sólo el exportador de geometría usa Three.js 0.180.0 (MIT). Python escribe
el PNG sin modificar las muestras RGB. No se requieren navegador, GPU ni servicios.

Con Node.js 22+, pnpm 11 y Python 3.9+, desde la raíz:

```sh
pnpm --dir examples/berry-pop install --frozen-lockfile --ignore-scripts
make check-demo
```

Genera `out/F000.png` y `out/F001.png` a 640 × 640 con 12 muestras por píxel
y compara el RGB con las referencias. Usá `make demo` para generar sin comparar.
Las referencias son salidas de prueba, nunca entradas del motor. La prueba es
exacta con la misma cadena de herramientas; otras bibliotecas matemáticas pueden
producir pequeñas diferencias de redondeo.

Para reproducir la entrega de 1536 × 1536 después del paso anterior:

```sh
python3 examples/berry-pop/render.py --out out/full --width 1536 --spp 40 --threads 8 0 1
```

Agregá `--macro` para un plano más cerrado. El ancho debe ser múltiplo de 16.
Las mallas binarias de `build/` son temporales y locales a la máquina.

## Vista 3D interactiva

Para un enlace de revisión de Berry POP, usar por defecto el **visor interactivo**
en vez de una galería de PNG. Después de instalar las dependencias del ejemplo,
ejecutar `make preview` y servir por HTTP únicamente `build/preview/`. No requiere
CDN ni imágenes externas. Usa WebGL 2 y las mismas mallas del exportador; el
sombreado Three.js es una aproximación en tiempo real, no el render C++.

- Arrastrar gira; rueda o pinza acerca al punto de interés (50–500 %).
  Con dos dedos, Mayús o el botón de movimiento se desplaza el encuadre.
  Doble clic restablece. Con el lienzo enfocado: flechas, +, − y 0.
- El botón de luz alterna entre el estudio HDR y la iluminación original sin
  cambiar de pose. Inicio alternativo: `?light=original#raspberry` o `#macro`.
  El entorno es una textura HDR sintética de 256 × 128, calculada una vez;
  sus reflejos siguen la normal de la superficie. No es una foto HDRI.
- Para otros modelos reutilizar [attachCamera](viewer/camera.mjs):
  `attachCamera(canvas, draw, {width, height, panLimit})`. La función
  `draw(w, h, scale, x, y, yaw, pitch)` recibe el tamaño en píxeles CSS,
  la escala, el desplazamiento en unidades de escena y los ángulos en radianes.
  Usar un canvas enfocable con `touch-action: none`. El controlador suaviza
  con tiempos de 36 ms durante el arrastre y 78 ms al soltar o usar la rueda,
  detiene los cuadros en reposo y respeta movimiento reducido. Usar
  `update()` al cambiar de luz y `dispose()` al desmontar el visor.

## Desarrollo

La rama de trabajo es `dev`; `main` está reservada para versiones aprobadas.
En la flota MDX, ejecutar los comandos de compilación y prueba mediante
`test-remote`, como indica [la receta de verificación](.claude/skills/verify/SKILL.md).

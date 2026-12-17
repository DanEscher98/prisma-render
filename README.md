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
Sólo el exportador de geometría usa Three.js 0.180.0 (MIT). Python escribe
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

## Desarrollo

La rama de trabajo es `dev`; `main` está reservada para versiones aprobadas.
En la flota MDX, ejecutar los comandos de compilación y prueba mediante
`test-remote`, como indica [la receta de verificación](.claude/skills/verify/SKILL.md).

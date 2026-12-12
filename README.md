# vhdlview

Visor de escritorio para Linux que abre un proyecto VHDL, deduce su jerarquía y la muestra como un diagrama de bloques navegable. Solo lee: nunca modifica los ficheros del proyecto ni usa la red.

## Requisitos

Ubuntu 22.04 o equivalente:

```sh
sudo apt install clang-14 clang-tidy-14 llvm-14 cmake qt6-base-dev libstdc++-12-dev
```

## Compilar y probar

```sh
cmake -B build -DCMAKE_CXX_COMPILER=clang++
ctest --test-dir build --output-on-failure
```

`ctest` compila, ejecuta los tests, exige 100 % de cobertura, pasa clang-tidy, repite los tests con ASan/UBSan/LSan (más 60 s de fuzzing) y comprueba los presupuestos de tamaño, carga, memoria y fotograma en un build de release. Fuzzing largo (10 min): `cmake --build build --target fuzz_long`.

El ejecutable optimizado queda en `build/_release/vhdlview`.

## Uso

Abre una carpeta (Ctrl+Mayús+O) o un fichero `.vhd`/`.vhdl` (Ctrl+O), o arrástralos a la ventana.

- Rueda: zoom. Arrastrar el fondo: desplazar. Ctrl+0: ajustar a la ventana.
- Doble clic o Intro sobre un bloque: entrar. Tab / Mayús+Tab: cambiar de bloque.
- Retroceso: subir un nivel. Alt+← / Alt+→ o botones laterales del ratón: atrás y adelante.
- La ruta de arriba es pulsable; el selector «Top» cambia la entidad raíz; el panel derecho muestra los detalles del bloque seleccionado.

## Licencia

MIT. El fixture `tests/fixtures/OV7670_ArtyA7` es de vogma/OV7670_ArtyA7, también MIT (ver su `LICENSE`).

# Artículo IEEE (E3)

`main.tex` es el artículo en formato IEEE de doble columna (clase `IEEEtran`, modo *conference*), con los resultados de las pruebas del 2026-12-05.

## Cómo se llenan los resultados

1. Hacer las pruebas del plan de pruebas de la [propuesta](../docs/PROPUESTA.md) (resultados en [`docs/RESULTADOS_PRUEBAS.md`](../docs/RESULTADOS_PRUEBAS.md)).
2. Ejecutar `mediciones/scripts/analizar.py`: genera `articulo/resultados.tex` (los números) y las figuras en `mediciones/figuras/`.
3. Compilar de nuevo. Mientras no existan, los números salen como `--` y las figuras como un recuadro rojo.
4. La figura de jitter del artículo (`jitter_excedencia.png`) la genera `mediciones/scripts/figuras_articulo.py` con los mismos registros. Los datos que no están en `resultados.tex` (huecos, P-03, P-08) vienen de `docs/RESULTADOS_PRUEBAS.md`.

## Compilar

- **En la PC:** `pdflatex main && pdflatex main` dentro de esta carpeta.
- **En Overleaf:** subir `main.tex`, `resultados.tex` y una carpeta `figuras/` con los `.png` de `mediciones/figuras/`. El documento busca las figuras en las dos ubicaciones.

## Antes de entregar

- Revisar las referencias: son trabajos publicados reales, pero conviene abrir cada una y confirmar los datos.
- Confirmar el número de páginas que pide el profesor (el artículo ocupa 4 páginas).

<p align="center">
  <a href="README.md">English</a> ·
  <a href="README.ja.md">日本語</a> ·
  <a href="README.zh.md">简体中文</a> ·
  <a href="README.ko.md">한국어</a> ·
  <a href="README.de.md">Deutsch</a> ·
  <strong>Español</strong> ·
  <a href="README.ru.md">Русский</a> ·
  <a href="README.fr.md">Français</a>
</p>

# NoteDesk

Un editor rápido y en un solo ejecutable para texto, documentos, hojas de cálculo, código y datos en Linux y Windows.

![Vista WYSIWYG de Markdown](docs/screenshots/markdown_wysiwyg.png)

![Pestaña de diferencias en paralelo](docs/screenshots/diff_split.png)

![Vista de tabla CSV](docs/screenshots/csv_table.png)

![Resaltado de sintaxis de Odin con panel de carpetas, minimapa y plegado de código](docs/screenshots/code_odin.png)

![Banco de trabajo SQLite y consola SQL en vivo](docs/screenshots/sqlite_workbench.png)

![Visor 3D interactivo](docs/screenshots/viewer_3d.png)

![Tema claro y anotaciones en el margen](docs/screenshots/toml_light_inlays.png)

## Características

- **Inicio instantáneo y ejecutable único**: un solo binario independiente por sistema operativo, sin dependencias externas en tiempo de ejecución
- **Edición con pestañas y vista dividida**: pestañas arrastrables con vistas previas al pasar el cursor, historial Atrás/Adelante por pestaña, barra de direcciones, vista dividida, borradores con guardado automático y restauración de sesión
- **Documentos y Markdown**: vista previa de Markdown con formato en vivo (`Ctrl+Mayús+M`) con encabezados, listas de tareas, bloques de código, tablas editables e imágenes incrustadas (arrastrar y soltar, y copia con clic derecho), además de Word (`.docx`, `.doc`), OpenDocument (`.odt`), RTF, HTML, EPUB (lectura y edición), PDF (lectura y exportación), MOBI y DjVu
- **Hojas de cálculo y bases de datos**: vista de tabla para CSV, TSV, Excel (`.xlsx`) y Calc (`.ods`) con ordenación, reglas de columna y pestañas multihoja; banco de trabajo SQLite integrado con resaltado de sintaxis SQL en vivo y vistas previas de expresiones de solo lectura
- **Código y formateo**: resaltado de sintaxis para más de 35 lenguajes (incluidos C, C++, Rust, Go, Python, JS/TS, Odin, GDScript, Godot `.tscn`, XML/XAML/CSPROJ, Makefile, vista de tabla `.log`, DOT y OBJ/MTL), embellecedor integrado / Formatear al guardar, minimapa del archivo, panel de carpetas, esquema y pestañas de comparación/diferencias en paralelo
- **Inspección visual y binaria**: vista previa SVG en paralelo, diseño de grafos Graphviz DOT, visor 3D interactivo (`.obj`/`.mtl`, `.glb`/`.gltf`, `.stl`, `.ply`) con modos de sombreado, preajustes de órbita (Estándar, Blender, Maya, CAD) y giro continuo, además de un inspector binario PE (`.dll`/`.exe`) y ELF
- **Búsqueda, navegación y edición**: búsqueda y reemplazo rápidos (`Ctrl+F` / `Ctrl+H`) con expresiones regulares, palabra completa, coincidencia de mayúsculas/minúsculas y bloqueo al llegar al final; Ir a la línea (`Ctrl+G`), marcadores, macros, deshacer/rehacer persistente entre reinicios y compatibilidad con archivos enormes
- **Temas, idiomas y accesibilidad**: temas con vista previa en vivo y Estudio de temas Oklab, 8 idiomas de interfaz con detección automática del sistema operativo, fuentes de respaldo CJK y compatibilidad con IME, márgenes de lectura para pantallas anchas, pantalla completa sin distracciones (`F11`), compatibilidad con lectores de pantalla (Windows UI Automation y Linux AT-SPI2), atajos de teclado editables y actualizador integrado

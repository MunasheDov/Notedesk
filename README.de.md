<p align="center">
  <a href="README.md">English</a> ·
  <a href="README.ja.md">日本語</a> ·
  <a href="README.zh.md">简体中文</a> ·
  <a href="README.ko.md">한국어</a> ·
  <strong>Deutsch</strong> ·
  <a href="README.es.md">Español</a> ·
  <a href="README.ru.md">Русский</a> ·
  <a href="README.fr.md">Français</a>
</p>

# NoteDesk

Ein schneller Text-, Dokument-, Tabellen-, Code- und Dateneditor als einzelne ausführbare Datei für Linux und Windows.

![Markdown-WYSIWYG](docs/screenshots/markdown_wysiwyg.png)

![Geteilte Diff-Ansicht](docs/screenshots/diff_split.png)

![CSV-Tabellenansicht](docs/screenshots/csv_table.png)

![Odin-Syntaxhervorhebung mit Ordner-Seitenleiste, Minimap und Code-Faltung](docs/screenshots/code_odin.png)

![SQLite-Workbench und Live-SQL-Konsole](docs/screenshots/sqlite_workbench.png)

![Interaktiver 3D-Betrachter](docs/screenshots/viewer_3d.png)

![Helles Farbschema und Randanmerkungen](docs/screenshots/toml_light_inlays.png)

## Funktionen

- **Sofortiger Start & einzelne ausführbare Datei**: eine eigenständige Binärdatei pro Betriebssystem ohne externe Laufzeitabhängigkeiten
- **Multi-Tab & geteilte Bearbeitung**: ziehbare Tabs mit Vorschau beim Überfahren, Zurück-/Vorwärts-Verlauf pro Tab, Adressleiste, geteilte Ansicht, automatisch gespeicherte Notizen und Sitzungswiederherstellung
- **Dokumente & Markdown**: formatierte Markdown-Live-Vorschau (`Strg+Umschalt+M`) mit Überschriften, Checklisten, Codeblöcken, bearbeitbaren Tabellen und eingebetteten Bildern (Drag-and-Drop & Kopieren per Rechtsklick), dazu Word (`.docx`, `.doc`), OpenDocument (`.odt`), RTF, HTML, EPUB (lesen & bearbeiten), PDF (lesen & exportieren), MOBI und DjVu
- **Tabellen & Datenbanken**: Tabellenansicht für CSV, TSV, Excel (`.xlsx`) und Calc (`.ods`) mit Sortierung, Spaltenregeln und Arbeitsblatt-Tabs; integrierte SQLite-Workbench mit Live-SQL-Syntaxhervorhebung und schreibgeschützter Ausdrucksvorschau
- **Code & Formatierung**: Syntaxhervorhebung für über 35 Sprachen (darunter C, C++, Rust, Go, Python, JS/TS, Odin, GDScript, Godot `.tscn`, XML/XAML/CSPROJ, Makefile, `.log`-Tabellenansicht, DOT, OBJ/MTL), integriertes Pretty-Print / Formatieren beim Speichern, Datei-Minimap, Ordner-Seitenleiste, Gliederung sowie geteilte Diff-/Vergleichs-Tabs
- **Visuelle & Binär-Inspektion**: SVG-Vorschau nebeneinander, Graphviz-DOT-Graphlayout, interaktiver 3D-Betrachter (`.obj`/`.mtl`, `.glb`/`.gltf`, `.stl`, `.ply`) mit Shading-Modi, Orbit-Voreinstellungen (Standard, Blender, Maya, CAD) und Drehteller-Rotation sowie ein PE- (`.dll`/`.exe`) und ELF-Binär-Inspektor
- **Suchen, Navigieren & Bearbeiten**: schnelles Suchen & Ersetzen (`Strg+F` / `Strg+H`) mit regulären Ausdrücken, Ganzwortsuche, Groß-/Kleinschreibung und Umbruch-Sperre; Gehe zu Zeile (`Strg+G`), Lesezeichen, Makros, dauerhaftes Rückgängig/Wiederholen über Neustarts hinweg und Unterstützung sehr großer Dateien
- **Farbschemata, Sprachen & Barrierefreiheit**: Live-Vorschau für Farbschemata mit Oklab-Theme-Studio, 8 Oberflächensprachen mit automatischer Systemerkennung, CJK-Schriftarten-Fallback und IME-Unterstützung, Lesebreite für breite Bildschirme, ablenkungsfreier Vollbildmodus (`F11`), Screenreader-Unterstützung (Windows UI Automation & Linux AT-SPI2), anpassbare Tastenkürzel und integrierter Updater

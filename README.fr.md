<p align="center">
  <a href="README.md">English</a> ·
  <a href="README.ja.md">日本語</a> ·
  <a href="README.zh.md">简体中文</a> ·
  <a href="README.ko.md">한국어</a> ·
  <a href="README.de.md">Deutsch</a> ·
  <a href="README.es.md">Español</a> ·
  <a href="README.ru.md">Русский</a> ·
  <strong>Français</strong>
</p>

# NoteDesk

Un éditeur rapide en exécutable unique pour le texte, les documents, les feuilles de calcul, le code et les données, sur Linux et Windows.

![Markdown WYSIWYG](docs/screenshots/markdown_wysiwyg.png)

![Onglet de comparaison côte à côte](docs/screenshots/diff_split.png)

![Vue tableau CSV](docs/screenshots/csv_table.png)

![Coloration syntaxique Odin avec panneau des dossiers, minimap et pliage de code](docs/screenshots/code_odin.png)

![Atelier SQLite et console SQL en direct](docs/screenshots/sqlite_workbench.png)

![Visionneuse 3D interactive](docs/screenshots/viewer_3d.png)

![Thème clair et annotations dans la marge](docs/screenshots/toml_light_inlays.png)

## Fonctionnalités

- **Démarrage instantané et exécutable unique** : un binaire autonome par système d'exploitation, sans aucune dépendance externe à l'exécution
- **Onglets multiples et édition fractionnée** : onglets réorganisables avec aperçu au survol, historique Précédent/Suivant par onglet, barre d'adresse, vue fractionnée, brouillons enregistrés automatiquement et restauration de session
- **Documents et Markdown** : aperçu Markdown mis en forme en direct (`Ctrl+Shift+M`) avec titres, listes de tâches, blocs de code, tableaux modifiables, images intégrées (glisser-déposer et copie par clic droit), ainsi que la prise en charge de Word (`.docx`, `.doc`), OpenDocument (`.odt`), RTF, HTML, EPUB (lecture et édition), PDF (lecture et export), MOBI et DjVu
- **Feuilles de calcul et bases de données** : vue tableau pour CSV, TSV, Excel (`.xlsx`) et Calc (`.ods`) avec tri, règles de colonnes et onglets multi-feuilles ; atelier SQLite intégré avec coloration syntaxique SQL en direct et aperçus d'expressions en lecture seule
- **Code et formatage** : coloration syntaxique pour plus de 35 langages (dont C, C++, Rust, Go, Python, JS/TS, Odin, GDScript, Godot `.tscn`, XML/XAML/CSPROJ, Makefile, vue tableau `.log`, DOT, OBJ/MTL), formatage intégré / formatage à l'enregistrement, minimap, panneau des dossiers, plan du document et onglets de comparaison côte à côte
- **Inspection visuelle et binaire** : aperçu SVG côte à côte, rendu de graphes Graphviz DOT, visionneuse 3D interactive (`.obj`/`.mtl`, `.glb`/`.gltf`, `.stl`, `.ply`) avec modes d'ombrage, préréglages d'orbite (Standard, Blender, Maya, CAO) et rotation sur plateau, ainsi qu'un inspecteur binaire PE (`.dll`/`.exe`) et ELF
- **Recherche, navigation et édition** : recherche et remplacement rapides (`Ctrl+F` / `Ctrl+H`) avec expressions régulières, mot entier, respect de la casse et confirmation avant bouclage ; Aller à la ligne (`Ctrl+G`), signets, macros, annulation/rétablissement persistants entre redémarrages et prise en charge des fichiers volumineux
- **Thèmes, langues et accessibilité** : thèmes avec aperçu en direct et Studio de thèmes Oklab, 8 langues d'interface avec détection automatique du système, repli de polices CJK et prise en charge IME, marges de lecture pour écrans larges, mode plein écran sans distraction (`F11`), prise en charge des lecteurs d'écran (Windows UI Automation et Linux AT-SPI2), raccourcis personnalisables et outil de mise à jour intégré

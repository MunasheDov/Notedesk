<p align="center">
  <a href="README.md">English</a> ·
  <a href="README.ja.md">日本語</a> ·
  <strong>简体中文</strong> ·
  <a href="README.ko.md">한국어</a> ·
  <a href="README.de.md">Deutsch</a> ·
  <a href="README.es.md">Español</a> ·
  <a href="README.ru.md">Русский</a> ·
  <a href="README.fr.md">Français</a>
</p>

# NoteDesk

一款面向 Linux 和 Windows 的极速单文件文本、文档、电子表格、代码与数据编辑器。

![Markdown 所见即所得预览](docs/screenshots/markdown_wysiwyg.png)

![并排差异对比标签页](docs/screenshots/diff_split.png)

![CSV 表格视图](docs/screenshots/csv_table.png)

![Odin 语法高亮、文件夹侧边栏、缩略图与代码折叠](docs/screenshots/code_odin.png)

![SQLite 工作台与实时 SQL 控制台](docs/screenshots/sqlite_workbench.png)

![交互式 3D 查看器](docs/screenshots/viewer_3d.png)

![浅色主题与边距批注](docs/screenshots/toml_light_inlays.png)

## 核心功能

- **瞬时启动与单可执行文件**：每个操作系统仅需一个独立可执行文件，零外部运行时依赖
- **多标签页与分屏编辑**：支持拖拽排序与悬停预览的标签页、按标签页独立记录的前进/后退历史、地址栏、分屏视图、自动保存草稿以及会话恢复
- **文档与 Markdown**：实时排版 Markdown 预览（`Ctrl+Shift+M`），支持标题、任务清单、代码块、可编辑表格和内联图片（拖放与右键复制）；同时支持 Word（`.docx`、`.doc`）、OpenDocument（`.odt`）、RTF、HTML、EPUB（阅读与编辑）、PDF（阅读与导出）、MOBI 和 DjVu
- **电子表格与数据库**：CSV、TSV、Excel（`.xlsx`）和 Calc（`.ods`）表格视图，支持排序、列规则和多工作表标签；内置 SQLite 工作台，提供实时 SQL 语法高亮与只读表达式预览
- **代码与格式化**：支持 35 种以上语言的语法高亮（涵盖 C、C++、Rust、Go、Python、JS/TS、Odin、GDScript、Godot `.tscn`、XML/XAML/CSPROJ、Makefile、`.log` 表格视图、DOT、OBJ/MTL），内置代码美化 / 保存时格式化、文件缩略图、文件夹侧边栏、文档大纲以及并排差异/比较标签页
- **可视化与二进制检查**：并排 SVG 预览、Graphviz DOT 图形布局、交互式 3D 查看器（`.obj`/`.mtl`、`.glb`/`.gltf`、`.stl`、`.ply`），支持多种着色模式、轨道视角预设（标准、Blender、Maya、CAD）和转台旋转；内置 PE（`.dll`/`.exe`）与 ELF 二进制检查器
- **搜索、导航与编辑**：高速查找和替换（`Ctrl+F` / `Ctrl+H`），支持正则表达式、全字匹配、区分大小写以及循环查找边界提示；支持转到行（`Ctrl+G`）、书签、宏录制、跨重启持久化撤销/重做以及超大文件支持
- **主题、多语言与无障碍**：支持实时预览主题与 Oklab 主题工作室、8 种界面语言（自动检测系统语言）、CJK 字体回退与输入法支持、宽屏舒适阅读边距、免打扰全屏模式（`F11`）、屏幕阅读器支持（Windows UI Automation 与 Linux AT-SPI2）、可自定义快捷键以及内置更新器

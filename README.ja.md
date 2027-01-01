<p align="center">
  <a href="README.md">English</a> ·
  <strong>日本語</strong> ·
  <a href="README.zh.md">简体中文</a> ·
  <a href="README.ko.md">한국어</a> ·
  <a href="README.de.md">Deutsch</a> ·
  <a href="README.es.md">Español</a> ·
  <a href="README.ru.md">Русский</a> ·
  <a href="README.fr.md">Français</a>
</p>

# NoteDesk

Linux と Windows に対応した、単一実行ファイルで動作する高速なテキスト・文書・スプレッドシート・コード・データエディター。

![Markdown WYSIWYG 編集](docs/screenshots/markdown_wysiwyg.png)

![並列差分比較タブ](docs/screenshots/diff_split.png)

![CSV テーブルビュー](docs/screenshots/csv_table.png)

![Odin のシンタックスハイライト・フォルダーサイドバー・ミニマップ・コード折りたたみ](docs/screenshots/code_odin.png)

![SQLite ワークベンチと SQL コンソール](docs/screenshots/sqlite_workbench.png)

![インタラクティブ 3D ビューアー](docs/screenshots/viewer_3d.png)

![ライトテーマと余白注釈](docs/screenshots/toml_light_inlays.png)

## 主な機能

- **瞬時起動＆単一実行ファイル**: 外部ランタイム依存なしのスタンドアロンバイナリを各 OS 向けに提供
- **マルチタブ＆分割編集**: ホバープレビュー付きドラッグ可能なタブ、タブごとの戻る／進む履歴、アドレスバー、分割表示、自動保存されるメモ、セッション復元
- **文書＆Markdown**: 見出し、チェックリスト、コードブロック、編集可能な表、インライン画像（ドラッグ＆ドロップ、右クリックコピー対応）を備えたリアルタイム Markdown プレビュー編集（`Ctrl+Shift+M`）。さらに Word（`.docx`、`.doc`）、OpenDocument（`.odt`）、RTF、HTML、EPUB（閲覧・編集）、PDF（閲覧・エクスポート）、MOBI、DjVu に対応
- **スプレッドシート＆データベース**: 並べ替え、列ルール、マルチシートタブを備えた CSV、TSV、Excel（`.xlsx`）、Calc（`.ods`）テーブルビュー。リアルタイム SQL シンタックスハイライトと読み取り専用式プレビュー付きの SQLite ワークベンチを内蔵
- **コード＆整形**: 35 以上の言語（C、C++、Rust、Go、Python、JS/TS、Odin、GDScript、Godot `.tscn`、XML/XAML/CSPROJ、Makefile、`.log` テーブルビュー、DOT、OBJ/MTL など）のシンタックスハイライト、組み込みの整形／保存時自動整形、ミニマップ、フォルダーサイドバー、アウトライン、並列差分／比較タブ
- **ビジュアル＆バイナリ解析**: 並列 SVG プレビュー、Graphviz DOT グラフレイアウト、シェーディング切替・カメラ操作プリセット（標準、Blender、Maya、CAD）・ターンテーブル回転を備えたインタラクティブ 3D ビューアー（`.obj`/`.mtl`、`.glb`/`.gltf`、`.stl`、`.ply`）、さらに PE（`.dll`/`.exe`）および ELF バイナリインスペクターを搭載
- **検索・移動・編集**: 正規表現、単語単位、大文字／小文字の区別、折り返しロックに対応した高速な検索と置換（`Ctrl+F` / `Ctrl+H`）。行へ移動（`Ctrl+G`）、ブックマーク、マクロ、再起動後も保持される元に戻す／やり直し、巨大ファイル対応
- **テーマ・多言語・アクセシビリティ**: Oklab テーマスタジオ付きのリアルタイムプレビューテーマ、OS の言語自動検出に対応した 8 言語 UI、CJK フォントフォールバックと IME 対応、ワイド画面向けの読みやすい余白設定、集中モード（`F11`）、スクリーンリーダー対応（Windows UI Automation および Linux AT-SPI2）、カスタマイズ可能なキー割り当て、自動アップデーター内蔵

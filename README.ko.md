<p align="center">
  <a href="README.md">English</a> ·
  <a href="README.ja.md">日本語</a> ·
  <a href="README.zh.md">简体中文</a> ·
  <strong>한국어</strong> ·
  <a href="README.de.md">Deutsch</a> ·
  <a href="README.es.md">Español</a> ·
  <a href="README.ru.md">Русский</a> ·
  <a href="README.fr.md">Français</a>
</p>

# NoteDesk

Linux와 Windows용 빠르고 가벼운 단일 실행 파일 기반 텍스트, 문서, 스프레드시트, 코드 및 데이터 편집기입니다.

![Markdown WYSIWYG](docs/screenshots/markdown_wysiwyg.png)

![나란히 비교 탭](docs/screenshots/diff_split.png)

![CSV 표 보기](docs/screenshots/csv_table.png)

![Odin 구문 강조, 폴더 사이드바, 미니맵 및 코드 접기](docs/screenshots/code_odin.png)

![SQLite 워크벤치 및 실시간 SQL 콘솔](docs/screenshots/sqlite_workbench.png)

![대화형 3D 뷰어](docs/screenshots/viewer_3d.png)

![라이트 테마 및 여백 주석](docs/screenshots/toml_light_inlays.png)

## 주요 기능

- **즉시 실행 및 단일 실행 파일**: 외부 런타임 의존성 없이 OS별 독립 실행 바이너리 하나로 동작
- **멀티 탭 및 분할 편집**: 드래그 가능한 탭과 호버 미리 보기, 탭별 뒤로/앞으로 기록, 주소 표시줄, 분할 보기, 자동 저장 메모, 세션 복원
- **문서 및 Markdown**: 제목, 체크리스트, 코드 블록, 편집 가능한 표, 인라인 이미지(드래그 앤 드롭 및 우클릭 복사)를 지원하는 실시간 서식 Markdown 미리 보기(`Ctrl+Shift+M`), 그리고 Word(`.docx`, `.doc`), OpenDocument(`.odt`), RTF, HTML, EPUB(읽기 및 편집), PDF(읽기 및 내보내기), MOBI, DjVu 지원
- **스프레드시트 및 데이터베이스**: 정렬, 열 규칙, 다중 시트 탭을 지원하는 CSV, TSV, Excel(`.xlsx`), Calc(`.ods`) 표 보기 및 실시간 SQL 구문 강조와 읽기 전용 수식 미리 보기를 갖춘 내장 SQLite 워크벤치
- **코드 및 서식 지정**: 35개 이상의 언어(C, C++, Rust, Go, Python, JS/TS, Odin, GDScript, Godot `.tscn`, XML/XAML/CSPROJ, Makefile, `.log` 표 보기, DOT, OBJ/MTL 포함) 구문 강조, 내장 서식 정리 / 저장 시 서식 지정, 파일 미니맵, 폴더 사이드바, 문서 개요, 나란히 비교(Diff/Compare) 탭
- **시각 및 바이너리 검사**: 나란히 보는 SVG 미리 보기, Graphviz DOT 그래프 레이아웃, 셰이딩 모드·궤도 프리셋(표준, Blender, Maya, CAD)·턴테이블 회전을 지원하는 대화형 3D 뷰어(`.obj`/`.mtl`, `.glb`/`.gltf`, `.stl`, `.ply`), 그리고 PE(`.dll`/`.exe`) 및 ELF 바이너리 검사기
- **검색, 탐색 및 편집**: 정규식, 단어 단위, 대/소문자 구분, 끝/처음 반복 잠금을 지원하는 빠른 찾기 및 바꾸기(`Ctrl+F` / `Ctrl+H`), 줄 이동(`Ctrl+G`), 북마크, 매크로, 재시작 후에도 유지되는 실행 취소/다시 실행, 대용량 파일 지원
- **테마, 언어 및 접근성**: Oklab 테마 스튜디오가 포함된 실시간 미리 보기 테마, OS 자동 감지를 지원하는 8개 UI 언어, CJK 글꼴 대체 및 IME 지원, 와이드스크린 읽기 여백, 집중 전체 화면 모드(`F11`), 스크린 리더 지원(Windows UI Automation 및 Linux AT-SPI2), 사용자 지정 단축키, 내장 업데이터

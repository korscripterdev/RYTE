<p align="center"><img src="resources/app/ryte.png" width="128" alt="RYTE"></p>

<h1 align="center">RYTE</h1>
<p align="center">OLED風の外観、丸みのあるUI、滑らかな動きを備えたネイティブC++コードエディター — <b>korscripterdev</b>。</p>
<p align="center"><a href="README.md">English</a> · <a href="README.ko.md">한국어</a> · <b>日本語</b></p>

---

RYTEは **C++20 + Qt 6** で開発され、**Windows、macOS、Debian / Ubuntu** で **CMake + Ninja** を使ってビルドできます。ターミナル版 `ryte` は **Rust** 製です（`cli/`）。言語サポート、ビルドツール、Gitなどの主要機能を標準搭載し、別プロセスで動作する拡張機能にも対応しています。

RYTE自体はデスクトップアプリです。**Android・iOS向けアプリは提供していません。** Android関連機能は、PCから端末・エミュレーター・APKを扱うための開発ツールです。

## 機能

| 分野 | 内容 |
| --- | --- |
| エディター | シンタックスハイライト、複数カーソル、折りたたみ、ミニマップ、Git変更表示、あいまい検索のIntelliSense、自動インポート、オフライン補完、インライン提案。スニペット、インデントガイド、括弧・引用符の自動補完、正規表現の検索・置換、分割編集、Emmet、EditorConfig、各種文字コード、Markdownプレビュー、SVGのコード・画像表示。UIはPretendard、ハングルのコード表示はD2Codingを使用します。[補完エンジン](docs/COMPLETION.md)。 |
| 言語サーバー | LSPによる補完・シグネチャ・診断・定義・参照・名前変更・クイックフィックス・整形・アウトライン。clangd、basedpyright、csharp-ls、JDT LS、Kotlin、TypeScript、HTML/CSS/JSON、Bash、YAML、PHP、Dockerfile、Go、Rust、Lua、Swift、Dart、ZigをPATHから探すか、初回使用時に自動ダウンロードします。 |
| ビルド・実行 | CMake、Gradle、Maven、.NET、Pythonプロジェクトを検出。実行（F5）、ビルド（Ctrl+Shift+B）、テスト、クリーン、Gradleタスク一覧、`tasks.json`、現在のファイルの実行。 |
| メディア | 音声・動画の再生、シーク、ループ、速度・音量、全画面。画像のズーム、ピクセルグリッド・色の確認、Space+ドラッグによる移動。 |
| Web | Qt WebEngineのChromiumによるHTMLライブプレビュー、関連CSS・JS・画像の更新、DevTools。内蔵ブラウザーはWindowsでEdge WebView2、macOSでWKWebViewを使用します。 |
| ファイルの関連付け | ファイル形式をRYTEに関連付け、任意で「RYTEで開く」を追加します。ファイルは実行中のウィンドウに渡されます。 |
| ドキュメント表示 | PDFのサムネイル・ページ移動・フィット・検索・ダークページ、GIF/WebP/APNGの再生・一時停止・コマ送り。 |
| ヘルプ | F1で開く10言語のガイドと、実行中のプログラムから生成するコマンド・ショートカット・設定リファレンス。 |
| フォントビューアー | TTF、OTF、TTC、WOFF、WOFF2の表示。入力テスト、サイズ調整、サイズ別見本、グリフ一覧、nameテーブルのメタデータ。 |
| Git | 変更表示、ステージ・コミット・破棄、ブランチ、push/pull/fetch、リモート、左右比較、blame、stash、競合処理、タイムライン、初期化・クローン、GitHubのPR・Issue管理。 |
| セキュリティ | キー・トークン・パスワードの検出と画面上のマスク、コミット前の検査、`.env`への移動、ワークスペース・Git履歴検索。危険なコードのルール、Semgrep、OSV.devによる依存関係の脆弱性検査。 |
| テーマスタジオ | UI・エディター・言語別構文色、独自の表示文言、角丸・境界線・間隔、透明度・背景、アイコン・フォント・アニメーションをライブ編集し、JSONで保存・読み込み・書き出し。 |
| アニメーション | アクティビティー表示、サイドバー、パネル、タブ、ポップアップ、通知、カーソル、スクロール。調整・無効化が可能です。 |
| ワークベンチ | コマンドパレット、ファイル・シンボル検索、ファイル横断の検索・置換、分割ターミナル、ショートカット編集、220以上のツール、ファイル比較・ローカル履歴・クリップボード履歴。セッション・未保存変更の復元、スクラッチタブ、ドラッグ分割、ハングル初声検索、ショートカットの英字入力切り替え。 |
| 拡張機能 | `.rytex`・`.vsix`・フォルダー・URLからインストール、有効化・削除。初期状態で追加拡張はありません。テンプレート、ライブリロード、パッケージ化、別のQuickJSプロセスの`ryte`/`vscode` APIでコマンド・設定・テーマ・文法・言語サーバー・ビュー・診断などを提供します。[拡張機能ガイド](docs/EXTENSIONS.md)。 |
| 設定 | `resources/settings/schema.json`に定義した35分類・694項目。`settings.json`、言語別上書き、`.vscode/settings.json`、検索・変更表示・リセット・JSON直接編集。 |
| Python | venv・conda・pyenv・PATHなどからインタープリターを選び、実行・デバッグ・言語サーバー・ターミナルに適用。Shift+EnterのREPLと`.venv`作成。 |
| デバッグ | DAPの条件付きブレークポイント、ヒット数、ログポイント、インライン値、`launch.json`と`preLaunchTask`、ステップ実行、スタック、変数、ウォッチ、コンソール。lldb-dap/GDB、debugpy、netcoredbg、Java・Kotlinアダプター。 |
| プロファイリング | 内蔵サンプラーでPythonを、macOSの`sample`・Linuxの`perf`でネイティブプログラムを解析。フレームグラフ、関数別時間、検索、ソース移動。 |
| コードカバレッジ | LCOV、Cobertura XML、Goのレポートと変更時の再読み込み。内蔵トレーサーによるPython・pytest実行、ファイル別割合、実行行の表示。 |
| 言語 | KSyntaxHighlightingによる350以上の言語のハイライト。UIは英語・韓国語・日本語・簡体字中国語・繁体字中国語・スペイン語・フランス語・ドイツ語・ロシア語・ブラジルポルトガル語に対応。 |
| Jupyterノートブック | `.ipynb`のコード・Markdown・Rawセル、セル・全体の実行、中断、再起動。内蔵Pythonカーネルが変数を保持し、Jupyterの別途インストールなしでテキスト・エラー・表・画像・matplotlib出力を保存します。 |
| データビューアー | CSV/TSVの並べ替え・フィルター・編集、JSONツリー・パス・検索・値編集、16進検索・オフセット・値検査、SQLiteのテーブル・フィルター・行編集・SQLコンソール。 |
| データベースクライアント | `psql`・`mysql`を使うPostgreSQL・MySQL/MariaDB接続。パスワードはシステムのキーチェーン、スキーマ・テーブル・列の表示、SQL実行・CSV出力、主キーのあるテーブルのトランザクション単位の行編集。 |
| ポート・環境・ログ | 待ち受けポート・プロセスの確認と終了、`.env.dev`/`.env.staging`/`.env.prod`、読み取り専用ログのフィルター、クリップボード固定、コミット前のTODO・デバッグ痕跡の確認。本番環境への切り替えは確認を求めます。 |
| Docker | Compose別コンテナーの開始・停止・再起動・削除、ログ・シェル・イメージ管理、Compose up/down。Docker CLI経由でDesktop・OrbStack・Colima・リモートホストを利用します。 |
| 開発コンテナー | `devcontainer.json`からのビルド・起動・再利用、フォルダーのマウント。コンテナー内の言語サーバー・タスク・ターミナル、再ビルドとローカルで開き直す操作。 |
| バイナリー検査 | ELF・PE・Mach-O・Universalの形式・アーキテクチャー・エントリーポイント・SHA-256、セクション・エントロピー・シンボル・インポート・エクスポート・ライブラリー・文字列。フィルター・並べ替え・コピー・16進表示への移動。 |
| 起動・ランチャー | 新規ウィンドウ・プロジェクト、単一ファイルモード、言語・テーマ・フォント・キーマップの初期設定、設定・テーマ・コマンド・エディター・Web検索の⚡ランチャー。 |
| アセット・シェーダー | 大きな画像・音声、2の累乗でないテクスチャの検査・圧縮。球・立方体・スプライトでのGLSL/HLSL/Unity ShaderLabプレビュー。 |
| リバースエンジニアリング | CPU別逆アセンブル、関数一覧・制御フローグラフ・GhidraによるC逆コンパイル（F5）、相互参照・名前・コメント・関数型・C型と`.ryteidb`保存。x86-64/ARM64エミュレーション。JavaがあればVineflower/CFRによるJAR・class逆コンパイル。 |
| メモリースキャナー | デバッグ対象の値を検索・再検索して編集・固定します。Int32/Int64/Float/Double、同値・増加・減少・変化のフィルター。メモリーアクセス対応のDAPアダプターと、一時停止したリトルエンディアンの対象が必要です。 |
| ターミナル版 | Rust製`ryte`でキーボードによる探索・検索・Git・タブ・分割・ターミナル・構文色を利用し、設定と10言語を共有。設定・16進・JSON・CSV・検索・diff・ハッシュ・計算などのCLIツールと`ryte --gui`。 |
| AI | Claude、OpenAI、Gemini、OpenRouter、NVIDIA NIM、Grok、Ollama、OpenAI互換サーバー。キーチェーン、モデル選択、ファイル・コマンドツール、スキル・MCP、権限設定、差分・取り消し、Markdown/JSONの会話書き出し、AI全体の無効化。 |
| アーカイブ | ZIP・7z・RAR・TAR・ISO・CAB・DEB・RPMなどの一覧・部分展開・閲覧・圧縮。AES-256/ZipCryptoのZIPパスワードと、選択したフォルダー外への展開を防ぐパス検査。 |
| パッケージ作成 | ビルド結果からmacOSの`.app`/`.dmg`、Debianの`.deb`、Archの`.pkg.tar.zst`、Windows NSISの`.exe`を作成。DEB・Archはdpkg・pacmanなしで生成します。 |
| ベクター編集 | SVGのパス・ノード・曲線ハンドル、ペン、結合・差分・交差、整列・塗り・線・取り消し。グループ・グラデーション・テキストを保持します。 |
| APKツール | apktoolによるAPK展開・再ビルド。Android SDK build-toolsがあれば整列とデバッグキーの署名に対応します。 |
| 番号・コード画像 | リスト番号の振り直し・形式変更・逆順。コード内ではコメント・文字列の番号だけを変更。画面のモザイクと、ペン・マーカー・図形・矢印・文字を追加するコードスクリーンショット。 |
| メディア変換 | 複数の音声・動画を一括変換。3段階の品質・無劣化リパック、インストール済みffmpegまたは内蔵音声コーデックを使います。 |
| プログラム実行 | エクスプローラーからアプリ・インストーラー・スクリプト・Wineを確認後に起動し、別のアプリでも開けます。実行可能な形式はOSによって異なります。 |
| AIワークスペース | Claude Code・Gemini CLI・Codexに役割・タスク・モデルを指定し、順次実行・結果引き継ぎ・停止・会話履歴を管理。公式CLIのローカルアカウント、作業前のスナップショット、変更比較・復元。[ガイド](docs/AI-WORKSPACE.md)。 |
| AIコーディングCLI | Claude Code、Codex、Gemini CLI、OpenCode、Aider、Cursor、Copilotなどを独立したGit worktree・ブランチのターミナルで起動し、変更を確認・マージ・破棄します。 |
| OS開発 | QEMUでカーネル・ディスクイメージ・ISOを実行し、シリアル端末とGDB stubでデバッグ。Multiboot 1/2ヘッダー、GDT・IDTの検査、カーネルテンプレート。 |
| SSH・SFTP・FTP | OpenSSHの設定・キー・エージェント、共有ログインとリモートファイルの閲覧・転送・名前変更・削除・編集。curlのFTP/FTPS、キーチェーン、SSHキーの作成・コピー。 |
| リモートフォルダー | SSHフォルダーのローカルコピーをワークスペースにしてrsyncで双方向同期。ローカル変更・削除を数秒以内に送信し、リモートは15秒ごとに確認。未送信ファイルは上書きしません。 |
| 共同編集 | 開いたフォルダーでホストするかアドレス・コードで参加。ホストの承認、OT同時編集、参加者別カーソル・選択色、ゲストからの保存。 |
| パケットキャプチャー | PCAP/PCAPNGの一覧、Ethernet・IPv4/IPv6・TCP・UDP・DNS・HTTP・TLSなどの階層解析、Wireshark形式のフィルター、TCPストリーム表示。 |
| HTTPクライアント | `.http`/`.rest`のリクエスト、変数・`.env`・本文ファイル、Ctrl+Alt+Enterで送信、応答整形、curlの取り込み・書き出し。 |
| APIワークベンチ | OpenAPI/Swagger、GraphQL introspection、`grpcurl`のgRPC、WebSocket。仕様に基づく入力フォームと、サンプルを返すローカルモックサーバー。 |
| コードマップ | 継承・呼び出し元・呼び出し先・3D呼び出しグラフ、include/import依存、複雑度・未使用関数の推定。ソーステキストからの解析には限界があります。 |
| ラボ | 数式グラフ・スライダー・時間アニメーション、Pythonの実行行・ローカル変数の記録、`.trace`の前後移動、変数を最後に変更した行への移動。 |
| 負荷テスト | 同時ユーザー1〜200、最大10分。処理量・応答時間・エラー・パーセンタイル・ステータスを表示し、ローカルネットワーク外の対象では確認を求めます。 |
| 翻訳エディター | JSON・ARB・PO・Qt TSの言語別テーブル、未翻訳の表示とAI補完。変更しないファイルのバイト列は保持します。 |
| スケジュール | cron式の説明と次回実行時刻。ローカル・SSHホストのcrontabの表編集、systemdタイマー。 |
| 依存関係 | npm・pip・Cargo・Go・vcpkg・CMakeのパッケージ、要求時のライセンス・最新バージョン・OSV脆弱性照会、CycloneDX 1.5 SBOM書き出し。 |
| 画面録画 | ffmpegでRYTEのウィンドウ・エディター領域を最大2分のGIF/MP4に録画。 |
| Gitグラフ・リベース | ブランチ・タグ・コミットのグラフ、チェックアウト・cherry-pick・revert・reset、対話型リベースの並べ替え・squash・fixup・drop。 |
| スクリプト・テスト | npm・pnpm・yarn・bun・make・just・task・composer・deno・cargo・goのタスク。pytest・Go・Rust・Jest/Vitest・CTestの実行・失敗再実行・出力。 |
| セッション | タブ・レイアウトを名前付きで保存し、Gitブランチの切り替えに合わせてタブを復元。 |
| ワークスペース・Studio | `.ryproj`とCode・Dev・Designer・Hackable。Dev UI Designerの`.ryui`、整列・レスポンシブ配置・画面遷移・HTML/QML/React出力。Pixel Studioのブラシ・選択・変形・レイヤー・アニメーション・スプライトシート・GIF・`.rypix`。Studio別AI会話と承認後のUI変更。 |
| フロー | `.ryflow`のノードを接続し、Python式・実行・ステップ・ブレークポイント・変数を扱います。同じプログラムを入れ子のブロックで表示し、Pythonスクリプトに書き出せます。 |
| シェーダーノード | `.ryshader`のuv・time・float・color・演算・outputノードからGLSLを生成。ライブプレビュー、コピー、`.frag`書き出し。 |
| ゲーム | `.ryscene`のオブジェクト・コンポーネント・ビヘイビアー・イベント・JavaScript、タイルマップ、Animator、キーフレーム、2D照明、パララックス、A*経路探索。編集画面での再生・停止・コマ送り・ブレークポイント・ウォッチ、HTML5・PWA・itch.io ZIP・デスクトップ出力。 |
| 復旧・共有 | `.ryte/snapshots`の自動・手動スナップショット、現在の状態を保全するファイル・プロジェクト復元と破損検査。機密情報を除き、パス・サイズ・SHA-256を確認する`.rypack`の入出力。 |
| Office・3D・CAD・音声 | DOCX・HWPX・HWP 5・XLSX・PPTXの閲覧とMarkdown/HTML/CSV出力、OBJ/STL/PLY、DXFのレイヤー・SVG/PNG出力、音声波形・トリミング・音声/動画編集。一部のメディア処理にはFFmpeg・ffprobeが必要です。 |
| Android開発 | adb端末・エミュレーター、ライブlogcatのフィルター、APKインストール、スクリーンショット。Android上でRYTEを実行する機能ではありません。 |
| レイアウト | メイン・サブサイドバーとパネルの切り替え。サイドバーは左右、パネルは下・左右に配置できます。 |

## 主なワークフロー

- **AIエージェント:** ワークスペースで公式CLIのアカウント・モデル・権限を選び、タスクを渡します。ビルドエージェントは回数制限内でビルド・修正を繰り返します。AI画面は別のRYTEを操作し、macOS・Windowsのアプリ操作では、許可されたエージェントが作ったアプリを別画面でテストします。一部のGPU描画はキャプチャーできない場合があります。
- **暗号化された共同編集:** WebRTCの招待・応答トークンを交換し、ホストが参加を承認します。Qt WebEngineが必要です。STUN/TURNを設定できますが、標準のシグナリング・リレーサーバーはありません。TCP接続はLAN・SSH・VPN向けに残されています。[接続方法と制限](docs/COLLABORATION.md)。
- **エンジンプロジェクト:** 共通設定画面で一般コード・Unity・Unreal Engine・Godotを選びます。プロジェクトファイルの同期・競合解決・復旧・予約を行い、エンジン本体やエディター内のシーンオブジェクト操作は複製しません。[設定ガイド](docs/COLLABORATION-SETTINGS.md)。
- **ゲーム・デザイン:** ビヘイビアープラグインのテンプレート、インスペクター項目、エディター・出力後のコールバックを利用できます。UIのスタイルコピー・貼り付けは、色・境界線・角丸・フォント・影を一度に転送します。[ゲームエンジン](docs/GAME-ENGINE.md)。

高度な機能には、実行可能なゲームロジックグラフ、Clangによる影響解析、ベクター・Bézierグラフ、読み取り専用SQL、スキーマモック、ターミナルグループ、依存更新、GPUレポート、rr記録、LLDBによる関数置換があります。プラットフォーム・ツール・対象の条件と検証範囲は[高度なツール](docs/ADVANCED-TOOLS.md)を参照してください。

## インストール

[GitHub Releases](https://github.com/korscripterdev/RYTE/releases)で、OSとCPUに合うファイルを選んでください。

- **Windows:** `RYTE-Setup-<version>-x64.exe`。ユーザー単位のインストールで、ショートカット・エクスプローラー・PATHの設定とポータブルZIPを提供します。
- **macOS:** `RYTE-<version>-macOS.dmg`を開き、**RYTEをApplicationsフォルダーへドラッグ**します。DMGはmacOS専用です。ARM64ビルドはApple Silicon用、UniversalビルドはApple Silicon・Intel用です。ヘルプのシェルコマンドのインストールで、ターミナル版`ryte`をPATHに追加できます。
- **Debian 12+ / Ubuntu 22.04+:** `sudo apt install ./ryte_<version>_amd64.deb`。`ryte`がターミナル版、`ryte-gui`がデスクトップ版です。ポータブル版`RYTE-linux-x64.tar.gz`も提供します。
- **全プラットフォーム:** `RYTE-<version>-all-platforms.zip`にはOS別インストーラー・ポータブル版・CLIが入っています。使用中のOSに対応するフォルダーを開いてください。

**ヘルプ › 更新を確認**から新しいバージョンを探せます。1日1回の自動確認は設定で無効にできます。

自分でパッケージを作る場合は、Windowsで`.\scripts\package-windows.ps1`、Linuxで`scripts/package-linux.sh <build dir> <Qt prefix>`、macOSで`scripts/package-macos.sh`を使います。macOSは`RYTE_SIGN_IDENTITY`でDeveloper ID署名、`RYTE_NOTARY_PROFILE`で公証を設定し、未設定時はアドホック署名を使います。開発用アプリは保持し、`dist/macos-package/RYTE.app`のコピーにQtを同梱します。

## ビルド

CMake 3.21以上、Ninja、**Qt 6.7以上**（CIは6.8.3）、C++20コンパイラー（MSVC 2022・Xcode clang・GCC 11以上）が必要です。Rustの`cargo`があればターミナル版もビルドし、`-DRYTE_CLI=OFF`で除外できます。

Qt Multimedia・MultimediaWidgetsは必須です。Image Formats、PDF、WebEngine・WebChannel・Positioningは任意で、見つからないモジュールの機能はビルドから除外されます。初回構成時にbrotli・woff2、Capstone、ghidra-native、CFR・Vineflowerをダウンロードします。それぞれ`RYTE_WOFF2`、`RYTE_DISASM`、`RYTE_DECOMPILER`、`RYTE_JAVA_DECOMPILERS`を`OFF`にして除外できます。Ghidraのパッチ適用にはPython 3が必要です。

ビルドメニューは`build-tools/windows-build.cmd`、`build-tools/macos-build.command`、`build-tools/debian-build.sh`から開けます。**1**はビルド、ほかの項目でQtのパス・モジュール・テスト・パッケージ・署名を設定します。必要なツールは、確認後にインストールします。

**Windows:**

```powershell
.\scripts\build.ps1 -Config Release -QtDir C:\Qt\6.8.3\msvc2022_64
```

**macOS — 使用中のMac向けビルド:**

HomebrewのQtをインストール済みなら、次のコマンドを使ってください。Apple SiliconではARM64、Intel Macではx86_64になります。

```bash
./scripts/build.sh release
```

Qtの場所を指定する場合は、実際のインストール先を使います。

```bash
./scripts/build.sh release /opt/homebrew/opt/qt
```

**Universalビルドが必要な場合のみ:** ARM64とx86_64の両方を含むQt SDKを用意してください。HomebrewのARM64専用QtではUniversalビルドは作れません。次のパスは実際のインストール先に置き換えてください。

```bash
./scripts/build.sh macos-universal /actual/path/to/universal/Qt/macos
```

**プリセットによるビルド・テスト:**

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
cargo test --manifest-path cli/Cargo.toml
```

Qtが標準検索パスにない場合は、CMake構成時に`-DCMAKE_PREFIX_PATH=<Qtのパス>`を指定してください。QtのFFmpegプラグインがない環境では、一部のメディア出力・フレーム読み出しにFFmpeg・ffprobeが必要です。

## CI・リリース

- `tests.yml`: macOS・Windowsのアプリと全テスト、Linux・macOS・WindowsのCLIテスト。
- `macbuild.yml`: ARM64+x86_64のUniversalアプリ、テスト、Qt同梱DMG・ポータブルZIP。署名・公証用シークレットがあれば使用します。
- `windowsbuild.yml`: x64アプリ・CLI・インストーラー・ポータブルZIP。
- `debianbuild.yml`: Debian 12・Ubuntu 22.04以降向けのDEB・ポータブルTAR.GZ。
- `crossbuild.yml`: 各プラットフォームの成果物をまとめ、`v*`タグでGitHub Releaseへ公開します。

設定は[.github/workflows](.github/workflows)にあります。ローカルテストの成功は、別のOSでの動作確認を意味しません。

## ドキュメント・ロードマップ

[ドキュメント一覧](docs/README.md) · [日本語ヘルプ](resources/help/ja.md) · [変更履歴](changelogs.md) · [ロードマップ](ROADMAP.md)

## テーマ

テーマ形式は`ryte-theme/1`のJSONです。標準テーマはRYTE OLED、Midnight、Glass、Daylightです。

ユーザーテーマの保存先:

- Windows: `%APPDATA%\korscripterdev\RYTE\themes`
- macOS: `~/Library/Application Support/korscripterdev/RYTE/themes`

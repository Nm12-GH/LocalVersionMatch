# LocalVersionMatch — Switch 1 送信版（実験版）

[English](SWITCH-EN.md) · 日本語

自分で利用する権利のある Switch 1 の公式更新データ専用。送信側に更新をインストールする必要はありません。ゲーム本編、DLC、分割NSP、NSZ、複数台への同時配信には対応しません。Build 4 でアプレットから起動し、Switch 2 への転送完了を1例確認しました。旧 .lvm は読み込みません。通信ログは sdmc:/updates/LocalVersionMatch.log に追記します。

## Build 6 実機解析版（実験中）

SD用ZIPの switch フォルダをSDカードのルートへコピーし、sdmc:/updates/ に更新NSPを置きます。アルバムから起動してNSPを選んでください。全体のSHA-256は計算せず、NSP内のファイル一覧とメタデータを読みます。

グループ選択画面で配信情報の取得元を確認できます。

- Matching .lvm4 は同名の補助ファイルを利用しています。
- Reused .lvm4 は同じフォルダにある別名の補助ファイルから、メタデータとコンテンツ構成が一致する情報を利用しています。
- Installed patch (NS) は送信側に同一の更新がインストール済みで、本体のシステムサービスから配信情報を取得できた場合です。この経路は実機未確認です。送信側にゲームをインストールする機能はありません。

本体だけで試す場合は対象の補助ファイルをバックアップしたうえで updates の外に移動し、NSPだけで選択します。タイトルIDだけでは一致と判定しません。インストール済みでも内容や権限によって取得できない場合があります。未インストールで一致する補助ファイルもない更新には、以下のPC準備が必要です。鍵やファームウェアをSDへ置く必要はありません。

## 初回と更新ファイルの準備

1. 配布版はビルド済みです。PCにPython 3.12以降を用意し、ZIPの展開先を開きます。ソースからビルドする場合はソースZIPをPCで展開し、Python 3.12 以降を用意します。ソースZIPにNROは含まれません。devkitPro の Switch 開発環境で、prepare.py があるフォルダから `make -C native` を実行してください。
2. 元プロジェクトと同じく、自分の環境の prod.keys と Switch 1 のファームウェア（ZIPまたは展開フォルダ）が必要です。同梱していません。他人に渡したりログに貼ったりしないでください。
3. 次の例でパスを実際のものに変更して実行します。無線アダプターや Linux の ldn は不要です。

```
python -m pip install pycryptodome
python prepare.py "D:/updates/game.nsp" --keys "D:/private/prod.keys" --firmware "D:/private/firmware.zip"
```

同じ場所に game.nsp.lvm4 を作成します。既存の同名の補助ファイルは更新します。NSPを変更した場合は再生成してください。第三者から受け取った補助ファイルは使わないでください。Build 6では同じサイズのファイルの取り違えや破損は検出できません。

## SDカードの配置

- sdmc:/switch/LocalVersionMatch/LocalVersionMatch.nro（配布ZIP内の switch フォルダを使用）
- sdmc:/updates/game.nsp
- sdmc:/updates/game.nsp.lvm4

鍵とファームウェアをこのアプリ用にSDへコピーする必要はありません。NSPは分割せず、短い英数字の名前を推奨します。FAT32では4GiB以上の単一ファイルは置けません。先頭256件までを表示します。

## 使い方

1. 受信側で対象ゲームの＋メニューから「ソフトの更新」→「近くの人とバージョンをそろえる」を開き、グループを作成します。
2. 送信側でアルバムからHomebrew Menuをアプレットモードで開き、NROを起動し、上下とAで更新ファイルを選びます。Build 6ではNSPのファイル一覧とメタデータを確認し、グループを検索します。
3. 同じタイトルIDのグループを選び、Aで参加します。Yで再検索、Bで戻るか中止、＋で終了します。送信中は両方の本体を起動したままにします。
4. 受信側に Updater が表示されたら開始します。受信側で完了表示、バージョン、ゲーム起動を確認してください。送信側はインストールの成功を判定しません。

## 確認が必要な点

PCで作成した補助ファイルは元の Python 版と同じゲーム更新専用の配信情報（23.0.1 設定）を使用します。本体はLDNのシステムサービスで参加します。Homebrewの実行環境で利用できない場合は処理を停止します。エラー時は画面上の関数名、数値、本体バージョン、起動方法を記録してください。受信側のインストール結果は未確認です。

## 開発

devkitPro の Switch 開発環境で make -C native を実行します。Windowsでの合成データによるTCPテストはリポジトリ直下で次を実行します。Pythonにpycryptodome、PATHにMinGW GCCが必要です。127.0.0.1 の 55555 と 55556 を使用します。

```
python -m venv .venv
.venv/Scripts/python -m pip install pycryptodome
gcc -O2 -o .venv/host.exe native/tests/host.c -lws2_32
.venv/Scripts/python test_sender.py
```

原作 Belopode/LocalVersionMatch (ad97cea938f037687ed392e4273d893eb1b2e969)。変更点はSwitch送信版、PC用インデックス作成、無線依存の遅延読み込み、テスト。ライセンスは LICENSE 参照。

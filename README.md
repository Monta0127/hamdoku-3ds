# Hamdoku — 3DS 用ハムスター Queens パズル

日本語 | [English](README.en.md)

CFW 環境の 3DS に **CIA でインストール**して遊ぶパズルゲームです（Meowdoku / LinkedIn Queens と同じルール）。
**アプリ自動更新**（署名付き・SHA-256 検証つき）を内蔵しています。

## インストール（かんたん）

CFW 環境の 3DS に **FBI** が入っていれば、QR コードを読み取るだけでインストールできます。

<p align="center"><img src="docs/install-qr.png" width="240" alt="hamdoku.cia のインストール用 QR コード"></p>

1. 3DS で **FBI** を起動 → **Remote Install** → **Scan QR Code**
2. 上の QR コードを（PC の画面などに表示して）3DS のカメラで読み取る
3. 確認画面で、インストール先に **SD** を選んでインストール
4. HOME メニューから「Hamdoku」を起動

この QR コードは常に**最新リリースの `hamdoku.cia`**（`https://github.com/Monta0127/hamdoku-3ds/releases/latest/download/hamdoku.cia`）を指すので、
バージョンが上がっても作り直す必要はありません。インストール後の更新は、ゲーム内の **タイトル > 設定** から行えます。

FBI のバージョンや通信環境によって読み込みに失敗する場合は、[Releases](https://github.com/Monta0127/hamdoku-3ds/releases/latest) から
`hamdoku.cia` をダウンロードして SD カードにコピーし、FBI の **SD → ファイル → Install CIA** でインストールしてください。

## ルール

- n×n の盤が n 個の色ブロックに分かれています（5×5〜10×10）。
- **各行・各列・各色ブロックに、ハムスターをちょうど 1 匹**置きます。
- ハムスター同士は **ななめでも隣り合ってはいけません**（離れたななめは OK）。
- 解は必ず 1 つで、あてずっぽうなしで論理だけで解けます（PC 上で検証済みの問題をアプリに内蔵し、
  回転・反転・色替えでバリエーションを作ります。`tools/gen_bank.sh` で作り直せます）。

| 操作 | 内容 |
|---|---|
| タッチ | ますをタップ: 1回 ×、2回 ハムスター、3回 消す |
| 十字キー / A | ますを移動 / ×→ハム→消す |
| B / X | 消す / × をつける・はずす |
| Y / L / R | ヒント / もどす / じどう×（ひかえめな目印）ON・OFF |
| START | メニュー（ポーズ） |

メニュー画面（タイトル・おおきさ・ポーズ・設定・クリア）は、十字キーの上下（おおきさは左右も）で選んで **A** で決定、**B** で戻れます。
ポーズ画面では START / B でゲームに戻ります。

言語（日本語 / English）は **タイトル > 設定** で切り替えられます。初回はゲーム機の言語設定に合わせます（日本語以外は English）。
ゲーム名は常に「Hamdoku」です。

セーブデータ: `sdmc:/3ds/hamdoku/save.dat`

## ビルド手順 (macOS)

### 1. 必要なもの

```bash
# devkitPro の 3DS 開発環境（libctru, citro2d, citro3d, 3dstools, picasso）
sudo dkp-pacman -S 3ds-dev

export DEVKITPRO=/opt/devkitpro
export DEVKITARM=/opt/devkitpro/devkitARM
```

CIA を作るには次の 2 つも必要です（`3ds-dev` には含まれません）。`tools/bin/` に置けば Makefile が見つけます。

- **makerom** … <https://github.com/3DSGuy/Project_CTR/releases> の `makerom-*-macos_arm64.zip`（Intel Mac は `macos_x86_64`）
- **bannertool** … <https://github.com/carstene1ns/3ds-bannertool/releases>（Steveice10 版のバックアップ。CMake で `bannertool` をビルド）

```bash
mkdir -p tools/bin && cp /path/to/makerom /path/to/bannertool tools/bin/
```

### 2. ビルド

```bash
make            # out/hamdoku.3dsx  (Homebrew Launcher 用)
make cia        # out/hamdoku.cia   (FBI などでインストール)
make test       # PC 上の単体テスト（3DS ツールチェーン不要）
```

`out/hamdoku.cia` を SD カードにコピーし、3DS で FBI 等から **SD → 該当ファイル → Install** してください。

## 自動更新のしくみ

```
起動 ─► update.json を取得(HTTPS) ─► Ed25519 署名を検証 ─► 新しければ「NEW」表示
                                                         │
                       設定画面で「インストールする」
                                                         ▼
   .cia をダウンロードしながら 3DS のインストーラ(AM)へ直接書き込み＋SHA-256 計算
        サイズ・SHA-256 が署名済み update.json と一致したときだけ確定 ─► 「再起動する」
```

- **通信方式**: 3DS 標準の通信機能（httpc）は古い暗号方式しか使えず、GitHub（`github.com` と、ダウンロード本体の
  `release-assets.githubusercontent.com`）には接続できません。そのため `source/tlsget.c` が mbedtls（TLS 1.2, ECDHE + AES-GCM）で
  直接 HTTPS 通信します。mbedtls が失敗した場合のみ httpc にフォールバックします。失敗時は、エラー画面の `[ ]` 内に
  どの段階で失敗したか（例: `handshake -0x7780`）が表示されます。
- **安全性**: 更新情報 `update.json` は開発者の秘密鍵で署名されており、アプリ内の公開鍵 (`source/pubkey.h`) で検証します。
  署名が合わない／ハッシュが合わない場合は何もインストールしません。そのため、3DS の証明書ストアに
  GitHub のルート証明書がなく TLS 検証に失敗する場合でも、検証なし接続へフォールバックして問題ありません（内容は署名で保護）。
- 起動時の自動チェックは **設定**画面（タイトル > 設定）で ON/OFF できます。通信は別スレッドで、ゲームは止まりません。
- インストール中は HOME ボタン／スリープを無効化します。
- 3DSX（Homebrew Launcher）起動時はチェックのみ可能で、インストールは CIA 版でのみ行えます。

### 配信の設定（最初に 1 回）

1. **更新サーバー URL**は `source/config.h` の `UPDATE_MANIFEST_URL` に設定済みです
   （`https://github.com/Monta0127/hamdoku-3ds/releases/latest/download/update.json`）。
   フォークして使う場合は、この URL を自分のリポジトリに変えてビルドしてください（`make UPDATE_URL=...` でも指定できます）。
   ビルド済みアプリを書き換えたくない場合は、SD カードの `3ds/hamdoku/update_url.txt` に URL を 1 行書いても上書きできます。
2. **署名鍵**は作成済みです（`keys/update_signing.key`＝秘密鍵、`source/pubkey.h`＝公開鍵）。
   秘密鍵は **絶対に公開せず、バックアップしてください**（`.gitignore` 済み）。
   失くす／作り直すと、すでに配布したアプリは新しい更新を検証できなくなります。
   鍵を作り直す場合: `python3 tools/keygen.py --force`

### 新バージョンの出し方

```bash
echo 1.1.2 > VERSION
make release UPDATE_BASE_URL=https://github.com/Monta0127/hamdoku-3ds/releases/download/v1.1.2 NOTES="更新内容" NOTES_EN="What changed"
# → out/hamdoku.cia と、署名済みの out/update.json ができる
```

GitHub で `v1.1.2` のリリースを作り、`hamdoku.cia` と `update.json` の **2 つを添付**すれば、
既存の利用者は次回起動時に更新通知を受け取ります（`releases/latest/download/update.json` は常に最新リリースを指します）。
**バージョンの付け方の注意**: 3DS の AM は、インストール済みと同じ、または古い CIA を `0xC8E083FC`（already exists）で拒否します。
そのため CIA 内部のタイトルバージョンは VERSION から自動で上がるようにしてあります（`1.M.P` を `M*1024+P` として格納。
`M ≤ 63`、`P ≤ 15`。現在の makerom は minor ビットを無視するため。FBI では 1.1.3 が「1.0.3」、1.2.0 が「2.0.0」と見えます）。
`make cia` は `tools/cia_info.py` で格納された値を表示します。ビルド済みの ELF に VERSION が入っていない場合は失敗します。
`update.json` の `cia_url` はそのバージョンのタグ（`/releases/download/vX.Y.Z/hamdoku.cia`）を指すこと。

## ファイル構成

```
source/main.c       ゲーム本体・画面
source/queens.c     盤面ルール判定・ヒント・パズルバンク（source/puzzle_bank.h は tools/gen_bank.sh で生成）
source/updater.c    更新の確認・AM への CIA ストリーミングインストール（エラー文は言語別）
source/tlsget.c     mbedtls による HTTPS 取得（GitHub に接続するため）
source/manifest.c   update.json 解析・署名検証・バージョン比較
source/ed25519.c, sha.c   署名検証 / SHA-256・512
source/ui.c         citro2d 描画・ハムスター
source/lang.c       UI 言語（日本語 / English）。文言は main.c の L("日本語", "English") で切り替え
resources/          app.rsf, アイコン, バナー（tools/gen_assets.py で再生成可）
tools/              keygen.py, make_update_json.py, ed25519_ref.py, gen_assets.py
tests/              PC 上で動く単体テスト（make test）
```

## 動作確認の状況（正直なところ）

- ✅ `make test`（PC 上）: SHA-256/512、Ed25519 署名検証（RFC 8032 ベクタ＋改ざん検出）、update.json 解析、Queens エンジン（バンク全問が一意解・論理で解けること、回転/反転後も有効なこと）
- ✅ `make`（ARM 向けコンパイル＆リンク）→ `out/hamdoku.3dsx`
- ✅ `make cia` → `out/hamdoku.cia`（makerom が受理。CIA ヘッダ/TMD を解析し、タイトル ID `0004000005A7C100` がアプリ内定数と一致することを確認）
- ✅ `make release` で作った署名付き update.json を、アプリと同じ C コードで検証 → 署名 OK・サイズ/SHA-256 一致
- ✅ 実機（CFW 環境）で **CIA のインストールと起動**を確認（RSF の権限不足による起動クラッシュは修正済み）。
- ✅ 実機で **アプリ内アップデート**（GitHub Releases から取得 → 検証 → インストール → 再起動）が成功することを確認（1.1.2 → 1.1.3）。
  実機で問題があれば、症状（どの画面で何が起きたか）を教えてください。

### mbedtls のビルド

`dkp-pacman -S 3ds-mbedtls` が使えない環境では、リリース版 mbedtls 3.6.8 を取得して（SHA-256 検証付き）
3DS 向けにビルドする `tools/build_mbedtls.sh` を使います（設定は `tools/mbedtls/user_config.h`）。
`tests/tlsget_host.sh [URL]` は、同じ通信コードを PC 上で本物の GitHub に対して試します。

```bash
export DEVKITPRO=$HOME/.local/devkitpro-3ds DEVKITARM=/opt/devkitpro/devkitARM
sh tools/build_mbedtls.sh     # 1 回だけ
sh tests/tlsget_host.sh       # 任意: 公開済み update.json を取得して確認
```

### この Mac での開発環境メモ

pacman（`sudo dkp-pacman -S 3ds-dev`）の代わりに、公式 GitHub のソースから libctru / citro3d / citro2d を
`~/.local/devkitpro-3ds` にビルドして使っています（picasso・3dsxtool・smdhtool も同様）。

```bash
export DEVKITPRO=$HOME/.local/devkitpro-3ds
export DEVKITARM=/opt/devkitpro/devkitARM
make
```

`tools/bin/` に makerom v0.19.0（Project_CTR 公式の macOS arm64 版）と bannertool 1.2.3（carstene1ns/3ds-bannertool のソースを
clang++ でビルド。clang が受け付けない可変長配列の初期化 1 行だけ `u8 pad[4] = {0};` に直しています）を置いています。

### CIA が起動時に「The SD card was removed」で落ちる場合

CIA は 3DSX と違い、`resources/app.rsf` の権限どおりにしか SD カードやサービスを使えません。
SD への書き込み権限（`DirectSdmcWrite`）などが足りないと、この ErrDisp が出ます。
`app.rsf` は実績のある Universal-Updater の権限セットに合わせてあります。
それでも出る場合は、FBI で **SD** にインストールしているか（NAND ではなく）と、古い版を一度削除して入れ直したかを確認してください。

## ライセンス

MIT License（`LICENSE` 参照）。

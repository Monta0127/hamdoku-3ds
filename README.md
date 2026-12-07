# Hamdoku — 3DS 用ハムスター Queens パズル

日本語 | [English](README.en.md)

CFW 環境の 3DS に **CIA でインストール**して遊ぶパズルゲームです（Meowdoku / LinkedIn Queens と同じルール）。
2 つのモード（ノーマル / デュオ）があり、アプリ内から更新できます。日本語 / English に対応しています。

## インストール

CFW 環境の 3DS に **FBI** が入っていれば、QR コードを読み取るだけでインストールできます。

<p align="center"><img src="docs/install-qr.png" width="240" alt="hamdoku.cia のインストール用 QR コード"></p>

1. 3DS で **FBI** を起動 → **Remote Install** → **Scan QR Code**
2. 上の QR コードを（PC の画面などに表示して）3DS のカメラで読み取る
3. インストール先に **SD** を選んでインストール
4. HOME メニューから「Hamdoku」を起動

この QR コードは常に最新リリースの `hamdoku.cia` を指します。読み込めない場合は、
[Releases](https://github.com/Monta0127/hamdoku-3ds/releases/latest) から `hamdoku.cia` をダウンロードして SD カードにコピーし、
FBI の **SD → ファイル → Install CIA** でインストールしてください。

## 遊びかた

- n×n の盤が n 個の色ブロックに分かれています（5×5〜10×10）。
- **各行・各列・各色ブロックに、ハムスターをちょうど 1 匹**置きます。
- ハムスター同士は **ななめでも隣り合ってはいけません**。
- 解は必ず 1 つで、あてずっぽうなしで論理だけで解けます。

**モード**
- **ノーマル**: 5×5〜10×10。各行・各列・各色ブロックに 1 匹。
- **デュオモード**: 9×9 と 10×10。各行・各列・各色ブロックに **2 匹**ずつ（くっつかないルールはそのまま。
  8×8 以下では盤を作れないため、この 2 サイズだけです）。

**ミスと失格**（どちらのモードも）
- 正しくない場所にハムスターを置くとミスになり、そのマスは × になります。**3 回で失格**です。
- 失格したら、**新しい問題でやり直す**か、**記録なしで続ける**（タイム・クリア数・れんぞくクリアを記録しない）かを選びます。

**れんぞくクリア**: 失格せずにクリアした回数を、モードごとに記録します（現在の連続回数とベスト）。

**チュートリアル**: **タイトル > あそびかた > チュートリアル**。4×4・3色の盤で基本を体験してから、4×4・4色の本物のルールで 1 問解きます。

| 操作 | 内容 |
|---|---|
| タッチ | ますをタップ: 1回 ×、2回 ハムスター、3回 消す |
| 十字キー / A | ますを移動 / ×→ハム→消す |
| B / X | 消す / × をつける・はずす |
| Y / L / R | ヒント / もどす / じどう×（ひかえめな目印）ON・OFF |
| START | ポーズメニュー |

メニュー画面は、十字キーの上下（おおきさは左右も）で選び、**A** で決定、**B** で戻ります。
**タイトル > 設定** で、BGM・効果音の ON/OFF、テーマ（通常 / ココア / ミッドナイト）、言語（日本語 / English）、
じどう×、起動時の更新チェック、アップデートを操作できます。
音は 3DS の DSP を使うため、SD カードに `3ds/dspfirm.cdc`（DSP ファームウェアのダンプ）が必要です。無い場合は音が出ません（設定画面に表示されます）。

## 更新

**タイトル > 設定 > アップデートをさがす > インストールする** で、GitHub Releases の最新版に更新できます
（起動時の自動チェックは設定で ON/OFF）。更新情報は署名付きで、署名や SHA-256 が合わなければ何もインストールしません。
3DSX（Homebrew Launcher）版は更新の確認のみで、インストールは CIA 版で行います。

## ビルド

devkitARM / libctru / citro2d / mbedtls（`sh tools/build_mbedtls.sh`）と、`tools/bin/` に置いた makerom・bannertool が必要です。

```bash
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
make          # out/hamdoku.3dsx
make cia      # out/hamdoku.cia
make test     # PC 上の単体テスト
```

新バージョンを出すには `VERSION`（`1.M.P`、M ≤ 63、P ≤ 15）を上げて次を実行し、`out/hamdoku.cia` と `out/update.json` を Release に添付します。
CIA 内部のバージョンは VERSION から自動で上がります。署名鍵 `keys/update_signing.key` は公開せず、バックアップしてください。

```bash
make release UPDATE_BASE_URL=https://github.com/Monta0127/hamdoku-3ds/releases/download/vX.Y.Z NOTES="更新内容" NOTES_EN="What changed"
```

## ライセンス

MIT License（[LICENSE](LICENSE)）。

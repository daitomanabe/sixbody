# SIXBODY macOS アプリ

## 操作

1. `Input` で6本の正弦波、チャンネルごとに1フレームずらしたインパルス、音声ファイルを選ぶ。音声ファイルは `Open Audio…`（⌘O）で開くか、ウィンドウにファイルをドロップする（ドロップ中はウィンドウの縁が光る）。48 kHz の WAV（1/2/6ch、16/24/32-bit 整数、32/64-bit 浮動小数点）と、ヘッダーなしの6ch float32 LE に対応する。ファイルの検証はC++側で行い、エラーは画面下部に出る。ファイル名の右に形式（例: `WAV · 2 ch · int24 → 6 ch`、`Raw · 6 ch · float32`）を表示し、ヘルプにチャンネルの割り当てを示す。
   - 1ch: 6チャンネルすべてに同じ信号を入れる。
   - 2ch: 左を `LW1, LW2, LT`、右を `RT, RW1, RW2` に入れる。
   - 6ch: ファイルの順序のまま `LW1, LW2, LT, RT, RW1, RW2`。
2. `Unmute`（⇧⌘M）でシミュレーション信号を表示する。出力モニターの右上で表示長を 64 / 512 / 4096 / 48000 フレーム（1.3 ms / 10.7 ms / 85.3 ms / 1 s、既定は 4096）から選ぶ。同一の縦軸でピークと RMS を dBFS で表示し、横軸の右端に長さとサンプル数を出す。1サンプルの幅が3点以上になる表示（64フレームなど）では、各サンプルを点つきの棒で描くので、遅延や FIR のタップを読み取れる。分数の遅延は帯域を制限した補間なので、インパルスの前後に小さな波が出る。入力が短い場合はファイル末尾までを表示する。
3. 左のチャンネルを選ぶ（⌘1〜⌘6）と、右のパラメータを設定できる。数値欄は Return で確定。FIR はカンマ区切りで1〜64タップを入力する。`Reset` は表示中のチャンネルを初期値に戻し、`Signal` メニューの `Reset All Channels…` は確認のあと6チャンネルすべてを初期値に戻す。`Apply to All` は表示中のチャンネルの値（Gain / Delay / Polarity / FIR Coefficients / Frequency / Amplitude / Initial Phase / All Settings）を全チャンネルへ一度に写す。
4. `Export WAV`（⌘S）を押す。正弦波とインパルスは `WAV Length` に従い、音声ファイルは全フレームを処理する。書き出し開始時点の設定で、48 kHz、6ch float32 WAVを保存する。保存後は画面下部に `Saved <名前>` と `Show in Finder` を出す。ミュート中に書き出すと無音になるので、先に確認シートを出し、`Unmute and Export…` / `Export Silent WAV…` / `Cancel` から選ぶ。
5. `Copy CLI Command`（⌥⌘C、`Edit` メニュー）は、現在の設定を再現する `sixbody-sim` のコマンドをクリップボードにコピーする。既定値と同じ項目は省く。設定が不正なときは使えない。

アプリはファイル出力のみで、オーディオデバイスを開かない。`Telemetry` の `Missing` と `Unsafe` はシミュレーターの異常注入。波形は無音になり、書き出しボタンは無効になる。次のプレビューでは選択中の設定でDSPを初期化するので、`Nominal` に戻すと再計算する。異常は画面下部に文で表示する（例: `Simulated telemetry is missing. …`）。

### 記憶

設定、`WAV Length`、表示長、選択中のチャンネルは UserDefaults（`session.v1`）に保存し、変更の約0.5秒後と終了時に書く。次回起動時は必ずミュートと `Telemetry: Nominal` で復元し、数値はUIの範囲に収める。前回の入力ファイルが無ければ正弦波に戻す。ウィンドウの位置と大きさも記憶する（初回のみ中央に置く）。`--verify-ui` は保存も復元もしない。

### キーボードショートカット

| キー | 操作 |
|---|---|
| ⌘O | Open Audio… |
| ⌘S | Export WAV… |
| ⌥⌘C | Copy CLI Command |
| ⇧⌘M | Mute / Unmute |
| ⌘1〜⌘6 | チャンネル選択（LW1〜RW2） |
| ⌘M | Minimize |
| ⌘0 | SIXBODY ウィンドウを表示 |
| ⌘W | Close Window |
| ⌘Q | Quit |

## ビルドと確認

プロジェクトルートで実行する。

```sh
./app/Packaging/build_app.sh
./build/SIXBODY.app/Contents/MacOS/SIXBODY --verify-ui build/sixbody-ui.png
```

検証モードはウィンドウを表示せず、起動時ミュート、チャンネル設定、CLIコマンドの文字列、64フレームの表示長、異常時ミュート、10フレームのWAV書き出し、生PCMとWAVの読み込み（形式 `wav/6ch/float32` を含む）を確認し、最小ウィンドウサイズのPNGを保存する。アプリのパッケージはローカル起動用のアドホック署名。SwiftUIの画面とC++ DSPは同じバイナリに入り、CLIの別プロセスを起動しない。

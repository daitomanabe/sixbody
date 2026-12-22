# SIXBODY
MacBook Physical Audio Interface / R&D Bundle v0.1

MacBookの6個の内蔵振動板を独立した音響・機械振動アクチュエータとして扱う研究開発。標準6chオーディオデバイスを入口に、音響計測、位相制御、指向性制御、筐体振動、保護を統合する。

現在は C++20 の共通 DSP を使う6chシミュレーターを macOS アプリと CLI で使える。実機調査の第一候補は14インチ M2 Pro/Max（2023年の J414）。14インチ J314 は2021年の M1 Pro/Max。機種ごとの出典、既存保護と実機出力の判定は [上流監査](AUDIT.md) を参照。

## macOS アプリ

macOS 14以降を対象とし、検証済みのビルドは Apple Silicon 用。Swift 6 と macOS SDK がある環境でビルドする。

```sh
./app/Packaging/build_app.sh
open build/SIXBODY.app
```

起動時はミュート。`Unmute` を押すとファイルに書き出す信号を波形で確認できる。左の行でチャンネルを選び、右で周波数、振幅、位相、ゲイン、遅延、極性、FIRを設定する。`Open Audio…`（またはウィンドウへのドロップ）で48 kHz の WAV（1/2/6ch）か6ch float32 LE の生PCMを開き、`Export WAV` で6ch float32 WAVに書き出す。表示長の切り替え、現在の設定を再現する `Copy CLI Command`、ミュートで始まる前回設定の復元もある。詳しい操作とローカルでの検証方法は [macOS アプリ仕様](docs/10_macos_app.md) を参照。

## CLI を試す

CMake 3.20 以上と C++20 対応のコンパイラ・標準ライブラリが必要。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -R '^sixbody\.' --output-on-failure

# 起動時のミュートを確認。すべての peak と rms が 0 になる
./build/sixbody-sim --demo impulse --frames 10

# 6ch のルーティングを確認。各 ch の peak が 0.25 になる
./build/sixbody-sim --demo impulse --unmute --frames 10 --output build/routing.wav

# 6ch の独立した正弦波。1ch に分数遅延、2ch に初期位相を設定
./build/sixbody-sim --demo tones --unmute --delay-samples 1 0.5 --phase-deg 2 90 --output build/tones.wav

# 1ch の周波数と振幅を変える(--demo tones が必要)
./build/sixbody-sim --demo tones --unmute --frequency 1 220 --amplitude 1 0.3 --frames 10

# WAV を入力にする。末尾に input_format=wav/6ch/float32 が付く
./build/sixbody-sim --input build/tones.wav --unmute
```

入力 `--input` は先頭のバイト列で形式を判別する。48 kHz の WAV(整数 16/24/32 bit、float 32/64 bit、1・2・6ch)か、float32 リトルエンディアン6ch インターリーブの生 PCM。1ch は6本すべて、2ch は左を LW1・LW2・LT、右を RT・RW1・RW2 に割り当てる。出力は同じ順序の6ch float32 WAVE。入出力エラー(終了コード `2`)で止まったときは書きかけのファイルを残さない。論理順は `LW1, LW2, LT, RT, RW1, RW2`。`--output` を省くとピークと RMS の集計のみ表示する。シミュレーターはOSのオーディオデバイスを開かない。CLI の詳細は `--help`、処理の契約は [シミュレーター仕様](docs/09_simulator.md) を参照。

## 読む順番
1. docs/01_concept.md：企画と成果物
2. docs/02_architecture.md：システムとAPI
3. docs/03_dsp.md：信号処理と最適化
4. docs/04_measurement.md：計測・評価
5. docs/05_safety.md：保護と実験ゲート
6. docs/06_implementation.md：実装順序と受入条件
7. docs/07_agent_instructions.md：開発エージェント指示
8. docs/08_sources.md：上流資料と確認事項
9. config/interface.example.json：安全側に倒した設定雛形
10. examples：Max / SuperCollider / C++ 利用例（シミュレーション優先）

実機出力に進む条件は [実験ゲート](docs/05_safety.md) を参照。例で使う Max / Ableton / SuperCollider 向け仮想デバイスと OSC サーバーは後続フェーズの設計。

## ライセンス

MIT。全文は [LICENSE](LICENSE) を参照。Copyright (c) 2026 Daito Manabe

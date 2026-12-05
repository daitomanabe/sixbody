# SIXBODY
MacBook Physical Audio Interface / R&D Bundle v0.1

MacBookの6個の内蔵振動板を独立した音響・機械振動アクチュエータとして扱う研究開発。標準6chオーディオデバイスを入口に、音響計測、位相制御、指向性制御、筐体振動、保護を統合する。

現在は C++20 の共通 DSP とファイルベースの6chシミュレーターを使える。実機調査の第一候補は14インチ M2 Pro/Max（2023年の J414）。14インチ J314 は2021年の M1 Pro/Max。機種ごとの出典、既存保護と実機出力の判定は [上流監査](AUDIT.md) を参照。

## シミュレーターを試す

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
```

入力は48 kHz、float32 リトルエンディアン、6ch インターリーブの生 PCM を `--input` で指定する。出力は同じ順序の6ch float32 WAVE。論理順は `LW1, LW2, LT, RT, RW1, RW2`。`--output` を省くとピークと RMS の集計のみ表示する。シミュレーターはOSのオーディオデバイスを開かない。CLI の詳細は `--help`、処理の契約は [シミュレーター仕様](docs/09_simulator.md) を参照。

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

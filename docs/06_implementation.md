# 実装ロードマップと受入条件

| Phase | 実装 | 受入条件 |
|---|---|---|
| 0 | 上流ソースと機種対応の監査 | commit固定、物理ch対応、保護経路、ライセンス確認 |
| 1 | 共通DSP・6ch simulator | 6ch独立ルーティング、クロストークなし（デジタル）、mute既定、単体試験 |
| 2 | Linux安全sink | G0〜G4通過、実機ch対応実測、保護監視、異常時mute |
| 3 | 計測CLI・profile | IR/H/G保存、再現性、校正情報、検証点評価 |
| 4 | 制御DSP | 位相・遅延・振動・指向性、基準比較、保護制約遵守 |
| 5 | macOS virtual device / bridge | 6ch認識、各ch独立PCM、クロック同期、欠落時mute、Linux側保護維持 |
| 6 | Creative toolkit | Max/SC/Ableton/ofからの再生とOSC制御、GUI、ドキュメント |
| 7 | native macOS研究 | 公開/非公開経路の調査結果、実現性判定。未解決でも他Phaseを阻害しない |

## リポジトリ構成案
`dsp/`, `backends/simulator/`, `backends/pipewire/`, `backends/coreaudio/`, `transport/`, `measurement/`, `profiles/`, `gui/`, `plugins/`, `tests/`, `docs/`。CMake + CTest、Linux/macOS CI、Python測定CLI。物理機が不要なテストをCIの標準とする。

## テスト
6ch impulse routing、fractional delay、FIR参照比較、phase/polarity、NaN/Inf、profile欠落、過大信号、テレメトリ欠落、ネットワーク欠落/順序逆転、クロックずれ、プロセス停止、再起動時mute。実機テストは別suiteで明示的に承認。

## 初期性能目標（未検証）
48kHz/float32、128〜256 samplesの処理ブロック、30分のsimulator連続試験でxrunなし。ネットワーク遅延は実測して予算化する。96kHzは対応確認後。物理6chの可否を最優先のGo/No-Goとする。

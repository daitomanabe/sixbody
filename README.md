# SIXBODY
MacBook Physical Audio Interface / R&D Bundle v0.1

MacBookの6個の内蔵振動板を独立した音響・機械振動アクチュエータとして扱う研究開発。標準6chオーディオデバイスを入口に、音響計測、位相制御、指向性制御、筐体振動、保護を統合する。

本バンドルは設計・実装開始用資料であり、動作するドライバや実機検証結果ではない。第一候補は14インチM2 Pro/Max世代（J414/J416等と混同しないよう実機識別子と上流対応表を照合すること）。従来の会話でJ314をM2 Proとした記述は未検証であり、購入判断に使わない。J314を含む機種別設定は上流ソースと実機で再確認する。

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

最初はシミュレーターを動かし、実機出力は安全ゲートの承認まで禁止する。macOS仮想デバイスは物理6chを解放するものではない。Linux実機へのネットワーク接続と、同一macOS機の直接駆動は別の成果物として扱う。

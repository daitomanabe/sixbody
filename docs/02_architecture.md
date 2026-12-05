# 技術仕様・アーキテクチャ

```mermaid
flowchart TD
 A[Max / SC / Ableton / openFrameworks] --> B[6ch virtual device]
 B --> C[Local or network PCM transport]
 C --> D[Realtime DSP: synthesis / phase / FIR / optimization]
 D --> E[Mandatory safety chain]
 E --> F[Verified hardware backend]
 F --> G[Six physical transducers]
 G --> H[Microphones / accelerometers / telemetry]
 H --> I[Measurement and offline optimization]
 I --> D
```

Linux: PipeWire/JACK公開sink → 独自DSP → 既存保護と整合したハードウェアバックエンド。RawSpeakersへの無保護接続は禁止。macOS: AudioServerPlugInによる6ch出力 → 共有メモリ → ユーザー空間ブリッジ → 別のLinux実機。macOS直接駆動は独立した調査課題。シミュレーションは同じDSPとインターフェースを使用する。

## 論理チャンネル
1 LW1、2 LW2、3 LT、4 RT、5 RW1、6 RW2。これは公開APIの規約でありALSAの物理順序ではない。機種別profileに論理→物理の全単射、電気極性、機械方向、帯域、許容値を格納し、未確認なら出力しない。

## データプレーン
内部float32、48 kHzを初期目標（96 kHzはハードウェア対応を確認後）。ブロック128/256 samplesを候補とする。RTスレッドでメモリ確保、ロック、ファイルIO禁止。SPSC ring、パラメータ平滑化、バッファ不足時は安全ミュート。処理順序：入力→合成/ミックス→位相/遅延→FIR/制御行列→帯域制限→保護→出力。保護段の後にゲインやEQを置かない。

## ネットワーク
PCM 6ch float32 interleaved、48kHzで9.216 Mbps（ペイロードのみ）。UDP packetにversion、stream ID、sequence、sample timestamp、frames、channels、formatを持たせる。MTUを超えないパケット長。ジッタバッファ、クロック差推定とASRC、欠落時ランプ付きミュート。制御は信頼できるローカル接続に限定。ネットワーク異常でも受信側保護は独立動作。

## OSC制御案
`/sixbody/ch/1/gain_db`、`/sixbody/ch/1/phase_deg`、`/sixbody/ch/1/delay_samples`、`/sixbody/ch/1/polarity`、`/sixbody/mode`、`/sixbody/mute`、`/sixbody/status`。chは1..6。受信値を検証し安全範囲へ制約。OSCで保護解除・実機armは不可。位相は正弦発振の初期位相と任意信号の分数遅延を区別する。

## モード
SIMULATION（既定）、MEASURE、PLAY、CANCEL、EXCITE、DIRECTIVITY、FAULT。実機モードはローカル承認・検証済みprofileが必要。FAULTは手動確認までラッチ。

## 実装技術
C++20 DSP、PipeWire/ALSA/JACK、AudioServerPlugIn、JUCE GUI/VST3/AU、Python NumPy/SciPy測定、JSON設定、Max SDK、OSC。GUIは各ch波形、保護ゲイン、センサー状態、IR、極座標指向性を表示。

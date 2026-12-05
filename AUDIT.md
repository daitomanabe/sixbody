# SIXBODY 上流監査と実機判定

2026-12-06 時点のソース監査。対象は14インチ MacBook Pro の J314 / J414。ここでいう「確認済み」は出典上で確認した内容を指す。

## 確認済み

| 機種 | モデル識別子 | 製品 ID |
| --- | --- | --- |
| 14インチ MacBook Pro、2021、M1 Pro | MacBookPro18,3 | J314sAP |
| 14インチ MacBook Pro、2021、M1 Max | MacBookPro18,4 | J314cAP |
| 14インチ MacBook Pro、2023、M2 Pro | Mac14,9 | J414sAP |
| 14インチ MacBook Pro、2023、M2 Max | Mac14,5 | J414cAP |
| 16インチ MacBook Pro、2023、M2 Pro / Max | Mac14,10 / Mac14,6 | J416sAP / J416cAP |

対応表の Speakers は Asahi の標準スピーカー経路を指す。[Device List](https://asahilinux.org/docs/hw/devices/device-list/)、[M1 Feature Support](https://asahilinux.org/docs/platform/feature-support/m1/)、[M2 Feature Support](https://asahilinux.org/docs/platform/feature-support/m2/#m2-promaxultra-devices)

- **アンプ**。J414 のデバイスツリーは J314/J316 共通定義を継承し、J314 のオーディオドライバ設定を共用する。共通定義に左右それぞれウーファー2基、ツイーター1基に対応する6個の TI SN012776 コーデックがある。ドライバはスピーカー経路でコーデックごとに1チャンネルを数える。[J414s DTS](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/arch/arm64/boot/dts/apple/t6020-j414s.dts#L35-L43)、[J414c DTS](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/arch/arm64/boot/dts/apple/t6021-j414c.dts#L35-L43)、[継承定義](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/arch/arm64/boot/dts/apple/t602x-j414-j416.dtsi#L12-L18)、[コーデック定義](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/arch/arm64/boot/dts/apple/t600x-j314-j316.dtsi#L268-L349)、[ドライバのチャンネル数](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/sound/soc/apple/macaudio.c#L649-L656)
- **標準DSP**。アプリ側はステレオで、フィルターの出力側が6ch。低域合成とラウドネス補正の後、ツイーターとウーファーで別々の FIR を通る。ウーファー側はさらに圧縮を通し、同じ側の2基へ複製する。WirePlumber はフィルターを配置し、その親の RawSpeakers を隠す。J414 用グラフは J314 のグラフから生成される。[グラフ](https://github.com/AsahiLinux/asahi-audio/blob/f8f20535c9af07fe92ec8fc5f11262fb6671d371/firs/j314/graph.json#L163-L227)、[WirePlumber](https://github.com/AsahiLinux/asahi-audio/blob/f8f20535c9af07fe92ec8fc5f11262fb6671d371/conf/wireplumber.conf#L167-L201)、[Makefile](https://github.com/AsahiLinux/asahi-audio/blob/f8f20535c9af07fe92ec8fc5f11262fb6671d371/Makefile#L20-L33)
- **保護**。カーネルはアンプのゲイン上限、ハイパス、過電流時の設定を持つ。音量制限の解除には制御ロックの所有者と更新期限を確認する。デーモンは電圧・電流のフィードバックで温度モデルを評価し、グループ内で最も厳しいゲインを各メンバーに適用する。J414 のデーモン設定は J314 へのシンボリックリンク。ツイーター群とウーファー群でゲインを共有する。[カーネルの制御](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/sound/soc/apple/macaudio.c#L231-L305)、[アンプの設定](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/sound/soc/apple/macaudio.c#L1241-L1273)、[J314 のグループ設定](https://github.com/AsahiLinux/speakersafetyd/blob/a87e6da5627150edd3ac45c622739c5998ebc3a1/conf/apple/j314.conf#L14-L120)、[J414 のリンク](https://github.com/AsahiLinux/speakersafetyd/blob/a87e6da5627150edd3ac45c622739c5998ebc3a1/conf/apple/j414.conf)、[ゲイン更新](https://github.com/AsahiLinux/speakersafetyd/blob/a87e6da5627150edd3ac45c622739c5998ebc3a1/src/main.rs#L314-L347)、[Asahi Userspace Audio Stack](https://asahilinux.org/docs/sw/audio-userspace/#smart-amp-safety-support)

## ソースからの推定

| SIXBODY 公開順 | 上流グラフ出力 | DTS のコーデック |
| --- | --- | --- |
| 1 LW1 | AUX0 | `speaker_left_woof1` |
| 2 LW2 | AUX4 | `speaker_left_woof2` |
| 3 LT | AUX2 | `speaker_left_tweet` |
| 4 RT | AUX3 | `speaker_right_tweet` |
| 5 RW1 | AUX1 | `speaker_right_woof1` |
| 6 RW2 | AUX5 | `speaker_right_woof2` |

標準グラフのポート名、DTS の左右別 DAI 定義とカーネルの左右インターリーブを対応させた候補。実測前の仮説として記録し、実行用プロファイルには登録しない。DTS にある電流・電圧のセンス番号は再生チャンネル番号とは別の値。 [グラフの出力順](https://github.com/AsahiLinux/asahi-audio/blob/f8f20535c9af07fe92ec8fc5f11262fb6671d371/firs/j314/graph.json#L179-L190)、[DTS の配線](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/arch/arm64/boot/dts/apple/t600x-j314-j316.dtsi#L610-L626)、[カーネルの左右マスク](https://github.com/AsahiLinux/linux/blob/201be96df5654336bdcbe1da2103f193d7a0b940/sound/soc/apple/macaudio.c#L669-L708)

## 未確認と判定

- **Go — ファイルベースの6chシミュレーター**。機種別の設定を使わず、デジタル経路と異常時ミュートを検証する。
- **No-Go — J414/J314 の実機出力**。対象個体の識別子、稼働中の Linux / firmware / DSP の組み合わせ、実効ルーティング、電気極性、機械方向、独立駆動時の変位・総負荷と保護作動が未確認。G0〜G3 の確認と承認後に G4 の単ch計測へ進む。[実験ゲート](docs/05_safety.md)
- **macOS**。Apple が文書化する AudioServerPlugIn は将来の仮想6ch入力の候補。物理6chへの経路は未確認。[Core Audio](https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in)

## ライセンスと依存関係

| 監査対象 | 固定リビジョンと条件 |
| --- | --- |
| asahi-audio | [`f8f20535`](https://github.com/AsahiLinux/asahi-audio/tree/f8f20535c9af07fe92ec8fc5f11262fb6671d371) の README は 4.2 まで MIT、以後のコードは GPLv2 と記載。一部ファイルには `GPL-2.0-or-later` の指定がある。実際に再利用する際には対象ファイルごとに確認する。Linux 標準経路の依存関係は [README の一覧](https://github.com/AsahiLinux/asahi-audio/blob/f8f20535c9af07fe92ec8fc5f11262fb6671d371/README.md#L24-L31) を参照。 |
| speakersafetyd | [`a87e6da5`](https://github.com/AsahiLinux/speakersafetyd/blob/a87e6da5627150edd3ac45c622739c5998ebc3a1/Cargo.toml#L1-L7)、`GPL-2.0-only`。 |
| linux-asahi | [`201be96d`](https://github.com/AsahiLinux/linux/tree/201be96df5654336bdcbe1da2103f193d7a0b940)。確認した機種の DTS は `GPL-2.0+ OR MIT`、`macaudio.c` は `GPL-2.0-only`。 |

SIXBODY のシミュレーターは C++ 標準ライブラリを使用し、上流の実装、IR、保護設定を同梱しない。

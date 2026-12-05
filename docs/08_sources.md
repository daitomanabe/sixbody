# 参考資料・監査対象

以下は会話で挙げた参照先。今回のZIP作成時にはオンラインで再取得・最新版確認を行っていない。実装時にリンク、対象機種、commit、ライセンスを再確認する。

* Asahi Audio: https://github.com/AsahiLinux/asahi-audio
* J314 graph（パス要再確認）: https://github.com/AsahiLinux/asahi-audio/blob/main/firs/j314/graph.json
* Speaker Safety Daemon: https://github.com/AsahiLinux/speakersafetyd
* Audio userspace: https://asahilinux.org/docs/sw/audio-userspace/
* Asahi feature support: https://asahilinux.org/docs/platform/feature-support/
* Apple AudioServerPlugIn: https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
* PipeWire: https://docs.pipewire.org/
* SuperCollider: https://doc.sccode.org/
* Max SDK: https://github.com/Cycling74/max-sdk
* RNBO: https://rnbo.cycling74.com/
* JUCE: https://juce.com/

監査対象：6ch RawSpeakersの存在と物理アンプ対応、既存DSPのクロスオーバー・補正・保護順序、独立駆動時の保護モデル妥当性、対応機種、macOSネイティブ経路。Asahi AudioのGPL等の適用範囲は対象commitごとに確認する。現時点で専用Max/SC/VST製品の不存在を断定しない。

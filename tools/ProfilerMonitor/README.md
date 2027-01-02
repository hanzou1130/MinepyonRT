# MinepyonRT Profiler

Windows用のC++/Win32ネイティブProfiler表示アプリです。スレッド名付きの新しい出力と、旧形式の出力に対応します。

## ビルド・起動

ビルドにはWindows、Visual StudioまたはBuild ToolsのC++ x64ツール、
CMake 3.16以降、Ninja、Windows PowerShellを使用します。
CMakeとNinjaはPATH上のもの、またはRenesas環境のものを使用します。
.NET SDKやNuGetパッケージは不要です。

リポジトリのルートで実行します。

```powershell
.\tools\ProfilerMonitor\build.ps1 -Test
.\build\ProfilerMonitorNative\ProfilerMonitor.exe
```

実機を接続せず、サンプル値で表示を確認する場合:

```powershell
.\build\ProfilerMonitorNative\ProfilerMonitor.exe --demo
```

デモはタイトルと接続状態に明示され、COMポートを開きません。
Visual Studioでは、このディレクトリの`CMakeLists.txt`を開くこともできます。
配布時は生成された`ProfilerMonitor.exe`を使用します。MSVCランタイムは静的にリンクし、
.NET Frameworkには依存しません。

## 接続

1. 既存のシリアルモニターなど、同じCOMポートを使用するアプリを閉じます。
2. RH850 Starter KitのUSBシリアルに対応するCOMポートを選択します。
3. 既定値の`3000000` bpsで`Connect`を押します。

通信設定は8データビット、パリティなし、1ストップビット、フロー制御なしです。
DTR/RTSは無効に設定し、ターゲットへの送信は行いません。
ポートを開く瞬間の信号状態はUSBシリアル機器・ドライバに依存します。

CPU、Idle、スレッド名ごとの使用率を一覧・バーで表示します。
現在のファームウェアは生成順の番号とスレッド名を送信し、旧形式の番号だけのレポートも表示できます。
ログにはProfiler以外の受信行も表示します。
「Log thread load」をOFFにすると、以後のスレッド負荷の行（Thread・Idle・CPU）はログに表示しません（グラフは更新します）。
画面は左がグラフ、右が仮想LCD、下がログです。仮想LCDは縦横にスクロールできます。
仮想LCDは、`Debug_CPrintf`の出力（LCD向けを含む。ANSIのカーソル位置指定で受信）を表示します。この行はログに表示しません。
位置の制限はありません。欄の大きさはWindowに追従し、はみ出した分は表示されません。

## データの扱い

- 生成順のThread行、`Idle`、最後の`CPU`まで揃ってから画面を更新します。
- 接続途中の不完全なレポートや不正な数値を表示値へ反映しません。
- `ThreadMonitor: no elapsed time`はレポート収集状態をリセットします。
- 3秒以上更新がなければ`STALE`を表示します。最終値は最新値として扱わないでください。
- 受信待ち行列は1024行、受信ログは65536文字、1行は4096文字に制限します。
  超過や非ASCIIデータは警告を表示し、行単位で再同期します。
- 受信エラー・切断は画面とログに表示します。ポートを確認して再接続してください。
- Windowsドライバが3 Mbpsの設定に対応している必要があります。
- 使用率はファームウェアのタイマによるスレッド選択時間を表示します。
  割り込みおよびスケジューラの時間は、その時点のスレッドに含まれます。
  計測にはTAUJ3チャネル0を占有します。CPU使用率は100%からIdleを引いた値で、
  Idle中の割り込みはIdleに含まれます。
  旧ファームウェアではTickサンプリングによる値を表示します。

`build.ps1 -Test`は名前付き・旧形式の出力、地域設定に依存しない数値解析、
欠落・不正レポート、16スレッド、分割受信、長すぎる行を検証します。
このテストは画面や実COMポートを開きません。

画面描画と実際のCOMポート通信は、このテストでは検証しません。

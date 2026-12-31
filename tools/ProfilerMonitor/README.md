# MinepyonRT Profiler Monitor

Windows用のProfiler表示アプリです。RH850側の変更は不要です。

## ビルド・起動

Windowsの.NET Framework 4.8以降とWindows PowerShellを使用します。
追加の.NET SDKやNuGetパッケージは不要です。

リポジトリのルートで実行します。

```powershell
.\tools\ProfilerMonitor\build.ps1 -Test
.\build\ProfilerMonitor\ProfilerMonitor.exe
```

実機を接続せず、サンプル値で表示を確認する場合:

```powershell
.\build\ProfilerMonitor\ProfilerMonitor.exe --demo
```

デモはタイトルと接続状態に明示され、COMポートを開きません。
Visual Studioでは.NET Framework 4.8の開発用ターゲットパックを導入した環境で
`ProfilerMonitor.csproj`を開けます。出力先はどちらも`build\ProfilerMonitor`です。
配布時は生成された`ProfilerMonitor.exe`を使用します。配布先にも.NET Framework
4.8以降が必要です。

## 接続

1. 既存のシリアルモニターなど、同じCOMポートを使用するアプリを閉じます。
2. RH850 Starter KitのUSBシリアルに対応するCOMポートを選択します。
3. 既定値の`3000000` bpsで`Connect`を押します。

通信設定は8データビット、パリティなし、1ストップビット、フロー制御なしです。
DTR/RTSによるリセット操作や、ターゲットへの送信は行いません。

CPU、Idle、Thread00以降の使用率を一覧・バーで表示します。
Threadの番号はカーネルへの生成順であり、スレッド名ではありません。
ログにはProfiler以外の受信行も表示します。

## データの扱い

- `Thread00`から連続するThread行、`Idle`、最後の`CPU`まで揃ってから画面を更新します。
- 接続途中の不完全なレポートや不正な数値を表示値へ反映しません。
- `ThreadMonitor: no samples`はレポート収集状態をリセットします。
- 3秒以上更新がなければ`STALE`を表示します。最終値は最新値として扱わないでください。
- 受信待ち行列は1024行、受信ログは65536文字、1行は4096文字に制限します。
  超過や非ASCIIデータは警告を表示し、行単位で再同期します。
- 受信エラー・切断は画面とログに表示します。ポートを確認して再接続してください。
- 使用率はファームウェアのTickサンプリング値をそのまま表示します。
  厳密な実行時間やISRのCPU占有率を測定するアプリではありません。

`build.ps1 -Test`は実際の出力形式、地域設定に依存しない数値解析、
欠落・不正レポート、16スレッド、分割受信、長すぎる行を検証します。
このテストは画面や実COMポートを開きません。

```powershell
.\tools\ProfilerMonitor\build.ps1 -WindowTest
```

上記の追加テストは一時的にデモ画面を開き、表示更新、受信過多、
ログ上限を検証して自動で閉じます。実COMポートは開きません。

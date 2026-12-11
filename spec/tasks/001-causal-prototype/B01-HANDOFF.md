# B01 实施与同包复测

## 集成版本

`0.1.0` 的 B01 已通过 [PR #56](https://github.com/nilesthump/UEgame/pull/56) 合入 `091c901`。受测产品为 `f0a7d2a`。竞争 Director 在绑定被拒后不接管输入或生成角色。灰盒会等本轮七个参与者实际注册、本地输入可用才提交世界就绪回执。分项结论见 [PROD-B01](../../evidence/evidence.md)，共享入口及写入归属见 [B14 接收清单](../../progress/CURRENT.md)。

下列命令使用 ops 的最终归档。先核对包根 `BUILD-IDENTITY.json` 的产品提交，再将报告写入新的本地目录。持续最小化负例的历史结果仅对应旧包。

## 历史候选 b58e07d

目标版本 `0.1.0`。稳定批次与死亡优先、按有序请求身份派发效果、Session 绑定宿主世界分别见 `3755ff4`、`da1af65`、`55c5bdd`。同批结算应拒绝不完整、重复或旧代次事实；解绑后的世界回调不得推进当前轮次。真实宿主回执、对应画面与独立包启动需分别取证。

[PR #53](https://github.com/nilesthump/UEgame/pull/53) 对应产品提交 `b58e07d`，独立验收提交 `df15b96` 随 [PR #54](https://github.com/nilesthump/UEgame/pull/54) 合并为 `48ac4e6`。历史通过范围见[候选 b58e07d 的独立验收](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)。

接手时运行 `git merge-base --is-ancestor b58e07d HEAD` 核对已检出分支是否包含产品候选（退出 0 表示包含，1 表示不包含）。即使包含，也要核对候选之后影响 B01 的差异及[当前检出中的验收记录](../../evidence/evidence.md)。对缺失的实现先明确依赖或选用含该基线的现有工作区；复测新构建须另记构建身份和实测结果。

候选 `b58e07d` 的运行时从游戏视口取得原生窗口，在字幕绘制时核对 Slate 绘制目标、Win32 可见性和最小化状态。窗口失去呈现资格会中断该段计时。恢复后，回执需要同一窗口重新积满该条字幕的阅读时长。可选参数 `-B01TraceTownViewport` 记录帧号、事件采样 UTC、窗口、字幕代号、绘制资格和时长。

## 复测集成候选 f0a7d2a

在本次复测的独立输出目录串行运行同一个 Win64 Development 包。核对包根 BUILD-IDENTITY.json 所列的产品提交，再运行两种窗口回归。运行中隐藏用例应在群众字幕第二次显示后将原 HWND 隐藏七秒，期间无合格绘制和回执。恢复后第一次合格绘制从零开始，群众和教师各获得一次回执。隐藏启动用例继续要求同一窗口恢复可见。保存每次的 window.txt、game.log 和原生报告供复核。

```powershell
$productRoot = 'G:/UEgame/.worktrees/pipelines/ops'
$archive = Join-Path $productRoot 'Deliverables/B01-0.1.0-f0a7d2a'
$fixture = Join-Path $productRoot 'Tests/Bootstrap/Test-HiddenTownStartup.ps1'
$batch = Get-Date -Format yyyyMMdd-HHmmss
& $fixture -Archive $archive -ReportDirectory ".build/runtime-hide-$batch" -DuringDialogue
& $fixture -Archive $archive -ReportDirectory ".build/startup-hide-$batch"
```

十一项正常窗口回归使用下列入口。核对 D3D12、逐项报告和本轮新生成的截图。

```powershell
$ErrorActionPreference = 'Stop'
$candidateExe = 'G:/UEgame/.worktrees/pipelines/ops/Deliverables/B01-0.1.0-f0a7d2a/Windows/UEgame/Binaries/Win64/UEgame.exe'
$reportRoot = Join-Path $PWD ('.build/b01-viewport-receive-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $reportRoot -ErrorAction Stop | Out-Null
$cases = @(
    @{ Name='magic'; Test='UEgame.WorldScenario.B01.MagicTownDialogue'; Flags=@('-B01RescueGraybox') },
    @{ Name='mixed'; Test='UEgame.WorldScenario.B01.MixedTownDialogue'; Flags=@('-B01RescueGraybox') },
    @{ Name='town-dialogue'; Test='UEgame.WorldScenario.B01.TownDialogue'; Flags=@('-B01RescueGraybox') },
    @{ Name='revisit'; Test='UEgame.WorldScenario.B01.Revisit'; Flags=@('-B01RescueGraybox') },
    @{ Name='rescue-success'; Test='UEgame.WorldScenario.B01.RescueSuccess'; Flags=@('-B01RescueGraybox') },
    @{ Name='rescue-teardown'; Test='UEgame.WorldScenario.B01.RescueTeardown'; Flags=@('-B01AftermathGraybox','-B01DraftTextPreview') },
    @{ Name='delayed-ready'; Test='UEgame.WorldScenario.B01.DelayedReadiness'; Flags=@('-B01AftermathGraybox') },
    @{ Name='lifecycle'; Test='UEgame.WorldScenario.B01.Lifecycle'; Flags=@('-B01AftermathGraybox','-B01DraftTextPreview') },
    @{ Name='default'; Test='UEgame.WorldScenario.B01.Bootstrap'; Flags=@() },
    @{ Name='aftermath'; Test='UEgame.WorldScenario.B01.Aftermath'; Flags=@('-B01AftermathGraybox','-B01DraftTextPreview') },
    @{ Name='text-source'; Test='UEgame.B01.DraftTextSource'; Flags=@() }
)
foreach ($case in $cases) {
    $caseReport = Join-Path $reportRoot $case.Name
    $runArgs = @('-windowed','-ResX=1280','-ResY=720','-unattended','-d3d12') + $case.Flags + @(
        ('-ExecCmds="Automation RunTests ' + $case.Test + ';Quit"'),
        '-TestExit="Automation Test Queue Empty"',
        ('-ReportExportPath="' + $caseReport + '"'),
        ('-abslog="' + $caseReport + '.log"')
    )
    $process = Start-Process -FilePath $candidateExe -ArgumentList $runArgs -WindowStyle Normal -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw ('Process failed: ' + $case.Name) }
    Write-Output ('ProcessExit=' + $process.ExitCode + '; Case=' + $case.Name)
    $report = Get-Content (Join-Path $caseReport 'index.json') -Raw | ConvertFrom-Json
    if (@($report.tests).Count -ne 1 -or $report.tests[0].fullTestPath -ne $case.Test -or $report.tests[0].state -ne 'Success') { throw ('Unexpected case: ' + $case.Name) }
    if ($report.succeeded -ne 1 -or $report.failed -ne 0 -or $report.notRun -ne 0 -or $report.inProcess -ne 0 -or $report.succeededWithWarnings -ne 0) {
        throw ('Report requires investigation: ' + $case.Name)
    }
    if ($report.tests[0].errors -ne 0 -or $report.tests[0].warnings -ne 0 -or !(Select-String -LiteralPath ($caseReport + '.log') -SimpleMatch 'TEST COMPLETE. EXIT CODE: 0')) { throw ('Inspect native logs: ' + $case.Name) }
    if (!(Select-String -LiteralPath ($caseReport + '.log') -Pattern 'LogRHI: Loading RHI module D3D12RHI')) { throw ('Missing D3D12 evidence: ' + $case.Name) }
    if ((Get-Item -LiteralPath (Join-Path $caseReport 'index.html') -ErrorAction Stop).Length -eq 0) { throw ('Empty HTML report: ' + $case.Name) }
    if (!(Select-String -LiteralPath ($caseReport + '.log') -SimpleMatch 'Successfully wrote html results file!')) { throw ('Missing HTML export confirmation: ' + $case.Name) }
    Write-Output ('Passed=' + $case.Test)
}
```

## 该历史候选的覆盖边界

保留持续最小化的负例，核对无业务回执及预期超时，不以该负例替代正常窗口成功用例。完整战斗、导航、环境后果、世界卸载与恢复仍待实现或验证。正式文本、同步语音、实物输入、输入到画面实际呈现小于 50 ms 和本人体验各需独立证据。对 `#51` 旧包的异常没有经证实的历史根因。早期启动、救援、回访、字幕回执和窗口诊断的逐批记录保留于[迁移前的技术开发记录](https://github.com/nilesthump/UEgame/blob/07c7ece/spec/pipelines/tech/CURRENT.md)和[原交接文档](https://github.com/nilesthump/UEgame/blob/07c7ece/spec/pipelines/tech/TEST-HANDOFF-0.1.0.md)。

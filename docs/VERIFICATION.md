# 验证记录 · TableMod

## 1.1.0 发布验证

使用 MSVC v143 和 Windows SDK 10.0.26100.0 重新构建 Release x64。版本资源为 1.1.0，程序类型为 Windows GUI。

| 检查 | 结果 |
| --- | --- |
| 模型与存储测试 | 103 项通过 |
| 界面冒烟与调度测试 | 116 项通过 |
| 从 ZIP 解压后启动 | 创建桌面挂件，以隔离目录写入状态，正常退出 |
| ZIP 内容 | 仅含一个 `TableMod.exe`，与本地 Release 构建的 SHA-256 一致 |

| 发布文件 | SHA-256 |
| --- | --- |
| `TableMod.exe` | `144DD8E3C330CB55B8D006C5AFCDD875FC4D331948A90620A395B71FC51B7176` |
| `TableMod-v1.1.0-win-x64.zip` | `3B57C493B4BAA25EE788F3314E021030F09708E8E53280BEAADD8CFFE35141E7` |

## 历史记录 · 恢复原始字体与检查开机自启

当时构建的 `TableMod.exe` 为 481,280 字节，SHA-256 为 `562CAD33911B5F137977AE7C5FE7A21E96D4246ADB1E41CFD0D24E876CB14CD7`。

- 应用字体恢复为 Microsoft YaHei UI，保留 TableMod 名称和[编辑页](screenshots/editor.png)分栏标签。最窄挂件宽 320 像素时可完整显示 TableMod。
- 116 项界面与调度检查、103 项模型与存储检查通过。自启测试使用 [RegLoadAppKeyW](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-regloadappkeyw) 加载测试目录内的独立注册表文件。测试覆盖开关、带引号的程序路径、错误值类型、其他副本、保存及重新启动应用。
- 只读参数 `--check-autostart-access` 检查本进程能否访问用户的启动项。测试环境下正式版返回 Windows 错误 5，当前用户的实际启动项没有改动。未注销或重启 Windows。

## 历史记录 · 字体和名称更新

当时构建的 `TableMod.exe` 为 475,136 字节，SHA-256 为 `58E80A0CBF54DEBDAA2DE4CB508B4EF96651A80B41FF0D048210D7F4C44EF47F`。

- 产品名及应用窗口名称已统一为 TableMod。中文使用宋体，英文标识和数字时钟使用 Segoe UI。系统标题栏和托盘提示保留 Windows 的字体。
- 107 项界面和调度检查通过。检查覆盖窗口标题、控件字体、菜单、确认框和标签绘制位置。[新建提醒截图](screenshots/editor.png) 中的“重复”和“提前提醒”分别位于两个下拉框上方。
- 测试进程退出后仍出现下文记录的写入提示。独立测试目录中的设置文件可正常回读。

## 挂件外观更新时的记录

Windows 11 x64、96 DPI，当时 Release 构建的 `TableMod.exe` 为 467,968 字节，SHA-256 为 `F7204B45B6EDCD74BAD2291EDC45184DF552167FBBF871C0FF86D5A965699AD1`。

- 模型和存储测试通过 103 项，覆盖旧配置兼容、外观字段往返和异常值回退。
- 窗口与调度测试通过 85 项，覆盖[外观设置](screenshots/appearance.png)、取消与重置、键盘保存、圆角裁切、RGB 像素、屏幕边界和重启恢复。测试进程退出时另有一条写入提示，提示文本见该进程加载的 PicFace64.dll。退出后重新读取数据文件成功。
- 在隔离目录启动发布版并保存宽 442、高 358、圆角半径 36、RGB（10，120，230）。退出并重新运行后，实测窗口为 442 × 358，配置文件中六个数值均与输入一致。两次进程都正常退出，未出现该写入提示。

## 以下为更新前的验证记录

验证日期：2026-12-19（Asia/Shanghai）  
环境：Windows 11 x64（NT 10.0.26300）、96 DPI、MSVC 14.44、Windows SDK 10.0.26100.0。

当时构建的发布文件为 `dist/TableMod.exe`。

- 大小：**430,080 字节**
- SHA-256：`A19A457C12F9C2AE01B3CF449377D444CC647B1B86461306B10A0FB0935D5B0A`
- 版本资源：1.0.0，产品名「桌畔提醒」
- 已检查内嵌清单：`asInvoker`、PerMonitorV2、longPathAware、Common Controls v6

## 1. 模型与存储测试

命令（在 MSVC x64 开发者环境中）：

```powershell
cl /nologo /utf-8 /std:c++20 /EHsc /W4 /DUNICODE /D_UNICODE `
   tests\model_tests.cpp src\model.cpp src\storage.cpp `
   /Fe:build\tests\model_tests.exe /Fo:build\tests\ /link ole32.lib user32.lib
.\build\tests\model_tests.exe
```

结果：**95 passed, 0 failed**。

覆盖内容：

- 本地时间与 epoch 双向转换、中文日期显示、提前量文案、倒计时文案。
- 每天、工作日（跳过周末）、每周、每月（含 31 日跨过没有 31 日的月份）、闰年 2 月 29 日。
- 完成后推进周期、过期周期自动推进、早于目标完成仍进入下一周期。
- JSON UTF-8 往返（引号、反斜杠、换行、制表符、emoji 代理对）。
- 数据文件 BOM、未知字段、非法 JSON 拒绝、整数溢出/小数拒绝。
- 原子保存、`.bak` 备份、主文件损坏时从备份恢复、无主文件时从备份恢复。

## 2. GUI 冒烟与调度状态机测试

测试程序：[`tests/ui_smoke.cpp`](../tests/ui_smoke.cpp) + [`tests/UiTests.vcxproj`](../tests/UiTests.vcxproj)。

它在同一进程内创建**真实的** Win32 窗口、调用真实窗口过程，并通过 `PrintWindow(PW_CLIENTONLY | PW_RENDERFULLCONTENT)` 生成客户区截图；并非模拟截图。测试使用 `--data-dir` 对应的临时数据目录，不读写正式 `%APPDATA%\TableMod`。

命令：

```powershell
& $msbuild '.\tests\UiTests.vcxproj' /m /nologo /p:Configuration=Release /p:Platform=x64
& '.\build\tests\UiSmoke.exe' "$PWD\build\ui-test-data" "$PWD\build\snapshots"
```

结果：**52 checks, 0 failed**。

通过的检查包括：

- 空挂件启动可见，尺寸 400×308；添加 5 条提醒后挂件尺寸 400×476（显示最近 4 条，底边锚定不越界）。
- 管理页打开并生成 900×650 客户区截图；点击「新建提醒」按钮后编辑窗口出现。
- 在真实编辑控件输入标题，**Tab** 从标题移动到日期选择器，**Enter** 保存并关闭编辑窗口；新提醒写入内存状态。
- 在编辑器中点击「保存」的路径、日期/时间选择器读取、预览计算。
- 弹窗在提前量到达时出现；通过**真实点击坐标**触发「稍后 10 分钟」按钮，核对 `snoozeUntil` 约等于当前 +600 秒、绑定当前周期；快进 snooze 后再次弹出；通过真实点击「完成」按钮，核对弹窗隐藏、一次性提醒进入已完成。
- 重复提醒完成后保留为待提醒，并恰好推进一个周期。
- 点击管理页的「已完成」/「待提醒」标签，点击底部「提示音」开关并恢复。
- 首条弹窗显示后下一条保留在队列，关闭首条后第二条出现，队列最终清空。
- 提前量触发、同一周期不重复弹窗、仅关闭不完成不重复打扰、逾期一次性补提醒、24 小时内重复补提醒、超过 24 小时错失周期跳过并推进、重复提醒自动推进、恢复已完成提醒等状态机分支。

生成的客户区截图位于本地 `build/snapshots`，其中用于展示的副本位于 [`docs/screenshots`](screenshots)。

## 3. 真实 exe 探针

脚本位于 [`tools/live_probe.ps1`](../tools/live_probe.ps1)。

命令：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\live_probe.ps1 -IdleSeconds 65
```

本次输出（节选）：

```text
APP pid=32596 exited=False session=1
TableMod.Widget        True 1496,700,1896,1008
TableMod.Controller    False 0,0,136,39         TableMod.Controller

IDLE_START workingSetMB=20.55 privateMB=3.49 threads=11 handles=264 cpuSeconds=0.046875
IDLE_END seconds=65 workingSetMB=20.54 privateMB=3.38 threads=7 handles=265 cpuUsedSeconds=0 avgCpuPercent=0
CPU_TOTAL=0.046875

SECOND_INSTANCE exited=True
TableMod.Widget        True 1496,700,1896,1008
TableMod.Manager       True 502,171,1418,860   桌畔提醒 · 提醒管理
TableMod.Controller    False 0,0,136,39         TableMod.Controller

CLOSE posted=True exited=True
STATE_EXISTS=True STATE_LENGTH=232
STDOUT=[] STDERR=[]
AUTOSTART_VALUE_PRESENT=False
```

说明：

- 工作集 = 进程 Working Set；私有内存 = Private Bytes。
- 65 秒窗口期间 CPU 时间增量在 15.625 ms 计时分辨率下为 0 秒；启动后总 CPU 不到 0.05 秒。
- 真实 exe 窗口在 1920×1080、任务栏工作区下：挂件 400×308，位于 (1496, 700)；管理页 916×689 外框，位于 (502, 171)。
- 第二次启动同一 exe 时第二个进程退出，并由已有实例打开管理窗口（单实例交接）。
- 向隐藏控制窗口发送 `WM_CLOSE` 后，进程走正常收尾流程退出，托盘图标移除、状态文件保存。
- 探针输出为空的标准输出/错误流（GUI 子系统正常）。
- 探针在启动前移除了 `--data-dir` 测试目录中的旧状态文件，使用隔离数据目录；没有写入正式用户数据。

## 4. 数据目录回退回归测试（修复「无法创建数据目录」启动失败）

### 问题与原因

用户从交付文件入口启动时看到过：

```text
无法创建数据目录：%APPDATA%\TableMod
```

复现检查显示，该受限会话无法写入 `%APPDATA%` 与 `%LOCALAPPDATA%`。旧版 `App::Initialize` 在创建默认数据目录失败时直接退出。

### 修复

- 数据目录选择不再只尝试 Roaming AppData：
  - `--data-dir` 显式指定时只使用指定位置；
  - 否则按 `%APPDATA%\TableMod` → `%LOCALAPPDATA%\TableMod` → `exe 同目录\TableModData` → `%TEMP%\TableMod` 的顺序寻找；
  - **已有** `state.json` 或 `.bak` 的目录优先沿用（即使它是后备目录），避免下次从普通桌面会话启动时出现“数据消失”；
  - 没有已有数据时选择第一个真正可写的目录；写入权不是只看属性，而是真实创建并写入一个临时测试文件后删除；
  - 检测到已有数据但目录不可写时明确报错，不改用空目录启动；
  - 所有候选都失败时，错误信息列出每个路径和失败原因。
- 托盘/挂件右键菜单新增「打开数据文件夹」，方便确认实际数据位置。

### 回归结果

脚本位于 [`tools/fallback_probe.ps1`](../tools/fallback_probe.ps1)。

该探针只在 Roaming AppData 确实不可写的受限会话中运行（普通会话会直接跳过，不会启动 exe 或污染正式数据）。它把 exe 复制到 `build\fallback-test\TableMod.exe`，**不带 `--data-dir` 参数**启动，然后核对：

```text
SETUP Roaming AppData is denied as expected: Access to the path 'TableModRoamProbe_983a60' is denied.
APP pid=21364 exited=False
WINDOW TableMod.Widget vis=True rect=1496,700,1896,1008
WINDOW TableMod.Controller vis=False rect=0,0,136,39
PASS  widget window exists
PASS  exe-side fallback TableModData\state.json exists
PASS  closed cleanly after fallback startup
PASS  Roaming AppData was not modified
PASS  second launch reuses the fallback data directory
PASS  fallback state.json is preserved across launch
PASS  second fallback launch closed cleanly
CLEAN removed build\fallback-test
Fallback probe: PASS
```

**7 项检查全部通过**。在该受限会话中，修复后的程序不带参数启动会将数据写入程序旁的 `TableModData\state.json`。后续启动会优先沿用可写的现有数据目录。

## 5. 开机自启测试（未完成端到端验证）

`tools/live_probe.ps1 -TestAutoStart` 会发送 `WM_COMMAND 106` 切换开机自启开关，检查
`HKCU\Software\Microsoft\Windows\CurrentVersion\Run\TableMod` 是否出现且指向 exe，再次发送后确认移除。

本次交付测试会话中，真实 exe 进程写入该注册表键时被系统以「拒绝访问」拦截，应用按设计弹出中文提示（标题「桌畔提醒」，内容包含「无法打开开机启动设置：拒绝访问。」），随后仍能正常响应关闭与保存。为避免影响系统设置，测试会话没有强行改动真实启动项。

因此：

- 开机自启的界面入口、错误提示、状态恢复路径已检查；**成功写入/移除 `Run` 值没有在本次受控会话中得到端到端验证**。
- 在普通用户桌面会话中，可直接在管理页切换，或执行 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\live_probe.ps1 -IdleSeconds 5 -TestAutoStart` 验证；脚本会在结束时清除自己创建的测试启动项。
- 如果用户策略或安全软件禁止向 `Run` 写入，应用会显示中文错误提示，不会崩溃。

## 6. 其它已做检查

- Release x64 / MSVC `/W4` 构建成功；`dist/TableMod.exe` 为独立静态 CRT 可执行文件，无额外 DLL 或运行时依赖。
- 内嵌清单通过 `mt.exe -inputresource:dist\TableMod.exe;#1` 提取核对。
- 界面验证使用上述窗口过程测试、截图与实际 exe 探针。

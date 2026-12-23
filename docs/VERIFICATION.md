# 验证记录 · 桌畔提醒 1.0.0

验证日期：2026-12-19（Asia/Shanghai）  
环境：Windows 11 x64（NT 10.0.26300）、96 DPI、MSVC 14.44、Windows SDK 10.0.26100.0。

发布文件：[`dist/TableMod.exe`](../dist/TableMod.exe)

- 大小：**422,912 字节**
- SHA-256：`A20F94A4569536DE21FCC7DEE049E4B1764C56F7780FA16D4869228914E10249`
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

测试输出存档：[`docs/logs/model-tests.log`](logs/model-tests.log)。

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

测试输出存档：[`docs/logs/ui-smoke.log`](logs/ui-smoke.log)。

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

生成的客户区截图位于 [`build/snapshots`](../build/snapshots)，其中用于展示的副本位于 [`docs/screenshots`](screenshots)。

## 3. 真实 exe 探针

脚本：[`tools/live_probe.ps1`](../tools/live_probe.ps1)  
日志：[`docs/logs/live-probe.log`](logs/live-probe.log)。

命令：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\live_probe.ps1 -IdleSeconds 65
```

本次输出（节选）：

```text
APP pid=38080 exited=False session=1
TableMod.Widget        True 1496,700,1896,1008
TableMod.Controller    False 0,0,136,39         TableMod.Controller

IDLE_START workingSetMB=20.48 privateMB=3.35 threads=11 handles=264 cpuSeconds=0.046875
IDLE_END seconds=65 workingSetMB=20.45 privateMB=3.25 threads=7 handles=265 cpuUsedSeconds=0.0156 avgCpuPercent=0.024
CPU_TOTAL=0.0625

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
- 65 秒窗口期间 CPU 仅使用 0.0156 秒，约单核 0.024%；退出时总 CPU 0.0625 秒。
- 真实 exe 窗口在 1920×1080、任务栏工作区下：挂件 400×308，位于 (1496, 700)；管理页 916×689 外框，位于 (502, 171)。
- 第二次启动同一 exe 时第二个进程退出，并由已有实例打开管理窗口（单实例交接）。
- 向隐藏控制窗口发送 `WM_CLOSE` 后，进程走正常收尾流程退出，托盘图标移除、状态文件保存。
- 探针输出为空的标准输出/错误流（GUI 子系统正常）。
- 探针在启动前移除了 `--data-dir` 测试目录中的旧状态文件，使用隔离数据目录；没有写入正式用户数据。

## 4. 开机自启测试（未完成端到端验证）

`tools/live_probe.ps1 -TestAutoStart` 会发送 `WM_COMMAND 106` 切换开机自启开关，检查
`HKCU\Software\Microsoft\Windows\CurrentVersion\Run\TableMod` 是否出现且指向 exe，再次发送后确认移除。

本次交付测试会话中，真实 exe 进程写入该注册表键时被系统以「拒绝访问」拦截，应用按设计弹出中文提示（标题「桌畔提醒」，内容包含「无法打开开机启动设置：拒绝访问。」），随后仍能正常响应关闭与保存。为避免影响系统设置，测试会话没有强行改动真实启动项。

因此：

- 开机自启的界面入口、错误提示、状态恢复路径已检查；**成功写入/移除 `Run` 值没有在本次受控会话中得到端到端验证**。
- 在普通用户桌面会话中，可直接在管理页切换，或执行 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\live_probe.ps1 -IdleSeconds 5 -TestAutoStart` 验证；脚本会在结束时清除自己创建的测试启动项。
- 如果用户策略或安全软件禁止向 `Run` 写入，应用会显示中文错误提示，不会崩溃。

## 5. 其它已做检查

- Release x64 / MSVC `/W4` 构建成功；`dist/TableMod.exe` 为独立静态 CRT 可执行文件，无额外 DLL 或运行时依赖。
- 内嵌清单通过 `mt.exe -inputresource:dist\TableMod.exe;#1` 提取核对。
- 未在普通交互式桌面上通过 CUA 做人工操作验证：交付会话对桌面应用的 Computer Use 授权请求在时限内未获响应（APP_ACCESS_TIMED_OUT），因此改用上述进程内真实窗口过程测试、截图与实际 exe 探针完成验证。

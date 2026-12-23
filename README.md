# TableMod

一个面向 **Windows 11** 的原生低消耗桌面提醒事项应用：桌面挂件常驻显示目标日期、事项与倒计时，并可按选择的提前量弹出提醒。使用 C++20 / Win32 编写，单文件 exe、无需安装、无 Electron / WebView / .NET 运行时，完全离线运行。

当前版本：**1.1.0**

![桌面挂件](docs/screenshots/widget.png)

## 快速开始

1. 从 [GitHub Releases](https://github.com/Lrq1368299079/TableMod-OpenSource/releases/latest) 下载 Windows x64 便携包，解压后双击 `TableMod.exe`，无需安装。
2. 默认在桌面右下角出现挂件，托盘显示「TableMod」图标。
3. 点击挂件的 **＋ 新建** 或 **新建第一条提醒**，填写事项、目标日期与时间、重复周期、提前提醒量即可。
4. 关闭管理窗口后挂件仍会运行。要彻底退出，请使用托盘或挂件右键菜单里的 **退出 TableMod**。

> 未签名的本地构建 exe 可能触发 Windows SmartScreen 首次提示，这是 Windows 对未知发布者的常规提示。应用不需要管理员权限，不联网，仅写入本地数据目录（默认 `%APPDATA%\TableMod`；不可写时自动回退）与（可选）当前用户开机启动项。

## 挂件外观

点击挂件顶栏的 **外观**，或从管理窗口底部、挂件右键菜单、托盘右键菜单打开 **外观设置**。右侧实时预览挂件，点击 **保存设置** 或按 Enter 应用。按 Esc 或点击 **取消** 放弃修改。

![挂件外观设置](docs/screenshots/appearance.png)

| 选项 | 可调范围 | 默认值 |
| --- | --- | --- |
| 宽度 | 320–1000 px | 400 px |
| 高度 | 取消勾选 **自动高度** 后可输入 248–1000 px | 随提醒数量调整 |
| 圆角半径 | 0–64 px，0 为直角 | 18 px |
| 背景颜色 | R、G、B 分别输入 0–255，或拖动滑块 | RGB（245，241，233） |

尺寸会跟随 Windows 显示缩放。挂件超出屏幕工作区时会暂时缩小，保留设定值。点击 **恢复默认** 后再保存，只会重置挂件外观。提醒内容、管理窗口和提醒弹窗保持原样。

## 界面预览

| 管理提醒 | 新建 / 编辑提醒 |
| --- | --- |
| ![管理提醒](docs/screenshots/manager.png) | ![编辑提醒](docs/screenshots/editor.png) |

| 到点前弹窗 | 已完成列表 |
| --- | --- |
| ![提醒弹窗](docs/screenshots/popup.png) | ![已完成](docs/screenshots/manager-completed.png) |

| 空挂件 |
| --- |
| ![空挂件](docs/screenshots/widget-empty.png) |

## 功能

- **桌面常驻挂件**
  - 默认位于主显示器右下角、始终置顶，可拖动；位置自动保存。
  - 显示当前时间、日期、待提醒事项、目标日期和时间、倒计时、重复周期和提前提醒量。
  - 「置顶」切换桌面挂件与普通窗口的层级；「管理全部」打开完整列表。
  - 单击某条事项可直接打开编辑窗口。
  - 左键按住空白处拖动挂件；右键弹出通用菜单（新建、管理、显示/置顶/提示音/开机自启、打开数据文件夹、退出）。
- **提醒事项**
  - 标题（必填，最多 100 字）、备注（可选，最多 500 字）、目标日期与时间。
  - 重复周期：不重复、每天、工作日、每周、每月。
  - **提前提醒量**：到点提醒、提前 5 / 15 / 30 分钟、提前 1 / 2 小时、提前 1 天。
  - 编辑页实时预览「将在何时提醒、还有多久、是否保存后立即提醒」。
  - 重复提醒会在非重复日自动跳过：工作日跳过周末；每月 31 日的提醒在没有 31 日的月份自动顺延到下一个有 31 日的月份。
  - 新提醒可暂时保留在「已完成」中，支持 **恢复** 与 **删除**（删除有确认）。
- **提醒弹窗**
  - 在目标时间前所选提前量对应的时刻弹出；不抢键盘焦点。
  - 显示目标时间、倒计时、重复周期、备注。
  - 按钮：**知道了**（仅关闭本次提示）、**稍后 10 分钟**、**完成**。
  - 同一时刻多个提醒会排队逐个弹出。
  - 重复提醒完成后自动推进一个周期；一次性提醒完成后进入「已完成」。
  - 错过的提醒：一次性提醒会补弹一次并在挂件上标记逾期；重复提醒在 24 小时内补弹，超过 24 小时直接推进到下一次，避免堆积过期提醒。
- **系统集成**
  - 托盘图标：左键打开管理；右键菜单提供打开、新建、显示挂件、置顶、提示音、开机自启、打开数据文件夹、退出。
  - 单实例：第二次启动会把已有实例的管理窗口调到前景后退出。
  - 在管理页左下角或右键菜单切换 **开机自启**。启用后，当前用户登录 Windows 时会启动 TableMod。程序通过 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 中的 `TableMod` 值记录带引号的完整路径。普通启动仅在原设置已开启且旧的本地程序路径失效时修复路径，保留仍可用的其他副本。
  - 提示音：使用系统提示音；可在管理页左下角或右键菜单关闭。
  - 监听系统时间变更与休眠恢复（`WM_TIMECHANGE` / `WM_POWERBROADCAST`），恢复后立即重新核对到期提醒。
  - 托盘图标在资源管理器重启后自动恢复（`TaskbarCreated`）。

## 低消耗设计

- C++20 / Win32 / GDI+，静态链接 C 运行时，单个 exe 文件。不依赖 .NET、WebView2、Electron 或网络。
- 没有常驻轮询循环：控制器以 **单次定时器** 唤醒，唤醒时间取「下一个提醒触发点 / 稍后提醒到点 / 重复周期推进点 / 下一分钟边界」的最小值，上限 60 秒；空闲时大约每分钟只醒来一次。
- 不使用逐帧动画；弹窗、挂件、管理页和编辑页只在数据变化、鼠标悬停或分钟边界时重绘。
- 弹窗仅在需要时创建；不驻留多余的渲染进程或 WebView 进程。
- 以下为添加外观设置前的 Windows 11、96 DPI 空闲采样记录。

| 指标 | 实测 |
| --- | --- |
| 工作集（Working Set） | 约 **20.5 MB** |
| 私有内存（Private Bytes） | 约 **3.4 MB** |
| 稳定空闲线程数 | 7（刚启动约 3 秒时 11） |
| 连续 65 秒 CPU 时间增量 | **0 秒**（计时分辨率下未增长；约单核 0%） |
| 启动后总 CPU 时间 | 约 0.047 秒 |

> 资源占用随 Windows 版本、DPI、主题、字体与是否有弹窗/管理页打开而变化；以上仅为本次测试机的采样值。

## 数据与隐私

- 数据位置：默认 `%APPDATA%\TableMod\state.json`（UTF-8 JSON，包含提醒与设置）。可在托盘或挂件右键菜单选择 **打开数据文件夹** 直接查看。
- **启动时的数据目录选择**（`--data-dir` 显式指定时只使用指定位置）：
  1. 依次检查 `%APPDATA%\TableMod`、`%LOCALAPPDATA%\TableMod`、exe 同目录的 `TableModData`、`%TEMP%\TableMod`；其中**已经存在 `state.json` 或 `.bak` 的目录优先沿用**，避免同一份提醒因启动环境不同而被分到两处。
  2. 若没有已有数据，则按上述顺序选择第一个真正可写的目录：实际创建目录并写入、删除一个临时测试文件验证权限。
  3. 如果检测到已有提醒数据但所在目录当前不可写，程序会明确报错而不是改用空目录启动，避免提醒“消失”或被分成多份。
  4. 全部候选目录都不可写时，错误提示会列出每个尝试过的路径及失败原因。
- 写入采用「临时文件 + 原子替换」，并在上一次有效文件上保留 `state.json.bak`；主文件损坏时会尝试自动从 `.bak` 恢复。
- 若主文件不可解析，会保留为 `state.corrupt.json` 并通过提示告知，不会静默覆盖。
- 应用无网络代码、无遥测、无云同步；所有目标事项与备注只保存在本机。
- 删除提醒前会弹出确认；卸载/清除数据只需退出应用后删除实际使用的数据文件夹（用右键菜单 **打开数据文件夹** 可定位它）。

## 构建

环境：Windows 11 x64、Visual Studio 2022 Build Tools（MSVC v143 / 工具集 14.44）、Windows SDK 10.0.26100.0。

```powershell
$msbuild = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe'
& $msbuild '.\TableMod.sln' /m /nologo /p:Configuration=Release /p:Platform=x64
```

构建产物输出到 `dist/TableMod.exe`。工程仅提供 `Release|x64` 配置。

命令行参数（也用于测试）：

- `--data-dir <路径>`：使用指定的数据目录，不读写 `%APPDATA%\TableMod`。
- `--manager`：启动后立即打开管理窗口。
- `--check-autostart-access` 只检查本程序对当前用户启动项的访问权限，不打开窗口或修改数据。

## 测试与验证

| 测试 | 结果 | 说明 |
| --- | --- | --- |
| 模型 / 存储测试 | **103 通过，0 失败** | 日期和重复规则、外观读写、旧版配置兼容、越界处理、原子保存与备份恢复 |
| GUI 冒烟 / 调度状态机测试 | **116 通过，0 失败** | 微软雅黑 UI、标签位置、菜单与确认框、挂件外观、自启开关、保存和重启、提醒编辑与调度 |
| 实际 exe 探针（65 秒空闲） | 通过 | 真实 exe 启动、挂件窗口可见、资源占用采样、第二次启动交接并打开管理页、正常关闭、数据落盘 |
| 数据目录回退回归测试 | **7 通过，0 失败** | 在 Roaming AppData 不可写的会话中不带参数启动 exe 副本：挂件正常出现，自动使用 exe 旁的 `TableModData\state.json`；第二次启动继续沿用；关闭后正常退出，未改动 AppData |
| 开机自启 | **独立注册表测试通过** | 测试环境中正式版访问系统启动项时返回拒绝访问，未进行真实登录测试 |

更完整的日志与截图说明见 [`docs/VERIFICATION.md`](docs/VERIFICATION.md)。

### 测试命令

```powershell
# 1) 构建 GUI 冒烟测试
& $msbuild '.\tests\UiTests.vcxproj' /m /nologo /p:Configuration=Release /p:Platform=x64
& '.\build\tests\UiSmoke.exe' "$PWD\build\ui-test-data" "$PWD\build\snapshots"

# 2) 测试结束后，用 Visual Studio 的开发者命令提示符编译并运行模型测试
cl /nologo /utf-8 /std:c++20 /EHsc /W4 /DUNICODE /D_UNICODE `
   tests\model_tests.cpp src\model.cpp src\storage.cpp `
   /Fe:build\tests\model_tests.exe /Fo:build\tests\ /link ole32.lib user32.lib
.\build\tests\model_tests.exe

# 3) 实际 exe 探针（会短暂启动真实 app 并采样 65 秒）
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\live_probe.ps1 -IdleSeconds 65

# 4) 数据目录回退回归测试（仅在 AppData 不可写的受限会话中实际运行；普通会话会直接跳过）
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\fallback_probe.ps1
```

### 开机自启验证说明

界面测试使用测试目录中的 `startup-test.hiv`，覆盖启用、保存、重开、关闭和路径校验。测试不会更改当前用户的真实启动项。

要检查本机运行 TableMod 时的权限，可在项目目录下执行以下 PowerShell 命令。

```powershell
$p = Start-Process -FilePath '.\dist\TableMod.exe' -ArgumentList '--check-autostart-access' -WindowStyle Hidden -PassThru
$p.WaitForExit()
$p.ExitCode
```

返回 `0` 表示可以打开现有启动项进行读写，`5` 表示 Windows 拒绝访问。该检查不会启用自启，也不会验证登录时是否成功启动。若权限受限，请检查当前用户的系统权限及安全软件提示。

## 已知边界与设计取舍

- 仅提供中文界面和 Windows 11 x64 构建。应用界面使用最初的微软雅黑 UI（Microsoft YaHei UI），标题栏和托盘提示由 Windows 绘制。
- 使用自绘提醒窗口而非 Windows 系统 Toast；这样不依赖打包、AUMID 注册或后台任务，也更符合低占用目标。
- 提前提醒采用预设选项，不支持任意自定义分钟数；弹窗内的稍后提醒固定为 10 分钟。
- 重复提醒按本机本地时间解释；系统时区变化会自动反映，但夏令时切换点的极端时间（如 02:30 落在跳时缺口）可能按 Windows `mktime` 的规范化结果运行。中国大陆时区无夏令时。
- 自动高度最多显示最近 4 条待提醒。固定高度按空间显示完整卡片，点击 **管理全部** 可查看其余事项。
- 数据仅保存在本机，不含云同步、导入导出、日历视图或系统 Toast 快捷操作。
- 恢复已过期的一次性提醒时，会根据原目标时间重新进入待提醒并在下次 Tick 补/弹提醒；如果不想保留，请在恢复后修改时间或删除。

## 目录结构

```
TableMod/
  TableMod.sln                 解决方案（Release|x64）
  README.md
  dist/                        本地便携版构建产物
  build/                       编译中间文件和测试输出
  docs/screenshots/            界面截图
  docs/VERIFICATION.md         验证记录
  src/                         应用源码（Win32 UI、调度、存储）
  tests/                       模型测试与 GUI 冒烟测试
  tools/                       图标生成、实际 exe 探针、数据目录回退回归探针
```

## 版本

- 1.1.0 — 新增挂件外观设置与实时预览。修复默认数据目录不可写时无法启动的问题，支持优先沿用现有提醒数据，并可从菜单打开数据文件夹。完善开机自启路径处理和提醒编辑界面。
- 1.0.0 — 首个可运行 MVP：桌面挂件、提醒管理、重复周期、提前提醒、弹窗、稍后 10 分钟、完成/恢复/删除、托盘、单实例、提示音、开机自启、本地持久化。


### Open-source distribution

This public snapshot preserves the historical release source. The original unsigned executable is redistributed without modification. See the [MIT License](LICENSE) and [third-party notices](docs/THIRD_PARTY_NOTICES.md).

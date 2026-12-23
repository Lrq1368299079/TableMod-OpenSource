# TableMod

[简体中文](#简体中文) · [English](#english)

[MIT License](LICENSE) · [Privacy Policy / 隐私政策 & 卸载](docs/PRIVACY.md) · [Code signing policy / 代码签名政策](docs/CODE_SIGNING.md)

## 简体中文

一个面向 **Windows 11** 的原生低消耗桌面提醒事项应用：桌面挂件常驻显示目标日期、事项与倒计时，并可按选择的提前量弹出提醒。使用 C++20 / Win32 编写，单文件 exe、无需安装、无 Electron / WebView / .NET 运行时，完全离线运行。

当前版本 **V1.4.0**（2026-12-23）。[下载 V1.4.0](https://github.com/Lrq1368299079/TableMod-OpenSource/releases/tag/v1.4.0)

**V1.4.0 新增功能**：外观设置新增「界面语言」选项。选择中文或 English 后，可在外观窗口及挂件预览中查看草稿效果；点击「保存设置」应用至挂件、管理器、编辑器、菜单和提醒弹窗。语言偏好随本地设置保存，既有提醒标题和备注原样保留。英文日期使用 Mon–Sun、Jan–Dec 等简称；窗口尺寸、布局和原有主题不随语言切换而改变。

新增：新建提醒顶部的「一句话添加提醒」。输入「明天提醒我十点交作业」或「每周五早上八点提醒我上课」，点击「识别」或按 Enter，软件离线提取事项、日期、时间和重复周期，默认到点提醒。核对或修改预填表单后再保存；不自动创建数据。中英文均可输入，语言设置仅决定界面提示。

输入示例仅在框内以占位文字显示；框下状态区域在识别前留空，识别后显示结果。

V1.3.0 新增未定日期待办，调整提醒管理页文字对齐，并提高窗口边缘与小字号文字的辨识度。

![桌面挂件](docs/screenshots/widget.png)

托盘和桌面挂件的右键菜单使用统一的紧凑暖纸色样式：

![紧凑右键菜单](docs/screenshots/menu.png)

### 快速开始

1. 从 [GitHub Releases](https://github.com/Lrq1368299079/TableMod-OpenSource/releases/latest) 下载 Windows x64 便携包，解压后双击 `TableMod v1.4.0.exe`，无需安装。
2. 默认在桌面右下角出现挂件，托盘显示「TableMod」图标。
3. 点击挂件的 **＋ 新建** 或 **新建第一条提醒**，使用一句话输入后点击「识别」或按 Enter，也可手动填写；核对后保存。勾选 **未定日期** 可仅记录待办。
4. 关闭管理窗口后挂件仍会运行。要彻底退出，请使用托盘或挂件右键菜单里的 **退出 TableMod**。

> 未签名的本地构建 exe 可能触发 Windows SmartScreen 首次提示，这是 Windows 对未知发布者的常规提示。应用不需要管理员权限，不联网，仅写入本地数据目录（默认 `%APPDATA%\TableMod`；不可写时自动回退）与（可选）当前用户开机启动项。

### 挂件外观

点击挂件顶栏的 **外观**，或从管理窗口底部、挂件右键菜单、托盘右键菜单打开 **外观设置**。右侧实时预览挂件，点击 **保存设置** 或按 Enter 应用。按 Esc 或点击 **取消** 放弃修改。

![挂件外观设置](docs/screenshots/appearance.png)

| 选项 | 可调范围 | 默认值 |
| --- | --- | --- |
| 宽度 | 拖动桌面挂件左右边缘或角落，320–1000 px | 400 px |
| 高度 | 拖动桌面挂件上下边缘或角落，248–1000 px | 随提醒数量调整 |
| 圆角半径 | 0–64 px，0 为直角 | 18 px |
| 背景颜色 | R、G、B 分别输入 0–255，或拖动滑块 | RGB（245，241，233） |
| 应用字体 | 已安装、可用的常见中英文字体及其他中文字体 | 微软雅黑 UI |
| 界面语言 | 中文 / English，预览后保存生效 | 中文 |

挂件宽高不再需要数值输入。鼠标移到边缘或圆角边沿时会显示对应的拉伸光标，按住左键拖动，释放后自动保存尺寸和位置。左右拉伸保留自动高度状态；上下拉伸实际改变高度时自动切换到固定高度，可在外观设置中重新勾选 **自动高度** 并保存。直接拉伸会即时生效，外观设置的取消按钮仅撤销尚未保存的设置，不会撤销已经完成的拉伸操作。挂件尺寸跟随 Windows 显示缩放，并受屏幕工作区和最小、最大尺寸限制。点击 **恢复默认** 后再保存，会重置挂件外观和应用字体，但不修改提醒内容。

字体选择后，右侧挂件立即预览；保存后应用到挂件、管理、编辑、外观、提醒弹窗及应用菜单，重启后保留。TableMod 品牌图标和字标保持原有样式。若保存的字体不可用，则回退到微软雅黑 UI。Windows 绘制的标题栏、托盘提示和弹出的系统日历仍由系统控制；日期与时间输入框及选择按钮使用与软件一致的圆角、暖色样式。

![宋体预览示例](docs/screenshots/font-preview.png)

![英文外观设置](docs/screenshots/language-en.png)

### 界面预览

| 管理提醒 | 新建 / 编辑提醒 |
| --- | --- |
| ![管理提醒](docs/screenshots/manager.png) | ![编辑提醒](docs/screenshots/editor.png) |

| 到点前弹窗 | 已完成列表 |
| --- | --- |
| ![提醒弹窗](docs/screenshots/popup.png) | ![已完成](docs/screenshots/manager-completed.png) |

| 中文一句话提醒 | English Quick entry |
| --- | --- |
| ![中文一句话提醒](docs/screenshots/quick-entry-zh.png) | ![English Quick entry](docs/screenshots/quick-entry-en.png) |

| 空挂件 |
| --- |
| ![空挂件](docs/screenshots/widget-empty.png) |

### 功能

- **桌面常驻挂件**
  - 默认位于主显示器右下角、始终置顶，可拖动；位置自动保存。
  - 显示当前时间、日期、待提醒事项、目标日期和时间、倒计时、重复周期和提前提醒量。
  - 「置顶」切换桌面挂件与普通窗口的层级；「管理全部」打开完整列表。
  - 单击某条事项可直接打开编辑窗口。
  - 左键按住空白处拖动挂件；右键弹出通用菜单（新建、管理、显示/置顶/提示音/开机自启、打开数据文件夹、退出）。
- **提醒事项**
  - 标题（必填，最多 100 字）、备注（可选，最多 500 字）、目标日期与时间。
  - 一句话添加提醒：支持双语本地规则、明确日期及时间、每天、工作日、指定星期的每周重复；确认后保存，失败不改原字段。不支持任意复杂语句。
  - V1.3.0 的 **未定日期** 待办会出现在管理窗口的「待处理」列表和桌面挂件中，排在有日期的提醒之后，受挂件显示容量限制。待办无倒计时、重复和提醒弹窗，可完成、恢复或在编辑时添加日期。
  - 重复周期：不重复、每天、工作日、每周、每月。
  - **提前提醒量**：到点提醒、提前 5 / 15 / 30 分钟、提前 1 / 2 小时、提前 1 天。
  - 编辑页实时预览「将在何时提醒、还有多久、是否保存后立即提醒」。
  - 重复提醒会在非重复日自动跳过：工作日跳过周末；每月 31 日的提醒在没有 31 日的月份自动顺延到下一个有 31 日的月份。
  - 完成的一次性提醒和待办会进入「已完成」，支持 **恢复** 与 **删除**（删除有确认）。
- **提醒弹窗**
  - 在目标时间前所选提前量对应的时刻弹出；不抢键盘焦点。
  - 显示目标时间、倒计时、重复周期、备注。
  - 按钮：**知道了**（仅关闭本次提示）、**稍后 10 分钟**、**完成**。
  - 同一时刻多个提醒会排队逐个弹出。
  - 重复提醒完成后自动推进一个周期；一次性提醒完成后进入「已完成」。
  - 错过的提醒：一次性提醒会补弹一次并在挂件上标记逾期；重复提醒在 24 小时内补弹，超过 24 小时直接推进到下一次，避免堆积过期提醒。
- **系统集成**
  - 托盘图标：左键打开管理；右键菜单提供打开、新建、显示挂件、置顶、提示音、开机自启、打开数据文件夹、退出。
  - 单实例：第二次启动会显示已有实例的管理窗口，并将已启用的挂件临时带到前面，然后退出。
  - 在管理页左下角或右键菜单切换 **开机自启**。新版在当前用户的 Windows 启动文件夹创建快捷方式，并继续识别同一程序已有的注册表启动项。启用后，Windows 会在当前用户登录时启动 TableMod。
  - 如果程序所在目录继承了低完整性标签，使用普通用户目录中的运行副本，例如 `%LOCALAPPDATA%\Programs\TableMod`。当 Windows 拒绝修改自启配置时，应用会提供打开系统「启动应用」设置的选项。
  - 提示音：使用系统提示音；可在管理页左下角或右键菜单关闭。
  - 监听系统时间变更与休眠恢复（`WM_TIMECHANGE` / `WM_POWERBROADCAST`），恢复后立即重新核对到期提醒。
  - 托盘图标在资源管理器重启后自动恢复（`TaskbarCreated`）。

### 低消耗设计

- C++20 / Win32 / GDI+，静态链接 C 运行时，单个 exe 文件。不依赖 .NET、WebView2、Electron 或网络。
- 没有常驻轮询循环：控制器以 **单次定时器** 唤醒，唤醒时间取「下一个提醒触发点 / 稍后提醒到点 / 重复周期推进点 / 下一分钟边界」的最小值，上限 60 秒；空闲时大约每分钟只醒来一次。
- 不使用逐帧动画；弹窗、挂件、管理页和编辑页只在数据变化、鼠标悬停或分钟边界时重绘。
- 弹窗仅在需要时创建；不驻留多余的渲染进程或 WebView 进程。
- 以下为 V1.4.0 确认时在 Windows 11、96 DPI、隔离空数据目录的 5 秒空闲采样记录。

| 指标 | 实测 |
| --- | --- |
| 工作集（Working Set） | 约 **25.96 MB** |
| 私有内存（Private Bytes） | 约 **4.13 MB** |
| 空闲线程数 | 11 |
| 连续 5 秒 CPU 时间增量 | **0 秒**（计时分辨率下未增长） |
| 启动后总 CPU 时间 | 约 0.047 秒 |

> 资源占用随 Windows 版本、DPI、主题、字体与是否有弹窗/管理页打开而变化；以上仅为本次测试机的短时采样值，并非长期性能测试。

### 数据与隐私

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

开发者构建、测试与已知限制见 [开发与验证](docs/DEVELOPMENT.md)，详细验证结果见 [验证记录](docs/VERIFICATION.md)。

### 版本

- 1.4.0 —— 中英文界面切换、英文控件居中、英文日历、离线一句话添加提醒及具体星期重复设置。
- 1.3.0 —— 新增未定日期待办。改善管理窗口的文字对齐、窗口轮廓及小字对比度，沿用现有字体和圆角主题。
- 1.2.2 —— 改用当前用户启动文件夹登记自启，并为权限受限的启动方式提供 Windows 设置入口。
- 1.2.1 —— 修复首次启动或重复打开时已启用的桌面挂件被其他窗口遮住的问题。
- 1.2.0 —— 外观设置新增应用字体，支持实时预览、保存、取消、恢复默认及不可用字体回退；保持 TableMod 品牌图标和字标不变；统一字体选择菜单和日期/时间输入框、选择按钮的圆角暖色样式，保留原生日期与时间编辑和键盘操作；取消挂件宽高数值输入，支持直接拖动边缘和圆角拉伸、自动保存尺寸及位置。包含此前未确认的 1.1.1 改进。
- 1.1.1（未发布开发候选）—— 缩小托盘与桌面挂件右键菜单、重复周期与提前提醒下拉菜单的字号、行高和宽度；采用统一的暖纸色背景、橙色勾选和圆角高亮，保留原生菜单键盘操作；统一按钮、图标文字组及短选项/日期/时间框的水平与垂直视觉居中，修正数值和胶囊标签对齐。

- 1.1.0 — 新增挂件外观设置与实时预览。修复默认数据目录不可写时无法启动的问题，支持优先沿用现有提醒数据，并可从菜单打开数据文件夹。完善开机自启路径处理和提醒编辑界面。
- 1.0.0 — 首个可运行 MVP：桌面挂件、提醒管理、重复周期、提前提醒、弹窗、稍后 10 分钟、完成/恢复/删除、托盘、单实例、提示音、开机自启、本地持久化。

## English

TableMod is a lightweight native desktop reminder app for **Windows 11**. Its desktop widget shows upcoming dates, tasks, and countdowns, and the app can notify you before a deadline. Built with C++20 and Win32, it runs offline as a portable executable. The interface supports Simplified Chinese and English.

Current version **V1.4.0** (2026-12-23). [Download V1.4.0](https://github.com/Lrq1368299079/TableMod-OpenSource/releases/tag/v1.4.0)

**New in V1.4.0:** The widget, manager, editor, menus, and reminder pop-ups are available in English. Compact dates use Mon–Sun and Jan–Dec. [English interface previews](#interface-previews)

V1.4.0 adds **Quick entry** to the new reminder window. Enter “Remind me to submit homework tomorrow at 10 am” or “Every Friday at 8 am remind me to attend class”, then select Fill fields or press Enter. Supported Chinese and English sentences are parsed locally into editable fields, with an on-time alert by default. Review and save explicitly; no reminder is created by parsing alone.

The example appears only as placeholder text inside the input; feedback below it appears after parsing.

V1.3.0 adds undated to-dos, aligns reminder manager controls, and improves the clarity of window outlines and small text.

### Quick start

1. Download the Windows x64 portable ZIP, extract it, and open `TableMod v1.4.0.exe`. [GitHub Releases](https://github.com/Lrq1368299079/TableMod-OpenSource/releases/latest)
2. The widget appears in the lower-right corner of the primary display, and the TableMod icon appears in the system tray.
3. If TableMod opens in Chinese, [switch the interface to English](#switch-the-interface-to-english).
4. Click **New** or **Create your first reminder**. Enter a sentence in Quick entry and choose Fill fields or press Enter, then review and save. You can also fill the form manually or select **No date** for an undated to-do.
5. The widget keeps running after the manager closes. To quit, right-click the widget or tray icon and select **Exit TableMod** (退出 TableMod).

> Windows SmartScreen may show an unknown-publisher prompt when you first launch an unsigned build. TableMod runs with standard user permissions and stores its data locally.

### Widget appearance

Open **Style** (外观) from the widget header or **Appearance** (外观设置) from the manager footer or the widget or tray menu. The preview updates as you make changes. Click **Save** (保存设置) or press Enter to apply them. Click **Cancel** (取消) or press Esc to discard your edits.

| Setting | Range | Default |
| --- | --- | --- |
| Width | Drag a side or corner, 320–1000 px | 400 px |
| Height | Drag a top or bottom edge or corner, 248–1000 px | Automatic |
| Corner radius | 0–64 px, with 0 for square corners | 18 px |
| Background | Set R, G, and B to values from 0 to 255 | RGB (245, 241, 233) |
| App font | Choose an available installed font | Microsoft YaHei UI |
| Language | Chinese or English, applied on Save | Chinese |

Dragging the widget edges resizes it immediately. Releasing the mouse saves its size and position. A width change preserves automatic height, while a height change switches to fixed height. Re-enable **Auto ht.** (自动高度) in Appearance when needed. Widget dimensions follow Windows scaling and fit within the display work area. **Reset** (恢复默认) resets the appearance and font when saved.

The chosen font is previewed live and applied to the app's windows and menus when saved. Microsoft YaHei UI is the fallback when the saved font is unavailable. The brand keeps its own typeface. Windows draws title bars and system UI; the English date pop-up is localized within TableMod.

#### Switch the interface to English

1. In the widget header, click **外观** (Style). You can also click **外观设置** (Appearance) at the bottom of the reminder manager, or right-click the widget or the tray icon and choose **外观设置…**.
2. Open the **界面语言** (Language) dropdown near the bottom of the settings window and choose **English**. The settings window and widget preview switch to English.
3. Click **Save** in the lower-right corner. The rest of TableMod switches to English without a restart. Your reminder titles and notes keep their original text.

![TableMod appearance settings with English selected in Language and the Save button visible](docs/screenshots/language-en.png)

### Interface previews

| Desktop widget | Reminder manager |
| --- | --- |
| ![English desktop widget showing upcoming reminders and countdowns](docs/screenshots/widget-en.png) | ![English reminder manager showing pending reminders and their schedules](docs/screenshots/manager-en.png) |

![English new reminder window with Quick entry filled for a weekly reminder](docs/screenshots/quick-entry-en.png)

| Date picker | Reminder pop-up |
| --- | --- |
| ![English date picker with weekday abbreviations and Today and Cancel buttons](docs/screenshots/calendar-en.png) | ![English reminder pop-up with Dismiss, Snooze 10 min, and Done buttons](docs/screenshots/popup-en.png) |

### Features

- **Desktop widget.** See the current time and date, upcoming reminders, countdowns, repeat patterns, advance notice, and undated to-dos. Drag a blank area to move it, click a reminder to edit it, and use **Always on Top** (置顶) or **Manage All** (管理全部) from the widget.
- **Quick entry.** Local bilingual rules recognize explicit dates and times, daily, weekday and weekly schedules on a named day. Review the populated form before saving; unsupported sentences do not overwrite existing fields.
- **Reminders and to-dos.** Titles are required and limited to 100 characters. Notes are optional and limited to 500 characters. Dated reminders can repeat daily, on weekdays, weekly, or monthly. A reminder set for the 31st skips months that end sooner. Advance notice can be set to on time, 5, 15, or 30 minutes, 1 or 2 hours, or 1 day beforehand. The editor previews when the notification will appear.
- **Undated to-dos.** To-dos appear in the manager and widget after dated reminders. The widget shows as many items as fit. To-dos have no countdown, repeat pattern, or notification. You can add a date later, complete the to-do, or restore it from the completed list.
- **Notifications.** A reminder pop-up leaves keyboard focus where it is. Choose **Dismiss** (知道了), **Snooze 10 Minutes** (稍后 10 分钟), or **Complete** (完成). Simultaneous alerts are shown in order. Completing a recurring reminder advances its schedule. A missed one-time alert is shown once, and recurring alerts catch up for up to 24 hours before advancing to the next occurrence.
- **Windows integration.** The system tray menu provides access to the manager, widget visibility, always-on-top mode, sounds, startup, and the data folder. A second launch opens the existing manager and briefly brings the enabled widget forward. TableMod checks for due reminders after time changes and resume, and restores the tray icon after Explorer restarts.
- **Start with Windows.** Enable **Start with Windows** (开机自启) from the manager or menu. TableMod creates a shortcut in the current user's Startup folder and recognizes an existing registry entry for the same executable. A copy in a standard user directory such as `%LOCALAPPDATA%\Programs\TableMod` can be used if the program's folder has low-integrity permissions. The app can open Windows Startup Apps settings if access is denied.

### Resource use

The executable statically links the C runtime. It uses a one-shot timer for the next due alert, snooze, repeat update, or minute boundary. The widget and dialogs repaint on data changes, hover, or the minute tick. Notification windows are created on demand.

| V1.4.0 idle sample on Windows 11, 96 DPI | Observed |
| --- | --- |
| Working set | About 25.96 MB |
| Private bytes | About 4.13 MB |
| Idle threads | 11 |
| CPU time increase over 5 seconds | 0 seconds at the measurement resolution |
| CPU time after launch | About 0.047 seconds |

Resource use varies with Windows version, display scaling, theme, font, and which windows are open. These figures describe a short idle sample.

### Data and privacy

- The default data file is `%APPDATA%\TableMod\state.json`, a UTF-8 JSON file with reminders and settings. Choose **Open Data Folder** (打开数据文件夹) to find the directory in use.
- At startup, TableMod checks `%APPDATA%\TableMod`, `%LOCALAPPDATA%\TableMod`, `TableModData` beside the executable, and `%TEMP%\TableMod`. An existing `state.json` or backup takes priority. For a fresh setup it uses the first writable directory. `--data-dir <path>` uses only the specified directory. An inaccessible existing store or a lack of writable locations produces an error.
- TableMod writes through a temporary file and atomically replaces the state. The last valid copy is kept as `state.json.bak`. If the primary file cannot be read, TableMod attempts recovery and preserves the damaged file as `state.corrupt.json`.
- Titles, notes, and settings stay on the computer. TableMod has no telemetry, cloud sync, or network access. Deleting a reminder requires confirmation. To clear all local data, locate the active data folder and exit TableMod before removing it.

The build instructions, tests, and verification records are maintained in Chinese. [Development guide](docs/DEVELOPMENT.md) · [Verification record](docs/VERIFICATION.md)

### Version history

- **1.4.0** adds Chinese/English UI, English alignment and calendar, offline quick entry, and named-weekday recurrence labels.
- **1.3.0** adds undated to-dos, aligns manager controls, and improves window outlines and small-text contrast.
- **1.2.2** registers sign-in startup through the current user's Startup folder and provides a Windows settings entry when access is restricted.
- **1.2.1** brings the enabled widget forward on first or repeated launch when another window covers it.
- **1.2.0** adds application font selection and direct widget resizing. It includes the unreleased 1.1.1 adjustments to menus, date and time controls, and label alignment.
- **1.1.0** adds widget appearance settings, a live preview, a data-directory fallback, and improved startup paths and editing.
- **1.0.0** is the first release with the desktop widget, recurring reminders, notifications, snooze, tray controls, and local storage.

[Full changelog](CHANGELOG.md)


### Open-source distribution

This independent public repository contains the reviewed source for confirmed releases. The V1.4.0 Windows x64 executable is unsigned; no SignPath approval or signature is claimed. The public source ZIP corresponds to the public version tag. See the [MIT License](LICENSE) and [third-party notices](docs/THIRD_PARTY_NOTICES.md).

[Privacy policy](docs/PRIVACY.md) | [Code signing policy](docs/CODE_SIGNING.md)

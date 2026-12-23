# 验证记录 · TableMod

## V1.3.0 确认构建（2026-12-21）

- Release x64 输出为 `build/candidate-v1.3.0-clarity/app/TableMod v1.3.0.exe`，文件版本和产品版本均为 1.3.0。SHA-256 为 `BACE373613A2FB74C3901F2069615CFE952B53937BD3E672953780DD81689ACB`。
- 用 96 DPI 截图对照上一候选版。默认挂件直边与相邻底色的对比度由 1.22:1 提升到 1.96:1，深色挂件由 2.10:1 提升到 5.27:1，新建窗口键盘提示由 2.55:1 提升到 4.20:1。浅色和深色挂件及提醒弹窗的直边中点都是单像素描边。
- 自绘文字跟随 Windows 的字体平滑设置。测试环境启用了 ClearType，微软雅黑 UI 和自定义字体的选择、预览与应用验证均通过。[Microsoft 字体平滑说明](https://learn.microsoft.com/en-us/windows/win32/api/gdiplusenums/ne-gdiplusenums-textrenderinghint)
- 126 项模型与存储检查、189 项界面与调度检查、95 项截图检查全部通过。实际候选 EXE 可正常显示挂件和管理窗口并退出。管理窗口在桌面上的四条边均采样到设定的暖色边框。
- 构建测试日志和截图保存在本地 `build/candidate-v1.3.0-clarity/`。用户已确认以此二进制发布 V1.3.0。

## V1.3.0 待办与对齐候选版（2026-12-21）

- Release x64 输出为 `build/candidate-v1.3.0/app/TableMod v1.3.0.exe`。文件版本和产品版本均为 1.3.0，SHA-256 为 `76B6CBBFC41C578887F46BA96FC46398C762882443A3909C9CE1B6FACE32C29A`。
- 使用隔离提醒数据运行 126 项模型与存储检查、189 项界面和调度检查，全部通过。覆盖旧数据读取、未定日期切换、禁用日期时间输入、键盘操作、待办保存和重新加载、完成与恢复、补设日期后恢复提醒，以及改为待办时清除原有的稍后提醒。
- 96 DPI 下 91 项截图检查全部通过，覆盖挂件、管理、编辑、外观和弹窗。管理页「开机自启」「提示音」与各自开关的垂直中心偏差为 0 px。「编辑」文字的水平和垂直中心偏差均为 0.5 px。「未定日期」与同一行的「目标日期与时间」标题的垂直中心偏差为 0.5 px。
- 在 Windows 桌面运行该候选 EXE。挂件启动可见，重复启动打开管理窗口，退出码为 0。探针使用隔离数据目录，保存后的待办继续保持未定日期。自启开关的验证范围为隔离目录和测试注册表。
- 日志和截图保存在本地 `build/candidate-v1.3.0/`。归档、部署和 GitHub 发布待版本确认。

## Windows 登录自启排查（2026-12-20）

- 已安装的 1.2.1 自启权限探针返回 Windows 错误 5。Windows 的旧 TableMod 自启项指向桌面上已不存在的程序。
- 备份旧自启配置和四份现有提醒状态文件后，将自启迁移到当前用户的 Windows 启动文件夹。Windows 已枚举该入口，快捷方式指向 `F:\TableMod\dist\TableMod.exe`。
- 真实注销并重新登录后，Windows 资源管理器在 15:01:22 启动，随后在 15:02:21 自动启动了已安装的 1.2.1。已确认挂件窗口可见、未最小化且位于屏幕内。
- 1.2.2 候选版使用启动文件夹登记新的自启项。113 项模型与存储检查、166 项界面检查及 80 项截图检查通过。隔离测试覆盖快捷方式的创建、删除、重新启动后的状态和旧版注册表项兼容。
- 从真实 Explorer 桌面启动候选版，用独立提醒目录实测应用内开关。Windows 拒绝候选版修改当前用户的启动文件夹，候选版直接开启未通过。随后实测了权限提示中的 Windows「启动应用」设置入口，确认该入口可以打开系统设置。
- 另行实测了候选版的 Windows 登录启动。临时快捷方式使用隔离的空提醒目录。注销并重新登录后，Explorer 在 15:25:21 启动，并在约 32.7 秒后自动启动 1.2.2 候选版。确认挂件已可见、未最小化且位于屏幕内。测试后恢复原有 1.2.1 自启快捷方式并核对其 SHA-256，同时复核两个数据目录的现有提醒内容。登录启动通过，应用内直接修改自启的权限限制仍在。

## 1.2.2 完整性定位和真实开关验证（2026-12-20）

- F 盘上本项目的 `dist` 和测试编译目录继承了 Windows 低完整性标签。该目录内的程序经普通 Explorer 启动后仍是低完整性进程。分步诊断表明程序能读取启动文件夹和原有快捷方式，也能在工作区生成快捷方式，但在启动文件夹打开写权限或创建无自启作用的空文件时，Windows 均返回错误 5。账户权限没有被修改。[Windows 强制完整性控制](https://learn.microsoft.com/en-us/windows/win32/secauthz/mandatory-integrity-control)
- 在当前用户的 Local AppData 测试子目录重新编译 Release x64，二进制 SHA-256 为 `FE6F32AA7A417CC1B799B8C4192FCD7F7EC68B62B86E2E940839EFC91F383CE9`。候选程序以正常中完整性运行，使用独立提醒目录，实际点击管理窗口内的自启开关。开启时成功创建指向候选程序的快捷方式并保存开启状态。关闭时删除该快捷方式并保存关闭状态。113 项模型与存储检查、166 项界面检查和 80 项截图检查全部通过。
- 实机开关记录保存在 `build/startup-access-diagnostics/medium-toggle-20261220-154008-419/normal-user-toggle.json`。开关测试后按原 SHA-256 恢复 V1.2.1 自启快捷方式并核对两个现有数据目录的提醒内容。F 盘现有低完整性标签保留。
- 用户确认后，将已验证的 Release x64 可执行文件安装到 `%LOCALAPPDATA%\Programs\TableMod\TableMod.exe`，并将字节相同的副本同步到 `dist/TableMod.exe`。旧版程序、提醒状态和旧自启快捷方式均已备份。新版在普通用户桌面以中完整性启动，挂件和提醒管理窗口均可见。
- 实际注销并重新登录后，Explorer 于 19:06:42 启动，约 31.2 秒后自动启动已安装的 V1.2.2。已核对默认启动命令、运行路径、中完整性级别和可见桌面挂件，也复核了两个现有数据目录中的提醒内容。自启继续指向普通用户目录的运行副本。

## 1.2.1 最终确认构建（2026-12-20）

在已安装的 1.2.0 上复现：挂件可见且关闭置顶，重复打开程序后，提醒管理窗口完全覆盖位于同一屏幕的挂件。将挂件临时带到前面后，两个窗口均可见。截图中的开机自启提示单独复核，已安装程序的只读权限检查返回 Windows 错误 5。

- Release x64 构建路径为 `build/candidate-v1.2.1-widget-launch/bin/TableMod.exe`。文件版和产品版均为 1.2.1，SHA-256 为 `D8C02FD19F2A9FAFC807A1BD2F9356C160CF5182A5995F374E7DCF7A1097F6BA`。
- 实际 exe 使用隔离数据测试首次启动与重复启动。管理页覆盖挂件后，再次运行程序可将挂件带到管理页前面，两个窗口均可见，置顶偏好保留，退出正常。记录见 `build/candidate-v1.2.1-widget-launch/launch-zorder.log`。
- 113 项模型与存储检查、164 项 GUI 检查、80 项截图检查通过。新增回归覆盖管理页遮挡、重复启动恢复、模态交互和用户主动隐藏挂件。
- 部署到 `dist/TableMod.exe` 后复核了文件版本与哈希。首次启动和管理窗口完全遮挡挂件后的再次启动均确认两个窗口可见。升级前已备份 V1.2.0 程序和提醒状态，启动后复核两个现有数据目录的提醒内容。登录自启权限仍受 Windows 限制。

## 1.2.0 最终确认构建（2026-12-20）

在此前 1.2.0 候选版上移除外观设置的宽高输入控件，增加桌面挂件四边和圆角边缘拉伸。左右拉伸保留自动高度，实际改变高度时转为固定高度；释放鼠标后自动保存尺寸和位置。拖动中刷新窗口圆角，限制逻辑宽度 320–1000、高度 248–1000 以及当前显示器工作区，外观设置开放时同步实际拖动尺寸而保留其他尚未保存的外观字段。继续使用已有尺寸字段及版本资源，不变更数据格式。

| 检查 | 实际结果 |
| --- | --- |
| Release x64 编译 | 成功，文件版与产品版 1.2.0 |
| 模型与存储回归 | 113 通过，0 失败 |
| GUI/提醒回归 | 160 通过，0 失败：四边拉伸和相对边锚定、圆角边沿拉伸、取消拉伸、最小和最大尺寸/工作区约束、尺寸落盘、自动高度切换，以及原有字体和提醒操作 |
| 截图对齐、字体及品牌检查 | 80 通过，0 失败；删除 4 项已被移除的宽高数字框检查，其余检查覆盖原有控件 |
| 真实 exe 短时运行探针 | 挂件可见，空闲 5 秒工作集 21.46 MB、私有内存 3.63 MB、CPU 增量 0 秒；第二实例交接、正常退出、数据落盘均通过；未改动真实开机启动项 |

构建路径 `build/candidate-v1.2.0-resize/bin/TableMod.exe`；SHA-256 `66C706FC05DF55B4093FD6D1DD0E831560F910FC7A17C52B4375213A4CA018BC`。`dist/TableMod.exe` SHA-256 未变（`778DBD7D702893C4DDDF837318AB532F73D14E74D75CA57F906C48772A39E5FA`）。保留上一轮候选构建和 V1.1.0 正式归档。未进行 Git 提交、标签、远程发布或真实提醒数据修改。

测试记录位于 `build/candidate-v1.2.0-resize/` 的 `build-final.log`、`ui-build-final.log`、`model-tests.log`、`ui-smoke-final.log`、`alignment-final.log`、`live-probe.log`。最终截图 `snapshots-final/` 中包括默认和自定义外观、各窗体及最大尺寸挂件。四边拉伸测试通过真实窗口过程模拟鼠标消息，不是人工物理鼠标拖动；实测环境为 96 DPI（100% 缩放），暂未实测混合 DPI、多显示器和高对比度。此构建为 2026-12-20 用户确认的未签名 V1.2.0；确认时复核原始测试日志及二进制 SHA-256。提交、标签与发布状态记录在本地版本归档的 VERSION-INFO.md 中。

确认当天再次运行真实 exe 隔离探针（`confirm-live-probe.log`）：挂件可见、单实例交接、正常退出、状态落盘均通过；5 秒空闲工作集 21.47–21.50 MB，私有内存 3.64–3.66 MB，CPU 时间增量 0 秒；stdout/stderr 为空。未测试实际用户开机启动，不改动私人提醒数据。

## 1.2.0 候选版验证（2026-12-20，待确认发布）

此候选版包含尚未发布的 1.1.1 菜单与居中改进，新增全应用字体设置及统一日期/时间选择控件样式。版本资源、产品版本与清单均为 1.2.0。构建文件 `build/candidate-v1.2.0/bin/TableMod.exe`，未覆盖正式 `dist/TableMod.exe`，未创建发布标签或推送 GitHub。

| 检查 | 实际结果 |
| --- | --- |
| Release x64 构建 | 成功，MSVC v143 / Windows SDK 10.0.26100.0，文件/产品版本 1.2.0 |
| 模型与存储回归 | 113 通过，0 失败；新增字体写入、旧版缺省、无效输入处理 |
| GUI 冒烟及调度回归 | 152 通过，0 失败；选择字体、菜单与已选标记、预览与取消、保存和重开、恢复默认、实时刷新编辑页且保留未保存草稿 |
| 日期/时间 | 原生 SYSTEMTIME 读写与键盘分段编辑、日历选择、主题时间微调均通过；白色圆角框与浅橙色选择按钮 |
| 文字对齐与品牌验证 | 84 通过，0 失败；82 项居中检查最大水平误差 2.5 px、垂直误差 1.5 px；另 2 项验证切换字体后挂件 Logo 区域像素完全一致、提醒文字区域发生变化 |
| 实际候选 exe 运行探针 | 挂件可见，空闲 5 秒，第二实例退出并打开原实例管理页，正常关闭，隔离目录状态成功落盘，stdout/stderr 空 |
| 正式版本保护 | `dist/TableMod.exe` SHA-256 仍为 `778DBD7D702893C4DDDF837318AB532F73D14E74D75CA57F906C48772A39E5FA`；未触及真实提醒数据及 V1.1.0 归档 |

候选 exe SHA-256：`3DFCE643B235B5D28C4F59772119A1CEB725BDCE5D3FF02EC9A62241D29FD2F3`。

字体保存在现有 `state.json` 的外观设置中，字段为 `fontFamily`，缺失或不合法时使用默认字体，安装字体不可用时启动自动回退。列表包含可用的常见中英文字体以及已安装的其他中文字体；不会下载字体。系统标题栏、托盘提示和弹出的原生日历由 Windows 绘制；高对比度模式保留原生日期时间控件。品牌字标固定使用微软雅黑 UI。测试截图为合成提醒，非用户数据。

实际运行探针：空闲工作集 23.49 MB、私有内存 6.62 MB、11 线程、5 秒 CPU 时间增量 0 秒。这只是本次短时测试采样，并非长时间性能测试。当前仅实测 96 DPI（100% 缩放），未实测多显示器混合 DPI 或高对比度环境；开机启动使用隔离注册表测试，实际用户启动项未改动。候选程序未签名，等待用户确认后再归档并发布。

原始测试记录位于 `build/candidate-v1.2.0/`：`model-tests.log`、`ui-smoke.log`、`alignment.log`、`live-probe.log`；截图位于 `snapshots/`，包含默认和自定义字体预览、编辑页、挂件、管理页及菜单。展示用截图位于 `docs/screenshots/`。

## 1.1.1 候选版验证（2026-12-20，未确认发布）

本次修改通用原生弹出菜单、各窗口小控件的文字/图标布局和绘制，以及版本资源。候选可执行文件独立输出到 `build/candidate-v1.1.1/bin/TableMod.exe`，未覆盖 `dist/TableMod.exe`，未操作正式版本归档或 GitHub。模型、提醒调度和数据读写实现未修改。

| 检查 | 实际结果 |
| --- | --- |
| Release x64 编译 | 成功，MSVC v143 / Windows SDK 10.0.26100.0，文件/产品版本 1.1.1 |
| 模型与存储回归 | 103 通过，0 失败（从源码重新编译） |
| GUI 冒烟与调度回归 | 134 通过，0 失败；隔离数据目录和自启测试注册表 |
| 托盘、桌面挂件的右键菜单 | 两个真实入口均为 9 个命令，自绘标签、勾选状态、暖纸色菜单背景与紧凑尺寸均通过；96 DPI 客户区截图均为 152 × 230 像素 |
| 编辑窗口下拉菜单 | 重复周期和提前提醒菜单均通过同样的样式、标签、尺寸、勾选检查 |
| 文字居中像素检测 | 80 通过，0 失败；在 96 DPI 下，受检控件的可见文字或图标文字组的中心偏差水平最大 2.5 px、垂直最大 1.5 px，均在预定容差内 |
| 原生日期、时间控件 | 5 项新增回归通过：日期与时间值可写/可读且格式正确、两者支持键盘分段编辑、日期日历可打开 |
| 实际候选 exe 短时探针 | 挂件可见，空闲 5 秒，第二实例正常交接并显示管理窗口，正常退出（状态文件仅写入隔离目录），无 stdout/stderr 输出 |
| 正式数据与自启 | `dist` 可执行文件与数据未覆盖；未启用真实开机自启；既有归档保留 |

候选 exe SHA-256：`AA0288E8BFD2CEFCDB6F46BE7EAF4A761ADF2D7209E0E485AF768A80DA333064`。

默认菜单采用 13 逻辑像素微软雅黑 UI、24 逻辑像素行高、7 逻辑像素分隔行，基于实际字形宽度计算菜单尺寸。配色复用默认挂件的暖纸色背景、深墨色正文、橙色勾选及浅橙色圆角悬停高亮；高对比度模式保留系统颜色。保留原生菜单机制，外层边框/圆角与阴影由 Windows 控制。截图见 `docs/screenshots/menu.png`（测试数据，不包含个人提醒）。

小控件对齐复核：GDI+ 原单行文本按字体行盒居中，但部分可见字形轻微偏上；已为明确居中的标签加入与字号成比例的光学修正。图标及标签按实际测量宽度整体居中，修复挂件和管理页新建按钮的左偏。短选项框左右留出等宽空间；原生日期时间控件采用按字体实际宽度计算的显示格式前缀，数据仍由 SYSTEMTIME 读写（非字符串解析），保持日历、微调按钮和键盘分段编辑。数值/单位组与状态标签也复核。提醒名称、长备注、说明卡片和菜单条目的文本保持正常阅读对齐，不强制水平居中。

像素检测由 `tools/check_alignment.py`（需要 Pillow）执行，覆盖默认/紧凑挂件、管理页待提醒/已完成、编辑/新建、外观设置默认/自定义、提醒弹窗及确认框。截图固定为 96 DPI，用实际可见字形边界核算；不是所有可能内容和显示缩放的穷尽验证。图标文字组合整体居中，文字不单独与图标重叠。

验证限制：当前环境实测 96 DPI（100% 缩放），没有实测其他显示缩放或混合 DPI 多屏、高对比度模式、真实鼠标/键盘交互与登录自启。实际 exe 探针本次仅 5 秒，未重复 1.1.0 的 65 秒性能采样。候选版未签名，待用户验收后再归档、打标签和发布。

原始测试记录：`build/candidate-v1.1.1/model-tests-layout.log`、`ui-smoke-layout-final.log`、`alignment-final.log`、`live-probe-layout.log`；最终截图位于 `snapshots-layout-final/`（含 18_app_menu.png、19_tray_menu.png）。既有候选版日志及截图未删除，正式 `versions/V1.1.0` 归档保持原样。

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

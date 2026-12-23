# TableMod 开发与验证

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
- `--check-autostart-access` 只检查本程序对当前用户启动文件夹的访问权限，不打开窗口或修改数据。

## 测试与验证

| 测试 | 结果 | 说明 |
| --- | --- | --- |
| 模型 / 存储测试 | **113 通过，0 失败** | 日期和重复规则、外观与字体读写、旧版配置兼容、越界处理、原子保存与备份恢复 |
| GUI 冒烟 / 调度状态机测试 | **160 通过，0 失败**（1.2.0） | 四边及圆角拉伸、尺寸边界、自动保存、固定/自动高度切换、字体选择、预览、保存、取消、编辑草稿保护、日期时间选择、紧凑菜单、自启开关、提醒编辑与调度 |
| 截图对齐及字体对比（1.2.0） | **80 通过，0 失败** | 96 DPI；按钮、短选项框、日期时间、保留的数字字段、状态胶囊、确认框、Logo 不变及字体变化；移除了四项已取消的宽高输入框对齐检查 |
| 实际 exe 探针（1.1.0：65 秒；1.2.0：5 秒空闲） | 通过 | 真实 exe 启动、挂件窗口可见、资源占用采样、第二次启动交接并打开管理页、正常关闭、数据落盘 |
| 数据目录回退回归测试 | **7 通过，0 失败** | 在 Roaming AppData 不可写的会话中不带参数启动 exe 副本：挂件正常出现，自动使用 exe 旁的 `TableModData\state.json`；第二次启动继续沿用；关闭后正常退出，未改动 AppData |
| 开机自启（1.2.2） | **普通用户目录实测开关通过** | 使用隔离提醒目录验证快捷方式创建、删除及设置保存，同时覆盖旧注册表启动项兼容 |

更完整的日志与截图说明见 [`docs/VERIFICATION.md`](VERIFICATION.md)。

### 测试命令

```powershell
# 1) 构建 GUI 冒烟测试
& $msbuild '.\tests\UiTests.vcxproj' /m /nologo /p:Configuration=Release /p:Platform=x64
& '.\build\tests\UiSmoke.exe' "$PWD\build\ui-test-data" "$PWD\build\snapshots"
# 可选：使用 Pillow 对 96 DPI 的截图进行控件文字居中复核
python .\tools\check_alignment.py .\build\snapshots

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

界面测试使用隔离的启动文件夹和 `startup-test.hiv`，覆盖启用、保存、重开、关闭和旧注册表启动项。测试不会更改当前用户的真实启动项。

要检查本机运行 TableMod 时的权限，可将命令中的路径设为实际使用的运行副本。

```powershell
$exe = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Programs\TableMod\TableMod.exe'
$p = Start-Process -FilePath $exe -ArgumentList '--check-autostart-access' -WindowStyle Hidden -PassThru
$p.WaitForExit()
$p.ExitCode
```

返回 `0` 表示程序可打开当前用户的启动文件夹以创建文件。返回 `5` 表示访问被拒绝。该检查只读取权限，实际登录结果需通过注销并重新登录验证。低完整性进程写入普通用户启动文件夹会受 Windows 限制。

## 已知边界与设计取舍

- 仅提供中文界面和 Windows 11 x64 构建。应用界面默认使用微软雅黑 UI（Microsoft YaHei UI），可在外观设置中修改。部分英文字体没有中文字符时，Windows 会使用可用的替代字形；标题栏、托盘提示与弹出的系统日历由 Windows 绘制。
- 使用自绘提醒窗口而非 Windows 系统 Toast；这样不依赖打包、AUMID 注册或后台任务，也更符合低占用目标。
- 提前提醒采用预设选项，不支持任意自定义分钟数；弹窗内的稍后提醒固定为 10 分钟。
- 重复提醒按本机本地时间解释；系统时区变化会自动反映，但夏令时切换点的极端时间（如 02:30 落在跳时缺口）可能按 Windows `mktime` 的规范化结果运行。中国大陆时区无夏令时。
- 自动高度最多显示 4 条待处理事项。V1.3.0 将未定日期待办排在有日期的提醒之后。固定高度按空间显示完整卡片，点击 **管理全部** 可查看其余事项。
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


# Privacy policy / 隐私政策

TableMod is an offline Windows desktop reminder application. It does not send
reminder contents, settings, telemetry, analytics, or identifiers to servers.
It has no account, cloud sync, advertising, or automatic network update service.
The program will not transfer information to other networked systems unless
explicitly requested by the user or the person operating or installing it.

Reminder titles, notes, schedules and preferences are stored as local JSON.
To locate the active folder, choose **Open Data Folder** in the application's
tray or widget menu. The data directory normally starts at
`%APPDATA%\TableMod`; the documented fallback directories may be used if needed.
The state file and recovery backups are not encrypted by TableMod. Do not
include them in public bug reports or release archives.

Optional sign-in startup creates a shortcut in the current user's Windows
Startup folder (or recognizes an existing registry entry for the same program).
This setting is user-controlled. The application may open the Windows Startup
Apps settings or the local data folder at the user's request. Fonts, notification
sounds and visual controls use Windows facilities.

GitHub release downloads and issue reports, and any future SignPath signing
service, are separate services governed by their respective privacy policies:
[GitHub](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement)
and [SignPath](https://signpath.io/privacy-policy). The signing service operates
on release build artifacts, not users' local reminders. Do not attach private
data or credentials to issues.

## Uninstalling TableMod / 卸载 TableMod

1. If sign-in startup is enabled, disable it in the tray menu or manager before
   exiting. If needed, remove the matching TableMod entry via Windows Startup
   Apps settings. Do not remove unrelated startup entries.
2. Use **Open Data Folder** to locate your existing reminders and back them up
   if you intend to retain them. Exit TableMod from its tray menu.
3. Delete the portable executable and its extracted program folder (or only the
   TableMod program files if you placed it in `%LOCALAPPDATA%\Programs\TableMod`).
4. Optionally delete the active TableMod data directory only if you want to
   permanently remove your reminders and preferences. Keep it if you plan to
   reinstall or upgrade.

TableMod 不联网、不上传提醒及设置，不包含遥测、广告或云同步。提醒和设置保存在本地
JSON 文件中，备份文件不由 TableMod 加密。若需卸载，先关闭开机自启，定位并按需备份
数据，退出程序后删除程序文件。仅在确认不再需要提醒时才删除实际数据目录。

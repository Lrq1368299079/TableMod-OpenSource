# TableMod 开发与验证 / Build and test

## Requirements / 构建环境

- Windows 11 x64, Visual Studio 2022 C++ Build Tools (MSVC v143), Windows SDK 10.0.26100.0.
- Build the Release x64 configuration from a Visual Studio developer command prompt:

```powershell
msbuild TableMod.sln /m /p:Configuration=Release /p:Platform=x64
```

The portable executable is generated at `build/staging/TableMod v1.4.0.exe`. No network runtime dependency is needed.
The GitHub-hosted workflow builds an **unsigned** artifact and verifies version metadata.

## Test / 测试

Use an isolated data directory; do not use personal reminders in test fixtures.

```powershell
msbuild tests/UiTests.vcxproj /m /p:Configuration=Release /p:Platform=x64
.\build\tests\UiSmoke.exe "$PWD\build\test-data" "$PWD\build\snapshots"
python tools/check_alignment.py build/snapshots
cl /nologo /utf-8 /std:c++20 /EHsc /W4 /DUNICODE /D_UNICODE tests/model_tests.cpp src/model.cpp src/storage.cpp /Fe:build/test-model.exe /Fo:build/ /link ole32.lib user32.lib
.\build\test-model.exe
powershell -NoProfile -File tools/live_probe.ps1 -Exe "build/staging/TableMod v1.4.0.exe" -DataDir "build/live-data" -IdleSeconds 5
```

Screenshot analysis requires Python and Pillow. The test program uses synthetic data and an isolated startup configuration.
V1.4.0 quick entry understands explicit local dates and times, Chinese numerals and English AM/PM, and daily, weekday or weekly schedules on a named weekday. It does not interpret arbitrary natural language. Review the form before saving. A missing language preference defaults to Chinese; existing reminder text is preserved.

See [verification](VERIFICATION.md), [privacy](PRIVACY.md), [license](../LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).

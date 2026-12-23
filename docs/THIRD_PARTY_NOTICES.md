# Third-party components and build tools

TableMod's project source and artwork are licensed under the [MIT License](../LICENSE).
The application is a native Windows C++ executable. The checked-in icon is
generated from the project's own `tools/make_icon.py`; the script uses Pillow.
There are no bundled third-party application DLLs, fonts, Electron/WebView
components or separately downloaded runtime packages in the portable build.

The executable links Windows SDK system libraries and the statically linked
Microsoft Visual C++ runtime (`/MT`). Microsoft operating-system components and
redistributable runtime components retain their own applicable license terms;
the project's MIT license does not relicense those components. See the
[Microsoft redistribution documentation](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files).

The optional icon-generation and screenshot-analysis scripts use
[Pillow](https://github.com/python-pillow/Pillow/blob/main/LICENSE). Pillow is a
development/test tool, not shipped in the TableMod executable or portable ZIP.
GitHub Actions and MSBuild are build services/tools, not distributed application
dependencies. No signing keys, certificates with private keys, authentication
tokens or reminder data belong in a release package.

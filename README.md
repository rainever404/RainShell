# RainShell 雨壳终端

RainShell 是一个 Windows 桌面 Shell 工具，使用 C++、CMake、Qt 6 和 vcpkg 开发。

当前版本聚焦于类似 VS Code 的浅色终端工作区：

- 参照 VS Code `Default Light Modern` 的界面布局。
- 支持多个 PowerShell 终端会话。
- 支持保存 FTP/SFTP 连接配置。
- 密码通过 Windows DPAPI 保存。
- 支持远程目录浏览、上传、下载和远程编辑保存。

## 构建

```powershell
chcp 65001 > $null
cmake --preset vs2022
cmake --build --preset vs2022-debug
```

项目依赖：

- Qt: `C:\opt\Qt\6.5.3\msvc2019_64`
- vcpkg: `C:\opt\vcpkg`
- Visual Studio 2022 C++ 工具链

FTP 使用 vcpkg/libcurl。SFTP 使用本机 WinSCP 命令行后端 `C:\opt\WinSCP\WinSCP.com`，这样不需要强制在本机编译 OpenSSL 也能支持 SFTP。

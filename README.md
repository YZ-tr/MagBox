# MagBox 2.3 多文件盒版

[![下载最新版 MagBox.exe（Windows x64）](docs/download.svg)](https://github.com/YZ-tr/MagBox/releases/latest/download/MagBox.exe)

下载后双击运行，无需安装。建议使用 Windows 11 x64。升级前请先从托盘退出旧版。

[便携版 ZIP（含使用说明）](https://github.com/YZ-tr/MagBox/releases/download/v2.3.0/MagBox-2.3-x64.zip) · [更新记录与校验值](https://github.com/YZ-tr/MagBox/releases/latest)

Windows x64 单文件桌面工具。右键空白处新建或重命名文件盒，每个盒子可选常显名称。直接跨盒拖动移动引用，按住 Ctrl 拖动复制引用。

![两个带名称的文件盒](docs/boxes.png)

拖入文件只记录路径，照片直接显示缩略图。指向缩略图，点右上角的放大镜即可在盒内查看。也可使用鼠标中键或右键菜单。滚轮缩放，放大后拖动平移，点 × 或按中键返回。单击缩略图主体仍打开原文件。

[使用说明](使用说明.txt) · [测试结果与限制](测试报告.md)

![文件与图片混排](docs/light.png) ![盒内预览](docs/preview.png)

## 菜单与命名

菜单和对话框使用文件盒的浅色或深色主题。名称输入框保留 Windows 文本编辑与输入法支持。菜单支持方向键、Home、End、回车和 Esc。输入重名时会显示提示并禁用保存。删除操作需要确认，默认选中取消。

![右键菜单](docs/menu.png) ![深色菜单](docs/menu-dark.png)

![重命名](docs/rename.png) ![深色重命名](docs/rename-dark.png)

## 切换版本

先退出旧版，再运行 MagBox.exe。2.1、2.2 与 2.3 共用 boxes.json。若缺少有效的多盒配置，2.3 将从 %LOCALAPPDATA%\MagBox\settings.json 读取原有文件盒，保存到并列的 boxes.json。旧的 settings.json 不会被覆盖。两个版本共享实例锁。若更换了 EXE 所在目录，请重新开启自启动。

## 构建

使用 Visual Studio 2022 Build Tools，安装 MSVC x64/x86 工具和包含 C++/WinRT 的 Windows 11 SDK。打开 PowerShell，在此目录执行以下命令。

~~~powershell
.\build.ps1 -Test
~~~

输出位于 dist\MagBox-2.3-x64\MagBox.exe。构建使用 C++20、静态 CRT 和 Windows 系统库。无需 .NET、NuGet、外部控件库或浏览器运行时。原生测试读取 Windows 自带的 img0.jpg。

## 源码

| 文件 | 负责内容 |
| --- | --- |
| desktop.hpp | 多窗口生命周期、位置选择、托盘接管与整体保存 |
| popup.hpp、dialog.hpp | 菜单绘制与导航、新建、重命名、开关与删除确认 |
| main.cpp、window.hpp | 单实例、Win32 消息循环、托盘事件、DPI、显示器和桌面层级 |
| box.hpp、view.hpp | 视口布局、缓存、动效、图片预览和缩放 |
| media.hpp | 独立 STA 线程、WIC 缩放与方向、Shell 图标和失效检测 |
| drawing.hpp | Direct2D、DirectWrite、透明分层窗口与 Windows Composition 背景 |
| input.hpp | OLE 数据对象、源与目标、鼠标拖动和内部排序 |
| commands.hpp、preferences.hpp | 菜单、文件操作、托盘与设置 |
| state.hpp | 旧版导入和多盒 JSON、原子替换、备份恢复和启动项 |

## 界面测试

tests/core.cpp 是原生测试。tests/Smoke.csproj 是独立的 Windows 界面测试程序，仅开发复测需要 .NET 10 SDK。它直接启动已发布的原生 EXE，使用 .build 下的隔离测试配置和独立实例锁。界面测试示例如下。

~~~powershell
dotnet run --project tests/Smoke.csproj -c Release -- idle
dotnet run --project tests/Smoke.csproj -c Release -- visual
~~~

visual 使用 Windows 自带壁纸与项目路径，截图保存在 docs 中。multi 模式验证名称、重启和删除保护，gallery 核对并截图双盒及菜单，cross 执行真实的跨盒移动和 Ctrl 复制。另有 drag、explorer、edge、desktop 模式，分别操作鼠标、专用资源管理器目录、独立 Edge 本地测试页和 Win+D。请在空闲交互桌面上逐项执行。测试进程不属于正式运行依赖。

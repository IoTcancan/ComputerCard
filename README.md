# ComputerCard 电脑名片

简体中文 · [English](README.en.md)

ComputerCard 是一款用于电脑盘点和维修交接的 Windows x64 便携工具。点击“读取本机”，即可把 CPU、主板、内存、显卡、硬盘和网卡信息填入同一张名片，省去逐项查型号、抄参数的工夫。也可以手动建卡，把用途、故障现象或升级记录写在配置旁边。

- **随身带走整套台账。** 便携包下载不到 1 MB（990,975 字节），解压即用。空库首次运行时，整个便携目录的文件合计约 1.38 MB，已计入数据库和日志。关闭程序后，把文件夹复制到 U 盘即可带走软件和资料。
- **交接时少做一次整理。** 同事只问内存型号时，点内存行旁的“复制”就能回复；需要整机清单时，在名片预览中复制完整配置。盘点多台电脑时，还可以按搜索结果导出 CSV 或 JSON。

[下载 Windows x64 便携版 · 程序版本 1.5.2 · 构建号 8（Build 0008）](https://github.com/IoTcancan/ComputerCard/releases/tag/v1.5.2)

## 开始使用

将便携版 ZIP 解压到可写目录，运行 `ComputerCard.exe`。首次启动会在程序旁创建 `data/computers.db`。程序使用 Win32 控件和系统字体，SQLite 已编入可执行文件。迁移或升级前，请先关闭程序，再复制完整的 `data/` 目录。

- **查找与编辑**　按 `Ctrl+F` 搜索，从左侧列表选择名片，在右侧查看配置。双击名称或字段即可编辑。
- **预览与复制**　“预览名片”放大显示配置和备注，可复制配置文本。“预览名片 2”提供带年份的深色封面。
- **交换与备份**　在“数据管理”菜单中导入或导出 CSV、JSON，或备份、恢复数据库。导出范围为当前搜索结果，清空搜索即可导出全部。导入会先备份数据库，再追加记录。

## 软件界面

![主窗口：左侧选择名片，右侧查看硬件和备注](screenshots/card-details.png)

<details>
<summary>查看空库、新增名片和两种预览</summary>

![首次启动：空名片列表与可用的新增按钮](screenshots/empty-library.png)

![新增电脑名片：手动输入配置或读取本机硬件](screenshots/new-card.png)

![预览名片：按类别展示硬件，下方显示备注](screenshots/card-preview.png)

![预览名片 2：带可设置年份的深色配置封面](screenshots/cover-preview.png)

</details>

## 从源码构建

在 Windows 上安装 Visual Studio 的“使用 C++ 的桌面开发”工作负载、Windows SDK 和 PowerShell 7。在仓库根目录运行：

```powershell
pwsh -File .\build.ps1
```

脚本会定位 x64 MSVC 工具链。也可从已配置的 x64 Native Tools 环境运行同一命令。默认产物为 `dist/ComputerCard.exe`，构建日志位于 `build/logs/`。

[使用说明与 Minisign 验签命令](packaging/Support/readme.txt) · [版本记录](packaging/Support/History.txt) · [第三方声明](THIRD-PARTY-NOTICES.txt)

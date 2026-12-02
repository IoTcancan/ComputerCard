# ComputerCard 电脑名片

简体中文 · [English](README.en.md)

ComputerCard 是 Windows x64 平台的本地电脑配置台账，用于设备盘点、维修记录和配置交接。每台电脑对应一张名片，硬件信息支持本机采集和手工录入。可以单独复制部件规格，也可以按搜索结果导出 CSV 或 JSON。

Build 0008 的便携版 ZIP 约 **0.99 MB**（990,975 字节，约 0.95 MiB）。解压后，文件总大小约 **1.36 MB**。首次启动并创建空名片库后，便携目录内的文件合计约 **1.38 MB**，其中已包含数据库和运行日志。添加名片或保留更多备份后，目录会随之增大。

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

## 技术实现

- **界面。** 主程序使用 C 和 Win32 消息循环。编辑框、工具栏和列表使用系统控件，名片列表通过 `LVS_OWNERDATA` 按需提供显示内容。图标等自绘元素由 C++ 模块调用系统 Direct2D 绘制。见[主窗口](src/app.c)和[绘制代码](src/ui_paint.cpp)。
- **硬件采集。** 通过 CPUID 读取处理器标识，通过 SMBIOS 获取固件提供的硬件信息。显卡、网卡名称取自 Windows 即插即用设备属性，磁盘信息通过存储设备接口查询。采集字段的完整性取决于固件和驱动提供的数据。见[采集入口](src/hardware.c)、[SMBIOS 解析](src/hardware_smbios.c)和[设备枚举](src/hardware_devices.c)。
- **数据存储。** SQLite 编入 EXE。数据库工作线程依次执行查询、保存和导入导出，通过窗口消息通知界面。保存名片使用事务，导入前先备份数据库。大批量导入期间，后续数据库任务需要排队。见[任务队列](src/worker.c)和[存储实现](src/store.c)。

**查询规模的限制。** 搜索在名称、硬件和备注等字段上做子串匹配，再把所有匹配名片的完整字段读入内存。虚拟列表减少了控件需要保存的行数据，但查询结果仍随命中数增长。评估大规模台账时，需要分别测量搜索耗时和进程内存。

## 从源码构建

在 Windows 上安装 Visual Studio 的“使用 C++ 的桌面开发”工作负载、Windows SDK 和 PowerShell 7。在仓库根目录运行：

```powershell
pwsh -File .\build.ps1
```

脚本会定位 x64 MSVC 工具链。也可从已配置的 x64 Native Tools 环境运行同一命令。默认产物为 `dist/ComputerCard.exe`，构建日志位于 `build/logs/`。

[使用说明与 Minisign 验签命令](packaging/Support/readme.txt) · [版本记录](packaging/Support/History.txt) · [第三方声明](THIRD-PARTY-NOTICES.txt)

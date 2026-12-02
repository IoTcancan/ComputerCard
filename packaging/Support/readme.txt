电脑管理软件 1.5.2 (Build 0008) x64 · Windows 便携版

启动与数据
解压到可写目录后，双击 ComputerCard.exe。程序使用 Windows 原生控件及系统字体，SQLite 已编入主程序。
data\computers.db：电脑资料和软件设置，首次启动时创建。
data\backups：数据库备份。
data\logs：运行日志。
程序从自身目录定位 data。同一个便携目录一次只允许打开一个实例。移动或升级前，请先关闭软件，再复制完整的 data 目录。

基本操作
主窗口依次为工具栏、搜索区和工作区。Ctrl+F 定位搜索框。左侧选择电脑名片，右侧查看配置和备注。双击名称或字段可进入编辑。
点击“预览名片”打开最大化预览，直接显示电脑配置及备注。可使用标题栏还原窗口，或点击“关闭”返回。复制内容会复制配置。点击“预览名片 2”可打开深色硬件封面。右上角默认显示当前年份，点击“设置时间”可修改，设置保存在 data\cover-date.txt。
主工具栏可导入和导出 JSON。导出范围为当前搜索结果。清空搜索即可导出全部记录。导出同名文件时，确认后覆盖。右键菜单“数据管理”也提供 CSV、JSON、数据库备份和恢复。
JSON 为 UTF-8 名片数组，每项以 name 表示电脑名称，附加字段可参考导出样本。例如 [{"name":"办公电脑","cpu":"Intel Core i5","notes":"一行备注\n另一行备注"}]。导入会追加名片，先备份数据库。文件格式或字段错误时整批回滚。

校验下载
Minisign 校验公钥位于 Support\Signatures\ComputerCard.pub。请通过可信渠道核对公钥，再验证归档和程序的独立签名。
minisign -Vm ComputerCard-1.5.2-Build0008-win-x64-portable.zip -p ComputerCard.pub
minisign -Vm ComputerCard.exe -x Support\Signatures\ComputerCard.exe.minisig -p Support\Signatures\ComputerCard.pub

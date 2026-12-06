/* Interface text translation for the desktop (Windows) Hub.
 * Screens keep their English source strings; labels are translated when they
 * are drawn. Entries containing printf conversions are matched as patterns and
 * their captured values are translated too. Only built with ALICEHUB_DESKTOP_UI. */
#ifdef ALICEHUB_DESKTOP_UI
#include "hub.h"
#include "platform.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *en, *zh; } UiPair;

static const UiPair ui_pairs[] = {
    {"Font", "字体"},
    {"Shortcut: %s", "快捷键：{1}"},
    {"OK", "确定"},
    {"Press Ctrl+F to edit your search or Esc to clear it.", "按 Ctrl+F 修改搜索，按 Esc 清除搜索。"},
    {"Bundled fonts", "内置字体"},
    {"System font (Microsoft YaHei)", "系统字体（微软雅黑）"},
    {"Font changed. Games use it next launch; restart AliceHub for the menus.", "字体已切换：游戏下次启动生效，界面需重启 AliceHub。"},
    {"Library", "游戏库"},
    {"Online", "在线"},
    {"Import", "导入"},
    {"Settings", "设置"},
    {"Cannot start game", "无法启动游戏"},
    {"Engine launch failed.", "引擎启动失败。"},
    {"Online Download", "在线下载"},
    {"Browse the catalog  >", "浏览游戏目录  >"},
    {"Your games", "我的游戏"},
    {"Previous page", "上一页"},
    {"Next page", "下一页"},
    {"Add a game to its engine's games folder (%s).", "请将游戏放入对应引擎的 games 文件夹（{1}）。"},
    {"No games to show", "还没有游戏"},
    {"%zu of %zu", "第 {1} / {2} 个"},
    {"%zu games", "共 {1} 个游戏"},
    {"Enter   OK", "Enter   确定"},
    {"Enter text", "输入文字"},
    {"Enter  Confirm", "Enter  确认"},
    {"Esc  Cancel", "Esc  取消"},
    {"Ctrl+V Paste   Ctrl+U Clear", "Ctrl+V 粘贴   Ctrl+U 清空"},
    {"Unsupported or damaged settings; using defaults", "设置文件无法识别或已损坏，已使用默认设置"},
    {"Could not scan the %s library", "无法扫描{1}中的游戏库"},
    {"Some interrupted installs could not be recovered.", "部分中断的安装未能恢复。"},
    {"Some interrupted installs could not be recovered", "部分中断的安装未能恢复"},
    {"Could not read the engine result", "无法读取引擎返回结果"},
    {"Per-game override", "单独为此游戏设置"},
    {"Global profile", "全局方案"},
    {"Could not read saved profile", "无法读取已保存的按键方案"},
    {"Standard controls", "标准按键"},
    {"Could not save controls", "无法保存按键设置"},
    {"Check that storage is writable.", "请确认存储位置可以写入。"},
    {"Touch layout", "触屏布局"},
    {"Enabled", "已启用"},
    {"Disabled", "已停用"},
    {"Use global profile", "使用全局方案"},
    {"Reset global profile", "重置全局方案"},
    {"Controller profile", "手柄按键方案"},
    {"Global controls", "全局按键"},
    {"Remap", "重新映射"},
    {"Select", "选择"},
    {"Back", "返回"},
    {"Using global controls", "正在使用全局按键"},
    {"Using standard controls", "正在使用标准按键"},
    {"Could not reset controls", "无法重置按键"},
    {"In-game touch overlay", "游戏内触屏按钮"},
    {"Virtual button %zu", "虚拟按键 {1}"},
    {"%s  /  Col %u, Row %u", "{1}  /  第 {2} 列，第 {3} 行"},
    {"Toggle", "切换"},
    {"Edit", "编辑"},
    {"Reset layout", "重置布局"},
    {"Binding", "绑定"},
    {"Column (left to right)", "列（从左到右）"},
    {"Row (top to bottom)", "行（从上到下）"},
    {"%u of %u", "{1} / {2}"},
    {"Left / right to change; moving onto another button swaps positions", "左右键修改；移到其他按钮上会互换位置"},
    {"Change", "修改"},
    {"Up", "上"},
    {"Down", "下"},
    {"Left", "左"},
    {"Right", "右"},
    {"Left Stick", "左摇杆"},
    {"Right Stick", "右摇杆"},
    {"Unbound", "未绑定"},
    {"Start game", "开始游戏"},
    {"Game folder", "游戏文件夹"},
    {"Save folder", "存档文件夹"},
    {"%s  /  LOCAL GAME", "{1}  /  本地游戏"},
    {"Start", "开始"},
    {"Open", "打开"},
    {"Path is too long", "路径太长"},
    {"Selected", "已选择"},
    {"Could not save launch entry", "无法保存启动项"},
    {"Could not save text encoding", "无法保存文字编码"},
    {"Reading disc directory", "正在读取光盘目录"},
    {"Importing local game", "正在导入本地游戏"},
    {"Could not clean up the install", "无法清理安装"},
    {"Import canceled", "已取消导入"},
    {"Could not start import", "无法开始导入"},
    {"The background worker could not be started.", "后台任务无法启动。"},
    {"No folders or supported archives here", "这里没有文件夹或支持的压缩包"},
    {"Folder", "文件夹"},
    {"Import archive", "导入压缩包"},
    {"Could not read folder", "无法读取文件夹"},
    {"Game imported", "游戏已导入"},
    {"Could not refresh the library. Reopen AliceHub to see it.", "无法刷新游戏库，请重新打开 AliceHub 查看。"},
    {"Install recovery needed", "需要恢复安装"},
    {"SD recovery needed", "需要恢复存储"},
    {"Import failed", "导入失败"},
    {"Import local game", "导入本地游戏"},
    {"This PC", "此电脑"},
    {"Import folder", "导入此文件夹"},
    {"Preparing import", "正在准备导入"},
    {"Canceling import...", "正在取消导入…"},
    {"KEEP THIS SCREEN OPEN UNTIL IMPORT FINISHES", "导入完成前请不要关闭此页面"},
    {"Wait", "请稍候"},
    {"Cancel", "取消"},
    {"Could not open folder", "无法打开文件夹"},
    {"Could not open drive", "无法打开磁盘"},
    {"Move the game to a shorter path.", "请把游戏移到路径更短的位置。"},
    {"Copy created with its own save folder.", "已创建副本，并使用独立的存档文件夹。"},
    {"Game deleted. Saves kept.", "游戏已删除，存档已保留。"},
    {"Game and saves deleted.", "游戏和存档都已删除。"},
    {"Choose a valid SD folder name.", "请输入有效的文件夹名称。"},
    {"An install or save folder already uses that name.", "已有安装或存档文件夹使用了这个名称。"},
    {"Could not copy the game. Check the SD card and free space.", "无法复制游戏，请检查磁盘和剩余空间。"},
    {"Could not delete the game. Saves were not touched.", "无法删除游戏，存档未受影响。"},
    {"Game deleted, but its saves could not be removed.", "游戏已删除，但存档未能删除。"},
    {"SD card operation failed.", "磁盘操作失败。"},
    {"Copy", "复制"},
    {"Delete", "删除"},
    {"Wait for active downloads or installs to finish.", "请等待正在进行的下载或安装完成。"},
    {"Copying game...", "正在复制游戏…"},
    {"Deleting game...", "正在删除游戏…"},
    {"Please wait...", "请稍候…"},
    {"Please wait", "请稍候"},
    {"Too many operations are running.", "正在进行的操作太多。"},
    {"Could not start the storage operation.", "无法开始存储操作。"},
    {"Continue", "继续"},
    {"Could not refresh the library.", "无法刷新游戏库。"},
    {"Create a numbered copy", "创建编号副本"},
    {"Starts with empty saves", "从空存档开始"},
    {"Choose a name for the copy", "为副本取名"},
    {"Copy game", "复制游戏"},
    {"Cannot make a copy", "无法创建副本"},
    {"Could not find a free folder name.", "找不到可用的文件夹名称。"},
    {"Name this copy", "为这个副本命名"},
    {"This name identifies its game and save folders.", "此名称用于区分它的游戏和存档文件夹。"},
    {"Continue to save options", "继续设置存档选项"},
    {"Delete this installation?", "删除这个游戏？"},
    {"Delete game, keep saves", "删除游戏，保留存档"},
    {"Default", "默认"},
    {"Delete game and saves", "删除游戏和存档"},
    {"Cannot be undone", "此操作无法撤销"},
    {"Also delete this installation's saves?", "同时删除这个游戏的存档吗？"},
    {"Delete installation", "删除游戏"},
    {"Search your games", "搜索我的游戏"},
    {"Enter part of a game name", "输入游戏名称的一部分"},
    {"ENGINE", "引擎"},
    {"NAME", "名称"},
    {"SEARCH: %s  /  SORT: %s", "搜索：{1}  /  排序：{2}"},
    {"ALL ENGINES  /  SORT: %s", "全部引擎  /  排序：{1}"},
    {"No matching games", "没有匹配的游戏"},
    {"Press X to edit your search or B to clear it.", "按 X 修改搜索，按 Esc 清除搜索。"},
    {"Details", "详情"},
    {"Clear", "清除"},
    {"Exit", "退出"},
    {"Search", "搜索"},
    {"Looking for game data", "正在查找游戏数据"},
    {"Looking for disc images", "正在查找光盘镜像"},
    {"Checking companion disc", "正在检查附带光盘"},
    {"Could not create temporary storage on SD.", "无法创建临时文件。"},
    {"Choose an existing folder, ZIP or ISO on SD.", "请选择已有的文件夹、ZIP 或 ISO。"},
    {"Source path is too long.", "源路径太长。"},
    {"Disc image path is too long.", "光盘镜像路径太长。"},
    {"Could not extract archive. It may be invalid, unsupported or too large for the SD card.", "无法解压：文件可能已损坏、不受支持或空间不足。"},
    {"No playable System 3, 3.5 or 4 game data was found.", "没有找到可运行的 System 3、3.5 或 4 游戏数据。"},
    {"Could not read the disc set. Choose one game folder or one numbered set of ISO images.", "无法读取光盘组。请选择一个游戏文件夹或一组编号的 ISO 镜像。"},
    {"The game folder name is invalid or too long.", "游戏文件夹名称无效或太长。"},
    {"Could not prepare the game directory on SD. Try again after other installs finish.", "无法准备游戏目录，请在其他安装完成后重试。"},
    {"A game with this folder name is already installed.", "已安装了同名文件夹的游戏。"},
    {"Could not stage the game. Check the available SD card space.", "无法暂存游戏，请检查剩余空间。"},
    {"Could not publish the game to the library.", "无法把游戏加入游戏库。"},
    {"Adding game to the library", "正在加入游戏库"},
    {"Could not clean up the install. Restart AliceHub before retrying.", "无法清理安装，请重启 AliceHub 后重试。"},
    {"Copying installed files", "正在复制已安装文件"},
    {"Restoring original files", "正在恢复原始文件"},
    {"Local archive", "本地压缩包"},
    {"Reading archive", "正在读取压缩包"},
    {"Applying archive", "正在应用压缩包"},
    {"The installed game could not be identified.", "无法识别已安装的游戏。"},
    {"Could not open an install transaction. SD storage may be busy.", "无法开始安装，存储可能正忙。"},
    {"The patch does not match this installed game.", "补丁与已安装的游戏不匹配。"},
    {"Could not stage the installed game. Check free SD space.", "无法暂存已安装的游戏，请检查剩余空间。"},
    {"Could not update the standalone CG patch.", "无法更新独立 CG 补丁。"},
    {"The installed overlay's restore record is unreadable.", "已安装补丁的恢复记录无法读取。"},
    {"Could not restore the previous overlay.", "无法恢复之前的补丁。"},
    {"Could not apply the archive. The installed game was not changed.", "无法应用压缩包，已安装的游戏未改动。"},
    {"Could not install the required full release.", "无法安装所需的完整版本。"},
    {"Could not download, verify or apply the overlay archive.", "无法下载、校验或应用补丁包。"},
    {"The staged game did not pass verification or could not be published.", "暂存的游戏未通过校验或无法发布。"},
    {"Verifying staged game", "正在校验游戏"},
    {"Publishing on SD", "正在写入"},
    {"Rollback is incomplete. Restart AliceHub to recover this game.", "回滚未完成，请重启 AliceHub 恢复此游戏。"},
    {"Chinese translation", "中文汉化"},
    {"Uncensored CG patch", "无修正 CG 补丁"},
    {"Mods and patches", "模组与补丁"},
    {"Restore record unreadable", "恢复记录无法读取"},
    {"Not installed", "未安装"},
    {"Installed: %s", "已安装：{1}"},
    {"Installed", "已安装"},
    {"Downloading overlay", "正在下载补丁"},
    {"Could not initialize HTTPS.", "无法初始化 HTTPS。"},
    {"Network unavailable.", "网络不可用。"},
    {"Fetching available releases", "正在获取可用版本"},
    {"No valid overlay releases were found.", "没有找到可用的补丁版本。"},
    {"Enable Online access or wait for the other download.", "请开启在线下载，或等待其他下载完成。"},
    {"Could not start the overlay worker.", "无法启动补丁任务。"},
    {"Overlay updated; library refresh failed.", "补丁已更新，但游戏库刷新失败。"},
    {"Overlay removed.", "补丁已移除。"},
    {"Overlay installed.", "补丁已安装。"},
    {"Rollback is incomplete", "回滚未完成"},
    {"Canceled.", "已取消。"},
    {"Overlay operation failed", "补丁操作失败"},
    {"Preparing...", "正在准备…"},
    {"Canceling...", "正在取消…"},
    {"Cancelling...", "正在取消…"},
    {"Starting...", "正在开始…"},
    {"KEEP THIS SCREEN OPEN", "请不要关闭此页面"},
    {"Mods, translation and patches", "模组、汉化与补丁"},
    {"No overlay catalog for this game", "这个游戏没有可用的补丁目录"},
    {"Could not match the installed game files to a supported title.", "已安装的游戏文件与支持的作品不匹配。"},
    {"Browse online releases", "浏览在线版本"},
    {"Enable online access", "开启在线下载"},
    {"Local install and removal do not require internet", "本地安装和移除不需要联网"},
    {"Remove", "移除"},
    {"Install an overlay from %s", "从{1}安装补丁"},
    {"Enter a ZIP, RAR or 7z path", "输入 ZIP、RAR 或 7z 文件路径"},
    {"Enter a ZIP, RAR or 7z path starting with %s.", "输入以 {1} 开头的 ZIP、RAR 或 7z 路径。"},
    {"Required full release unavailable", "所需的完整版本不可用"},
    {"This patch cannot be installed by itself.", "此补丁不能单独安装。"},
    {"Remove overlay?", "移除补丁？"},
    {"Install overlay?", "安装补丁？"},
    {"Only the standalone CG patch will be removed.", "只会移除独立 CG 补丁。"},
    {"The files replaced by this overlay will be restored.", "被此补丁替换的文件将会恢复。"},
    {"Installs the required full release if needed, followed by this patch.", "如有需要会先安装完整版本，再安装此补丁。"},
    {"The installed game is backed up before publishing. Saves are not changed.", "写入前会备份已安装的游戏，存档不受影响。"},
    {"Confirm", "确认"},
    {"Removing cached downloads", "正在删除下载缓存"},
    {"Fetching manifest", "正在获取清单"},
    {"Network unavailable", "网络不可用"},
    {"Could not initialize HTTPS", "无法初始化 HTTPS"},
    {"Could not remove the download cache", "无法删除下载缓存"},
    {"Operation could not finish", "操作未能完成"},
    {"Manifest request paused; press A to retry", "清单请求已暂停，按 Enter 重试"},
    {"Canceled; partial files removed", "已取消，未完成的文件已删除"},
    {"Verified and installed", "已校验并安装"},
    {"Installed, but the SD library could not be refreshed", "已安装，但游戏库未能刷新"},
    {"Paused; partial files kept", "已暂停，已下载部分已保留"},
    {"Another online operation is running", "另一个在线操作正在进行"},
    {"Online access or SD install recovery is unavailable", "在线下载或安装恢复不可用"},
    {"Could not start the online worker", "无法启动在线任务"},
    {"Online Download terms", "在线下载条款"},
    {"DISCLAIMER & TERMS OF USE", "免责声明与使用条款"},
    {"Read the full terms on GitHub before enabling online downloads.", "开启在线下载前，请在 GitHub 上阅读完整条款。"},
    {"Read & Agree", "阅读并同意"},
    {"Decline", "拒绝"},
    {"Open in browser", "在浏览器中打开"},
    {"Browser unavailable. Use another device.", "无法打开浏览器，请使用其他设备查看。"},
    {"Could not save Online Install consent", "无法保存在线下载的同意记录"},
    {"Online access", "在线下载"},
    {"Stop Online Install", "停止在线下载"},
    {"Online Install is off", "在线下载未开启"},
    {"Disabling pauses active work. Local games remain available.", "关闭后会暂停进行中的任务，本地游戏仍可使用。"},
    {"Online access is optional. Accept the terms to use the catalog.", "在线下载是可选功能，同意条款后即可使用游戏目录。"},
    {"Disable", "关闭"},
    {"Read terms", "阅读条款"},
    {"Could not disable Online Install on SD", "无法关闭在线下载"},
    {"Online catalog", "在线游戏目录"},
    {"ALICEHUB CDN", "AliceHub CDN"},
    {"Online installs are unavailable. Local games can still be used.", "在线下载不可用，本地游戏仍可使用。"},
    {"Tasks", "任务"},
    {"Read and accept the terms before contacting the CDN.", "连接 CDN 前请先阅读并同意条款。"},
    {"Press Y to change the search.", "按 Tab 修改搜索。"},
    {"Search by name (Chinese, English or Japanese)", "输入游戏名搜索（中文、英文、日文均可）"},
    {"Try another name, or press Esc to clear the search.", "换个名字试试，或按 Esc 清空搜索。"},
    {"Clear search", "清空搜索"},
    {"All", "全部"},
    {"Has Chinese", "有中文"},
    {"No Chinese", "无中文"},
    {"Japanese text", "日文"},
    {"Chinese text", "中文"},
    {"Chinese text (JP glyphs)", "中文（日式字形）"},
    {"English text", "英文"},
    {"Japanese text · CN patch in Mods", "日文 · Mods 有汉化补丁"},
    {"Search the online catalog", "搜索在线游戏目录"},
    {"Online manifest", "在线清单"},
    {"You can go back without waiting.", "可以直接返回，无需等待。"},
    {"Could not load install details", "无法加载安装详情"},
    {"Retry", "重试"},
    {"Engine", "引擎"},
    {"Status", "状态"},
    {"Folder occupied", "文件夹已被占用"},
    {"Remaining download (upper estimate)", "剩余下载量（估计上限）"},
    {"Staged files (plus archive expansion)", "暂存文件（含解压空间）"},
    {"Staged files", "暂存文件"},
    {"Free SD space (old install stays until commit)", "剩余空间（旧版本在完成前保留）"},
    {"Review update", "确认更新"},
    {"Review install", "确认安装"},
    {"Update game", "更新游戏"},
    {"Install game", "安装游戏"},
    {"Replace installed game files?", "替换已安装的游戏文件？"},
    {"Download and install?", "下载并安装？"},
    {"Mods and game edits are replaced. Separate saves are kept.", "模组和对游戏的修改会被替换，独立存档会保留。"},
    {"The download is verified before adding the game to your library.", "下载内容会先校验，再加入游戏库。"},
    {"Update", "更新"},
    {"Install", "安装"},
    {"Active", "进行中"},
    {"Failed", "失败"},
    {"Done", "完成"},
    {"Paused", "已暂停"},
    {"Canceled", "已取消"},
    {"Download tasks", "下载任务"},
    {"No download tasks", "没有下载任务"},
    {"Install a title from the online catalog to see its progress here.", "从在线游戏目录安装游戏后，可在这里查看进度。"},
    {"Pause", "暂停"},
    {"Clear cache", "清除缓存"},
    {"Dismiss", "关闭"},
    {"Could not write download to SD", "无法写入下载文件"},
    {"Server sent an invalid download range or length", "服务器返回的下载范围或长度无效"},
    {"Incomplete response", "响应不完整"},
    {"Could not check the SD install path", "无法检查安装路径"},
    {"Could not read free SD space", "无法读取剩余空间"},
    {"Checking installed files and free space", "正在检查已安装文件和剩余空间"},
    {"Not enough SD space for remaining downloads and staged files", "剩余空间不足，无法完成下载和暂存"},
    {"Unpacking verified archive", "正在解压已校验的压缩包"},
    {"Committing verified install", "正在完成安装"},
    {"Engine startup failed", "引擎启动失败"},
    {"Local storage", "本地存储"},
    {"Game path is too long", "游戏路径太长"},
    {"Cannot open the game folder", "无法打开游戏文件夹"},
    {"Cannot create a writable save folder", "无法创建可写入的存档文件夹"},
    {"Could not spawn engine process", "无法启动引擎进程"},
    {"Lost contact with engine process", "与引擎进程失去连接"},
    {"%s exited with status %d", "{1} 已退出（状态码 {2}）"},
    {"%s crashed (exception 0x%08X)", "{1} 崩溃（异常 0x{2}）"},
    {"Engine executable not found: %.120s", "找不到引擎程序：{1}"},
    {"Could not start engine process (Windows error %lu)", "无法启动引擎进程（Windows 错误 {1}）"},
    {"WINDOWS HUB", "WINDOWS 版"},
    {"Finding saves", "正在查找存档"},
    {"Reading save", "正在读取存档"},
    {"Saving changes", "正在保存修改"},
    {"Restoring previous save", "正在恢复之前的存档"},
    {"Working", "处理中"},
    {"Changes saved", "修改已保存"},
    {"Previous save restored", "已恢复之前的存档"},
    {"Save editor", "存档编辑器"},
    {"Could not start the save worker.", "无法启动存档任务。"},
    {"Presets", "预设"},
    {"Discard", "放弃"},
    {"Save edits", "保存修改"},
    {"Invalid value", "数值无效"},
    {"Unsaved changes", "有未保存的修改"},
    {"Apply preset", "应用预设"},
    {"Selected preset", "已选预设"},
    {"Confirm save change", "确认修改存档"},
    {"Prepare SD folders", "准备文件夹"},
    {"Import and Sync", "导入与同步"},
    {"Import from SD", "从文件夹导入"},
    {"Export original saves", "导出原始存档"},
    {"Export PC-compatible saves", "导出 PC 兼容存档"},
    {"Create backup", "创建备份"},
    {"Backups", "备份"},
    {"Restore latest backup", "恢复最新备份"},
    {"Sync new files both ways", "双向同步新文件"},
    {"Sync", "同步"},
    {"Pull from sync folder", "从同步文件夹拉取"},
    {"Push to sync folder", "推送到同步文件夹"},
    {"Working on %s...", "正在处理 {1}…"},
    {"Import and Sync folders are ready.", "导入与同步文件夹已就绪。"},
    {"%u copied, %u conflicts left unchanged.", "已复制 {1} 个，{2} 个冲突未改动。"},
    {"%u exported, %u converted to PC format.", "已导出 {1} 个，其中 {2} 个转换为 PC 格式。"},
    {"%u files copied.", "已复制 {1} 个文件。"},
    {"Could not start save operation", "无法开始存档操作"},
    {"Save manager", "存档管理"},
    {"Full-CG save", "全CG存档"},
    {"Search & install  >", "搜索并安装  >"},
    {"Search the web for a full-CG save", "在网上搜索全CG存档"},
    {"Opens your browser (Chinese keywords)", "在浏览器中打开（中文关键词）"},
    {"Search Japanese sites", "搜索日文网站"},
    {"Opens your browser (Japanese keywords)", "在浏览器中打开（日文关键词）"},
    {"Open import folder", "打开导入文件夹"},
    {"Extract the downloaded save here", "把下载的存档解压到这里"},
    {"Install full-CG save", "安装全CG存档"},
    {"Merges into this game's saves; backs up first", "合并到本游戏存档，会先自动备份"},
    {"Built-in full unlock", "内置全解锁"},
    {"Save editor > Install full unlock", "存档编辑器 > 安装全解锁"},
    {"Built-in CG unlock", "内置 CG 解锁"},
    {"In game: F1 > Live modifiers > Unlock All CG", "游戏中按 F1 > 实时修改 > 解锁全部 CG…"},
    {"In game: F1 > Unlock all CG & replays", "游戏中按 F1 > 解锁全部 CG 和回想"},
    {"Show all CG & replays: On", "显示全部 CG 和回想：开"},
    {"Show all CG & replays: Off", "显示全部 CG 和回想：关"},
    {"Gallery shows everything; your saves are untouched", "鉴赏模式全部可看；不改动你的存档，可随时关闭"},
    {"Select to unlock the whole gallery (undo any time)", "选中即可解锁整个鉴赏模式（随时可关闭）"},
    {"Could not change the gallery setting", "无法更改鉴赏设置"},
    {"Start the game once so its save folder exists, then try again.", "请先启动一次游戏，让它创建存档文件夹，然后再试。"},
    {"Could not open the browser", "无法打开浏览器"},
    {"Search for the game's full-CG save manually.", "请手动搜索该游戏的全CG存档。"},
    {"Could not create the import folder", "无法创建导入文件夹"},
    {"Import folder", "导入文件夹"},
    {"Start the game, press F1, open Live modifiers and choose Unlock All CG.", "启动游戏后按 F1，进入「实时修改」，选择「解锁全部 CG」开头的那一项。"},
    {"Load any save, press F1, choose Unlock all CG & replays, then save the game once.", "进入游戏（读任意存档）后按 F1，选择「解锁全部 CG 和回想」，然后再存一次档。"},
    {"Choose an installed game", "选择已安装的游戏"},
    {"No installed games", "没有已安装的游戏"},
    {"Add a game to its engine's games folder on the SD card.", "请将游戏放入对应引擎的 games 文件夹。"},
    {"Save operation stopped", "存档操作已停止"},
    {"Save operation ended.", "存档操作已结束。"},
    {"SD folder", "存档文件夹"},
    {"Save manager folder", "存档管理文件夹"},
    {"Merge imported saves? Existing files are backed up first.", "合并导入的存档？现有文件会先备份。"},
    {"Replace the SaveData export folder?", "替换 SaveData 导出文件夹？"},
    {"Replace the PC_SaveData export folder?", "替换 PC_SaveData 导出文件夹？"},
    {"Replace all active saves? Existing files are backed up first.", "替换所有当前存档？现有文件会先备份。"},
    {"Copy missing files both ways? Different files are left untouched.", "双向复制缺少的文件？内容不同的文件不会改动。"},
    {"Use SD copies for matching files? Active saves are backed up first.", "对同名文件使用文件夹中的版本？当前存档会先备份。"},
    {"Use active saves for matching files in the sync folder?", "用当前存档覆盖同步文件夹中的同名文件？"},
    {"Library sort order", "游戏库排序"},
    {"By engine", "按引擎"},
    {"By name", "按名称"},
    {"Rescan game folders", "重新扫描游戏文件夹"},
    {"Could not save settings", "无法保存设置"},
    {"Game library refreshed", "游戏库已刷新"},
    {"Could not scan the game library", "无法扫描游戏库"},
    {"General", "常规"},
    {"Games & input", "游戏与按键"},
    {"Storage & saves", "存储与存档"},
    {"Help & about", "帮助与关于"},
    {"Window, library order and game folders", "语言、字体、窗口、游戏库排序和游戏文件夹"},
    {"Add games from disk and set up controllers", "从磁盘导入游戏，设置手柄"},
    {"Catalog, downloads, access and updates", "游戏目录、下载任务、在线下载开关和更新"},
    {"Saves, backups and disk usage", "存档、备份和磁盘占用"},
    {"Manual, logs, licenses and links", "说明书、日志、许可证和链接"},
    {"Window mode", "窗口模式"},
    {"Fullscreen  (F11)", "全屏  (F11)"},
    {"Windowed  (F11)", "窗口  (F11)"},
    {"Scan now", "立即扫描"},
    {"Open  >", "打开  >"},
    {"Check that the AliceHub-data folder is writable.", "请确认 AliceHub-data 文件夹可以写入。"},
    {"ALICEHUB  /  WINDOWS", "AliceHub  /  Windows"},
    {"Scan", "扫描"},
    {"Interface language", "界面语言"},
    {"Could not read storage", "无法读取存储信息"},
    {"Some cache files could not be cleared", "部分缓存文件未能清除"},
    {"Cache & Storage", "缓存与存储"},
    {"Some usage figures are unavailable", "部分占用数据不可用"},
    {"Games, saves and downloads are not deleted", "不会删除游戏、存档和下载内容"},
    {"Clear Cache", "清除缓存"},
    {"Free space", "剩余空间"},
    {"Total capacity", "总容量"},
    {"Games", "游戏"},
    {"Saves", "存档"},
    {"Refresh", "刷新"},
    {"Only temporary cache files will be deleted. Games, saves and downloads are kept.", "只会删除临时缓存，游戏、存档和下载内容都会保留。"},
    {"Delete temporary cache", "删除临时缓存"},
    {"Could not read the file", "无法读取文件"},
    {"Page", "页"},
    {"Game Manual", "游戏说明书"},
    {"Offline text view", "离线文本查看"},
    {"Manual not found", "找不到说明书"},
    {"Open Source Licenses", "开源许可证"},
    {"Bundled license texts", "随附的许可证文本"},
    {"About & Links", "关于与链接"},
    {"Report an issue", "反馈问题"},
    {"QQ Group", "QQ 交流群"},
    {"Browser unavailable", "无法打开浏览器"},
    {"Error Reports", "错误报告"},
    {"Most recent game launch error", "最近一次游戏启动错误"},
    {"No logs yet", "还没有日志"},
    {"View log", "查看日志"},
    {"Export report", "导出报告"},
    {"Export to SD card", "导出到文件夹"},
    {"Report exported", "报告已导出"},
    {"Could not export the report", "无法导出报告"},
    {"Check for updates", "检查更新"},
    {"AliceHub update available in Settings", "AliceHub 有可用更新：请查看设置"},
    {"AliceHub update available", "AliceHub 有可用更新"},
    {"Check the latest GitHub release on startup.", "启动时检查 GitHub 上的最新版本。"},
    {"Enable", "开启"},
    {"View release", "查看版本"},
    {"On", "开"},
    {"Off", "关"},
    {"Run", "运行"},
    {"Reset", "重置"},
    /* Patterns and labels added by the localisation review. */
    {"GLOBAL  /  ALICEHUB", "全局  /  AliceHub"},
    {"Page %zu / %zu", "第 {1} / {2} 页"},
    {"Bundled license texts · Page %zu / %zu", "随附的许可证文本 · 第 {1} / {2} 页"},
    {"Reading storage…", "正在读取存储信息…"},
    {"Copy complete", "复制完成"},
    {"Copy failed", "复制失败"},
    {"Delete complete", "删除完成"},
    {"Delete failed", "删除失败"},
    {"%.105s · %.1f MiB/s", "{1} · {2} MiB/s"},
    {"%u%% %s", "{1}% {2}"},
    {"Download", "下载"},
    {"Manifest", "清单"},
    {"%s: HTTP %ld", "{1}：HTTP {2}"},
    {"SHA-256 mismatch: %.128s", "SHA-256 校验不一致：{1}"},
    {"Invalid manifest or file exceeds FAT32 limit", "清单无效，或文件超过 FAT32 大小限制"},
    {"No supported engine or install path in this manifest", "清单里没有支持的引擎或安装路径"},
    {"Could not read verified payload", "无法读取已校验的文件"},
    {"Could not stage and verify game file", "无法暂存并校验游戏文件"},
    {"Could not open archive", "无法打开压缩包"},
    {"Archive is unsupported, unsafe or too large for the SD card", "压缩包不受支持、不安全或超出剩余空间"},
    {"Install target changed or contains a different game; reopen the catalog entry", "安装位置已变化或其中是另一个游戏，请重新打开该游戏的目录页"},
    {"Could not begin the install transaction", "无法开始安装"},
    {"Install target changed during staging", "暂存期间安装位置发生了变化"},
    {"Could not prepare download cache", "无法准备下载缓存"},
    {"Invalid manifest entry order", "清单条目顺序无效"},
    {"Staged game failed the engine startup check", "暂存的游戏没有通过引擎启动检查"},
    {"Could not commit the game transaction", "无法完成游戏安装"},
    {"SD rollback incomplete; restart the Hub to recover", "回滚未完成，请重启 AliceHub 恢复"},
    {"Could not convert %.115s to PC format.", "无法把 {1} 转换为 PC 格式。"},
    {"Save publication is pending recovery in %.110s.", "{1} 中的存档写入待恢复。"},
    {"Not enough memory for save transfer.", "内存不足，无法传输存档。"},
    {"Cancelled.", "已取消。"},
    {"No readable System 4 launcher or script", "找不到可读取的 System 4 启动文件或脚本"},
    {"No readable scenario ALD or xsystem35.gr", "找不到可读取的剧本 ALD 或 xsystem35.gr"},
    {"Missing or invalid System 3 scenario disk (ADISK.DAT, GDISK.DAT, or AGAME.DAT)", "缺少 System 3 剧本盘，或文件无效（ADISK.DAT、GDISK.DAT 或 AGAME.DAT）"},
    {"Failed to resolve AliceHub data directory", "无法确定 AliceHub 数据文件夹"},
    {"Data directory path is too long", "数据文件夹路径太长"},
    {"Out of memory preparing engine environment", "内存不足，无法准备引擎环境"},
    {"Out of memory preparing engine command line", "内存不足，无法准备引擎命令行"},
    /* Rance 10 save editor */
    {"Global save", "全局存档"},
    {"Account-wide progress", "跨周目的全局进度"},
    {"Install full unlock", "安装全解锁"},
    {"Gallery and global progress", "鉴赏和全局进度"},
    {"Restore pre-unlock saves", "恢复解锁前的存档"},
    {"Undo full unlock", "撤销全解锁"},
    {"Progress save", "进度存档"},
    {"Offline editing is available for Rance 10.", "离线编辑目前只支持兰斯10。"},
    {"Could not read the SD save folder.", "无法读取存档文件夹。"},
    {"No progress saves found", "没有找到进度存档"},
    {"The save path is too long.", "存档路径太长。"},
    {"Apply multiple changes", "一次修改多项数值"},
    {"Restore previous save", "恢复之前的存档"},
    {"Undo offline edits", "撤销离线修改"},
    {"Not set", "未设置"},
    {"%s  (unsaved)", "{1}  （未保存）"},
    {"Select a value to edit it", "选择一项即可修改"},
    {"No readable global save data; install full unlock first.", "没有可读取的全局存档，请先安装全解锁。"},
    {"Could not read this save.", "无法读取这个存档。"},
    {"Enter 0 or 1", "输入 0 或 1"},
    {"Enter a nonnegative number", "输入不小于 0 的数"},
    {"Enter a whole number", "输入整数"},
    {"Enter a number in the allowed range.", "请输入允许范围内的数值。"},
    {"Could not queue this change.", "无法记录这项修改。"},
    {"Save or discard your manual changes before using a preset.", "使用预设前，请先保存或放弃手动修改。"},
    {"Save presets", "存档预设"},
    {"Select a preset to confirm before overwriting your save.", "选择一个预设，覆盖存档前会再确认一次。"},
    {"Could not prepare this preset for the selected save.", "无法为所选存档准备这个预设。"},
    {"Gallery and global progress will be replaced. Existing files are backed up.", "鉴赏和全局进度会被替换，现有文件会先备份。"},
    {"\"%s\" will bulk-overwrite this save. A pre-edit backup is created first.", "「{1}」会批量覆盖这个存档，修改前会先创建备份。"},
    {"Bulk card/character or completion edits will overwrite this save. A backup is created first.", "批量修改卡片／角色或完成度会覆盖这个存档，会先创建备份。"},
    {"This replaces the current data with the backup.", "将用备份替换当前数据。"},
    {"Installing full unlock", "正在安装全解锁"},
    {"Restoring pre-unlock saves", "正在恢复解锁前的存档"},
    {"Full unlock installed", "全解锁已安装"},
    {"Install incomplete; retry or restore the unlock backup", "安装未完成，请重试或恢复解锁前的备份"},
    {"Pre-unlock saves restored", "已恢复解锁前的存档"},
    {"Restore incomplete; check SD card and retry", "恢复未完成，请检查磁盘后重试"},
    {"Some changes could not be saved; use Restore to undo", "部分修改未能保存，可用「恢复之前的存档」撤销"},
    {"Max Resources & Stats", "资源与能力全满"},
    {"100% Treasure Drop", "宝物 100% 掉落"},
    {"All Cards x99 & 5★", "全部卡片 x99 并升到 5★"},
    {"Max Armies & 0 Casualties", "兵力全满且零伤亡"},
    {"Max CP, Medals & Bonuses", "CP、勋章和加成全满"},
    {"Current turn", "当前回合"},
    {"Chapter", "章节"},
    {"Difficulty", "难度"},
    {"Battle count", "战斗次数"},
    {"Food tickets", "食券"},
    {"Medals", "勋章"},
    {"Friend points", "友情点数"},
    {"Total EXP", "总经验值"},
    {"Party rank", "队伍等级"},
    {"Item star bonus", "道具星级加成"},
    {"Rare pity count", "稀有保底计数"},
    {"Zippo count", "Zippo 数量"},
    {"Party HP", "队伍 HP"},
    {"Max party HP", "队伍最大 HP"},
    {"Deploy slots", "出战人数"},
    {"Lock party stats", "锁定队伍能力"},
    {"Party attack", "队伍攻击力"},
    {"Physical attack bonus %", "物理攻击加成 %"},
    {"Magic attack bonus %", "魔法攻击加成 %"},
    {"Physical defence bonus %", "物理防御加成 %"},
    {"Magic defence bonus %", "魔法防御加成 %"},
    {"Critical hit bonus %", "暴击加成 %"},
    {"Multi-hit bonus %", "连击加成 %"},
    {"EXP bonus %", "经验值加成 %"},
    {"Treasure bonus %", "宝物加成 %"},
    {"Human population", "人类人口"},
    {"Human casualties", "人类死亡数"},
    {"Curse turns", "诅咒回合数"},
    {"Rare luck", "稀有运"},
    {"Sea fleet strength", "海上舰队兵力"},
    {"Leazas allied strength", "利萨斯友军兵力"},
    {"Helman allied strength", "赫尔曼友军兵力"},
    {"Zeth allied strength", "泽斯友军兵力"},
    {"Free Cities allied strength", "自由都市友军兵力"},
    {"Leazas enemy strength", "利萨斯敌军兵力"},
    {"Helman enemy strength", "赫尔曼敌军兵力"},
    {"Zeth enemy strength", "泽斯敌军兵力"},
    {"Free Cities enemy strength", "自由都市敌军兵力"},
    {"Set every card stack", "所有卡片张数"},
    {"Minimum card attack", "卡片攻击力下限"},
    {"Minimum card HP", "卡片 HP 下限"},
    {"Minimum character stars", "角色星级下限"},
    {"Set every character's EXP", "所有角色经验值"},
    {"Clear CP", "通关 CP"},
    {"Part 2 max CP", "第二部 CP 上限"},
    {"Auto battle medals", "自动战斗勋章"},
    {"Achievement points", "成就点数"},
    {"Total clears", "总通关次数"},
    {"Rank A clears", "A 评价通关次数"},
    {"Rank B clears", "B 评价通关次数"},
    {"Rank C clears", "C 评价通关次数"},
    {"Best score", "最高分"},
    {"Demon lord minimum turn", "魔王线最短回合"},
    {"Part 2 minimum turn", "第二部最短回合"},
    {"Part 2 cleared", "第二部已通关"},
    {"Monsterpedia unlocked", "怪物图鉴已解锁"},
    {"All trophies complete", "全部奖杯已达成"},
    {"All cards collected", "全部卡片已收集"},
    {"Global play count", "总游玩次数"},
    {"Global item star rank", "全局道具星级"},
    {"Set all character ranks", "所有角色等级"},
    {"Set all carry-over card counts", "所有继承卡片张数"},
    {"Leader attack ratio", "主角攻击倍率"},
    {"Trophy EXP bonus %", "奖杯经验值加成 %"},
    {"Trophy stat cap %", "奖杯能力上限 %"},
};

enum { MAX_CAPS = 4, RING = 8, OUT_SIZE = 1024 };

static int ui_lang = HUB_UI_LANG_ZH;

int hub_ui_language(void) { return ui_lang; }

static void language_path(char path[HUB_PATH_SIZE])
{
    snprintf(path, HUB_PATH_SIZE, "%s/ui-language.txt", hub_root());
}

void hub_ui_language_load(void)
{
    char path[HUB_PATH_SIZE], value[16] = {0};
    language_path(path);
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    if (fgets(value, sizeof(value), f))
        ui_lang = !strncmp(value, "en", 2) ? HUB_UI_LANG_EN : HUB_UI_LANG_ZH;
    fclose(f);
}

bool hub_ui_set_language(int language)
{
    ui_lang = language == HUB_UI_LANG_EN ? HUB_UI_LANG_EN : HUB_UI_LANG_ZH;
    char path[HUB_PATH_SIZE];
    language_path(path);
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    fputs(ui_lang == HUB_UI_LANG_EN ? "en\n" : "zh\n", f);
    return fclose(f) == 0;
}

static int game_font_mode = -1;

static void font_mode_path(char path[HUB_PATH_SIZE])
{
    snprintf(path, HUB_PATH_SIZE, "%s/font-mode.txt", hub_root());
}

int hub_game_font_mode(void)
{
    if (game_font_mode < 0) {
        game_font_mode = 0;
        char path[HUB_PATH_SIZE], value[16] = {0};
        font_mode_path(path);
        FILE *f = fopen(path, "r");
        if (f) {
            if (fgets(value, sizeof(value), f) && !strncmp(value, "bundled", 7))
                game_font_mode = 1;
            fclose(f);
        }
    }
    return game_font_mode;
}

bool hub_set_game_font_mode(int mode)
{
    game_font_mode = mode == 1 ? 1 : 0;
    char path[HUB_PATH_SIZE];
    font_mode_path(path);
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    fputs(game_font_mode == 1 ? "bundled\n" : "system\n", f);
    return fclose(f) == 0;
}

/* Length of the printf conversion at pat (which points at '%'), or 0. */
static size_t conversion_length(const char *pat)
{
    size_t i = 1;
    while (pat[i] && strchr("-+ #0", pat[i]))
        ++i;
    while (isdigit((unsigned char)pat[i]) || pat[i] == '.' || pat[i] == '*')
        ++i;
    while (pat[i] && strchr("hlzjtL", pat[i]))
        ++i;
    if (!pat[i] || !strchr("diouxXfFeEgGcsp", pat[i]))
        return 0;
    return i + 1;
}

static bool match(const char *pat, const char *s, const char **caps, size_t *lens, int depth)
{
    while (*pat) {
        if (*pat == '%' && pat[1] == '%') {
            if (*s != '%')
                return false;
            pat += 2;
            ++s;
            continue;
        }
        size_t conv = *pat == '%' ? conversion_length(pat) : 0;
        if (conv) {
            if (depth >= MAX_CAPS)
                return false;
            size_t rest = strlen(s);
            /* Numeric conversions only capture digits, so game titles such as
             * "Rance 03: Fall of Leazas" never match "%zu of %zu". */
            if (strchr("diuxXf", pat[conv - 1])) {
                size_t digits = 0;
                while (digits < rest && (isdigit((unsigned char)s[digits]) || s[digits] == '.' ||
                                         s[digits] == ',' || (!digits && s[digits] == '-')))
                    ++digits;
                rest = digits;
            }
            for (size_t k = 1; k <= rest; ++k) {
                if (match(pat + conv, s + k, caps, lens, depth + 1)) {
                    caps[depth] = s;
                    lens[depth] = k;
                    return true;
                }
            }
            return false;
        }
        if (*pat != *s)
            return false;
        ++pat;
        ++s;
    }
    return *s == '\0';
}

static const char *exact(const char *text)
{
    for (size_t i = 0; i < sizeof(ui_pairs) / sizeof(*ui_pairs); ++i)
        if (!strcmp(ui_pairs[i].en, text))
            return ui_pairs[i].zh;
    return NULL;
}

/* Developer aid: ALICEHUB_UI_MISSING_LOG=<file> records each label drawn
 * without a translation, once. */
static void log_missing(const char *text)
{
    static FILE *log;
    static int state;
    if (state == 0) {
        const char *path = getenv("ALICEHUB_UI_MISSING_LOG");
        log = path && *path ? fopen(path, "a") : NULL;
        state = log ? 1 : -1;
    }
    if (state < 0)
        return;
    enum { SEEN = 1024 };
    static unsigned long seen[SEEN];
    static size_t count;
    unsigned long h = 5381;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        h = h * 33 + *p;
    for (size_t i = 0; i < count; ++i)
        if (seen[i] == h)
            return;
    if (count < SEEN)
        seen[count++] = h;
    fprintf(log, "%s\n", text);
    fflush(log);
}

const char *hub_ui_tr(const char *text)
{
    if (!text || !*text || ui_lang != HUB_UI_LANG_ZH)
        return text;
    const char *hit = exact(text);
    if (hit)
        return hit;
    static char ring[RING][OUT_SIZE];
    static unsigned slot;
    for (size_t i = 0; i < sizeof(ui_pairs) / sizeof(*ui_pairs); ++i) {
        const char *pat = ui_pairs[i].en;
        if (!strchr(pat, '%'))
            continue;
        const char *caps[MAX_CAPS] = {0};
        size_t lens[MAX_CAPS] = {0};
        if (!match(pat, text, caps, lens, 0))
            continue;
        char *out = ring[slot++ % RING];
        size_t n = 0;
        for (const char *t = ui_pairs[i].zh; *t && n + 1 < OUT_SIZE; ++t) {
            if (t[0] == '{' && t[1] >= '1' && t[1] <= '0' + MAX_CAPS && t[2] == '}') {
                int idx = t[1] - '1';
                char cap[OUT_SIZE];
                size_t len = lens[idx] < sizeof(cap) - 1 ? lens[idx] : sizeof(cap) - 1;
                memcpy(cap, caps[idx] ? caps[idx] : "", len);
                cap[len] = '\0';
                const char *value = exact(cap);
                if (!value)
                    value = cap;
                size_t vlen = strlen(value);
                if (n + vlen >= OUT_SIZE)
                    vlen = OUT_SIZE - 1 - n;
                memcpy(out + n, value, vlen);
                n += vlen;
                t += 2;
            } else {
                out[n++] = *t;
            }
        }
        out[n] = '\0';
        return out;
    }
    log_missing(text);
    return text;
}
#endif

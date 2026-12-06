/* Interface text translation for the desktop (Windows) Hub.
 * Screens keep their English source strings; labels are translated when they
 * are drawn. Entries containing printf conversions are matched as patterns and
 * their captured values are translated too. Only built with ALICEHUB_DESKTOP_UI. */
#ifdef ALICEHUB_DESKTOP_UI
#include "hub.h"
#include "platform.h"

#include <ctype.h>
#include <stdio.h>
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
    {"Enable Online access or wait for the other download.", "请开启在线访问，或等待其他下载完成。"},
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
    {"Enable online access", "开启在线访问"},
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
    {"Online access or SD install recovery is unavailable", "在线访问或安装恢复不可用"},
    {"Could not start the online worker", "无法启动在线任务"},
    {"Online Download terms", "在线下载条款"},
    {"DISCLAIMER & TERMS OF USE", "免责声明与使用条款"},
    {"Read the full terms on GitHub before enabling online downloads.", "开启在线下载前，请在 GitHub 上阅读完整条款。"},
    {"Read & Agree", "阅读并同意"},
    {"Decline", "拒绝"},
    {"Open in browser", "在浏览器中打开"},
    {"Browser unavailable. Use another device.", "无法打开浏览器，请使用其他设备查看。"},
    {"Could not save Online Install consent", "无法保存在线安装同意记录"},
    {"Online access", "在线访问"},
    {"Stop Online Install", "停止在线安装"},
    {"Online Install is off", "在线安装未开启"},
    {"Disabling pauses active work. Local games remain available.", "关闭后会暂停进行中的任务，本地游戏仍可使用。"},
    {"Online access is optional. Accept the terms to use the catalog.", "在线访问是可选功能，同意条款后即可使用游戏目录。"},
    {"Disable", "关闭"},
    {"Read terms", "阅读条款"},
    {"Could not disable Online Install on SD", "无法关闭在线安装"},
    {"Online catalog", "在线游戏目录"},
    {"ALICEHUB CDN", "AliceHub CDN"},
    {"Online installs are unavailable. Local games can still be used.", "在线安装不可用，本地游戏仍可使用。"},
    {"Tasks", "任务"},
    {"Read and accept the terms before contacting the CDN.", "连接 CDN 前请先阅读并同意条款。"},
    {"Press Y to change the search.", "按 Tab 修改搜索。"},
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
    {"Built-in CG unlock", "内置CG解锁"},
    {"In game: F1 > Live modifiers > Unlock All CG", "游戏中按 F1 > Live modifiers > Unlock All CG"},
    {"In game: F1 > Unlock all CG & replays", "游戏中按 F1 > Unlock all CG & replays"},
    {"Show all CG & replays: On", "显示全部CG和回想：开"},
    {"Show all CG & replays: Off", "显示全部CG和回想：关"},
    {"Gallery shows everything; your saves are untouched", "鉴赏模式全部可看；不改动你的存档，可随时关闭"},
    {"Select to unlock the whole gallery (undo any time)", "选中即可解锁整个鉴赏模式（随时可关闭）"},
    {"Could not change the gallery setting", "无法更改鉴赏设置"},
    {"Start the game once so its save folder exists, then try again.", "请先启动一次游戏，让它创建存档文件夹，然后再试。"},
    {"Could not open the browser", "无法打开浏览器"},
    {"Search for the game's full-CG save manually.", "请手动搜索该游戏的全CG存档。"},
    {"Could not create the import folder", "无法创建导入文件夹"},
    {"Import folder", "导入文件夹"},
    {"Start the game, press F1, open Live modifiers and choose Unlock All CG.", "启动游戏后按 F1，进入 Live modifiers，选择 Unlock All CG。"},
    {"Load any save, press F1, choose Unlock all CG & replays, then save the game once.", "进入游戏（读任意存档）后按 F1，选择 Unlock all CG & replays，然后再存一次档。"},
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
    {"Catalog, downloads, access and updates", "游戏目录、下载、在线访问和更新"},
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
        if (!strchr(ui_pairs[i].en, '%') && !strcmp(ui_pairs[i].en, text))
            return ui_pairs[i].zh;
    return NULL;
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
    return text;
}
#endif

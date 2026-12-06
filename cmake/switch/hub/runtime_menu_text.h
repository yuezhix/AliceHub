/* Simplified Chinese text for the in-game F1 menu on the desktop (Windows)
 * build. Included by runtime_menu.c only when ALICEHUB_DESKTOP_UI is defined.
 * Menu rows keep their English source labels; menu_tr() translates them when
 * they are drawn, following the Hub's interface language (ui-language.txt in
 * the AliceHub data folder, Chinese unless it says "en"). Labels without an
 * entry are drawn in English. */
#ifndef ALICEHUB_RUNTIME_MENU_TEXT_H
#define ALICEHUB_RUNTIME_MENU_TEXT_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *en, *zh; } MenuTextPair;

static const MenuTextPair menu_text_pairs[] = {
    /* Menu frame */
    {"Resume game", "返回游戏"},
    {"Save screenshot", "保存截图"},
    {"Live modifiers", "实时修改"},
    {"Game menu", "游戏菜单"},
    {"[A] Confirm", "再按一次确认"},
    {"Enter/A: Confirm   Esc/B: Cancel   Arrows/D-pad: Cancel & Move",
     "Enter/A：确认   Esc/B：取消   方向键：取消并移动"},
    {"Arrows/D-pad: Move   Enter/A: Select   Esc/B: Back   F1/L+R: Close",
     "方向键：移动   Enter/A：选择   Esc/B：返回   F1/L+R：关闭"},
    {"Cancelled.", "已取消。"},
    {"Couldn't save screenshot.", "无法保存截图。"},
    {"On", "开"},
    {"Off", "关"},
    {"Run", "执行"},
    {"Reset", "重置"},
    {"Ctrl skip", "Ctrl 快进"},
    {"Skip read text", "跳过已读文本"},
    {"Restart game", "重新开始游戏"},
    {"Text scale (Parts UI)", "文字大小（Parts 界面）"},
    {"Scrollbar scale (Parts UI)", "滚动条大小（Parts 界面）"},
    /* Gallery / CG unlock */
    {"Unlock all CG & replays", "解锁全部 CG 和回想"},
    {"Gallery: show all CG & replays", "鉴赏：显示全部 CG 和回想"},
    {"Queued: resume game to unlock and save all CG & replays.", "已排队：返回游戏后解锁并保存全部 CG 和回想。"},
    {"Couldn't write to the save folder.", "无法写入存档文件夹。"},
    {"Gallery shows everything. Reopen the gallery screen to see it.", "鉴赏已全部显示，重新打开鉴赏画面即可看到。"},
    {"Gallery is back to your real progress.", "鉴赏已恢复为实际进度。"},
    {"Applied for this session; couldn't save settings.", "本次游戏已生效，但设置未能保存。"},
    {"Unlock gallery", "解锁鉴赏"},
    {"Unlock All CG & BGM", "解锁全部 CG 和 BGM"},
    {"Queued: resume game to save all CG & BGM.", "已排队：返回游戏后保存全部 CG 和 BGM。"},
    {"Unlock All CG & Clear Flags", "解锁全部 CG 和通关标记"},
    {"Queued: resume game to save unlocked gallery.", "已排队：返回游戏后保存解锁的鉴赏。"},
    {"Unlock NG+ & Clear Bonuses", "解锁二周目和通关奖励"},
    {"Queued: resume game to save NG+ & clear bonuses.", "已排队：返回游戏后保存二周目和通关奖励。"},
    {"Unlock special items", "解锁特殊道具"},
    /* One-shot actions */
    {"Allies Full HP/MP/VP", "我方 HP/MP/VP 回满"},
    {"Queued: resume game to heal allies.", "已排队：返回游戏后回复我方。"},
    {"Boost Allies in Battle", "战斗中强化我方"},
    {"Queued: resume game to boost allies.", "已排队：返回游戏后强化我方。"},
    {"1-HP Enemies in Battle", "战斗中敌人 HP 变为 1"},
    {"Queued: resume game to set enemies to 1 HP.", "已排队：返回游戏后把敌人 HP 设为 1。"},
    {"Add Money +1,000,000", "金钱 +1,000,000"},
    {"Queued: resume game to add money.", "已排队：返回游戏后增加金钱。"},
    {"Queued for when the game resumes.", "已排队，返回游戏后生效。"},
    {"Heal now", "立即回复"},
    {"Heal party", "回复队伍"},
    {"Refill libido", "补满性欲"},
    {"Refill D2 energy", "补满 D2 能量"},
    {"Set enemy HP to 1", "敌人 HP 设为 1"},
    {"Boost stats", "提升能力"},
    {"Boost party stats", "提升队伍能力"},
    {"Boost ally HP", "提升我方 HP"},
    {"Gold +10000", "金钱 +10000"},
    {"Gold +10M", "金钱 +10M"},
    {"EXP +500", "经验值 +500"},
    {"Clear debt", "清空债务"},
    {"Reset actions", "重置行动次数"},
    /* Toggles */
    {"Lock HP", "锁定 HP"},
    {"Lock HP & MP", "锁定 HP 和 MP"},
    {"Lock HP & stamina", "锁定 HP 和体力"},
    {"Lock HP & energy", "锁定 HP 和能量"},
    {"Lock party HP", "锁定队伍 HP"},
    {"Lock party MP", "锁定队伍 MP"},
    {"Lock party VP", "锁定队伍 VP"},
    {"Lock party HP & AP", "锁定队伍 HP 和 AP"},
    {"Lock ally HP", "锁定我方 HP"},
    {"Lock ally HP and SP", "锁定我方 HP 和 SP"},
    {"Lock ally HP & vitality", "锁定我方 HP 和活力"},
    {"Lock unit HP & SP", "锁定部队 HP 和 SP"},
    {"Lock admiral HP", "锁定提督 HP"},
    {"Lock girl HP", "锁定女孩 HP"},
    {"Lock libido", "锁定性欲"},
    {"Lock affection", "锁定好感度"},
    {"Lock stamina", "锁定体力"},
    {"Lock energy", "锁定能量"},
    {"Lock energy & libido", "锁定能量和性欲"},
    {"Lock technique levels", "锁定技巧等级"},
    {"Lock combo", "锁定连击"},
    {"Lock battle round to 1", "战斗回合锁定为 1"},
    {"Lock mental & refresh", "锁定精神和刷新"},
    {"Lock wild & humor", "锁定野性和幽默"},
    {"Lock Love Guard", "锁定 Love Guard"},
    {"One-hit defeats", "一击必杀"},
    {"Zero enemy attack", "敌人攻击力为 0"},
    {"Zero enemy power", "敌人战力为 0"},
    {"Weaken rivals", "削弱对手"},
    {"Boost leader critical rate", "提高主角暴击率"},
    {"Ally invulnerability", "我方无敌"},
    {"Block debuffs", "免疫减益"},
    {"Infinite AP", "无限 AP"},
    {"Infinite SP", "无限 SP"},
    {"Infinite BP", "无限 BP"},
    {"Infinite TP", "无限 TP"},
    {"Infinite skill uses", "技能无限使用"},
    {"Infinite skills", "无限技能"},
    {"Infinite Zippo", "无限 Zippo"},
    {"Infinite money", "无限金钱"},
    {"Infinite gold", "无限金钱"},
    {"Infinite items", "无限道具"},
    {"Infinite actions", "无限行动"},
    {"Unlimited actions", "无限行动次数"},
    {"Unlimited moves", "无限移动"},
    {"Infinite resources", "无限资源"},
    {"Infinite technology", "无限科技"},
    {"Infinite dungeon actions", "迷宫内无限行动"},
    {"Infinite durability", "无限耐久"},
    {"Infinite magic plates", "无限魔法板"},
    {"Infinite condoms", "无限避孕套"},
    {"Infinite capture ropes", "无限捕获绳"},
    {"No encounters", "不遇敌"},
    {"No cooldowns", "无冷却"},
    {"No spend & EXP boost", "不消耗并提高经验值"},
    {"Disable restrictions", "解除限制"},
    {"Freeze work timer", "冻结工作计时"},
    {"Freeze turn count", "冻结回合数"},
    {"Max resources", "资源全满"},
    {"Max satisfaction", "满意度全满"},
    {"Max luck", "运气全满"},
    {"Max Magnum", "Magnum 全满"},
    {"Max loyalty", "忠诚度全满"},
    {"Max loyalty & popularity", "忠诚度和人气全满"},
    {"Max star peace", "星之和平全满"},
    {"Max affection", "好感度全满"},
    {"Max affection & training", "好感度和调教度全满"},
    {"Max affection, zero jealousy", "好感度全满、嫉妒为 0"},
    {"Max credit", "信用全满"},
    {"Max win stars", "胜利星全满"},
    {"Max peace & love", "和平与爱全满"},
    {"Max customize stats", "改造能力全满"},
    {"Max fondness", "喜爱度全满"},
    {"Max gold", "金钱全满"},
    {"Max gold bars & EXP orbs", "金条和经验球全满"},
    {"Max gold & EXP orbs", "金钱和经验球全满"},
    {"Max durability", "耐久全满"},
    {"Max stamina", "体力全满"},
    {"Max technique levels", "技巧等级全满"},
    {"Max heroine levels", "女主角等级全满"},
    {"Max ropes & feathers", "绳子和羽毛全满"},
    {"Best worker condition", "工人状态最佳"},
    {"Best security", "治安最佳"},
    {"Guaranteed treasure", "必出宝物"},
    {"Guaranteed drops", "必定掉落"},
    {"100% drop rate", "100% 掉落率"},
    {"Growth bonus", "成长加成"},
    {"Casual boosts", "轻松模式加成"},
    {"Always boost", "始终强化"},
    {"Streamer mode", "直播模式"},
    {"Zero debt", "债务为 0"},
    {"Zero pollution", "污染为 0"},
    {"Zero fertilization", "受精率为 0"},
    {"Zero rival semen", "对手精液为 0"},
};

static int menu_text_lang = -1; /* 1 = Chinese, 0 = English */

static const char *menu_text_exact(const char *en)
{
    for (size_t i = 0; i < sizeof(menu_text_pairs) / sizeof(*menu_text_pairs); ++i)
        if (!strcmp(menu_text_pairs[i].en, en))
            return menu_text_pairs[i].zh;
    return NULL;
}

static const char *menu_tr(const char *text)
{
    if (!text || !*text)
        return text;
    if (menu_text_lang < 0) {
        menu_text_lang = 1;
        const char *root = getenv("ALICEHUB_ROOT");
        char path[1024], value[16] = {0};
        if (root && *root && (size_t)snprintf(path, sizeof(path), "%s/ui-language.txt", root) < sizeof(path)) {
            FILE *f = fopen(path, "r");
            if (f) {
                if (fgets(value, sizeof(value), f) && !strncmp(value, "en", 2))
                    menu_text_lang = 0;
                fclose(f);
            }
        }
    }
    if (!menu_text_lang)
        return text;
    const char *hit = menu_text_exact(text);
    if (hit)
        return hit;
    static const char prefix[] = "Confirm: ";
    static const char suffix[] = "? Press Enter/A again to apply, Esc/B to cancel";
    size_t len = strlen(text), plen = sizeof(prefix) - 1, slen = sizeof(suffix) - 1;
    if (len > plen + slen && !strncmp(text, prefix, plen) && !strcmp(text + len - slen, suffix)) {
        static char out[512];
        char label[256];
        size_t n = len - plen - slen;
        if (n >= sizeof(label))
            n = sizeof(label) - 1;
        memcpy(label, text + plen, n);
        label[n] = '\0';
        const char *zh = menu_text_exact(label);
        snprintf(out, sizeof(out), "确认执行「%s」？再按 Enter/A 应用，按 Esc/B 取消", zh ? zh : label);
        return out;
    }
    return text;
}

/* Decodes one UTF-8 sequence; returns its length (at least 1). */
static size_t menu_utf8_next(const char *s, unsigned long *cp)
{
    const unsigned char *u = (const unsigned char *)s;
    size_t n = u[0] < 0x80 ? 1 : (u[0] & 0xe0) == 0xc0 ? 2 : (u[0] & 0xf0) == 0xe0 ? 3 : (u[0] & 0xf8) == 0xf0 ? 4 : 1;
    unsigned long c = n == 1 ? u[0] : n == 2 ? (u[0] & 0x1fu) : n == 3 ? (u[0] & 0x0fu) : (u[0] & 0x07u);
    for (size_t i = 1; i < n; ++i) {
        if ((u[i] & 0xc0) != 0x80) {
            *cp = u[0];
            return 1;
        }
        c = (c << 6) | (u[i] & 0x3fu);
    }
    *cp = c;
    return n;
}

#endif
